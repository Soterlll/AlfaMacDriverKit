#pragma once

#include "StationManagementStateMachine.hpp"

#include <cstdint>
#include <system_error>

namespace alfa {

struct StationPhaseTimeouts {
  std::uint32_t probeMilliseconds{300};
  std::uint32_t authenticationMilliseconds{500};
  std::uint32_t associationMilliseconds{700};
  std::uint32_t disconnectMilliseconds{300};
  std::uint32_t txStatusMilliseconds{250};
};

enum class StationPhaseTimerResult : std::uint8_t {
  notArmed,
  waiting,
  expired,
  stale,
  canceled,
};

struct StationPhaseTimerStatus {
  StationManagementPhase phase{StationManagementPhase::idle};
  std::uint64_t operationSequence{};
  std::uint64_t generation{};
  std::uint64_t deadlineMilliseconds{};
  bool waitingForTxStatus{};
  bool armed{};
  bool shuttingDown{};
};

class StationPhaseTimer final {
public:
  explicit StationPhaseTimer(StationPhaseTimeouts timeouts = {}) noexcept;

  std::error_code arm(StationManagementPhase phase,
                      std::uint64_t operationSequence,
                      std::uint64_t nowMilliseconds,
                      bool waitingForTxStatus) noexcept;
  StationPhaseTimerResult poll(StationManagementPhase phase,
                               std::uint64_t operationSequence,
                               std::uint64_t generation,
                               std::uint64_t nowMilliseconds) const noexcept;
  void cancel() noexcept;
  void beginShutdown() noexcept;

  StationPhaseTimerStatus status() const noexcept;

private:
  static bool validTimeout(std::uint32_t milliseconds) noexcept;
  std::uint32_t timeoutFor(StationManagementPhase phase,
                           bool waitingForTxStatus) const noexcept;

  StationPhaseTimeouts timeouts_;
  StationPhaseTimerStatus status_{};
};

} // namespace alfa
