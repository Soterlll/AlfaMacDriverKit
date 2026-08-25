#pragma once

#include "StationFirmwareCoordinator.hpp"
#include "StationManagementRuntime.hpp"
#include "StationPhaseTimer.hpp"

#include <atomic>
#include <cstdint>
#include <system_error>
#include <vector>

namespace alfa {

class StationDeadlineScheduler {
public:
  virtual ~StationDeadlineScheduler() = default;

  virtual std::uint64_t nowMilliseconds() const noexcept = 0;
  virtual std::error_code schedule(std::uint64_t deadlineMilliseconds,
                                   std::uint64_t generation) = 0;
  virtual void cancelScheduledDeadline() noexcept = 0;
};

struct StationConnectionTarget {
  StationManagementSessionTarget session;
  StationFirmwareTarget firmware;
  std::vector<std::byte> authenticatorRsnInformation;
};

struct StationConnectionOrchestratorStatistics {
  std::uint64_t receivedFrames{};
  std::uint64_t transmitStatusEvents{};
  std::uint64_t timerEvents{};
  std::uint64_t staleTimerEvents{};
  std::uint64_t firmwareActivations{};
  std::uint64_t cleanupAttempts{};
};

struct StationConnectionOrchestratorStatus {
  StationManagementSessionStatus management;
  StationFirmwareStatus firmware;
  StationPhaseTimerStatus timer;
  StationConnectionOrchestratorStatistics statistics;
  std::error_code lastError;
  bool shuttingDown{};
};

class StationConnectionOrchestrator final
    : public StationManagementFrameReceiver {
public:
  StationConnectionOrchestrator(StationManagementRuntime &runtime,
                                StationFirmwareCoordinator &firmwareCoordinator,
                                StationDeadlineScheduler &scheduler,
                                StationPhaseTimeouts timeouts = {}) noexcept;

  std::error_code begin(StationConnectionTarget target);
  std::error_code requestDisconnect(std::uint16_t reasonCode);
  std::error_code completeDisconnect();
  std::error_code configureBlockAck(StationBlockAckConfiguration configuration);
  std::error_code
  transmitAuxiliaryManagementFrame(StationManagementFrameKind kind,
                                   std::span<const std::byte> frame);
  std::error_code cancel() noexcept;
  void beginShutdown() noexcept;

  void
  receivedStationManagementFrame(Channel channel,
                                 std::span<const std::byte> frame) override;
  void receivedStationTransmitStatus() override;
  void receivedStationTimer(std::uint64_t generation,
                            std::uint64_t nowMilliseconds) override;

  StationConnectionOrchestratorStatus status() const noexcept;

private:
  static bool validTarget(const StationConnectionTarget &target) noexcept;
  static bool
  timerRelevant(const StationManagementSessionStatus &before,
                const StationManagementSessionStatus &after) noexcept;
  static void increment(std::uint64_t &value) noexcept;

  std::error_code reconcile(bool forceTimerRefresh);
  std::error_code failAndCleanup(std::error_code error) noexcept;
  std::error_code cleanupFirmware() noexcept;
  void lock() const noexcept;
  void unlock() const noexcept;

  StationManagementRuntime &runtime_;
  StationFirmwareCoordinator &firmwareCoordinator_;
  StationDeadlineScheduler &scheduler_;
  StationPhaseTimer timer_;
  mutable std::atomic_flag operationInProgress_ = ATOMIC_FLAG_INIT;
  StationConnectionOrchestratorStatistics statistics_{};
  std::error_code lastError_{};
  bool shuttingDown_{};
};

} // namespace alfa
