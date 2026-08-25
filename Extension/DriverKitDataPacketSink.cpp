#include "DriverKitDataPacketSink.hpp"

#include "AlfaUsbDriver.h"
#include "DriverKitIoBuffer.hpp"

#include <DriverKit/IODispatchQueue.h>
#include <DriverKit/IOLib.h>
#include <DriverKit/OSAction.h>
#include <NetworkingDriverKit/NetworkingDriverKit.h>
#include <USBDriverKit/IOUSBHostInterface.h>
#include <USBDriverKit/IOUSBHostPipe.h>
#include <USBDriverKit/USBDriverKitDefs.h>
#include <os/log.h>

#include <algorithm>
#include <cstring>
#include <limits>

namespace {

constexpr std::array<std::uint8_t, 4> kQueueEndpoints{
    0x05, // AC_BK: background
    0x04, // AC_BE: best effort and management
    0x06, // AC_VI: video
    0x07, // AC_VO: voice
};
constexpr std::uint32_t kControlWriteTimeoutMilliseconds = 1000;
// Bulk endpoint backpressure is unbounded; shutdown and reset abort pending IO.
constexpr std::uint32_t kDataWriteTimeoutMilliseconds = 0;
constexpr char kTxCompletionQueueName[] = "TxCompletionQueue";

} // namespace

DriverKitDataPacketSink::DriverKitDataPacketSink(
    AlfaUsbDriver &owner, IOUSBHostInterface &usbInterface) noexcept
    : owner_(owner), usbInterface_(usbInterface) {}

DriverKitDataPacketSink::~DriverKitDataPacketSink() {
  cancel();
  releaseResources();
}

std::error_code DriverKitDataPacketSink::initialize() {
  for (auto *pipe : pipes_) {
    if (pipe != nullptr) {
      return std::make_error_code(std::errc::operation_in_progress);
    }
  }

  IODispatchQueue *completionQueue = nullptr;
  kern_return_t result =
      IODispatchQueue::Create(kTxCompletionQueueName, 0, 0, &completionQueue);
  if (result != kIOReturnSuccess || completionQueue == nullptr) {
    OSSafeReleaseNULL(completionQueue);
    return result == kIOReturnSuccess
               ? std::make_error_code(std::errc::not_enough_memory)
               : translateError(result);
  }
  result = owner_.SetDispatchQueue(kTxCompletionQueueName, completionQueue);
  OSSafeReleaseNULL(completionQueue);
  if (result != kIOReturnSuccess) {
    return translateError(result);
  }

  for (std::size_t index = 0; index < pipes_.size(); ++index) {
    result = usbInterface_.CopyPipe(kQueueEndpoints[index], &pipes_[index]);
    if (result != kIOReturnSuccess || pipes_[index] == nullptr) {
      releaseResources();
      return result == kIOReturnSuccess
                 ? std::make_error_code(std::errc::no_such_device)
                 : translateError(result);
    }

    IOUSBStandardEndpointDescriptors descriptors{};
    result = pipes_[index]->GetDescriptors(
        &descriptors, kIOUSBGetEndpointDescriptorCurrentPolicy);
    if (result != kIOReturnSuccess) {
      releaseResources();
      return translateError(result);
    }
    const std::uint16_t maxPacketSize =
        USBToHost16(descriptors.descriptor.wMaxPacketSize) & 0x07ffU;
    if (maxPacketSize == 0 || maxPacketSize > kTransferSize) {
      releaseResources();
      return std::make_error_code(std::errc::not_supported);
    }
    os_log(OS_LOG_DEFAULT,
           "AlfaUsbDriver: data TX endpoint=0x%02x max_packet=%u",
           kQueueEndpoints[index], static_cast<unsigned>(maxPacketSize));
  }

  for (std::size_t index = 0; index < slots_.size(); ++index) {
    auto &slot = slots_[index];
    if (const auto error = slot.buffer.prepare(kTransferSize)) {
      releaseResources();
      return error;
    }
    result = owner_.CreateActionCompleteDataOut(sizeof(ActionReference),
                                                &slot.action);
    if (result != kIOReturnSuccess || slot.action == nullptr) {
      releaseResources();
      return result == kIOReturnSuccess
                 ? std::make_error_code(std::errc::not_enough_memory)
                 : translateError(result);
    }
    auto *reference =
        static_cast<ActionReference *>(slot.action->GetReference());
    if (reference == nullptr) {
      releaseResources();
      return std::make_error_code(std::errc::bad_address);
    }
    reference->slot = static_cast<std::uint32_t>(index);
  }

  nextSlot_.store(0, std::memory_order_release);
  lock();
  pendingHead_ = 0;
  pendingTail_ = 0;
  pendingCount_ = 0;
  activeTransferCount_ = 0;
  peakPendingCount_ = 0;
  peakActiveTransferCount_ = 0;
  submissionInProgress_ = false;
  controlTransferInProgress_ = false;
  for (auto &slot : slots_) {
    slot.requestedBytes = 0;
    slot.queue = 0;
    slot.state = TransferState::free;
    slot.abortExpected = false;
  }
  unlock();
  resettingConnection_.store(false, std::memory_order_release);
  dataPathFailed_.store(false, std::memory_order_release);
  canceled_.store(false, std::memory_order_release);
  return {};
}

std::error_code
DriverKitDataPacketSink::send(alfa::Mt7921TxQueue queue,
                              std::span<const std::byte> packet) {
  if (canceled_.load(std::memory_order_acquire) ||
      resettingConnection_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (dataPathFailed_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::io_error);
  }
  if (packet.empty() || packet.size() > kTransferSize) {
    return std::make_error_code(std::errc::invalid_argument);
  }

  const std::size_t selectedQueue = queueIndex(queue);
  if (pipes_[selectedQueue] == nullptr) {
    return std::make_error_code(std::errc::not_connected);
  }

  const std::uint32_t cursor =
      nextSlot_.fetch_add(1, std::memory_order_acq_rel);
  lock();
  if (canceled_.load(std::memory_order_acquire) ||
      resettingConnection_.load(std::memory_order_acquire)) {
    unlock();
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (dataPathFailed_.load(std::memory_order_acquire)) {
    unlock();
    return std::make_error_code(std::errc::io_error);
  }
  if (pendingCount_ == pendingSlots_.size()) {
    noBufferRejections_.fetch_add(1, std::memory_order_relaxed);
    unlock();
    return std::make_error_code(std::errc::no_buffer_space);
  }

  std::size_t selectedSlotIndex = kNoActiveSlot;
  for (std::size_t offset = 0; offset < slots_.size(); ++offset) {
    const std::size_t index = (cursor + offset) % slots_.size();
    if (slots_[index].state == TransferState::free) {
      selectedSlotIndex = index;
      break;
    }
  }
  if (selectedSlotIndex == kNoActiveSlot) {
    noBufferRejections_.fetch_add(1, std::memory_order_relaxed);
    unlock();
    return std::make_error_code(std::errc::no_buffer_space);
  }

  auto &selectedSlot = slots_[selectedSlotIndex];
  std::memcpy(selectedSlot.buffer.bytes(), packet.data(), packet.size());
  selectedSlot.requestedBytes = static_cast<std::uint32_t>(packet.size());
  selectedSlot.queue = static_cast<std::uint8_t>(selectedQueue);
  selectedSlot.state = TransferState::queued;
  selectedSlot.abortExpected = false;
  pendingSlots_[pendingTail_] = static_cast<std::uint16_t>(selectedSlotIndex);
  pendingTail_ = (pendingTail_ + 1) % pendingSlots_.size();
  ++pendingCount_;
  peakPendingCount_ = std::max(peakPendingCount_, pendingCount_);
  unlock();

  submitNext();
  return {};
}

std::error_code
DriverKitDataPacketSink::sendControl(alfa::Mt7921TxQueue queue,
                                     std::span<const std::byte> packet) {
  if (canceled_.load(std::memory_order_acquire) ||
      resettingConnection_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (dataPathFailed_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::io_error);
  }
  if (packet.empty() || packet.size() > kTransferSize) {
    return std::make_error_code(std::errc::invalid_argument);
  }

  const std::size_t selectedQueue = queueIndex(queue);
  IOUSBHostPipe *pipe = pipes_[selectedQueue];
  if (pipe == nullptr) {
    return std::make_error_code(std::errc::not_connected);
  }

  lock();
  if (canceled_.load(std::memory_order_acquire) ||
      resettingConnection_.load(std::memory_order_acquire)) {
    unlock();
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (controlTransferInProgress_ || activeTransferCount_ != 0 ||
      pendingCount_ != 0) {
    unlock();
    return send(queue, packet);
  }
  controlTransferInProgress_ = true;
  unlock();

  DriverKitIoBuffer ioBuffer;
  std::error_code error = ioBuffer.prepare(packet.size());
  std::uint32_t actualByteCount = 0;
  if (!error) {
    std::memcpy(ioBuffer.bytes(), packet.data(), packet.size());
    const kern_return_t result =
        pipe->IO(ioBuffer.memory(), static_cast<std::uint32_t>(packet.size()),
                 &actualByteCount, kControlWriteTimeoutMilliseconds);
    if (result != kIOReturnSuccess) {
      error = translateError(result);
    } else if (actualByteCount != packet.size()) {
      error = std::make_error_code(std::errc::message_size);
    }
  }

  lock();
  controlTransferInProgress_ = false;
  unlock();
  submitNext();

  if (error) {
    os_log(OS_LOG_DEFAULT,
           "AlfaUsbDriver: synchronous control TX failed error=%d "
           "expected=%u actual=%u",
           error.value(), static_cast<unsigned>(packet.size()),
           static_cast<unsigned>(actualByteCount));
  } else {
    os_log(OS_LOG_DEFAULT,
           "AlfaUsbDriver: synchronous control TX completed bytes=%u",
           static_cast<unsigned>(actualByteCount));
  }
  return error;
}

void DriverKitDataPacketSink::submitNext() noexcept {
  lock();
  if (submissionInProgress_) {
    unlock();
    return;
  }
  submissionInProgress_ = true;
  unlock();

  while (true) {
    lock();
    if (canceled_.load(std::memory_order_acquire) ||
        resettingConnection_.load(std::memory_order_acquire) ||
        dataPathFailed_.load(std::memory_order_acquire) ||
        controlTransferInProgress_ ||
        activeTransferCount_ >= kMaximumConcurrentTransfers ||
        pendingCount_ == 0) {
      submissionInProgress_ = false;
      unlock();
      return;
    }

    const std::size_t slotIndex = pendingSlots_[pendingHead_];
    pendingHead_ = (pendingHead_ + 1) % pendingSlots_.size();
    --pendingCount_;
    auto &slot = slots_[slotIndex];
    slot.state = TransferState::inFlight;
    ++activeTransferCount_;
    peakActiveTransferCount_ =
        std::max(peakActiveTransferCount_, activeTransferCount_);
    IOUSBHostPipe *pipe = pipes_[slot.queue];
    const std::uint32_t requestedBytes = slot.requestedBytes;
    OSAction *action = slot.action;
    auto *memory = slot.buffer.memory();
    unlock();

    if (canceled_.load(std::memory_order_acquire) ||
        resettingConnection_.load(std::memory_order_acquire) ||
        dataPathFailed_.load(std::memory_order_acquire)) {
      lock();
      if (slot.state == TransferState::inFlight) {
        --activeTransferCount_;
        slot.requestedBytes = 0;
        slot.state = TransferState::free;
      }
      submissionInProgress_ = false;
      unlock();
      return;
    }

    const kern_return_t result =
        pipe == nullptr ? kIOReturnNotOpen
                        : pipe->AsyncIO(memory, requestedBytes, action,
                                        kDataWriteTimeoutMilliseconds);
    if (result == kIOReturnSuccess) {
      submittedTransfers_.fetch_add(1, std::memory_order_relaxed);
      continue;
    }

    lock();
    if (slot.state == TransferState::inFlight) {
      --activeTransferCount_;
      slot.requestedBytes = 0;
      slot.state = TransferState::free;
    }
    unlock();
    failedTransfers_.fetch_add(1, std::memory_order_relaxed);
    lastCompletionError_.store(result, std::memory_order_release);
    lastExpectedBytes_.store(requestedBytes, std::memory_order_release);
    lastActualBytes_.store(0, std::memory_order_release);
    lastFailedSlot_.store(static_cast<std::uint32_t>(slotIndex),
                          std::memory_order_release);
    os_log(OS_LOG_DEFAULT,
           "AlfaUsbDriver: asynchronous data TX submission failed "
           "slot=%u status=0x%x",
           static_cast<unsigned>(slotIndex), result);
    reportDataPathFailure();
  }
}

bool DriverKitDataPacketSink::complete(OSAction *action, IOReturn status,
                                       std::uint32_t actualByteCount) noexcept {
  if (action == nullptr) {
    lastCompletionError_.store(kIOReturnBadArgument, std::memory_order_release);
    lastExpectedBytes_.store(0, std::memory_order_release);
    lastActualBytes_.store(actualByteCount, std::memory_order_release);
    lastFailedSlot_.store(static_cast<std::uint32_t>(kNoActiveSlot),
                          std::memory_order_release);
    failedTransfers_.fetch_add(1, std::memory_order_relaxed);
    return false;
  }
  const auto *reference =
      static_cast<const ActionReference *>(action->GetReference());
  if (reference == nullptr || reference->slot >= slots_.size()) {
    lastCompletionError_.store(kIOReturnBadArgument, std::memory_order_release);
    lastExpectedBytes_.store(0, std::memory_order_release);
    lastActualBytes_.store(actualByteCount, std::memory_order_release);
    lastFailedSlot_.store(static_cast<std::uint32_t>(kNoActiveSlot),
                          std::memory_order_release);
    failedTransfers_.fetch_add(1, std::memory_order_relaxed);
    return false;
  }

  lock();
  auto &slot = slots_[reference->slot];
  if (slot.state != TransferState::inFlight || activeTransferCount_ == 0) {
    unlock();
    lastCompletionError_.store(kIOReturnBadArgument, std::memory_order_release);
    lastExpectedBytes_.store(0, std::memory_order_release);
    lastActualBytes_.store(actualByteCount, std::memory_order_release);
    lastFailedSlot_.store(reference->slot, std::memory_order_release);
    failedTransfers_.fetch_add(1, std::memory_order_relaxed);
    return false;
  }
  const std::uint32_t expectedBytes = slot.requestedBytes;
  const bool completed =
      status == kIOReturnSuccess && actualByteCount == expectedBytes;
  const bool canceledCompletion =
      status == kIOReturnAborted &&
      (slot.abortExpected || canceled_.load(std::memory_order_acquire) ||
       resettingConnection_.load(std::memory_order_acquire));
  slot.requestedBytes = 0;
  slot.state = TransferState::free;
  slot.abortExpected = false;
  --activeTransferCount_;
  if (!completed && !canceledCompletion) {
    discardPendingLocked();
  }
  unlock();

  if (completed) {
    completedTransfers_.fetch_add(1, std::memory_order_relaxed);
  } else if (!canceledCompletion) {
    const IOReturn error =
        status == kIOReturnSuccess ? kIOReturnUnderrun : status;
    lastCompletionError_.store(error, std::memory_order_release);
    lastExpectedBytes_.store(expectedBytes, std::memory_order_release);
    lastActualBytes_.store(actualByteCount, std::memory_order_release);
    lastFailedSlot_.store(reference->slot, std::memory_order_release);
    failedTransfers_.fetch_add(1, std::memory_order_relaxed);
    os_log(OS_LOG_DEFAULT,
           "AlfaUsbDriver: asynchronous data TX failed slot=%u "
           "status=0x%x expected=%u actual=%u",
           static_cast<unsigned>(reference->slot), error,
           static_cast<unsigned>(expectedBytes),
           static_cast<unsigned>(actualByteCount));
    reportDataPathFailure();
  }
  if (completed) {
    submitNext();
  }
  return completed || canceledCompletion;
}

void DriverKitDataPacketSink::resetConnection() noexcept {
  if (canceled_.load(std::memory_order_acquire)) {
    return;
  }
  resettingConnection_.store(true, std::memory_order_release);
  std::array<bool, kQueueCount> activeQueues{};
  lock();
  discardPendingLocked();
  for (auto &slot : slots_) {
    if (slot.state == TransferState::inFlight && slot.queue < kQueueCount) {
      slot.abortExpected = true;
      activeQueues[slot.queue] = true;
    }
  }
  unlock();
  bool resetSucceeded = true;
  for (std::size_t queue = 0; queue < activeQueues.size(); ++queue) {
    if (!activeQueues[queue] || pipes_[queue] == nullptr) {
      continue;
    }
    const kern_return_t result =
        pipes_[queue]->Abort(kIOUSBAbortSynchronous, kIOReturnAborted, nullptr);
    if (result != kIOReturnSuccess) {
      resetSucceeded = false;
      lock();
      for (auto &slot : slots_) {
        if (slot.state == TransferState::inFlight && slot.queue == queue) {
          slot.abortExpected = false;
        }
      }
      unlock();
      os_log(OS_LOG_DEFAULT,
             "AlfaUsbDriver: active data TX reset failed queue=%u status=0x%x",
             static_cast<unsigned>(queue), result);
    }
  }
  dataPathFailed_.store(!resetSucceeded, std::memory_order_release);
  resettingConnection_.store(false, std::memory_order_release);
}

DriverKitDataPacketSinkDiagnostics
DriverKitDataPacketSink::diagnostics() noexcept {
  DriverKitDataPacketSinkDiagnostics result{
      .submittedTransfers = submittedTransfers_.load(std::memory_order_acquire),
      .completedTransfers = completedTransfers_.load(std::memory_order_acquire),
      .failedTransfers = failedTransfers_.load(std::memory_order_acquire),
      .lastCompletionError = static_cast<std::uint32_t>(
          lastCompletionError_.load(std::memory_order_acquire)),
      .lastExpectedBytes = lastExpectedBytes_.load(std::memory_order_acquire),
      .lastActualBytes = lastActualBytes_.load(std::memory_order_acquire),
      .lastFailedSlot = lastFailedSlot_.load(std::memory_order_acquire),
      .noBufferRejections = noBufferRejections_.load(std::memory_order_acquire),
      .maximumConcurrentTransfers =
          static_cast<std::uint32_t>(kMaximumConcurrentTransfers),
  };
  lock();
  result.activeSlot = std::numeric_limits<std::uint32_t>::max();
  for (std::size_t index = 0; index < slots_.size(); ++index) {
    if (slots_[index].state == TransferState::inFlight) {
      result.activeSlot = static_cast<std::uint32_t>(index);
      break;
    }
  }
  result.pendingCount = static_cast<std::uint32_t>(pendingCount_);
  result.activeTransferCount = static_cast<std::uint32_t>(activeTransferCount_);
  result.peakActiveTransferCount =
      static_cast<std::uint32_t>(peakActiveTransferCount_);
  result.peakPendingCount = static_cast<std::uint32_t>(peakPendingCount_);
  unlock();
  if (dataPathFailed_.load(std::memory_order_acquire)) {
    result.flags |= 1U << 0U;
  }
  if (resettingConnection_.load(std::memory_order_acquire)) {
    result.flags |= 1U << 1U;
  }
  if (canceled_.load(std::memory_order_acquire)) {
    result.flags |= 1U << 2U;
  }
  return result;
}

void DriverKitDataPacketSink::reportDataPathFailure() noexcept {
  if (dataPathFailed_.exchange(true, std::memory_order_acq_rel)) {
    return;
  }
  const IOReturn result = owner_.reportLinkStatus(
      kIOUserNetworkLinkStatusInactive, kIOUserNetworkMediaEthernetAuto);
  os_log(OS_LOG_DEFAULT,
         "AlfaUsbDriver: data TX failure forced station link inactive "
         "status=0x%x",
         result);
}

void DriverKitDataPacketSink::discardPendingLocked() noexcept {
  pendingHead_ = 0;
  pendingTail_ = 0;
  pendingCount_ = 0;
  for (auto &slot : slots_) {
    if (slot.state == TransferState::queued) {
      slot.requestedBytes = 0;
      slot.state = TransferState::free;
    }
  }
}

void DriverKitDataPacketSink::cancel() noexcept {
  canceled_.store(true, std::memory_order_release);
  lock();
  discardPendingLocked();
  unlock();
  for (auto *pipe : pipes_) {
    if (pipe != nullptr) {
      pipe->Abort(kIOUSBAbortSynchronous, kIOReturnAborted, nullptr);
    }
  }
}

void DriverKitDataPacketSink::releaseResources() noexcept {
  for (auto &slot : slots_) {
    if (slot.action != nullptr) {
      slot.action->Cancel(^{
      });
    }
    OSSafeReleaseNULL(slot.action);
    slot.buffer.reset();
    slot.requestedBytes = 0;
    slot.queue = 0;
    slot.state = TransferState::free;
  }
  for (auto *&pipe : pipes_) {
    OSSafeReleaseNULL(pipe);
  }
}

void DriverKitDataPacketSink::lock() noexcept {
  while (queueLock_.test_and_set(std::memory_order_acquire)) {
    queueLock_.wait(true, std::memory_order_acquire);
  }
}

void DriverKitDataPacketSink::unlock() noexcept {
  queueLock_.clear(std::memory_order_release);
  queueLock_.notify_all();
}

std::size_t
DriverKitDataPacketSink::queueIndex(alfa::Mt7921TxQueue queue) noexcept {
  switch (queue) {
  case alfa::Mt7921TxQueue::background:
    return 0;
  case alfa::Mt7921TxQueue::bestEffort:
    return 1;
  case alfa::Mt7921TxQueue::video:
    return 2;
  case alfa::Mt7921TxQueue::voice:
    return 3;
  }
  return 1;
}

std::error_code
DriverKitDataPacketSink::translateError(kern_return_t result) noexcept {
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
