#include "StationManagementRuntime.hpp"

#include <limits>
#include <utility>

namespace alfa {
namespace {

class OperationGuard {
public:
  explicit OperationGuard(std::atomic_flag &flag) noexcept : flag_(flag) {}
  ~OperationGuard() {
    flag_.clear(std::memory_order_release);
    flag_.notify_all();
  }

  OperationGuard(const OperationGuard &) = delete;
  OperationGuard &operator=(const OperationGuard &) = delete;

private:
  std::atomic_flag &flag_;
};

std::uint16_t read16(std::span<const std::byte> frame,
                     std::size_t offset) noexcept {
  return std::to_integer<std::uint16_t>(frame[offset]) |
         (std::to_integer<std::uint16_t>(frame[offset + 1]) << 8U);
}

bool addressMatches(std::span<const std::byte> frame, std::size_t offset,
                    const MacAddress &address) noexcept {
  if (offset > frame.size() || frame.size() - offset < address.bytes.size()) {
    return false;
  }
  for (std::size_t index = 0; index < address.bytes.size(); ++index) {
    if (std::to_integer<std::uint8_t>(frame[offset + index]) !=
        address.bytes[index]) {
      return false;
    }
  }
  return true;
}

std::uint8_t managementSubtype(std::span<const std::byte> frame) noexcept {
  if (frame.size() < 24) {
    return 0xff;
  }
  const std::uint16_t control = read16(frame, 0);
  if ((control & 0x000fU) != 0 || ((control >> 2U) & 0x03U) != 0 ||
      (control & 0x4300U) != 0 || (read16(frame, 22) & 0x000fU) != 0) {
    return 0xff;
  }
  return static_cast<std::uint8_t>((control >> 4U) & 0x0fU);
}

bool hasValidInformationElements(std::span<const std::byte> frame,
                                 std::size_t offset) noexcept {
  while (offset < frame.size()) {
    if (frame.size() - offset < 2) {
      return false;
    }
    const std::size_t length = std::to_integer<std::uint8_t>(frame[offset + 1]);
    offset += 2;
    if (length > frame.size() - offset) {
      return false;
    }
    offset += length;
  }
  return true;
}

void increment(std::atomic<std::uint64_t> &value) noexcept {
  std::uint64_t current = value.load(std::memory_order_relaxed);
  while (current != std::numeric_limits<std::uint64_t>::max() &&
         !value.compare_exchange_weak(current, current + 1,
                                      std::memory_order_relaxed)) {
  }
}

} // namespace

StationManagementRuntime::StationManagementRuntime(
    StationManagementFrameTransmitter &transmitter,
    Mt7921TxStatusSource *txStatusSource) noexcept
    : session_(transmitter), txStatusSource_(txStatusSource) {}

std::error_code
StationManagementRuntime::begin(StationManagementSessionTarget target) {
  if (shuttingDown_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (!tryLock()) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  OperationGuard guard{operationInProgress_};
  if (shuttingDown_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  return session_.begin(std::move(target));
}

std::error_code StationManagementRuntime::timeout() {
  if (shuttingDown_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (!tryLock()) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  OperationGuard guard{operationInProgress_};
  if (shuttingDown_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  return session_.timeout();
}

std::error_code
StationManagementRuntime::requestDisconnect(std::uint16_t reasonCode) {
  if (shuttingDown_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (!tryLock()) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  OperationGuard guard{operationInProgress_};
  if (shuttingDown_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  return session_.requestDisconnect(reasonCode);
}

std::error_code StationManagementRuntime::completeDisconnect() {
  if (shuttingDown_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (!tryLock()) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  OperationGuard guard{operationInProgress_};
  if (shuttingDown_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  return session_.completeDisconnect();
}

std::error_code StationManagementRuntime::pollTransmitStatus() {
  if (shuttingDown_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (!tryLock()) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  OperationGuard guard{operationInProgress_};
  if (shuttingDown_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_canceled);
  }

  const auto current = session_.status();
  if (!current.awaitingTxStatus) {
    return {};
  }
  if (txStatusSource_ == nullptr) {
    return std::make_error_code(std::errc::not_supported);
  }
  const auto result = Mt7921StationTxStatusGate::evaluate(
      current.pendingTransmission, *txStatusSource_);
  if (result.disposition == StationTxStatusDisposition::pending) {
    return std::make_error_code(std::errc::resource_unavailable_try_again);
  }
  if (result.disposition == StationTxStatusDisposition::untracked) {
    return std::make_error_code(std::errc::operation_not_permitted);
  }
  return session_.notifyTransmissionStatus(
      current.pendingTransmission.packetIdentifier, result.snapshot.sequence,
      result.disposition == StationTxStatusDisposition::succeeded);
}

std::error_code StationManagementRuntime::receiveManagementFrame(
    Channel channel, std::span<const std::byte> frame) {
  if (shuttingDown_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (!tryLock()) {
    increment(busyDrops_);
    return std::make_error_code(std::errc::operation_in_progress);
  }
  OperationGuard guard{operationInProgress_};
  if (shuttingDown_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_canceled);
  }

  const auto current = session_.status();
  if (!current.active || !sameChannel(channel, current.channel)) {
    increment(ignoredFrames_);
    return {};
  }
  if (isTargetObservation(frame, current)) {
    const auto error = session_.confirmTargetObservation(current.bssid);
    if (!error) {
      increment(targetObservations_);
    }
    return error;
  }
  if (!isExpectedResponse(frame, current)) {
    increment(ignoredFrames_);
    return {};
  }

  increment(forwardedFrames_);
  return session_.receiveManagementFrame(frame);
}

std::error_code StationManagementRuntime::transmitAuxiliaryManagementFrame(
    StationManagementFrameKind kind, std::span<const std::byte> frame) {
  if (shuttingDown_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (!tryLock()) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  OperationGuard guard{operationInProgress_};
  return session_.transmitAuxiliaryManagementFrame(kind, frame);
}

void StationManagementRuntime::receivedStationManagementFrame(
    Channel channel, std::span<const std::byte> frame) {
  (void)receiveManagementFrame(channel, frame);
}

void StationManagementRuntime::receivedStationTransmitStatus() {
  (void)pollTransmitStatus();
}

void StationManagementRuntime::cancel() noexcept {
  lock();
  session_.cancel();
  unlock();
}

void StationManagementRuntime::beginShutdown() noexcept {
  shuttingDown_.store(true, std::memory_order_release);
  lock();
  session_.beginShutdown();
  unlock();
}

StationManagementSessionStatus
StationManagementRuntime::status() const noexcept {
  lock();
  const auto output = session_.status();
  unlock();
  return output;
}

StationManagementRuntimeStatistics
StationManagementRuntime::statistics() const noexcept {
  return {
      .targetObservations = targetObservations_.load(std::memory_order_acquire),
      .forwardedFrames = forwardedFrames_.load(std::memory_order_acquire),
      .ignoredFrames = ignoredFrames_.load(std::memory_order_acquire),
      .busyDrops = busyDrops_.load(std::memory_order_acquire),
  };
}

bool StationManagementRuntime::tryLock() const noexcept {
  return !operationInProgress_.test_and_set(std::memory_order_acquire);
}

void StationManagementRuntime::lock() const noexcept {
  while (operationInProgress_.test_and_set(std::memory_order_acquire)) {
    operationInProgress_.wait(true, std::memory_order_acquire);
  }
}

void StationManagementRuntime::unlock() const noexcept {
  operationInProgress_.clear(std::memory_order_release);
  operationInProgress_.notify_all();
}

bool StationManagementRuntime::sameChannel(Channel left,
                                           Channel right) noexcept {
  return left.number == right.number && left.band == right.band;
}

bool StationManagementRuntime::isTargetObservation(
    std::span<const std::byte> frame,
    const StationManagementSessionStatus &status) noexcept {
  return status.phase == StationManagementPhase::probing &&
         frame.size() >= 36 && managementSubtype(frame) == 5 &&
         hasValidInformationElements(frame, 36) &&
         addressMatches(frame, 4, status.stationAddress) &&
         addressMatches(frame, 10, status.bssid) &&
         addressMatches(frame, 16, status.bssid);
}

bool StationManagementRuntime::isExpectedResponse(
    std::span<const std::byte> frame,
    const StationManagementSessionStatus &status) noexcept {
  const std::uint8_t subtype = managementSubtype(frame);
  const bool relevantSubtype = subtype == 1 || subtype == 3 || subtype == 10 ||
                               subtype == 11 || subtype == 12;
  return relevantSubtype && addressMatches(frame, 4, status.stationAddress) &&
         addressMatches(frame, 10, status.bssid) &&
         addressMatches(frame, 16, status.bssid);
}

} // namespace alfa
