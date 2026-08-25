#include "StationManagementStateMachine.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

constexpr alfa::MacAddress kStation{{0x02, 0x11, 0x22, 0x33, 0x44, 0x55}};
constexpr alfa::MacAddress kBssid{{0x10, 0x20, 0x30, 0x40, 0x50, 0x60}};
constexpr alfa::MacAddress kOtherBssid{{0x20, 0x21, 0x31, 0x41, 0x51, 0x61}};

void write16(std::vector<std::byte> &bytes, std::size_t offset,
             std::uint16_t value) {
  bytes[offset] = static_cast<std::byte>(value);
  bytes[offset + 1] = static_cast<std::byte>(value >> 8U);
}

void writeAddress(std::vector<std::byte> &bytes, std::size_t offset,
                  const alfa::MacAddress &address) {
  for (std::size_t index = 0; index < address.bytes.size(); ++index) {
    bytes[offset + index] = static_cast<std::byte>(address.bytes[index]);
  }
}

std::vector<std::byte> response(std::uint8_t subtype, std::size_t bodySize) {
  std::vector<std::byte> bytes(24 + bodySize);
  bytes[0] = static_cast<std::byte>(subtype << 4U);
  writeAddress(bytes, 4, kStation);
  writeAddress(bytes, 10, kBssid);
  writeAddress(bytes, 16, kBssid);
  return bytes;
}

std::vector<std::byte> authenticationResponse(std::uint16_t statusCode) {
  auto bytes = response(11, 6);
  write16(bytes, 24, 0);
  write16(bytes, 26, 2);
  write16(bytes, 28, statusCode);
  return bytes;
}

std::vector<std::byte> associationResponse(std::uint16_t statusCode,
                                           std::uint16_t identifier = 0) {
  auto bytes = response(1, 6);
  write16(bytes, 24, 0x0431);
  write16(bytes, 26, statusCode);
  write16(bytes, 28,
          statusCode == 0 ? static_cast<std::uint16_t>(0xc000U | identifier)
                          : 0);
  return bytes;
}

std::vector<std::byte> disconnectFrame(std::uint16_t reasonCode) {
  auto bytes = response(12, 2);
  write16(bytes, 24, reasonCode);
  return bytes;
}

std::vector<std::byte> wpa2PskCcmpRsn() {
  return {
      std::byte{1},    std::byte{0},    std::byte{0x00}, std::byte{0x0f},
      std::byte{0xac}, std::byte{4},    std::byte{1},    std::byte{0},
      std::byte{0x00}, std::byte{0x0f}, std::byte{0xac}, std::byte{4},
      std::byte{1},    std::byte{0},    std::byte{0x00}, std::byte{0x0f},
      std::byte{0xac}, std::byte{2},    std::byte{0},    std::byte{0},
  };
}

alfa::StationManagementTarget target(bool activeProbeRequired) {
  return {
      .stationAddress = kStation,
      .bssid = kBssid,
      .channel = {6, alfa::RadioBand::band2GHz},
      .ssid = {std::byte{'T'}, std::byte{'e'}, std::byte{'s'}, std::byte{'t'}},
      .supportedRates = {0x82, 0x84, 0x8b, 0x96},
      .extendedSupportedRates = {0x0c, 0x12},
      .rsnInformation = wpa2PskCcmpRsn(),
      .capabilityInformation = 0x0431,
      .listenInterval = 10,
      .activeProbeRequired = activeProbeRequired,
  };
}

void associate(alfa::StationManagementStateMachine &machine) {
  const auto begin = machine.begin(target(false));
  assert(begin.outcome == alfa::StationManagementOutcome::transmitFrame);
  assert(begin.frameKind ==
         alfa::StationManagementFrameKind::authenticationRequest);

  const auto authenticated = machine.handleFrame(authenticationResponse(0));
  assert(authenticated.outcome ==
         alfa::StationManagementOutcome::transmitFrame);
  assert(authenticated.frameKind ==
         alfa::StationManagementFrameKind::associationRequest);

  const auto associated = machine.handleFrame(associationResponse(0, 42));
  assert(associated.outcome ==
         alfa::StationManagementOutcome::associationSucceeded);
  assert(associated.associationIdentifier == 42);
  assert(machine.phase() == alfa::StationManagementPhase::associated);
}

} // namespace

int main() {
  {
    alfa::StationManagementStateMachine machine;
    const auto first =
        machine.begin(target(true), {
                                        .probeAttempts = 2,
                                        .authenticationAttempts = 2,
                                        .associationAttempts = 2,
                                        .disconnectAttempts = 2,
                                    });
    assert(first.outcome == alfa::StationManagementOutcome::transmitFrame);
    assert(first.frameKind == alfa::StationManagementFrameKind::probeRequest);
    assert(first.frame[0] == std::byte{0x40});
    assert(machine.phase() == alfa::StationManagementPhase::probing);
    assert(machine.connectionState() == alfa::StationConnectionState::scanning);
    assert(machine.currentAttempt() == 1);

    const auto ignored = machine.confirmTargetObservation(kOtherBssid);
    assert(ignored.outcome == alfa::StationManagementOutcome::ignoredFrame);
    assert(machine.phase() == alfa::StationManagementPhase::probing);

    const auto retry = machine.onTimeout();
    assert(retry.outcome == alfa::StationManagementOutcome::transmitFrame);
    assert(retry.frameKind == alfa::StationManagementFrameKind::probeRequest);
    assert(machine.currentAttempt() == 2);

    const auto timedOut = machine.onTimeout();
    assert(timedOut.outcome == alfa::StationManagementOutcome::failed);
    assert(timedOut.failure ==
           alfa::StationManagementFailure::attemptLimitReached);
    assert(machine.phase() == alfa::StationManagementPhase::failed);
  }

  {
    alfa::StationManagementStateMachine machine;
    const auto invalid =
        machine.begin(target(true), {
                                        .probeAttempts = 0,
                                        .authenticationAttempts = 2,
                                        .associationAttempts = 2,
                                        .disconnectAttempts = 2,
                                    });
    assert(invalid.outcome == alfa::StationManagementOutcome::failed);
    assert(invalid.failure ==
           alfa::StationManagementFailure::invalidConfiguration);
    machine.reset();

    auto invalidTarget = target(false);
    invalidTarget.rsnInformation[5] = std::byte{2};
    const auto invalidRsn = machine.begin(std::move(invalidTarget));
    assert(invalidRsn.outcome == alfa::StationManagementOutcome::failed);
    assert(invalidRsn.failure ==
           alfa::StationManagementFailure::invalidConfiguration);
  }

  {
    alfa::StationManagementStateMachine machine;
    const auto probe = machine.begin(target(true));
    assert(probe.frameKind == alfa::StationManagementFrameKind::probeRequest);

    const auto authentication = machine.confirmTargetObservation(kBssid);
    assert(authentication.frameKind ==
           alfa::StationManagementFrameKind::authenticationRequest);
    assert(machine.phase() == alfa::StationManagementPhase::authenticating);

    auto malformed = authenticationResponse(0);
    write16(malformed, 22, 1);
    const auto rejected = machine.handleFrame(malformed);
    assert(rejected.outcome == alfa::StationManagementOutcome::rejectedFrame);
    assert(rejected.failure ==
           alfa::StationManagementFailure::responseMalformed);
    assert(machine.phase() == alfa::StationManagementPhase::authenticating);

    auto unrelated = associationResponse(0, 42);
    unrelated[0] = std::byte{0x08};
    assert(machine.handleFrame(unrelated).outcome ==
           alfa::StationManagementOutcome::ignoredFrame);

    const auto association = machine.handleFrame(authenticationResponse(0));
    assert(association.frameKind ==
           alfa::StationManagementFrameKind::associationRequest);
    assert(machine.phase() == alfa::StationManagementPhase::associating);

    const auto rejectedAssociation =
        machine.handleFrame(associationResponse(17));
    assert(rejectedAssociation.outcome ==
           alfa::StationManagementOutcome::failed);
    assert(rejectedAssociation.failure ==
           alfa::StationManagementFailure::associationRejected);
    assert(rejectedAssociation.statusCode == 17);
  }

  {
    alfa::StationManagementStateMachine machine;
    const auto begin = machine.begin(target(false));
    assert(begin.frameKind ==
           alfa::StationManagementFrameKind::authenticationRequest);
    const auto rejected = machine.handleFrame(authenticationResponse(13));
    assert(rejected.outcome == alfa::StationManagementOutcome::failed);
    assert(rejected.failure ==
           alfa::StationManagementFailure::authenticationRejected);
    assert(rejected.statusCode == 13);
  }

  {
    alfa::StationManagementStateMachine machine;
    associate(machine);
    assert(machine.associationIdentifier() == 42);
    assert(machine.connectionState() ==
           alfa::StationConnectionState::performingWPA2Handshake);

    const auto disconnect = machine.requestDisconnect(3);
    assert(disconnect.outcome == alfa::StationManagementOutcome::transmitFrame);
    assert(disconnect.frameKind ==
           alfa::StationManagementFrameKind::disassociation);
    assert(disconnect.frame[0] == std::byte{0xa0});
    assert(disconnect.frame[24] == std::byte{3});
    assert(machine.phase() == alfa::StationManagementPhase::disconnecting);

    const auto retry = machine.onTimeout();
    assert(retry.frameKind == alfa::StationManagementFrameKind::disassociation);
    const auto completed = machine.onTimeout();
    assert(completed.outcome == alfa::StationManagementOutcome::disconnected);
    assert(completed.reasonCode == 3);
    assert(machine.phase() == alfa::StationManagementPhase::idle);
  }

  {
    alfa::StationManagementStateMachine machine;
    associate(machine);
    const auto completed = machine.requestDisconnect(8);
    assert(completed.frameKind ==
           alfa::StationManagementFrameKind::disassociation);
    const auto txConfirmed = machine.completeDisconnect();
    assert(txConfirmed.outcome == alfa::StationManagementOutcome::disconnected);
    assert(txConfirmed.reasonCode == 8);
    assert(machine.phase() == alfa::StationManagementPhase::idle);
  }

  {
    alfa::StationManagementStateMachine machine;
    associate(machine);
    const auto remote = machine.handleFrame(disconnectFrame(4));
    assert(remote.outcome == alfa::StationManagementOutcome::failed);
    assert(remote.failure == alfa::StationManagementFailure::remoteDisconnect);
    assert(remote.reasonCode == 4);
    assert(machine.phase() == alfa::StationManagementPhase::recoveryRequired);
    assert(machine.associationIdentifier() == 0);
  }

  {
    alfa::StationManagementStateMachine machine;
    associate(machine);
    const auto lost = machine.notifyBeaconLoss();
    assert(lost.outcome == alfa::StationManagementOutcome::failed);
    assert(lost.failure == alfa::StationManagementFailure::beaconLost);
    assert(machine.phase() == alfa::StationManagementPhase::recoveryRequired);
  }

  {
    alfa::StationManagementStateMachine machine;
    machine.begin(target(true));
    const auto canceled = machine.cancel();
    assert(canceled.outcome == alfa::StationManagementOutcome::canceled);
    assert(machine.phase() == alfa::StationManagementPhase::idle);
    assert(machine.cancel().outcome ==
           alfa::StationManagementOutcome::noAction);
  }
}
