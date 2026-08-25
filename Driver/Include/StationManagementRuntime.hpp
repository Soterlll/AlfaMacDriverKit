#pragma once

#include "Mt7921StationTxStatusGate.hpp"
#include "StationManagementSession.hpp"

#include <atomic>
#include <cstdint>

namespace alfa {

class StationManagementFrameReceiver {
public:
  virtual ~StationManagementFrameReceiver() = default;

  virtual void
  receivedStationManagementFrame(Channel channel,
                                 std::span<const std::byte> frame) = 0;
  virtual void receivedStationTransmitStatus() {}
  virtual void receivedStationTimer(std::uint64_t generation,
                                    std::uint64_t nowMilliseconds) {
    (void)generation;
    (void)nowMilliseconds;
  }
};

struct StationManagementRuntimeStatistics {
  std::uint64_t targetObservations{};
  std::uint64_t forwardedFrames{};
  std::uint64_t ignoredFrames{};
  std::uint64_t busyDrops{};
};

class StationManagementRuntime final : public StationManagementFrameReceiver {
public:
  explicit StationManagementRuntime(
      StationManagementFrameTransmitter &transmitter,
      Mt7921TxStatusSource *txStatusSource = nullptr) noexcept;

  std::error_code begin(StationManagementSessionTarget target);
  std::error_code timeout();
  std::error_code requestDisconnect(std::uint16_t reasonCode);
  std::error_code completeDisconnect();
  std::error_code pollTransmitStatus();
  std::error_code receiveManagementFrame(Channel channel,
                                         std::span<const std::byte> frame);
  std::error_code
  transmitAuxiliaryManagementFrame(StationManagementFrameKind kind,
                                   std::span<const std::byte> frame);
  void
  receivedStationManagementFrame(Channel channel,
                                 std::span<const std::byte> frame) override;
  void receivedStationTransmitStatus() override;
  void cancel() noexcept;
  void beginShutdown() noexcept;

  StationManagementSessionStatus status() const noexcept;
  StationManagementRuntimeStatistics statistics() const noexcept;

private:
  bool tryLock() const noexcept;
  void lock() const noexcept;
  void unlock() const noexcept;
  static bool sameChannel(Channel left, Channel right) noexcept;
  static bool
  isTargetObservation(std::span<const std::byte> frame,
                      const StationManagementSessionStatus &status) noexcept;
  static bool
  isExpectedResponse(std::span<const std::byte> frame,
                     const StationManagementSessionStatus &status) noexcept;

  StationManagementSession session_;
  Mt7921TxStatusSource *txStatusSource_{nullptr};
  mutable std::atomic_flag operationInProgress_ = ATOMIC_FLAG_INIT;
  std::atomic<bool> shuttingDown_{false};
  std::atomic<std::uint64_t> targetObservations_{0};
  std::atomic<std::uint64_t> forwardedFrames_{0};
  std::atomic<std::uint64_t> ignoredFrames_{0};
  std::atomic<std::uint64_t> busyDrops_{0};
};

} // namespace alfa
