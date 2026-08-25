#pragma once

#include "Mt7921StationControl.hpp"
#include "StationManagementFrames.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace alfa {

struct StationManagementTarget {
  MacAddress stationAddress;
  MacAddress bssid;
  Channel channel;
  std::vector<std::byte> ssid;
  std::vector<std::uint8_t> supportedRates;
  std::vector<std::uint8_t> extendedSupportedRates;
  std::vector<std::byte> rsnInformation;
  std::uint16_t capabilityInformation{};
  std::uint16_t listenInterval{};
  bool activeProbeRequired{};
  bool qosEnabled{};
  bool htSupported{};
  bool vhtSupported{};
  bool heSupported{};
};

struct StationManagementRetryLimits {
  std::uint8_t probeAttempts{2};
  std::uint8_t authenticationAttempts{3};
  std::uint8_t associationAttempts{3};
  std::uint8_t disconnectAttempts{2};
};

enum class StationManagementPhase : std::uint8_t {
  idle,
  probing,
  authenticating,
  associating,
  associated,
  disconnecting,
  failed,
  recoveryRequired,
};

enum class StationManagementFrameKind : std::uint8_t {
  none,
  probeRequest,
  authenticationRequest,
  associationRequest,
  disassociation,
  blockAckAction,
};

enum class StationManagementOutcome : std::uint8_t {
  noAction,
  transmitFrame,
  associationSucceeded,
  disconnected,
  canceled,
  ignoredFrame,
  rejectedFrame,
  failed,
  invalidTransition,
};

enum class StationManagementFailure : std::uint8_t {
  none,
  invalidConfiguration,
  frameConstructionFailed,
  authenticationRejected,
  associationRejected,
  responseMalformed,
  attemptLimitReached,
  remoteDisconnect,
  beaconLost,
  transportFailure,
};

struct StationManagementTransition {
  StationManagementOutcome outcome{StationManagementOutcome::noAction};
  StationManagementFrameKind frameKind{StationManagementFrameKind::none};
  StationManagementFailure failure{StationManagementFailure::none};
  std::vector<std::byte> frame;
  std::uint16_t statusCode{};
  std::uint16_t associationIdentifier{};
  std::uint16_t reasonCode{};
};

class StationManagementStateMachine final {
public:
  StationManagementTransition
  begin(StationManagementTarget target,
        StationManagementRetryLimits retryLimits = {});

  StationManagementTransition confirmTargetObservation(const MacAddress &bssid);
  StationManagementTransition handleFrame(std::span<const std::byte> frame);
  StationManagementTransition onTimeout();
  StationManagementTransition requestDisconnect(std::uint16_t reasonCode);
  StationManagementTransition completeDisconnect();
  StationManagementTransition notifyBeaconLoss();
  StationManagementTransition notifyTransportFailure();
  StationManagementTransition cancel();

  void reset() noexcept;

  StationManagementPhase phase() const noexcept;
  StationConnectionState connectionState() const noexcept;
  std::uint16_t associationIdentifier() const noexcept;
  std::uint8_t currentAttempt() const noexcept;

private:
  static bool
  validRetryLimits(const StationManagementRetryLimits &retryLimits) noexcept;
  static bool addressesEqual(const MacAddress &left,
                             const MacAddress &right) noexcept;

  StationManagementTransition transmitProbeRequest();
  StationManagementTransition transmitAuthenticationRequest();
  StationManagementTransition transmitAssociationRequest();
  StationManagementTransition transmitDisassociation(std::uint16_t reasonCode);
  StationManagementTransition fail(StationManagementFailure failure,
                                   std::uint16_t statusCode = 0,
                                   std::uint16_t reasonCode = 0);
  std::uint16_t nextSequenceNumber() noexcept;
  void clearAttempt() noexcept;

  std::optional<StationManagementTarget> target_;
  StationManagementRetryLimits retryLimits_{};
  StationManagementPhase phase_{StationManagementPhase::idle};
  std::uint16_t sequenceNumber_{};
  std::uint16_t associationIdentifier_{};
  std::uint16_t disconnectReason_{};
  std::uint8_t currentAttempt_{};
};

} // namespace alfa
