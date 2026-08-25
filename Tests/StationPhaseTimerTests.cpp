#include "StationPhaseTimer.hpp"

#include <cassert>
#include <cstdint>
#include <limits>
#include <system_error>

int main() {
  {
    alfa::StationPhaseTimer timer;
    assert(!timer.arm(alfa::StationManagementPhase::authenticating, 7, 1'000,
                      false));
    const auto armed = timer.status();
    assert(armed.armed);
    assert(armed.deadlineMilliseconds == 1'500);
    assert(timer.poll(alfa::StationManagementPhase::authenticating, 7,
                      armed.generation,
                      1'499) == alfa::StationPhaseTimerResult::waiting);
    assert(timer.poll(alfa::StationManagementPhase::authenticating, 7,
                      armed.generation,
                      1'500) == alfa::StationPhaseTimerResult::expired);
    assert(timer.poll(alfa::StationManagementPhase::associating, 7,
                      armed.generation,
                      1'500) == alfa::StationPhaseTimerResult::stale);
  }

  {
    alfa::StationPhaseTimer timer;
    assert(!timer.arm(alfa::StationManagementPhase::associating, 9, 500, true));
    const auto first = timer.status();
    assert(first.deadlineMilliseconds == 750);
    assert(first.waitingForTxStatus);
    assert(
        !timer.arm(alfa::StationManagementPhase::associating, 9, 700, false));
    const auto second = timer.status();
    assert(second.generation == first.generation + 1);
    assert(second.deadlineMilliseconds == 1'400);
    assert(timer.poll(alfa::StationManagementPhase::associating, 9,
                      first.generation,
                      800) == alfa::StationPhaseTimerResult::stale);
  }

  {
    alfa::StationPhaseTimer timer;
    const auto nearMaximum = std::numeric_limits<std::uint64_t>::max() - 100;
    assert(!timer.arm(alfa::StationManagementPhase::probing, 1, nearMaximum,
                      false));
    assert(timer.status().deadlineMilliseconds ==
           std::numeric_limits<std::uint64_t>::max());
    timer.cancel();
    assert(timer.poll(alfa::StationManagementPhase::probing, 1, 1,
                      nearMaximum) == alfa::StationPhaseTimerResult::notArmed);
    timer.beginShutdown();
    assert(timer.arm(alfa::StationManagementPhase::probing, 1, 0, false) ==
           std::errc::operation_canceled);
    assert(timer.poll(alfa::StationManagementPhase::probing, 1, 1, 0) ==
           alfa::StationPhaseTimerResult::canceled);
  }

  {
    const alfa::StationPhaseTimeouts invalid{
        .probeMilliseconds = 9,
    };
    alfa::StationPhaseTimer timer{invalid};
    assert(timer.arm(alfa::StationManagementPhase::probing, 1, 0, false) ==
           std::errc::invalid_argument);
    assert(timer.arm(alfa::StationManagementPhase::associated, 1, 0, false) ==
           std::errc::invalid_argument);
    assert(timer.arm(alfa::StationManagementPhase::probing, 0, 0, true) ==
           std::errc::invalid_argument);
  }
}
