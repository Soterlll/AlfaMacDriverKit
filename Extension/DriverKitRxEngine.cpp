#include "DriverKitRxEngine.hpp"

#include "AlfaUsbDriver.h"
#include "DriverKitUsbEndpoints.hpp"

#include "../Driver/Include/Mt7921RxResubmitPolicy.hpp"

#include <DriverKit/IODispatchQueue.h>
#include <DriverKit/IOLib.h>
#include <DriverKit/IOTimerDispatchSource.h>
#include <DriverKit/OSAction.h>
#include <USBDriverKit/IOUSBHostInterface.h>
#include <USBDriverKit/IOUSBHostPipe.h>
#include <USBDriverKit/USBDriverKitDefs.h>
#include <os/log.h>

#include <algorithm>
#include <cstring>
#include <limits>
#include <optional>
#include <time.h>

namespace {

constexpr char kRxCompletionQueueName[] = "RxCompletionQueue";
constexpr char kStationQueueName[] = "StationManagementQueue";
constexpr std::uint64_t kNanosecondsPerMicrosecond = 1'000;
constexpr std::uint64_t kNanosecondsPerMillisecond = 1'000'000;
constexpr std::uint64_t kStationTimerLeewayNanoseconds = 1'000'000;

class FlagGuard {
public:
  explicit FlagGuard(std::atomic_flag &flag) noexcept : flag_(flag) {
    while (flag_.test_and_set(std::memory_order_acquire)) {
    }
  }

  ~FlagGuard() { flag_.clear(std::memory_order_release); }

  FlagGuard(const FlagGuard &) = delete;
  FlagGuard &operator=(const FlagGuard &) = delete;

private:
  std::atomic_flag &flag_;
};

bool isPotentialStationManagementFrame(
    const alfa::Mt7921RxFrameView &frame) noexcept {
  if (frame.fcsError || frame.bytes.size() < 24) {
    return false;
  }
  const std::uint16_t control =
      std::to_integer<std::uint16_t>(frame.bytes[0]) |
      (std::to_integer<std::uint16_t>(frame.bytes[1]) << 8U);
  if ((control & 0x000fU) != 0 || ((control >> 2U) & 0x03U) != 0 ||
      (control & 0x4300U) != 0) {
    return false;
  }
  const std::uint8_t subtype =
      static_cast<std::uint8_t>((control >> 4U) & 0x0fU);
  return subtype == 1 || subtype == 3 || subtype == 5 || subtype == 10 ||
         subtype == 11 || subtype == 12 || subtype == 13;
}

} // namespace

DriverKitRxEngine::DriverKitRxEngine(AlfaUsbDriver &owner,
                                     IOUSBHostInterface &usbInterface) noexcept
    : owner_(owner), usbInterface_(usbInterface), pipeline_(*this) {}

DriverKitRxEngine::~DriverKitRxEngine() { cancel(); }

std::error_code DriverKitRxEngine::initialize() {
  if (commandResponseInPipe_ != nullptr || packetDataInPipe_ != nullptr) {
    return std::make_error_code(std::errc::operation_in_progress);
  }

  IODispatchQueue *completionQueue = nullptr;
  kern_return_t result =
      IODispatchQueue::Create(kRxCompletionQueueName, 0, 0, &completionQueue);
  if (result != kIOReturnSuccess || completionQueue == nullptr) {
    OSSafeReleaseNULL(completionQueue);
    return result == kIOReturnSuccess
               ? std::make_error_code(std::errc::not_enough_memory)
               : translateError(result);
  }
  result = owner_.SetDispatchQueue(kRxCompletionQueueName, completionQueue);
  OSSafeReleaseNULL(completionQueue);
  if (result != kIOReturnSuccess) {
    return translateError(result);
  }

  result = IODispatchQueue::Create(kStationQueueName, 0, 0, &stationQueue_);
  if (result != kIOReturnSuccess || stationQueue_ == nullptr) {
    OSSafeReleaseNULL(stationQueue_);
    return result == kIOReturnSuccess
               ? std::make_error_code(std::errc::not_enough_memory)
               : translateError(result);
  }
  if (const auto error = initializeStationTimer()) {
    releaseResources();
    return error;
  }
  if (const auto error = initializeStationReorderTimer()) {
    releaseResources();
    return error;
  }

  result = usbInterface_.CopyPipe(alfa::usb::kCommandResponseInEndpoint,
                                  &commandResponseInPipe_);
  if (result != kIOReturnSuccess || commandResponseInPipe_ == nullptr) {
    OSSafeReleaseNULL(commandResponseInPipe_);
    return result == kIOReturnSuccess
               ? std::make_error_code(std::errc::no_such_device)
               : translateError(result);
  }
  result = usbInterface_.CopyPipe(alfa::usb::kPacketDataInEndpoint,
                                  &packetDataInPipe_);
  if (result != kIOReturnSuccess || packetDataInPipe_ == nullptr) {
    releaseResources();
    return result == kIOReturnSuccess
               ? std::make_error_code(std::errc::no_such_device)
               : translateError(result);
  }

  for (std::size_t index = 0; index < slots_.size(); ++index) {
    auto &slot = slots_[index];
    slot.pipe = index < kCommandResponseTransferSlotCount
                    ? commandResponseInPipe_
                    : packetDataInPipe_;
    if (const std::error_code error = slot.buffer.prepare(kTransferSize)) {
      releaseResources();
      return error;
    }

    result = owner_.CreateActionCompletePrimaryIn(sizeof(ActionReference),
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

  canceled_.store(false, std::memory_order_release);
  return {};
}

std::error_code DriverKitRxEngine::start() {
  if (commandResponseInPipe_ == nullptr || packetDataInPipe_ == nullptr) {
    return std::make_error_code(std::errc::not_connected);
  }
  if (running_.exchange(true, std::memory_order_acq_rel)) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  canceled_.store(false, std::memory_order_release);

  for (std::size_t index = 0; index < slots_.size(); ++index) {
    if (const std::error_code error = submit(index)) {
      running_.store(false, std::memory_order_release);
      commandResponseInPipe_->Abort(kIOUSBAbortSynchronous, kIOReturnAborted,
                                    nullptr);
      packetDataInPipe_->Abort(kIOUSBAbortSynchronous, kIOReturnAborted,
                               nullptr);
      return error;
    }
  }
  return {};
}

std::error_code DriverKitRxEngine::submit(std::size_t slotIndex) noexcept {
  if (!running_.load(std::memory_order_acquire) ||
      canceled_.load(std::memory_order_acquire) || slotIndex >= slots_.size()) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  auto &slot = slots_[slotIndex];
  if (slot.pipe == nullptr || slot.buffer.memory() == nullptr ||
      slot.action == nullptr) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  bool expected = false;
  if (!slot.pending.compare_exchange_strong(expected, true,
                                            std::memory_order_acq_rel)) {
    return std::make_error_code(std::errc::operation_in_progress);
  }

  const kern_return_t result = slot.pipe->AsyncIO(
      slot.buffer.memory(), static_cast<std::uint32_t>(kTransferSize),
      slot.action, 0);
  if (result != kIOReturnSuccess) {
    slot.pending.store(false, std::memory_order_release);
    lastIoError_.store(result, std::memory_order_release);
  }
  return translateError(result);
}

void DriverKitRxEngine::recoverSlot(std::size_t slotIndex) noexcept {
  if (slotIndex >= slots_.size() ||
      slots_[slotIndex].pending.load(std::memory_order_acquire)) {
    return;
  }

  const auto result = alfa::Mt7921RxResubmitPolicy::run(
      [this, slotIndex]() { return submit(slotIndex); },
      [](std::uint32_t delayMicroseconds) { IODelay(delayMicroseconds); });
  if (!result.error || result.error == std::errc::operation_canceled ||
      result.error == std::errc::not_connected) {
    return;
  }

  os_log(OS_LOG_DEFAULT,
         "AlfaUsbDriver: RX resubmit failed slot=%u attempts=%u error=%d",
         static_cast<unsigned>(slotIndex),
         static_cast<unsigned>(result.attempts), result.error.value());
}

void DriverKitRxEngine::complete(OSAction *action, IOReturn status,
                                 std::uint32_t actualByteCount,
                                 std::uint64_t completionTimestamp) noexcept {
  if (action == nullptr) {
    return;
  }
  const auto *reference =
      static_cast<const ActionReference *>(action->GetReference());
  if (reference == nullptr || reference->slot >= slots_.size()) {
    lastIoError_.store(kIOReturnBadArgument, std::memory_order_release);
    return;
  }

  auto &slot = slots_[reference->slot];
  slot.pending.store(false, std::memory_order_release);
  const bool stationPacketCompletion =
      reference->slot >= kCommandResponseTransferSlotCount &&
      stationModeActive_.load(std::memory_order_acquire);
  if (stationPacketCompletion) {
    stationPacketCompletions_.fetch_add(1, std::memory_order_relaxed);
    stationPacketBytes_.fetch_add(actualByteCount, std::memory_order_relaxed);
    if (status != kIOReturnSuccess) {
      stationPacketFailures_.fetch_add(1, std::memory_order_relaxed);
    }
  }
  if (status == kIOReturnSuccess && actualByteCount != 0 &&
      actualByteCount <= slot.buffer.length() &&
      slot.buffer.bytes() != nullptr) {
    const auto bytes =
        std::span<const std::byte>(slot.buffer.bytes(), actualByteCount);
    const std::uint32_t channel =
        encodedChannel_.load(std::memory_order_acquire);
    const alfa::Channel fallback{
        static_cast<std::uint16_t>(channel & 0xffffU),
        static_cast<alfa::RadioBand>((channel >> 16U) & 0xffU)};
    FlagGuard pipelineGuard{pipelineLock_};
    activeCompletionTimestamp_.store(completionTimestamp,
                                     std::memory_order_release);
    const auto previousScanObservations =
        pipeline_.statistics().scanObservations;
    const auto pipelineError = pipeline_.process(bytes, fallback);
    refreshPipelineSnapshot(pipeline_.statistics().scanObservations !=
                            previousScanObservations);
    if (pipelineError != alfa::Mt7921MonitorPipelineError::none) {
      lastIoError_.store(kIOReturnBadMedia, std::memory_order_release);
      if (stationPacketCompletion) {
        stationParseErrors_.fetch_add(1, std::memory_order_relaxed);
      }
    }
  } else if (status != kIOReturnAborted) {
    lastIoError_.store(status == kIOReturnSuccess ? kIOReturnUnderrun : status,
                       std::memory_order_release);
  }

  recoverSlot(reference->slot);
}

std::error_code DriverKitRxEngine::read(std::span<std::byte> destination,
                                        std::size_t &transferred,
                                        std::uint32_t timeoutMilliseconds) {
  transferred = 0;
  if (destination.empty() || timeoutMilliseconds == 0) {
    return std::make_error_code(std::errc::invalid_argument);
  }

  std::vector<std::byte> packet;
  for (std::uint32_t elapsed = 0; elapsed < timeoutMilliseconds; ++elapsed) {
    if (canceled_.load(std::memory_order_acquire)) {
      return std::make_error_code(std::errc::operation_canceled);
    }
    if (popMcuPacket(packet)) {
      if (packet.size() > destination.size()) {
        return std::make_error_code(std::errc::message_size);
      }
      std::copy(packet.begin(), packet.end(), destination.begin());
      transferred = packet.size();
      return {};
    }
    IODelay(1000);
  }
  return std::make_error_code(std::errc::timed_out);
}

bool DriverKitRxEngine::popMcuPacket(std::vector<std::byte> &packet) noexcept {
  FlagGuard guard{mcuQueueLock_};
  if (mcuQueueSize_ == 0) {
    return false;
  }
  packet = std::move(mcuQueue_[mcuQueueHead_]);
  mcuQueue_[mcuQueueHead_].clear();
  mcuQueueHead_ = (mcuQueueHead_ + 1U) % mcuQueue_.size();
  --mcuQueueSize_;
  return true;
}

void DriverKitRxEngine::cancel() noexcept {
  if (canceled_.exchange(true, std::memory_order_acq_rel) &&
      commandResponseInPipe_ == nullptr && packetDataInPipe_ == nullptr &&
      stationQueue_ == nullptr) {
    return;
  }
  running_.store(false, std::memory_order_release);
  if (commandResponseInPipe_ != nullptr) {
    commandResponseInPipe_->Abort(kIOUSBAbortSynchronous, kIOReturnAborted,
                                  nullptr);
  }
  if (packetDataInPipe_ != nullptr) {
    packetDataInPipe_->Abort(kIOUSBAbortSynchronous, kIOReturnAborted, nullptr);
  }
  cancelStationQueue();
  releaseResources();
}

std::error_code DriverKitRxEngine::initializeStationTimer() noexcept {
  if (stationQueue_ == nullptr || stationTimer_ != nullptr ||
      stationTimerAction_ != nullptr) {
    return std::make_error_code(std::errc::operation_in_progress);
  }

  kern_return_t result =
      IOTimerDispatchSource::Create(stationQueue_, &stationTimer_);
  if (result != kIOReturnSuccess || stationTimer_ == nullptr) {
    OSSafeReleaseNULL(stationTimer_);
    return result == kIOReturnSuccess
               ? std::make_error_code(std::errc::not_enough_memory)
               : translateError(result);
  }
  result = owner_.CreateActionStationTimerOccurred(0, &stationTimerAction_);
  if (result != kIOReturnSuccess || stationTimerAction_ == nullptr) {
    cancelStationTimer();
    return result == kIOReturnSuccess
               ? std::make_error_code(std::errc::not_enough_memory)
               : translateError(result);
  }
  result = stationTimer_->SetHandler(stationTimerAction_);
  if (result == kIOReturnSuccess) {
    result = stationTimer_->SetEnableWithCompletion(true, nullptr);
  }
  if (result != kIOReturnSuccess) {
    cancelStationTimer();
    return translateError(result);
  }
  return {};
}

void DriverKitRxEngine::cancelStationTimer() noexcept {
  stationTimerGeneration_.store(0, std::memory_order_release);
  stationTimerDeadlineMilliseconds_.store(0, std::memory_order_release);
  IOTimerDispatchSource *timer = stationTimer_;
  stationTimer_ = nullptr;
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
  if (stationTimerAction_ != nullptr) {
    stationTimerAction_->Cancel(^{
    });
  }
  OSSafeReleaseNULL(stationTimerAction_);
}

std::error_code DriverKitRxEngine::initializeStationReorderTimer() noexcept {
  if (stationQueue_ == nullptr || stationReorderTimer_ != nullptr ||
      stationReorderTimerAction_ != nullptr) {
    return std::make_error_code(std::errc::operation_in_progress);
  }

  kern_return_t result =
      IOTimerDispatchSource::Create(stationQueue_, &stationReorderTimer_);
  if (result != kIOReturnSuccess || stationReorderTimer_ == nullptr) {
    OSSafeReleaseNULL(stationReorderTimer_);
    return result == kIOReturnSuccess
               ? std::make_error_code(std::errc::not_enough_memory)
               : translateError(result);
  }
  result = owner_.CreateActionStationReorderTimerOccurred(
      0, &stationReorderTimerAction_);
  if (result != kIOReturnSuccess || stationReorderTimerAction_ == nullptr) {
    cancelStationReorderTimer();
    return result == kIOReturnSuccess
               ? std::make_error_code(std::errc::not_enough_memory)
               : translateError(result);
  }
  result = stationReorderTimer_->SetHandler(stationReorderTimerAction_);
  if (result == kIOReturnSuccess) {
    result = stationReorderTimer_->SetEnableWithCompletion(true, nullptr);
  }
  if (result != kIOReturnSuccess) {
    cancelStationReorderTimer();
    return translateError(result);
  }
  return {};
}

void DriverKitRxEngine::cancelStationReorderTimer() noexcept {
  cancelStationReorderDeadline();
  IOTimerDispatchSource *timer = stationReorderTimer_;
  stationReorderTimer_ = nullptr;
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
  if (stationReorderTimerAction_ != nullptr) {
    stationReorderTimerAction_->Cancel(^{
    });
  }
  OSSafeReleaseNULL(stationReorderTimerAction_);
}

void DriverKitRxEngine::cancelStationQueue() noexcept {
  cancelStationTimer();
  cancelStationReorderTimer();
  IODispatchQueue *queue = nullptr;
  std::atomic<bool> completed{false};
  auto *completion = &completed;
  kern_return_t result = kIOReturnSuccess;
  {
    FlagGuard guard{stationFrameQueueLock_};
    if (stationQueue_ == nullptr) {
      return;
    }
    queue = stationQueue_;
    stationQueue_ = nullptr;
    result = queue->Cancel(^{
      completion->store(true, std::memory_order_release);
      completion->notify_all();
    });
  }
  if (result == kIOReturnSuccess) {
    while (!completed.load(std::memory_order_acquire)) {
      completed.wait(false, std::memory_order_acquire);
    }
  }
  OSSafeReleaseNULL(queue);
  stationDrainScheduled_.store(false, std::memory_order_release);
  stationTxStatusPending_.store(false, std::memory_order_release);
  stationReceiver_.store(nullptr, std::memory_order_release);
  stationDataPath_.store(nullptr, std::memory_order_release);
}

void DriverKitRxEngine::releaseResources() noexcept {
  cancelStationTimer();
  cancelStationReorderTimer();
  for (auto &slot : slots_) {
    if (slot.action != nullptr) {
      slot.action->Cancel(^{
      });
    }
    OSSafeReleaseNULL(slot.action);
    slot.buffer.reset();
    slot.pipe = nullptr;
    slot.pending.store(false, std::memory_order_release);
  }
  OSSafeReleaseNULL(commandResponseInPipe_);
  OSSafeReleaseNULL(packetDataInPipe_);
  OSSafeReleaseNULL(stationTimer_);
  OSSafeReleaseNULL(stationTimerAction_);
  OSSafeReleaseNULL(stationReorderTimer_);
  OSSafeReleaseNULL(stationReorderTimerAction_);
  OSSafeReleaseNULL(stationQueue_);
}

bool DriverKitRxEngine::copyNextCapture(
    alfa::CapturedRadiotapPacket &packet) noexcept {
  captureRequested_.store(true, std::memory_order_release);
  FlagGuard guard{captureQueueLock_};
  if (captureQueueSize_ == 0) {
    return false;
  }
  auto &entry = captureQueue_[captureQueueHead_];
  packet.bytes = std::move(entry.bytes);
  packet.completionTimestamp = entry.completionTimestamp;
  entry = {};
  captureQueueHead_ = (captureQueueHead_ + 1U) % captureQueue_.size();
  --captureQueueSize_;
  return true;
}

void DriverKitRxEngine::copyScanSnapshot(
    std::array<alfa::PassiveScanRecord, alfa::PassiveScanDatabase::kCapacity>
        &records,
    std::size_t &count) noexcept {
  FlagGuard guard{snapshotLock_};
  records = scanSnapshot_;
  count = scanSnapshotSize_;
}

alfa::Mt7921CaptureStatistics DriverKitRxEngine::captureStatistics() noexcept {
  alfa::Mt7921CaptureStatistics output;
  {
    FlagGuard guard{snapshotLock_};
    output.pipeline = statisticsSnapshot_;
  }
  output.droppedMcuPackets = droppedMcuPackets_.load(std::memory_order_acquire);
  output.droppedCapturePackets =
      droppedCapturePackets_.load(std::memory_order_acquire);
  output.receivedTxStatuses =
      receivedTxStatuses_.load(std::memory_order_acquire);
  output.auxiliaryPackets = auxiliaryPackets_.load(std::memory_order_acquire);
  output.lastTxStatusWord = lastTxStatusWord_.load(std::memory_order_acquire);
  output.lastIoError =
      static_cast<std::int32_t>(lastIoError_.load(std::memory_order_acquire));
  return output;
}

alfa::Mt7921RxPhyDiagnosticsSnapshot
DriverKitRxEngine::rxPhyDiagnostics() noexcept {
  FlagGuard guard{rxPhyDiagnosticsLock_};
  return rxPhyDiagnostics_.snapshot();
}

alfa::StationBssRlmDiagnosticsSnapshot
DriverKitRxEngine::stationBssRlmDiagnostics() noexcept {
  FlagGuard guard{stationBssRlmDiagnosticsLock_};
  return stationBssRlmDiagnostics_;
}

void DriverKitRxEngine::observedStationBssRlm(
    const alfa::StationBssRlmDiagnosticsSnapshot &snapshot) noexcept {
  FlagGuard guard{stationBssRlmDiagnosticsLock_};
  stationBssRlmDiagnostics_ = snapshot;
}

alfa::RadioChannelCommandDiagnosticsSnapshot
DriverKitRxEngine::radioChannelCommandDiagnostics() noexcept {
  FlagGuard guard{radioChannelCommandDiagnosticsLock_};
  return radioChannelCommandDiagnostics_;
}

alfa::Mt7921BlockAckDiagnosticsSnapshot
DriverKitRxEngine::blockAckDiagnostics() noexcept {
  FlagGuard guard{blockAckDiagnosticsLock_};
  return blockAckDiagnostics_;
}

void DriverKitRxEngine::radioChannelCommandObserved(
    const alfa::RadioChannelCommandDiagnosticsSnapshot &snapshot) noexcept {
  FlagGuard guard{radioChannelCommandDiagnosticsLock_};
  radioChannelCommandDiagnostics_ = snapshot;
}

bool DriverKitRxEngine::copyTxStatus(
    std::uint8_t packetIdentifier,
    alfa::Mt7921TxStatusSnapshot &snapshot) noexcept {
  if (packetIdentifier == 0 || packetIdentifier >= txStatusRecords_.size()) {
    return false;
  }
  FlagGuard guard{txStatusLock_};
  const auto &record = txStatusRecords_[packetIdentifier];
  if (!record.valid) {
    return false;
  }
  snapshot = record.snapshot;
  return true;
}

void DriverKitRxEngine::observedBlockAckActionTransmission(
    const alfa::Mt7921BlockAckActionTransmission &transmission) noexcept {
  alfa::Mt7921TxStatusSnapshot currentStatus;
  const bool hasCurrentStatus =
      copyTxStatus(transmission.packetIdentifier, currentStatus) &&
      currentStatus.sequence > transmission.baselineSequence;

  FlagGuard guard{blockAckDiagnosticsLock_};
  auto &record = transmission.action == alfa::Mt7921BlockAckActionType::request
                     ? blockAckDiagnostics_.request
                     : blockAckDiagnostics_.response;
  record = {
      .transmission = transmission,
      .recordSequence = ++blockAckDiagnostics_.snapshotSequence,
      .valid = true,
  };
  if (hasCurrentStatus) {
    record.txStatus = currentStatus;
    record.txStatusReceived = true;
  }
}

void DriverKitRxEngine::setChannel(alfa::Channel channel) noexcept {
  const std::uint32_t encoded =
      channel.number | (static_cast<std::uint32_t>(channel.band) << 16U);
  encodedChannel_.store(encoded, std::memory_order_release);
}

void DriverKitRxEngine::radioChannelChanged(alfa::Channel channel) noexcept {
  setChannel(channel);
}

void DriverKitRxEngine::radioStationModeChanged(bool enabled) noexcept {
  if (enabled) {
    stationPacketCompletions_.store(0, std::memory_order_release);
    stationPacketBytes_.store(0, std::memory_order_release);
    stationPacketFailures_.store(0, std::memory_order_release);
    stationParsedFrames_.store(0, std::memory_order_release);
    stationParseErrors_.store(0, std::memory_order_release);
    {
      FlagGuard guard{rxPhyDiagnosticsLock_};
      rxPhyDiagnostics_.reset();
    }
    stationModeActive_.store(true, std::memory_order_release);
    os_log(OS_LOG_DEFAULT, "AlfaUsbDriver: station RX measurement started");
    return;
  }

  if (!stationModeActive_.exchange(false, std::memory_order_acq_rel)) {
    return;
  }
  os_log(OS_LOG_DEFAULT,
         "AlfaUsbDriver: station RX summary completions=%llu bytes=%llu "
         "failures=%llu frames=%llu parse_errors=%llu",
         static_cast<unsigned long long>(
             stationPacketCompletions_.load(std::memory_order_acquire)),
         static_cast<unsigned long long>(
             stationPacketBytes_.load(std::memory_order_acquire)),
         static_cast<unsigned long long>(
             stationPacketFailures_.load(std::memory_order_acquire)),
         static_cast<unsigned long long>(
             stationParsedFrames_.load(std::memory_order_acquire)),
         static_cast<unsigned long long>(
             stationParseErrors_.load(std::memory_order_acquire)));
}

bool DriverKitRxEngine::setStationManagementReceiver(
    alfa::StationManagementFrameReceiver *receiver) noexcept {
  auto *current = stationReceiver_.load(std::memory_order_acquire);
  if (current != nullptr && receiver != nullptr && current != receiver) {
    return false;
  }
  stationReceiver_.store(receiver, std::memory_order_release);
  return true;
}

std::uint64_t DriverKitRxEngine::nowMilliseconds() const noexcept {
  return clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW) /
         kNanosecondsPerMillisecond;
}

std::uint64_t DriverKitRxEngine::nowMicroseconds() const noexcept {
  return clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW) /
         kNanosecondsPerMicrosecond;
}

std::error_code DriverKitRxEngine::schedule(std::uint64_t deadlineMilliseconds,
                                            std::uint64_t generation) {
  if (generation == 0 || deadlineMilliseconds == 0 ||
      canceled_.load(std::memory_order_acquire) || stationQueue_ == nullptr ||
      stationTimer_ == nullptr) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (deadlineMilliseconds >
      std::numeric_limits<std::uint64_t>::max() / kNanosecondsPerMillisecond) {
    return std::make_error_code(std::errc::value_too_large);
  }

  stationTimerGeneration_.store(generation, std::memory_order_release);
  stationTimerDeadlineMilliseconds_.store(deadlineMilliseconds,
                                          std::memory_order_release);
  stationQueue_->DispatchAsync(^{
    if (stationTimer_ == nullptr ||
        stationTimerGeneration_.load(std::memory_order_acquire) != generation ||
        stationTimerDeadlineMilliseconds_.load(std::memory_order_acquire) !=
            deadlineMilliseconds) {
      return;
    }
    const kern_return_t result = stationTimer_->WakeAtTime(
        kIOTimerClockMonotonicRaw,
        deadlineMilliseconds * kNanosecondsPerMillisecond,
        kStationTimerLeewayNanoseconds);
    if (result != kIOReturnSuccess) {
      stationTimerGeneration_.store(0, std::memory_order_release);
      stationTimerDeadlineMilliseconds_.store(0, std::memory_order_release);
      lastIoError_.store(result, std::memory_order_release);
    }
  });
  return {};
}

void DriverKitRxEngine::cancelScheduledDeadline() noexcept {
  stationTimerGeneration_.store(0, std::memory_order_release);
  stationTimerDeadlineMilliseconds_.store(0, std::memory_order_release);
}

void DriverKitRxEngine::stationTimerOccurred(std::uint64_t time) noexcept {
  (void)time;
  const std::uint64_t generation =
      stationTimerGeneration_.exchange(0, std::memory_order_acq_rel);
  stationTimerDeadlineMilliseconds_.store(0, std::memory_order_release);
  auto *receiver = stationReceiver_.load(std::memory_order_acquire);
  if (generation != 0 && receiver != nullptr &&
      !canceled_.load(std::memory_order_acquire)) {
    receiver->receivedStationTimer(generation, nowMilliseconds());
  }
}

void DriverKitRxEngine::cancelStationReorderDeadline() noexcept {
  stationReorderTimerGeneration_.store(0, std::memory_order_release);
  stationReorderDeadlineMicroseconds_.store(0, std::memory_order_release);
}

void DriverKitRxEngine::refreshStationReorderTimer(
    alfa::Mt7921StationDataPath *dataPath) noexcept {
  const auto deadline =
      dataPath == nullptr ? std::optional<std::uint64_t>{}
                          : dataPath->nextReceiveReorderDeadlineMicroseconds();
  const std::uint64_t desired = deadline.value_or(0);
  if (stationReorderDeadlineMicroseconds_.load(std::memory_order_acquire) ==
      desired) {
    return;
  }
  if (desired == 0 || canceled_.load(std::memory_order_acquire) ||
      stationQueue_ == nullptr || stationReorderTimer_ == nullptr ||
      desired > std::numeric_limits<std::uint64_t>::max() /
                    kNanosecondsPerMicrosecond) {
    cancelStationReorderDeadline();
    return;
  }

  std::uint64_t generation =
      stationReorderTimerSequence_.fetch_add(1, std::memory_order_acq_rel) + 1;
  if (generation == 0) {
    generation =
        stationReorderTimerSequence_.fetch_add(1, std::memory_order_acq_rel) +
        1;
  }
  stationReorderTimerGeneration_.store(generation, std::memory_order_release);
  stationReorderDeadlineMicroseconds_.store(desired, std::memory_order_release);
  stationQueue_->DispatchAsync(^{
    if (stationReorderTimer_ == nullptr ||
        stationReorderTimerGeneration_.load(std::memory_order_acquire) !=
            generation ||
        stationReorderDeadlineMicroseconds_.load(std::memory_order_acquire) !=
            desired) {
      return;
    }
    const kern_return_t result = stationReorderTimer_->WakeAtTime(
        kIOTimerClockMonotonicRaw, desired * kNanosecondsPerMicrosecond,
        kStationTimerLeewayNanoseconds);
    if (result != kIOReturnSuccess) {
      cancelStationReorderDeadline();
      lastIoError_.store(result, std::memory_order_release);
    }
  });
}

void DriverKitRxEngine::stationReorderTimerOccurred(
    std::uint64_t time) noexcept {
  (void)time;
  const std::uint64_t generation =
      stationReorderTimerGeneration_.exchange(0, std::memory_order_acq_rel);
  stationReorderDeadlineMicroseconds_.store(0, std::memory_order_release);
  auto *dataPath = stationDataPath_.load(std::memory_order_acquire);
  if (generation == 0 || dataPath == nullptr ||
      canceled_.load(std::memory_order_acquire)) {
    return;
  }

  stationDataPathCalls_.fetch_add(1, std::memory_order_acq_rel);
  if (stationDataPath_.load(std::memory_order_acquire) == dataPath) {
    const auto error = dataPath->receiveReorderTimeout(nowMicroseconds());
    if (error) {
      const auto statistics = dataPath->statistics();
      os_log(OS_LOG_DEFAULT,
             "AlfaUsbDriver: station reorder timeout release failed "
             "reason=%u error=%d",
             static_cast<unsigned>(statistics.lastReceiveFailure),
             error.value());
    }
    refreshStationReorderTimer(dataPath);
  }
  if (stationDataPathCalls_.fetch_sub(1, std::memory_order_acq_rel) == 1) {
    stationDataPathCalls_.notify_all();
  }
}

void DriverKitRxEngine::detachStationManagementReceiver(
    alfa::StationManagementFrameReceiver *receiver) noexcept {
  auto *expected = receiver;
  (void)stationReceiver_.compare_exchange_strong(expected, nullptr,
                                                 std::memory_order_acq_rel);
  IODispatchQueue *queue = stationQueue_;
  if (queue != nullptr) {
    queue->DispatchSync(^{
    });
  }
}

bool DriverKitRxEngine::setStationDataPath(
    alfa::Mt7921StationDataPath *dataPath) noexcept {
  auto *current = stationDataPath_.load(std::memory_order_acquire);
  if (current != nullptr && dataPath != nullptr && current != dataPath) {
    return false;
  }
  stationDataPathLoggedFailures_.store(0, std::memory_order_release);
  stationDataPath_.store(dataPath, std::memory_order_release);
  return true;
}

void DriverKitRxEngine::detachStationDataPath(
    alfa::Mt7921StationDataPath *dataPath) noexcept {
  cancelStationReorderDeadline();
  auto *expected = dataPath;
  (void)stationDataPath_.compare_exchange_strong(expected, nullptr,
                                                 std::memory_order_acq_rel);
  while (stationDataPathCalls_.load(std::memory_order_acquire) != 0) {
    stationDataPathCalls_.wait(
        stationDataPathCalls_.load(std::memory_order_acquire),
        std::memory_order_acquire);
  }
}

void DriverKitRxEngine::enqueueStationFrame(
    const alfa::Mt7921RxFrameView &frame) noexcept {
  if (!isPotentialStationManagementFrame(frame)) {
    return;
  }

  FlagGuard guard{stationFrameQueueLock_};
  if (canceled_.load(std::memory_order_acquire) || stationQueue_ == nullptr) {
    return;
  }
  if (stationFrameQueueSize_ == stationFrameQueue_.size()) {
    stationFrameQueue_[stationFrameQueueHead_] = {};
    stationFrameQueueHead_ =
        (stationFrameQueueHead_ + 1U) % stationFrameQueue_.size();
    --stationFrameQueueSize_;
    droppedStationFrames_.fetch_add(1, std::memory_order_relaxed);
  }
  const std::size_t tail = (stationFrameQueueHead_ + stationFrameQueueSize_) %
                           stationFrameQueue_.size();
  stationFrameQueue_[tail].bytes.assign(frame.bytes.begin(), frame.bytes.end());
  stationFrameQueue_[tail].channel = frame.channel;
  ++stationFrameQueueSize_;
  scheduleStationDrainLocked();
}

void DriverKitRxEngine::scheduleStationDrainLocked() noexcept {
  if (!stationDrainScheduled_.exchange(true, std::memory_order_acq_rel)) {
    stationQueue_->DispatchAsync(^{
      drainStationFrames();
    });
  }
}

void DriverKitRxEngine::drainStationFrames() noexcept {
  while (!canceled_.load(std::memory_order_acquire)) {
    StationFrame frame;
    bool hasFrame = false;
    bool hasTxStatus = false;
    {
      FlagGuard guard{stationFrameQueueLock_};
      hasTxStatus =
          stationTxStatusPending_.exchange(false, std::memory_order_acq_rel);
      if (stationFrameQueueSize_ != 0) {
        frame = std::move(stationFrameQueue_[stationFrameQueueHead_]);
        stationFrameQueue_[stationFrameQueueHead_] = {};
        stationFrameQueueHead_ =
            (stationFrameQueueHead_ + 1U) % stationFrameQueue_.size();
        --stationFrameQueueSize_;
        hasFrame = true;
      }
      if (!hasFrame && !hasTxStatus) {
        stationDrainScheduled_.store(false, std::memory_order_release);
        return;
      }
    }

    auto *receiver = stationReceiver_.load(std::memory_order_acquire);
    if (receiver != nullptr) {
      if (hasTxStatus) {
        receiver->receivedStationTransmitStatus();
      }
      if (hasFrame) {
        receiver->receivedStationManagementFrame(frame.channel, frame.bytes);
      }
    }
  }
}

void DriverKitRxEngine::refreshPipelineSnapshot(
    bool refreshScanRecords) noexcept {
  FlagGuard guard{snapshotLock_};
  statisticsSnapshot_ = pipeline_.statistics();
  if (refreshScanRecords) {
    const auto records = pipeline_.scanDatabase().records();
    scanSnapshotSize_ = records.size();
    std::copy(records.begin(), records.end(), scanSnapshot_.begin());
    std::fill(scanSnapshot_.begin() + scanSnapshotSize_, scanSnapshot_.end(),
              alfa::PassiveScanRecord{});
  }
}

void DriverKitRxEngine::receivedFrame(const alfa::Mt7921RxFrameView &metadata) {
  if (stationModeActive_.load(std::memory_order_acquire)) {
    stationParsedFrames_.fetch_add(1, std::memory_order_relaxed);
  }
  {
    FlagGuard guard{rxPhyDiagnosticsLock_};
    rxPhyDiagnostics_.observe(metadata);
  }
  enqueueStationFrame(metadata);

  auto *dataPath = stationDataPath_.load(std::memory_order_acquire);
  if (dataPath != nullptr) {
    stationDataPathCalls_.fetch_add(1, std::memory_order_acq_rel);
    if (stationDataPath_.load(std::memory_order_acquire) == dataPath) {
      auto stationMetadata = metadata;
      stationMetadata.arrivalTimestampMicroseconds = nowMicroseconds();
      const auto error = dataPath->receiveWirelessFrame(stationMetadata);
      if (error) {
        const auto statistics = dataPath->statistics();
        const auto logged = stationDataPathLoggedFailures_.fetch_add(
            statistics.lastReceiveWasCandidate ? 1U : 0U,
            std::memory_order_acq_rel);
        if (statistics.lastReceiveWasCandidate && logged < 64U) {
          const std::uint16_t frameControl =
              metadata.bytes.size() >= 2
                  ? std::to_integer<std::uint16_t>(metadata.bytes[0]) |
                        (std::to_integer<std::uint16_t>(metadata.bytes[1])
                         << 8U)
                  : 0;
          os_log(OS_LOG_DEFAULT,
                 "AlfaUsbDriver: station RX rejected reason=%u error=%d "
                 "length=%u fc=0x%04x security=%u decrypted=%u cipher=%u "
                 "integrity=%u fcs=%u ampdu=%u amsdu=%u wcid=%u "
                 "sec_mode=%u key_id=%u",
                 static_cast<unsigned>(statistics.lastReceiveFailure),
                 error.value(), static_cast<unsigned>(metadata.bytes.size()),
                 static_cast<unsigned>(frameControl),
                 metadata.securityProcessed ? 1U : 0U,
                 metadata.hardwareDecrypted ? 1U : 0U,
                 metadata.cipherError ? 1U : 0U,
                 metadata.integrityError ? 1U : 0U, metadata.fcsError ? 1U : 0U,
                 metadata.ampdu ? 1U : 0U, metadata.amsdu ? 1U : 0U,
                 static_cast<unsigned>(metadata.wirelessClientIndex),
                 static_cast<unsigned>(metadata.cipherMode),
                 static_cast<unsigned>(metadata.keyIndex));
        }
      }
      refreshStationReorderTimer(dataPath);
    }
    if (stationDataPathCalls_.fetch_sub(1, std::memory_order_acq_rel) == 1) {
      stationDataPathCalls_.notify_all();
    }
  }
}

bool DriverKitRxEngine::wantsRadiotapPacket() const noexcept {
  return stationDataPath_.load(std::memory_order_acquire) == nullptr ||
         captureRequested_.load(std::memory_order_acquire);
}

void DriverKitRxEngine::receivedRadiotapPacket(
    std::span<const std::byte> packet, const alfa::Mt7921RxFrameView &) {
  {
    FlagGuard guard{captureQueueLock_};
    if (captureQueueSize_ == captureQueue_.size()) {
      captureRequested_.store(false, std::memory_order_release);
      captureQueue_[captureQueueHead_] = {};
      captureQueueHead_ = (captureQueueHead_ + 1U) % captureQueue_.size();
      --captureQueueSize_;
      droppedCapturePackets_.fetch_add(1, std::memory_order_relaxed);
    }
    const std::size_t tail =
        (captureQueueHead_ + captureQueueSize_) % captureQueue_.size();
    captureQueue_[tail].bytes.assign(packet.begin(), packet.end());
    captureQueue_[tail].completionTimestamp =
        activeCompletionTimestamp_.load(std::memory_order_acquire);
    ++captureQueueSize_;
  }
}

void DriverKitRxEngine::receivedTxStatus(const alfa::Mt7921TxStatus &status) {
  const std::uint64_t sequence =
      receivedTxStatuses_.fetch_add(1, std::memory_order_acq_rel) + 1;
  if (status.packetIdentifier > 0 &&
      status.packetIdentifier < txStatusRecords_.size()) {
    FlagGuard guard{txStatusLock_};
    auto &record = txStatusRecords_[status.packetIdentifier];
    record.snapshot = {
        .status = status,
        .sequence = sequence,
    };
    record.valid = true;
  }
  const std::uint64_t packed =
      status.packetIdentifier |
      (static_cast<std::uint64_t>(status.acknowledged) << 16U) |
      (static_cast<std::uint64_t>(status.transmissionCount) << 24U) |
      (static_cast<std::uint64_t>(status.state) << 32U);
  lastTxStatusWord_.store(packed, std::memory_order_release);

  {
    FlagGuard diagnosticsGuard{blockAckDiagnosticsLock_};
    const auto update = [&status,
                         sequence](alfa::Mt7921BlockAckActionTxRecord &record) {
      if (!record.valid || record.txStatusReceived ||
          record.transmission.packetIdentifier != status.packetIdentifier ||
          sequence <= record.transmission.baselineSequence) {
        return;
      }
      record.txStatus = {
          .status = status,
          .sequence = sequence,
      };
      record.txStatusReceived = true;
    };
    update(blockAckDiagnostics_.request);
    update(blockAckDiagnostics_.response);
  }

  FlagGuard guard{stationFrameQueueLock_};
  if (!canceled_.load(std::memory_order_acquire) && stationQueue_ != nullptr) {
    stationTxStatusPending_.store(true, std::memory_order_release);
    scheduleStationDrainLocked();
  }
}

void DriverKitRxEngine::receivedMcuEvent(std::span<const std::byte> packet) {
  if (packet.size() > 32) {
    os_log(OS_LOG_DEFAULT,
           "AlfaUsbDriver: MCU RX event=0x%02x seq=%u option=0x%02x "
           "ext=0x%02x bytes=%u",
           std::to_integer<unsigned>(packet[28]),
           std::to_integer<unsigned>(packet[29]),
           std::to_integer<unsigned>(packet[30]),
           std::to_integer<unsigned>(packet[32]),
           static_cast<unsigned>(packet.size()));
  }
  FlagGuard guard{mcuQueueLock_};
  if (mcuQueueSize_ == mcuQueue_.size()) {
    mcuQueue_[mcuQueueHead_].clear();
    mcuQueueHead_ = (mcuQueueHead_ + 1U) % mcuQueue_.size();
    --mcuQueueSize_;
    droppedMcuPackets_.fetch_add(1, std::memory_order_relaxed);
  }
  const std::size_t tail = (mcuQueueHead_ + mcuQueueSize_) % mcuQueue_.size();
  mcuQueue_[tail].assign(packet.begin(), packet.end());
  ++mcuQueueSize_;
}

void DriverKitRxEngine::receivedAuxiliaryPacket(alfa::Mt7921RxPacketKind,
                                                std::span<const std::byte>) {
  auxiliaryPackets_.fetch_add(1, std::memory_order_relaxed);
}

std::error_code
DriverKitRxEngine::translateError(kern_return_t result) noexcept {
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
