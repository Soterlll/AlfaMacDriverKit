#pragma once

#include "StationManagementStateMachine.hpp"
#include "StationManagementTransmission.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <system_error>

namespace alfa {

struct StationManagementSessionTarget {
  Channel channel;
  StationManagementTarget management;
  StationManagementRetryLimits retryLimits;
};

struct StationManagementSessionStatus {
  StationConnectionState connectionState{StationConnectionState::idle};
  StationManagementPhase phase{StationManagementPhase::idle};
  StationManagementOutcome lastOutcome{StationManagementOutcome::noAction};
  StationManagementFailure lastFailure{StationManagementFailure::none};
  StationManagementFrameKind lastFrameKind{StationManagementFrameKind::none};
  Channel channel{1, RadioBand::band2GHz};
  MacAddress stationAddress{};
  MacAddress bssid{};
  std::uint16_t statusCode{};
  std::uint16_t associationIdentifier{};
  std::uint16_t reasonCode{};
  std::uint8_t currentAttempt{};
  bool active{};
  bool shuttingDown{};
  std::uint64_t operationSequence{};
  std::uint32_t transmittedFrames{};
  std::uint32_t timeoutEvents{};
  std::uint32_t txStatusFailures{};
  StationManagementTransmitReceipt pendingTransmission{};
  bool awaitingTxStatus{};
};

class StationManagementFrameTransmitter {
public:
  virtual ~StationManagementFrameTransmitter() = default;

  virtual std::error_code
  transmitManagementFrame(Channel channel, StationManagementFrameKind kind,
                          std::span<const std::byte> frame) = 0;

  virtual std::optional<StationManagementTransmitReceipt>
  latestTransmitReceipt() const noexcept {
    return std::nullopt;
  }

  virtual std::error_code completeManagementExchange() { return {}; }
};

class StationManagementSession final {
public:
  explicit StationManagementSession(
      StationManagementFrameTransmitter &transmitter) noexcept;

  std::error_code begin(StationManagementSessionTarget target);
  std::error_code confirmTargetObservation(const MacAddress &bssid);
  std::error_code receiveManagementFrame(std::span<const std::byte> frame);
  std::error_code timeout();
  std::error_code requestDisconnect(std::uint16_t reasonCode);
  std::error_code completeDisconnect();
  std::error_code notifyBeaconLoss();
  std::error_code notifyTransmissionStatus(std::uint8_t packetIdentifier,
                                           std::uint64_t sequence,
                                           bool succeeded);
  std::error_code
  transmitAuxiliaryManagementFrame(StationManagementFrameKind kind,
                                   std::span<const std::byte> frame);
  void cancel() noexcept;
  void beginShutdown() noexcept;

  StationManagementSessionStatus status() const noexcept;

private:
  std::error_code apply(StationManagementTransition transition);
  static std::error_code
  transitionError(const StationManagementTransition &transition) noexcept;
  static bool isActivePhase(StationManagementPhase phase) noexcept;

  StationManagementFrameTransmitter &transmitter_;
  StationManagementStateMachine stateMachine_;
  StationManagementSessionTarget target_{};
  StationManagementTransition lastTransition_{};
  bool hasTarget_{false};
  bool shuttingDown_{false};
  std::uint64_t operationSequence_{};
  std::uint32_t transmittedFrames_{};
  std::uint32_t timeoutEvents_{};
  std::uint32_t txStatusFailures_{};
  std::optional<StationManagementTransmitReceipt> pendingTransmission_;
};

} // namespace alfa
