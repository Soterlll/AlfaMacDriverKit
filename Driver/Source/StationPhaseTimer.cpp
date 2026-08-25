#include "StationPhaseTimer.hpp"

#include <limits>

namespace alfa {
namespace {

constexpr std::uint32_t kMinimumTimeoutMilliseconds = 10;
constexpr std::uint32_t kMaximumTimeoutMilliseconds = 10'000;

std::uint64_t saturatedAdd(std::uint64_t left, std::uint32_t right) noexcept {
  if (left > std::numeric_limits<std::uint64_t>::max() - right) {
    return std::numeric_limits<std::uint64_t>::max();
  }
  return left + right;
}

} // namespace

StationPhaseTimer::StationPhaseTimer(StationPhaseTimeouts timeouts) noexcept
    : timeouts_(timeouts) {}

std::error_code StationPhaseTimer::arm(StationManagementPhase phase,
                                       std::uint64_t operationSequence,
                                       std::uint64_t nowMilliseconds,
                                       bool waitingForTxStatus) noexcept {
  if (status_.shuttingDown) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  const std::uint32_t timeout = timeoutFor(phase, waitingForTxStatus);
  if (operationSequence == 0 || timeout == 0 || !validTimeout(timeout)) {
    return std::make_error_code(std::errc::invalid_argument);
  }
  if (status_.generation == std::numeric_limits<std::uint64_t>::max()) {
    return std::make_error_code(std::errc::value_too_large);
  }
  ++status_.generation;
  status_.phase = phase;
  status_.operationSequence = operationSequence;
  status_.deadlineMilliseconds = saturatedAdd(nowMilliseconds, timeout);
  status_.waitingForTxStatus = waitingForTxStatus;
  status_.armed = true;
  return {};
}

StationPhaseTimerResult StationPhaseTimer::poll(
    StationManagementPhase phase, std::uint64_t operationSequence,
    std::uint64_t generation, std::uint64_t nowMilliseconds) const noexcept {
  if (status_.shuttingDown) {
    return StationPhaseTimerResult::canceled;
  }
  if (!status_.armed) {
    return StationPhaseTimerResult::notArmed;
  }
  if (phase != status_.phase ||
      operationSequence != status_.operationSequence ||
      generation != status_.generation) {
    return StationPhaseTimerResult::stale;
  }
  return nowMilliseconds >= status_.deadlineMilliseconds
             ? StationPhaseTimerResult::expired
             : StationPhaseTimerResult::waiting;
}

void StationPhaseTimer::cancel() noexcept {
  status_.phase = StationManagementPhase::idle;
  status_.operationSequence = 0;
  status_.deadlineMilliseconds = 0;
  status_.waitingForTxStatus = false;
  status_.armed = false;
}

void StationPhaseTimer::beginShutdown() noexcept {
  cancel();
  status_.shuttingDown = true;
}

StationPhaseTimerStatus StationPhaseTimer::status() const noexcept {
  return status_;
}

bool StationPhaseTimer::validTimeout(std::uint32_t milliseconds) noexcept {
  return milliseconds >= kMinimumTimeoutMilliseconds &&
         milliseconds <= kMaximumTimeoutMilliseconds;
}

std::uint32_t
StationPhaseTimer::timeoutFor(StationManagementPhase phase,
                              bool waitingForTxStatus) const noexcept {
  if (waitingForTxStatus) {
    return timeouts_.txStatusMilliseconds;
  }
  switch (phase) {
  case StationManagementPhase::probing:
    return timeouts_.probeMilliseconds;
  case StationManagementPhase::authenticating:
    return timeouts_.authenticationMilliseconds;
  case StationManagementPhase::associating:
    return timeouts_.associationMilliseconds;
  case StationManagementPhase::disconnecting:
    return timeouts_.disconnectMilliseconds;
  default:
    return 0;
  }
}

} // namespace alfa
