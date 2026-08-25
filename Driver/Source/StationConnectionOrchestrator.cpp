#include "StationConnectionOrchestrator.hpp"

#include <limits>
#include <utility>

namespace alfa {
namespace {

bool sameChannel(Channel left, Channel right) noexcept {
  return left.number == right.number && left.band == right.band;
}

bool sameReceipt(const StationManagementTransmitReceipt &left,
                 const StationManagementTransmitReceipt &right) noexcept {
  return left.packetIdentifier == right.packetIdentifier &&
         left.baselineSequence == right.baselineSequence &&
         left.acknowledgementRequired == right.acknowledgementRequired &&
         left.tracked == right.tracked;
}

} // namespace

StationConnectionOrchestrator::StationConnectionOrchestrator(
    StationManagementRuntime &runtime,
    StationFirmwareCoordinator &firmwareCoordinator,
    StationDeadlineScheduler &scheduler, StationPhaseTimeouts timeouts) noexcept
    : runtime_(runtime), firmwareCoordinator_(firmwareCoordinator),
      scheduler_(scheduler), timer_(timeouts) {}

std::error_code
StationConnectionOrchestrator::begin(StationConnectionTarget target) {
  lock();
  if (shuttingDown_) {
    unlock();
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (!validTarget(target)) {
    unlock();
    return std::make_error_code(std::errc::invalid_argument);
  }
  if (runtime_.status().active) {
    unlock();
    return std::make_error_code(std::errc::operation_in_progress);
  }
  if (firmwareCoordinator_.status().state != StationFirmwareState::idle) {
    if (const auto error = cleanupFirmware()) {
      lastError_ = error;
      unlock();
      return error;
    }
    if (firmwareCoordinator_.status().state != StationFirmwareState::idle) {
      const auto error =
          std::make_error_code(std::errc::state_not_recoverable);
      lastError_ = error;
      unlock();
      return error;
    }
  }

  lastError_.clear();
  auto error = firmwareCoordinator_.prepare(std::move(target.firmware));
  if (!error) {
    error = runtime_.begin(std::move(target.session));
  }
  if (!error) {
    error = reconcile(true);
  }
  if (error) {
    error = failAndCleanup(error);
  }
  unlock();
  return error;
}

std::error_code
StationConnectionOrchestrator::requestDisconnect(std::uint16_t reasonCode) {
  lock();
  if (shuttingDown_) {
    unlock();
    return std::make_error_code(std::errc::operation_canceled);
  }
  auto error = runtime_.requestDisconnect(reasonCode);
  if (!error) {
    error = reconcile(true);
  }
  if (error) {
    lastError_ = error;
  }
  unlock();
  return error;
}

std::error_code StationConnectionOrchestrator::completeDisconnect() {
  lock();
  if (shuttingDown_) {
    unlock();
    return std::make_error_code(std::errc::operation_canceled);
  }
  auto error = runtime_.completeDisconnect();
  if (!error) {
    error = reconcile(true);
  }
  if (error) {
    lastError_ = error;
  }
  unlock();
  return error;
}

std::error_code StationConnectionOrchestrator::configureBlockAck(
    StationBlockAckConfiguration configuration) {
  lock();
  const auto error =
      shuttingDown_ ? std::make_error_code(std::errc::operation_canceled)
                    : firmwareCoordinator_.configureBlockAck(configuration);
  unlock();
  return error;
}

std::error_code StationConnectionOrchestrator::transmitAuxiliaryManagementFrame(
    StationManagementFrameKind kind, std::span<const std::byte> frame) {
  lock();
  const auto error =
      shuttingDown_ ? std::make_error_code(std::errc::operation_canceled)
                    : runtime_.transmitAuxiliaryManagementFrame(kind, frame);
  unlock();
  return error;
}

std::error_code StationConnectionOrchestrator::cancel() noexcept {
  lock();
  scheduler_.cancelScheduledDeadline();
  timer_.cancel();
  runtime_.cancel();
  const auto error = cleanupFirmware();
  if (error) {
    lastError_ = error;
  }
  unlock();
  return error;
}

void StationConnectionOrchestrator::beginShutdown() noexcept {
  lock();
  if (!shuttingDown_) {
    shuttingDown_ = true;
    scheduler_.cancelScheduledDeadline();
    timer_.beginShutdown();
    runtime_.beginShutdown();
    const auto error = firmwareCoordinator_.beginShutdown();
    increment(statistics_.cleanupAttempts);
    if (error) {
      lastError_ = error;
    }
  }
  unlock();
}

void StationConnectionOrchestrator::receivedStationManagementFrame(
    Channel channel, std::span<const std::byte> frame) {
  lock();
  if (shuttingDown_) {
    unlock();
    return;
  }
  increment(statistics_.receivedFrames);
  const auto before = runtime_.status();
  const auto runtimeError = runtime_.receiveManagementFrame(channel, frame);
  const auto after = runtime_.status();
  auto error = runtimeError;
  if (timerRelevant(before, after)) {
    const auto reconcileError = reconcile(true);
    if (!error) {
      error = reconcileError;
    }
  }
  if (error) {
    lastError_ = error;
  }
  unlock();
}

void StationConnectionOrchestrator::receivedStationTransmitStatus() {
  lock();
  if (shuttingDown_) {
    unlock();
    return;
  }
  increment(statistics_.transmitStatusEvents);
  const auto before = runtime_.status();
  const auto runtimeError = runtime_.pollTransmitStatus();
  const auto after = runtime_.status();
  auto error = runtimeError;
  if (timerRelevant(before, after)) {
    const auto reconcileError = reconcile(true);
    if (!error || error == std::errc::resource_unavailable_try_again) {
      error = reconcileError;
    }
  }
  if (error && error != std::errc::resource_unavailable_try_again) {
    lastError_ = error;
  }
  unlock();
}

void StationConnectionOrchestrator::receivedStationTimer(
    std::uint64_t generation, std::uint64_t nowMilliseconds) {
  lock();
  if (shuttingDown_) {
    unlock();
    return;
  }
  increment(statistics_.timerEvents);
  const auto management = runtime_.status();
  const auto timerStatus = timer_.status();
  const auto result =
      timer_.poll(management.phase, management.operationSequence, generation,
                  nowMilliseconds);
  if (result == StationPhaseTimerResult::stale) {
    increment(statistics_.staleTimerEvents);
    unlock();
    return;
  }
  if (result == StationPhaseTimerResult::waiting) {
    const auto error =
        scheduler_.schedule(timerStatus.deadlineMilliseconds, generation);
    if (error) {
      (void)failAndCleanup(error);
    }
    unlock();
    return;
  }
  if (result != StationPhaseTimerResult::expired) {
    unlock();
    return;
  }

  std::error_code error;
  if (timerStatus.waitingForTxStatus) {
    error = runtime_.pollTransmitStatus();
    if (error == std::errc::resource_unavailable_try_again ||
        error == std::errc::not_supported) {
      error = runtime_.timeout();
    }
  } else {
    error = runtime_.timeout();
  }
  const auto reconcileError = reconcile(true);
  if (!error || error == std::errc::protocol_error) {
    error = reconcileError;
  }
  if (error) {
    lastError_ = error;
  }
  unlock();
}

StationConnectionOrchestratorStatus
StationConnectionOrchestrator::status() const noexcept {
  lock();
  const StationConnectionOrchestratorStatus output{
      .management = runtime_.status(),
      .firmware = firmwareCoordinator_.status(),
      .timer = timer_.status(),
      .statistics = statistics_,
      .lastError = lastError_,
      .shuttingDown = shuttingDown_,
  };
  unlock();
  return output;
}

bool StationConnectionOrchestrator::validTarget(
    const StationConnectionTarget &target) noexcept {
  return sameChannel(target.session.channel, target.firmware.channel) &&
         target.session.management.stationAddress.bytes ==
             target.firmware.stationAddress.bytes &&
         target.session.management.bssid.bytes == target.firmware.bssid.bytes;
}

bool StationConnectionOrchestrator::timerRelevant(
    const StationManagementSessionStatus &before,
    const StationManagementSessionStatus &after) noexcept {
  return before.phase != after.phase ||
         before.operationSequence != after.operationSequence ||
         before.associationIdentifier != after.associationIdentifier ||
         before.currentAttempt != after.currentAttempt ||
         before.transmittedFrames != after.transmittedFrames ||
         before.timeoutEvents != after.timeoutEvents ||
         before.txStatusFailures != after.txStatusFailures ||
         before.awaitingTxStatus != after.awaitingTxStatus ||
         !sameReceipt(before.pendingTransmission, after.pendingTransmission);
}

void StationConnectionOrchestrator::increment(std::uint64_t &value) noexcept {
  if (value != std::numeric_limits<std::uint64_t>::max()) {
    ++value;
  }
}

std::error_code
StationConnectionOrchestrator::reconcile(bool forceTimerRefresh) {
  const auto management = runtime_.status();
  auto firmware = firmwareCoordinator_.status();

  if (management.phase == StationManagementPhase::associated &&
      !firmware.associationActive) {
    const auto error =
        firmwareCoordinator_.activate(management.associationIdentifier);
    if (error) {
      return failAndCleanup(error);
    }
    increment(statistics_.firmwareActivations);
    firmware = firmwareCoordinator_.status();
  }

  if (management.phase == StationManagementPhase::idle) {
    scheduler_.cancelScheduledDeadline();
    timer_.cancel();
    return cleanupFirmware();
  }

  if (management.phase == StationManagementPhase::failed ||
      management.phase == StationManagementPhase::recoveryRequired) {
    scheduler_.cancelScheduledDeadline();
    timer_.cancel();
    return {};
  }

  if (management.phase == StationManagementPhase::associated) {
    scheduler_.cancelScheduledDeadline();
    timer_.cancel();
    return firmware.associationActive
               ? std::error_code{}
               : std::make_error_code(std::errc::state_not_recoverable);
  }

  const auto currentTimer = timer_.status();
  const bool timerMatches =
      currentTimer.armed && currentTimer.phase == management.phase &&
      currentTimer.operationSequence == management.operationSequence &&
      currentTimer.waitingForTxStatus == management.awaitingTxStatus;
  if (!forceTimerRefresh && timerMatches) {
    return {};
  }

  auto error =
      timer_.arm(management.phase, management.operationSequence,
                 scheduler_.nowMilliseconds(), management.awaitingTxStatus);
  if (error) {
    return error;
  }
  const auto armed = timer_.status();
  error = scheduler_.schedule(armed.deadlineMilliseconds, armed.generation);
  return error;
}

std::error_code
StationConnectionOrchestrator::failAndCleanup(std::error_code error) noexcept {
  scheduler_.cancelScheduledDeadline();
  timer_.cancel();
  runtime_.cancel();
  const auto cleanupError = cleanupFirmware();
  lastError_ = cleanupError ? cleanupError : error;
  return lastError_;
}

std::error_code StationConnectionOrchestrator::cleanupFirmware() noexcept {
  if (firmwareCoordinator_.status().state == StationFirmwareState::idle) {
    return {};
  }
  increment(statistics_.cleanupAttempts);
  return firmwareCoordinator_.cleanup();
}

void StationConnectionOrchestrator::lock() const noexcept {
  while (operationInProgress_.test_and_set(std::memory_order_acquire)) {
    operationInProgress_.wait(true, std::memory_order_acquire);
  }
}

void StationConnectionOrchestrator::unlock() const noexcept {
  operationInProgress_.clear(std::memory_order_release);
  operationInProgress_.notify_all();
}

} // namespace alfa
