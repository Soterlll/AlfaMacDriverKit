#include "StationManagementSession.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <system_error>
#include <utility>
#include <vector>

namespace {

constexpr alfa::MacAddress kStation{{0x02, 0x11, 0x22, 0x33, 0x44, 0x55}};
constexpr alfa::MacAddress kBssid{{0x10, 0x20, 0x30, 0x40, 0x50, 0x60}};

class MockTransmitter final : public alfa::StationManagementFrameTransmitter {
public:
  std::error_code
  transmitManagementFrame(alfa::Channel channel,
                          alfa::StationManagementFrameKind kind,
                          std::span<const std::byte> frame) override {
    if (failure) {
      return failure;
    }
    channels.push_back(channel);
    kinds.push_back(kind);
    frames.emplace_back(frame.begin(), frame.end());
    return {};
  }

  std::error_code completeManagementExchange() override {
    ++completedExchanges;
    return completionFailure;
  }

  std::error_code failure;
  std::error_code completionFailure;
  std::size_t completedExchanges{};
  std::vector<alfa::Channel> channels;
  std::vector<alfa::StationManagementFrameKind> kinds;
  std::vector<std::vector<std::byte>> frames;
};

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
                                           std::uint16_t identifier = 42) {
  auto bytes = response(1, 9);
  write16(bytes, 24, 0x0431);
  write16(bytes, 26, statusCode);
  write16(bytes, 28,
          statusCode == 0 ? static_cast<std::uint16_t>(0xc000U | identifier)
                          : 0);
  bytes[30] = std::byte{1};
  bytes[31] = std::byte{1};
  bytes[32] = std::byte{0x82};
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

alfa::StationManagementSessionTarget target(bool activeProbe = false) {
  return {
      .channel = {6, alfa::RadioBand::band2GHz},
      .management =
          {
              .stationAddress = kStation,
              .bssid = kBssid,
              .ssid =
                  {
                      std::byte{'T'},
                      std::byte{'e'},
                      std::byte{'s'},
                      std::byte{'t'},
                  },
              .supportedRates = {0x82, 0x84, 0x8b, 0x96},
              .rsnInformation = wpa2PskCcmpRsn(),
              .capabilityInformation = 0x0431,
              .listenInterval = 10,
              .activeProbeRequired = activeProbe,
          },
      .retryLimits =
          {
              .probeAttempts = 2,
              .authenticationAttempts = 2,
              .associationAttempts = 2,
              .disconnectAttempts = 2,
          },
  };
}

void associate(alfa::StationManagementSession &session) {
  assert(!session.begin(target()));
  assert(!session.receiveManagementFrame(authenticationResponse(0)));
  assert(!session.receiveManagementFrame(associationResponse(0)));
}

} // namespace

int main() {
  {
    MockTransmitter transmitter;
    alfa::StationManagementSession session(transmitter);
    assert(!session.begin(target()));
    assert(transmitter.frames.size() == 1);
    assert(transmitter.kinds.back() ==
           alfa::StationManagementFrameKind::authenticationRequest);

    auto status = session.status();
    assert(status.active);
    assert(status.phase == alfa::StationManagementPhase::authenticating);
    assert(status.connectionState ==
           alfa::StationConnectionState::authenticating);
    assert(status.operationSequence == 1);
    assert(status.transmittedFrames == 1);
    assert(status.channel.number == 6);

    assert(!session.receiveManagementFrame(authenticationResponse(0)));
    assert(transmitter.completedExchanges == 1);
    assert(transmitter.frames.size() == 2);
    assert(transmitter.kinds.back() ==
           alfa::StationManagementFrameKind::associationRequest);

    assert(!session.receiveManagementFrame(associationResponse(0)));
    assert(transmitter.completedExchanges == 2);
    status = session.status();
    assert(status.phase == alfa::StationManagementPhase::associated);
    assert(status.connectionState ==
           alfa::StationConnectionState::performingWPA2Handshake);
    assert(status.associationIdentifier == 42);
    assert(status.transmittedFrames == 2);

    assert(!session.requestDisconnect(3));
    assert(transmitter.kinds.back() ==
           alfa::StationManagementFrameKind::disassociation);
    assert(session.status().phase ==
           alfa::StationManagementPhase::disconnecting);
    assert(!session.completeDisconnect());
    assert(!session.status().active);
    assert(session.status().phase == alfa::StationManagementPhase::idle);
  }

  {
    MockTransmitter transmitter;
    alfa::StationManagementSession session(transmitter);
    assert(!session.begin(target(true)));
    assert(transmitter.kinds.back() ==
           alfa::StationManagementFrameKind::probeRequest);
    const alfa::MacAddress other{{0x22, 0x20, 0x30, 0x40, 0x50, 0x60}};
    assert(!session.confirmTargetObservation(other));
    assert(transmitter.frames.size() == 1);
    assert(!session.confirmTargetObservation(kBssid));
    assert(transmitter.frames.size() == 2);
    assert(transmitter.kinds.back() ==
           alfa::StationManagementFrameKind::authenticationRequest);
  }

  {
    MockTransmitter transmitter;
    alfa::StationManagementSession session(transmitter);
    auto retryTarget = target();
    retryTarget.retryLimits.authenticationAttempts = 1;
    assert(!session.begin(std::move(retryTarget)));
    const auto error = session.timeout();
    assert(transmitter.completedExchanges == 1);
    assert(error == std::errc::protocol_error);
    const auto status = session.status();
    assert(status.phase == alfa::StationManagementPhase::failed);
    assert(status.lastFailure ==
           alfa::StationManagementFailure::attemptLimitReached);
    assert(status.timeoutEvents == 1);
  }

  {
    MockTransmitter transmitter;
    alfa::StationManagementSession session(transmitter);
    assert(!session.begin(target()));
    transmitter.completionFailure = std::make_error_code(std::errc::io_error);
    assert(session.receiveManagementFrame(authenticationResponse(0)) ==
           transmitter.completionFailure);
    assert(transmitter.frames.size() == 1);
    assert(session.status().phase ==
           alfa::StationManagementPhase::authenticating);
  }

  {
    MockTransmitter transmitter;
    transmitter.failure = std::make_error_code(std::errc::io_error);
    alfa::StationManagementSession session(transmitter);
    const auto error = session.begin(target());
    assert(error == std::errc::io_error);
    const auto status = session.status();
    assert(status.phase == alfa::StationManagementPhase::failed);
    assert(status.lastFailure ==
           alfa::StationManagementFailure::transportFailure);
    assert(status.transmittedFrames == 0);
  }

  {
    MockTransmitter transmitter;
    alfa::StationManagementSession session(transmitter);
    assert(!session.begin(target()));
    auto malformed = authenticationResponse(0);
    malformed.pop_back();
    assert(session.receiveManagementFrame(malformed) == std::errc::bad_message);
    assert(session.status().phase ==
           alfa::StationManagementPhase::authenticating);
    session.cancel();
    assert(session.status().lastOutcome ==
           alfa::StationManagementOutcome::canceled);
    assert(session.status().phase == alfa::StationManagementPhase::idle);
  }

  {
    MockTransmitter transmitter;
    alfa::StationManagementSession session(transmitter);
    associate(session);
    assert(session.notifyBeaconLoss() == std::errc::protocol_error);
    const auto status = session.status();
    assert(status.phase == alfa::StationManagementPhase::recoveryRequired);
    assert(status.lastFailure == alfa::StationManagementFailure::beaconLost);
  }

  {
    MockTransmitter transmitter;
    alfa::StationManagementSession session(transmitter);
    session.beginShutdown();
    assert(session.status().shuttingDown);
    assert(session.begin(target()) == std::errc::operation_canceled);
    assert(session.timeout() == std::errc::operation_canceled);
  }
}
