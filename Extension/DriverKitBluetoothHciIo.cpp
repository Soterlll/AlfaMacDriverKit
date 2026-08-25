#include "DriverKitBluetoothHciIo.hpp"

#include "../Driver/Include/Mt7921BluetoothHci.hpp"
#include "AlfaBluetoothDriver.h"
#include "DriverKitIoBuffer.hpp"

#include <DriverKit/IODispatchQueue.h>
#include <DriverKit/IOLib.h>
#include <DriverKit/OSAction.h>
#include <DriverKit/IOTimerDispatchSource.h>
#include <USBDriverKit/IOUSBHostInterface.h>
#include <USBDriverKit/IOUSBHostPipe.h>
#include <USBDriverKit/USBDriverKitDefs.h>
#include <os/log.h>

#include <algorithm>
#include <cstring>
#include <limits>
#include <time.h>

namespace {

constexpr char kEventReadTimerQueueName[] = "BluetoothEventReadTimerQueue";
constexpr char kAclOutCompletionQueueName[] =
    "BluetoothAclOutCompletionQueue";
constexpr std::uint64_t kNanosecondsPerMillisecond = 1'000'000;
constexpr std::uint64_t kEventReadTimerLeewayNanoseconds = 1'000'000;

} // namespace

DriverKitBluetoothHciIo::DriverKitBluetoothHciIo(
    AlfaBluetoothDriver &owner, IOUSBHostInterface &usbInterface,
    std::uint8_t eventInEndpoint,
    std::uint8_t aclInEndpoint, std::uint8_t aclOutEndpoint,
    OSAction *eventReadTimerAction) noexcept
    : owner_(owner), usbInterface_(usbInterface),
      eventInEndpoint_(eventInEndpoint), aclInEndpoint_(aclInEndpoint),
      aclOutEndpoint_(aclOutEndpoint),
      eventReadTimerAction_(eventReadTimerAction) {
  if (eventReadTimerAction_ != nullptr) {
    eventReadTimerAction_->retain();
  }
}

DriverKitBluetoothHciIo::~DriverKitBluetoothHciIo() {
  cancel();
  releaseAclWritePool();
  OSSafeReleaseNULL(aclOutPipe_);
  OSSafeReleaseNULL(aclInPipe_);
  OSSafeReleaseNULL(eventInPipe_);
}

std::error_code DriverKitBluetoothHciIo::initialize() {
  if (eventInPipe_ != nullptr || aclInPipe_ != nullptr ||
      aclOutPipe_ != nullptr) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  kern_return_t result =
      usbInterface_.CopyPipe(eventInEndpoint_, &eventInPipe_);
  if (result == kIOReturnSuccess) {
    result = usbInterface_.CopyPipe(aclInEndpoint_, &aclInPipe_);
  }
  if (result == kIOReturnSuccess) {
    result = usbInterface_.CopyPipe(aclOutEndpoint_, &aclOutPipe_);
  }
  if (result != kIOReturnSuccess || eventInPipe_ == nullptr ||
      aclInPipe_ == nullptr || aclOutPipe_ == nullptr) {
    OSSafeReleaseNULL(aclOutPipe_);
    OSSafeReleaseNULL(aclInPipe_);
    OSSafeReleaseNULL(eventInPipe_);
    return result == kIOReturnSuccess
               ? std::make_error_code(std::errc::no_such_device)
               : translateError(result);
  }
  if (const auto error = initializeEventReadTimer()) {
    OSSafeReleaseNULL(aclOutPipe_);
    OSSafeReleaseNULL(aclInPipe_);
    OSSafeReleaseNULL(eventInPipe_);
    return error;
  }
  if (const auto error = initializeAclWritePool()) {
    cancelEventReadTimer();
    OSSafeReleaseNULL(aclOutPipe_);
    OSSafeReleaseNULL(aclInPipe_);
    OSSafeReleaseNULL(eventInPipe_);
    return error;
  }
  return {};
}

std::error_code DriverKitBluetoothHciIo::initializeAclWritePool() noexcept {
  IODispatchQueue *completionQueue = nullptr;
  kern_return_t result = IODispatchQueue::Create(
      kAclOutCompletionQueueName, 0, 0, &completionQueue);
  if (result != kIOReturnSuccess || completionQueue == nullptr) {
    OSSafeReleaseNULL(completionQueue);
    return result == kIOReturnSuccess
               ? std::make_error_code(std::errc::not_enough_memory)
               : translateError(result);
  }
  result = owner_.SetDispatchQueue(kAclOutCompletionQueueName,
                                   completionQueue);
  OSSafeReleaseNULL(completionQueue);
  if (result != kIOReturnSuccess) {
    return translateError(result);
  }

  for (std::size_t index = 0; index < aclWriteSlots_.size(); ++index) {
    auto &slot = aclWriteSlots_[index];
    if (const auto error = slot.buffer.prepare(maximumAclPacketSize)) {
      releaseAclWritePool();
      return error;
    }
    result = owner_.CreateActionCompleteBluetoothAclOut(
        sizeof(AclWriteActionReference), &slot.action);
    if (result != kIOReturnSuccess || slot.action == nullptr) {
      releaseAclWritePool();
      return result == kIOReturnSuccess
                 ? std::make_error_code(std::errc::not_enough_memory)
                 : translateError(result);
    }
    auto *reference = static_cast<AclWriteActionReference *>(
        slot.action->GetReference());
    if (reference == nullptr) {
      releaseAclWritePool();
      return std::make_error_code(std::errc::bad_address);
    }
    reference->slot = static_cast<std::uint32_t>(index);
  }
  nextAclWriteSlot_.store(0, std::memory_order_release);
  aclWriteCanceled_.store(false, std::memory_order_release);
  aclWriteFailed_.store(false, std::memory_order_release);
  return {};
}

std::error_code DriverKitBluetoothHciIo::initializeEventReadTimer() noexcept {
  if (eventReadTimerAction_ == nullptr || eventReadTimerQueue_ != nullptr ||
      eventReadTimer_ != nullptr) {
    return std::make_error_code(std::errc::invalid_argument);
  }
  kern_return_t result = IODispatchQueue::Create(
      kEventReadTimerQueueName, 0, 0, &eventReadTimerQueue_);
  if (result == kIOReturnSuccess && eventReadTimerQueue_ != nullptr) {
    result = IOTimerDispatchSource::Create(eventReadTimerQueue_,
                                           &eventReadTimer_);
  }
  if (result != kIOReturnSuccess || eventReadTimer_ == nullptr) {
    cancelEventReadTimer();
    return result == kIOReturnSuccess
               ? std::make_error_code(std::errc::not_enough_memory)
               : translateError(result);
  }
  result = eventReadTimer_->SetHandler(eventReadTimerAction_);
  if (result == kIOReturnSuccess) {
    result = eventReadTimer_->SetEnableWithCompletion(true, nullptr);
  }
  if (result != kIOReturnSuccess) {
    cancelEventReadTimer();
    return translateError(result);
  }
  return {};
}

void DriverKitBluetoothHciIo::cancelEventReadTimer() noexcept {
  activeEventReadGeneration_.store(0, std::memory_order_release);
  activeEventReadDeadlineNanoseconds_.store(0, std::memory_order_release);
  timedOutEventReadGeneration_.store(0, std::memory_order_release);

  IOTimerDispatchSource *timer = eventReadTimer_;
  eventReadTimer_ = nullptr;
  if (timer != nullptr) {
    std::atomic<bool> completed{false};
    auto *completion = &completed;
    const kern_return_t result = timer->Cancel(^{
      completion->store(true, std::memory_order_release);
      completion->notify_all();
    });
    if (result == kIOReturnSuccess) {
      while (!completed.load(std::memory_order_acquire)) {
        completed.wait(false, std::memory_order_acquire);
      }
    }
    OSSafeReleaseNULL(timer);
  }
  if (eventReadTimerAction_ != nullptr) {
    eventReadTimerAction_->Cancel(^{
    });
  }
  OSSafeReleaseNULL(eventReadTimerAction_);

  IODispatchQueue *queue = eventReadTimerQueue_;
  eventReadTimerQueue_ = nullptr;
  if (queue != nullptr) {
    std::atomic<bool> completed{false};
    auto *completion = &completed;
    const kern_return_t result = queue->Cancel(^{
      completion->store(true, std::memory_order_release);
      completion->notify_all();
    });
    if (result == kIOReturnSuccess) {
      while (!completed.load(std::memory_order_acquire)) {
        completed.wait(false, std::memory_order_acquire);
      }
    }
    OSSafeReleaseNULL(queue);
  }
}

std::error_code DriverKitBluetoothHciIo::armEventReadTimer(
    std::uint32_t timeoutMilliseconds, std::uint64_t &generation) noexcept {
  generation = 0;
  if (timeoutMilliseconds == 0 || eventReadTimerQueue_ == nullptr ||
      eventReadTimer_ == nullptr) {
    return std::make_error_code(std::errc::invalid_argument);
  }

  generation =
      eventReadTimerSequence_.fetch_add(1, std::memory_order_acq_rel) + 1;
  if (generation == 0) {
    generation =
        eventReadTimerSequence_.fetch_add(1, std::memory_order_acq_rel) + 1;
  }
  const std::uint64_t now = clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW);
  const std::uint64_t duration =
      static_cast<std::uint64_t>(timeoutMilliseconds) *
      kNanosecondsPerMillisecond;
  if (now > std::numeric_limits<std::uint64_t>::max() - duration) {
    generation = 0;
    return std::make_error_code(std::errc::value_too_large);
  }
  const std::uint64_t deadline = now + duration;
  timedOutEventReadGeneration_.store(0, std::memory_order_release);
  activeEventReadDeadlineNanoseconds_.store(deadline,
                                            std::memory_order_release);
  activeEventReadGeneration_.store(generation, std::memory_order_release);

  __block kern_return_t result = kIOReturnSuccess;
  eventReadTimerQueue_->DispatchSync(^{
    if (eventReadTimer_ == nullptr ||
        activeEventReadGeneration_.load(std::memory_order_acquire) !=
            generation) {
      result = kIOReturnAborted;
      return;
    }
    result = eventReadTimer_->WakeAtTime(
        kIOTimerClockMonotonicRaw, deadline,
        kEventReadTimerLeewayNanoseconds);
  });
  if (result != kIOReturnSuccess) {
    activeEventReadGeneration_.store(0, std::memory_order_release);
    activeEventReadDeadlineNanoseconds_.store(0,
                                              std::memory_order_release);
    generation = 0;
    return translateError(result);
  }
  return {};
}

bool DriverKitBluetoothHciIo::finishEventReadTimer(
    std::uint64_t generation) noexcept {
  std::uint64_t expected = generation;
  activeEventReadGeneration_.compare_exchange_strong(
      expected, 0, std::memory_order_acq_rel);
  activeEventReadDeadlineNanoseconds_.store(0, std::memory_order_release);
  return timedOutEventReadGeneration_.exchange(0,
                                                std::memory_order_acq_rel) ==
         generation;
}

void DriverKitBluetoothHciIo::eventReadTimerOccurred(
    std::uint64_t time) noexcept {
  (void)time;
  const std::uint64_t generation =
      activeEventReadGeneration_.load(std::memory_order_acquire);
  const std::uint64_t deadline =
      activeEventReadDeadlineNanoseconds_.load(std::memory_order_acquire);
  if (generation == 0 || deadline == 0 || eventReadTimer_ == nullptr) {
    return;
  }
  const std::uint64_t now = clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW);
  if (now < deadline) {
    eventReadTimer_->WakeAtTime(kIOTimerClockMonotonicRaw, deadline,
                                kEventReadTimerLeewayNanoseconds);
    return;
  }
  std::uint64_t expected = generation;
  if (!activeEventReadGeneration_.compare_exchange_strong(
          expected, 0, std::memory_order_acq_rel)) {
    return;
  }
  activeEventReadDeadlineNanoseconds_.store(0, std::memory_order_release);
  timedOutEventReadGeneration_.store(generation, std::memory_order_release);
  if (eventInPipe_ != nullptr) {
    eventInPipe_->Abort(kIOUSBAbortAsynchronous, kIOReturnAborted, nullptr);
  }
}

std::error_code
DriverKitBluetoothHciIo::readEvent(std::span<std::byte> destination,
                                   std::size_t &transferred,
                                   std::uint32_t timeoutMilliseconds) {
  if (dequeueEvent(destination, transferred)) {
    return {};
  }
  return readRawEvent(destination, transferred, timeoutMilliseconds);
}

std::error_code
DriverKitBluetoothHciIo::beginEventOperation(bool cancelableRead) noexcept {
  if (eventOperationInProgress_.test_and_set(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  eventOperationKind_.store(cancelableRead ? EventOperationKind::cancelableRead
                                           : EventOperationKind::command,
                            std::memory_order_release);
  return {};
}

void DriverKitBluetoothHciIo::endEventOperation() noexcept {
  eventOperationKind_.store(EventOperationKind::none,
                            std::memory_order_release);
  eventOperationInProgress_.clear(std::memory_order_release);
}

std::error_code DriverKitBluetoothHciIo::readCommandEvent(
    std::uint16_t opcode, std::span<std::byte> destination,
    std::size_t &transferred, std::uint32_t timeoutMilliseconds) {
  std::array<std::byte, maximumEventSize> event{};
  for (std::size_t attempt = 0; attempt < eventQueueCapacity; ++attempt) {
    std::size_t eventLength = 0;
    if (const auto error =
            readRawEvent(event, eventLength, timeoutMilliseconds)) {
      return error;
    }
    const auto packet = std::span<const std::byte>(event).first(eventLength);
    const auto parsed = alfa::Mt7921BluetoothHci::parseEvent(packet);
    if (parsed && parsed->opcode == opcode &&
        (parsed->kind == alfa::Mt7921BluetoothHciEventKind::commandComplete ||
         parsed->kind == alfa::Mt7921BluetoothHciEventKind::commandStatus)) {
      if (packet.size() > destination.size()) {
        return std::make_error_code(std::errc::message_size);
      }
      std::copy(packet.begin(), packet.end(), destination.begin());
      transferred = packet.size();
      return {};
    }
    if (!queueEvent(packet)) {
      return std::make_error_code(std::errc::no_buffer_space);
    }
  }
  return std::make_error_code(std::errc::no_buffer_space);
}

std::error_code
DriverKitBluetoothHciIo::readAcl(std::span<std::byte> destination,
                                 std::size_t &transferred,
                                 std::uint32_t timeoutMilliseconds) {
  return read(aclInPipe_, destination, transferred, timeoutMilliseconds);
}

std::error_code
DriverKitBluetoothHciIo::beginAclReadOperation() noexcept {
  if (aclReadOperationInProgress_.test_and_set(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  return {};
}

void DriverKitBluetoothHciIo::endAclReadOperation() noexcept {
  aclReadOperationInProgress_.clear(std::memory_order_release);
}

std::error_code
DriverKitBluetoothHciIo::writeAcl(std::span<const std::byte> packet,
                                  std::uint32_t timeoutMilliseconds) {
  if (aclOutPipe_ == nullptr) {
    return std::make_error_code(std::errc::not_connected);
  }
  if (packet.empty() || packet.size() > maximumAclPacketSize ||
      timeoutMilliseconds == 0) {
    return std::make_error_code(std::errc::invalid_argument);
  }
  if (aclWriteCanceled_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (aclWriteFailed_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::io_error);
  }

  const std::uint32_t cursor =
      nextAclWriteSlot_.fetch_add(1, std::memory_order_acq_rel);
  lockAclWrites();
  std::size_t selectedSlot = aclWriteSlots_.size();
  for (std::size_t offset = 0; offset < aclWriteSlots_.size(); ++offset) {
    const std::size_t index = (cursor + offset) % aclWriteSlots_.size();
    if (!aclWriteSlots_[index].inFlight) {
      selectedSlot = index;
      break;
    }
  }
  if (selectedSlot == aclWriteSlots_.size()) {
    unlockAclWrites();
    return std::make_error_code(std::errc::no_buffer_space);
  }
  auto &slot = aclWriteSlots_[selectedSlot];
  std::memcpy(slot.buffer.bytes(), packet.data(), packet.size());
  slot.requestedBytes = static_cast<std::uint32_t>(packet.size());
  slot.inFlight = true;
  slot.abortExpected = false;
  IOBufferMemoryDescriptor *memory = slot.buffer.memory();
  OSAction *action = slot.action;
  unlockAclWrites();

  const kern_return_t result = aclOutPipe_->AsyncIO(
      memory, static_cast<std::uint32_t>(packet.size()), action, 0);
  if (result != kIOReturnSuccess) {
    lockAclWrites();
    slot.requestedBytes = 0;
    slot.inFlight = false;
    unlockAclWrites();
    return translateError(result);
  }
  return {};
}

bool DriverKitBluetoothHciIo::completeAclWrite(
    OSAction *action, IOReturn status,
    std::uint32_t actualByteCount) noexcept {
  if (action == nullptr) {
    aclWriteFailed_.store(true, std::memory_order_release);
    return false;
  }
  const auto *reference = static_cast<const AclWriteActionReference *>(
      action->GetReference());
  if (reference == nullptr || reference->slot >= aclWriteSlots_.size()) {
    aclWriteFailed_.store(true, std::memory_order_release);
    return false;
  }

  lockAclWrites();
  auto &slot = aclWriteSlots_[reference->slot];
  if (!slot.inFlight) {
    unlockAclWrites();
    aclWriteFailed_.store(true, std::memory_order_release);
    return false;
  }
  const std::uint32_t expectedBytes = slot.requestedBytes;
  const bool canceledCompletion =
      status == kIOReturnAborted &&
      (slot.abortExpected ||
       aclWriteCanceled_.load(std::memory_order_acquire));
  const bool completed =
      status == kIOReturnSuccess && actualByteCount == expectedBytes;
  slot.requestedBytes = 0;
  slot.inFlight = false;
  slot.abortExpected = false;
  unlockAclWrites();

  if (!completed && !canceledCompletion) {
    aclWriteFailed_.store(true, std::memory_order_release);
    os_log(OS_LOG_DEFAULT,
           "AlfaBluetoothDriver: asynchronous ACL OUT failed slot=%u "
           "status=0x%x expected=%u actual=%u",
           reference->slot, status, expectedBytes, actualByteCount);
  }
  return completed || canceledCompletion;
}

std::error_code DriverKitBluetoothHciIo::cancelEventRead() noexcept {
  if (eventInPipe_ == nullptr) {
    return std::make_error_code(std::errc::not_connected);
  }
  if (eventOperationKind_.load(std::memory_order_acquire) !=
      EventOperationKind::cancelableRead) {
    return {};
  }
  return translateError(
      eventInPipe_->Abort(kIOUSBAbortAsynchronous, kIOReturnAborted, nullptr));
}

std::error_code DriverKitBluetoothHciIo::cancelAclRead() noexcept {
  if (aclInPipe_ == nullptr) {
    return std::make_error_code(std::errc::not_connected);
  }
  if (!aclReadOperationInProgress_.test(std::memory_order_acquire)) {
    return {};
  }
  return translateError(
      aclInPipe_->Abort(kIOUSBAbortAsynchronous, kIOReturnAborted, nullptr));
}

std::error_code
DriverKitBluetoothHciIo::readRawEvent(std::span<std::byte> destination,
                                      std::size_t &transferred,
                                      std::uint32_t timeoutMilliseconds) {
  std::uint64_t generation = 0;
  if (const auto error =
          armEventReadTimer(timeoutMilliseconds, generation)) {
    return error;
  }
  const auto error = read(eventInPipe_, destination, transferred, 0);
  const bool timedOut = finishEventReadTimer(generation);
  return timedOut && error == std::errc::operation_canceled
             ? std::make_error_code(std::errc::timed_out)
             : error;
}

bool DriverKitBluetoothHciIo::queueEvent(
    std::span<const std::byte> event) noexcept {
  if (event.empty() || event.size() > maximumEventSize ||
      eventQueueCount_ >= eventQueueCapacity) {
    return false;
  }
  const std::size_t tail =
      (eventQueueHead_ + eventQueueCount_) % eventQueueCapacity;
  std::copy(event.begin(), event.end(), eventQueue_[tail].begin());
  eventLengths_[tail] = event.size();
  ++eventQueueCount_;
  return true;
}

bool DriverKitBluetoothHciIo::dequeueEvent(std::span<std::byte> destination,
                                           std::size_t &transferred) noexcept {
  transferred = 0;
  if (eventQueueCount_ == 0) {
    return false;
  }
  const std::size_t length = eventLengths_[eventQueueHead_];
  if (length > destination.size()) {
    return false;
  }
  std::copy_n(eventQueue_[eventQueueHead_].begin(), length,
              destination.begin());
  eventLengths_[eventQueueHead_] = 0;
  eventQueueHead_ = (eventQueueHead_ + 1) % eventQueueCapacity;
  --eventQueueCount_;
  transferred = length;
  return true;
}

void DriverKitBluetoothHciIo::cancel() noexcept {
  aclWriteCanceled_.store(true, std::memory_order_release);
  activeEventReadGeneration_.store(0, std::memory_order_release);
  activeEventReadDeadlineNanoseconds_.store(0, std::memory_order_release);
  if (eventInPipe_ != nullptr) {
    eventInPipe_->Abort(kIOUSBAbortSynchronous, kIOReturnAborted, nullptr);
  }
  if (aclInPipe_ != nullptr) {
    aclInPipe_->Abort(kIOUSBAbortSynchronous, kIOReturnAborted, nullptr);
  }
  if (aclOutPipe_ != nullptr) {
    lockAclWrites();
    for (auto &slot : aclWriteSlots_) {
      if (slot.inFlight) {
        slot.abortExpected = true;
      }
    }
    unlockAclWrites();
    aclOutPipe_->Abort(kIOUSBAbortSynchronous, kIOReturnAborted, nullptr);
  }
  cancelEventReadTimer();
}

void DriverKitBluetoothHciIo::releaseAclWritePool() noexcept {
  for (auto &slot : aclWriteSlots_) {
    if (slot.action != nullptr) {
      slot.action->Cancel(^{});
    }
    OSSafeReleaseNULL(slot.action);
    slot.buffer.reset();
    slot.requestedBytes = 0;
    slot.inFlight = false;
    slot.abortExpected = false;
  }
}

void DriverKitBluetoothHciIo::lockAclWrites() noexcept {
  while (aclWriteLock_.test_and_set(std::memory_order_acquire)) {
    aclWriteLock_.wait(true, std::memory_order_acquire);
  }
}

void DriverKitBluetoothHciIo::unlockAclWrites() noexcept {
  aclWriteLock_.clear(std::memory_order_release);
  aclWriteLock_.notify_all();
}

std::error_code DriverKitBluetoothHciIo::read(
    IOUSBHostPipe *pipe, std::span<std::byte> destination,
    std::size_t &transferred, std::uint32_t timeoutMilliseconds) {
  transferred = 0;
  if (pipe == nullptr) {
    return std::make_error_code(std::errc::not_connected);
  }
  const bool interruptEndpoint = pipe == eventInPipe_;
  if (destination.empty() || destination.size() > UINT32_MAX ||
      (!interruptEndpoint && timeoutMilliseconds == 0)) {
    return std::make_error_code(std::errc::invalid_argument);
  }
  DriverKitIoBuffer buffer;
  if (const auto error = buffer.prepare(destination.size())) {
    return error;
  }
  std::uint32_t actual = 0;
  const std::uint32_t ioTimeoutMilliseconds =
      interruptEndpoint ? 0 : timeoutMilliseconds;
  const kern_return_t result =
      pipe->IO(buffer.memory(), static_cast<std::uint32_t>(destination.size()),
               &actual, ioTimeoutMilliseconds);
  if (result != kIOReturnSuccess) {
    os_log(OS_LOG_DEFAULT,
           "AlfaBluetoothDriver: HCI IN failed endpoint=0x%02x "
           "result=0x%x requested=%zu actual=%u",
           pipe == eventInPipe_ ? eventInEndpoint_ : aclInEndpoint_, result,
           destination.size(), actual);
    return translateError(result);
  }
  if (actual == 0) {
    return std::make_error_code(std::errc::timed_out);
  }
  if (actual > destination.size() || actual > buffer.length()) {
    return std::make_error_code(std::errc::message_size);
  }
  std::memcpy(destination.data(), buffer.bytes(), actual);
  transferred = actual;
  return {};
}

std::error_code
DriverKitBluetoothHciIo::translateError(kern_return_t result) noexcept {
  if (result == kIOReturnSuccess) {
    return {};
  }
  if (result == kIOReturnTimeout) {
    return std::make_error_code(std::errc::timed_out);
  }
  if (result == kIOReturnAborted) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (result == kIOReturnNoDevice || result == kIOReturnNotOpen) {
    return std::make_error_code(std::errc::not_connected);
  }
  if (result == kIOReturnNoMemory) {
    return std::make_error_code(std::errc::not_enough_memory);
  }
  return std::make_error_code(std::errc::io_error);
}
