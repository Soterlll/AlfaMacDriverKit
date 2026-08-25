#include "Mt7921StationManagementTransmitter.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <system_error>
#include <vector>

namespace {

class FakeMcu final : public alfa::RuntimeMcuCommandTransport,
                      public alfa::RuntimeMcuEventTransport {
public:
  std::error_code executeRuntime(alfa::Mt7921RuntimeCommand command,
                                 std::span<const std::byte> payload,
                                 alfa::OwnedMcuResponse *) override {
    if (command.kind == alfa::Mt7921RuntimeCommandKind::unified &&
        command.identifier == 0x27) {
      rocAborts.emplace_back(payload.begin(), payload.end());
    }
    return {};
  }

  std::error_code executeRuntimeAndWaitForUnsolicited(
      alfa::Mt7921RuntimeCommand command, std::span<const std::byte> payload,
      std::uint8_t expectedEventId, alfa::OwnedMcuResponse &event) override {
    assert(command.kind == alfa::Mt7921RuntimeCommandKind::unified);
    assert(command.identifier == 0x27);
    assert(expectedEventId == 0x27);
    rocAcquires.emplace_back(payload.begin(), payload.end());
    if (eventError) {
      return eventError;
    }
    assert(payload.size() == 28);
    event = {};
    event.eventId = 0x27;
    event.option = alfa::Mt7921McuResponseParser::kUnsolicitedEventOption;
    event.payload.resize(24);
    event.payload[6] = std::byte{20};
    event.payload[8] = payload[8];
    event.payload[9] = grantValid
                           ? payload[9]
                           : static_cast<std::byte>(
                                 std::to_integer<std::uint8_t>(payload[9]) + 1);
    event.payload[11] = payload[10];
    event.payload[12] = payload[11];
    event.payload[13] = payload[12];
    event.payload[14] = payload[13];
    event.payload[15] = payload[14];
    event.payload[16] = payload[15];
    event.payload[17] = payload[19];
    event.payload[18] = payload[24];
    for (std::size_t index = 0; index < 4; ++index) {
      event.payload[20 + index] = payload[20 + index];
    }
    return {};
  }

  std::vector<std::vector<std::byte>> rocAcquires;
  std::vector<std::vector<std::byte>> rocAborts;
  std::error_code eventError;
  bool grantValid{true};
};

class FakeHardware final : public alfa::Mt7921RadioHardwareConfiguration {
public:
  std::error_code initializeMac() override { return {}; }
  std::error_code clearWirelessTable() override { return {}; }
  std::error_code configureTiming(alfa::Channel) override { return {}; }
  std::error_code resetCounters() override { return {}; }
  std::error_code reenableReceiveDma() override { return {}; }
};

class FakeSink final : public alfa::Mt7921DataPacketSink {
public:
  std::error_code send(alfa::Mt7921TxQueue selectedQueue,
                       std::span<const std::byte> bytes) override {
    ++sends;
    queue = selectedQueue;
    packet.assign(bytes.begin(), bytes.end());
    return error;
  }

  std::error_code sendControl(alfa::Mt7921TxQueue selectedQueue,
                              std::span<const std::byte> bytes) override {
    ++controlSends;
    return send(selectedQueue, bytes);
  }

  std::size_t sends{};
  std::size_t controlSends{};
  alfa::Mt7921TxQueue queue{alfa::Mt7921TxQueue::background};
  std::vector<std::byte> packet;
  std::error_code error;
};

class FakeTxStatusSource final : public alfa::Mt7921TxStatusSource {
public:
  bool copyTxStatus(std::uint8_t packetIdentifier,
                    alfa::Mt7921TxStatusSnapshot &snapshot) noexcept override {
    snapshot = {
        .status = {.packetIdentifier = packetIdentifier},
        .sequence = 91,
    };
    return true;
  }

  void observedBlockAckActionTransmission(
      const alfa::Mt7921BlockAckActionTransmission &value) noexcept override {
    transmission = value;
    ++observations;
  }

  alfa::Mt7921BlockAckActionTransmission transmission{};
  std::size_t observations{};
};

std::uint32_t read32(std::span<const std::byte> bytes, std::size_t offset) {
  std::uint32_t value = 0;
  for (std::size_t index = 0; index < 4; ++index) {
    value |= std::to_integer<std::uint32_t>(bytes[offset + index])
             << (index * 8U);
  }
  return value;
}

std::uint16_t read16(std::span<const std::byte> bytes, std::size_t offset) {
  return std::to_integer<std::uint16_t>(bytes[offset]) |
         (std::to_integer<std::uint16_t>(bytes[offset + 1]) << 8U);
}

constexpr alfa::MacAddress kStation{{0x02, 0x11, 0x22, 0x33, 0x44, 0x55}};
constexpr alfa::MacAddress kBssid{{0x10, 0x20, 0x30, 0x40, 0x50, 0x60}};
constexpr alfa::Channel kChannel{6, alfa::RadioBand::band2GHz};
constexpr alfa::Channel kChannel5GHz{36, alfa::RadioBand::band5GHz};
constexpr std::array kAllowedChannels{
    kChannel,
    alfa::Channel{11, alfa::RadioBand::band2GHz},
    kChannel5GHz,
};

} // namespace

int main() {
  FakeMcu mcu;
  FakeHardware hardware;
  alfa::Mt7921RadioController radio{mcu, hardware};
  assert(!radio.markFirmwareReady());
  assert(!radio.initialize(kStation, {3, 3}, {'D', 'E'}, kAllowedChannels,
                           kChannel));

  FakeSink sink;
  FakeTxStatusSource statusSource;
  alfa::Mt7921StationJoinController channelAccess{mcu, mcu, 0};
  alfa::Mt7921StationManagementTransmitter transmitter{
      radio, sink, 1, channelAccess, &statusSource};
  const std::array rates{std::uint8_t{0x82}, std::uint8_t{0x84}};
  const std::array ssid{std::byte{'T'}, std::byte{'e'}, std::byte{'s'},
                        std::byte{'t'}};
  const auto probe = alfa::StationManagementFrameBuilder::probeRequest(
      kStation, ssid, rates, 1);
  assert(probe);

  assert(transmitter.transmitManagementFrame(
             kChannel, alfa::StationManagementFrameKind::probeRequest,
             *probe) == std::errc::operation_not_permitted);
  assert(sink.sends == 0);
  assert(sink.controlSends == 0);
  assert(!radio.enableMonitor());

  assert(!transmitter.transmitManagementFrame(
      kChannel, alfa::StationManagementFrameKind::probeRequest, *probe));
  assert(sink.sends == 1);
  assert(sink.controlSends == 1);
  assert(sink.queue == alfa::Mt7921TxQueue::bestEffort);
  assert(sink.packet.size() >= alfa::Mt7921TxwiEncoder::kSdioHeaderSize +
                                   alfa::Mt7921TxwiEncoder::kTxwiSize +
                                   probe->size());
  const std::size_t txwi = alfa::Mt7921TxwiEncoder::kSdioHeaderSize;
  assert((read32(sink.packet, txwi + 4) & 0x03ffU) == 0);
  assert((read32(sink.packet, txwi + 12) & 1U) != 0);
  assert((read32(sink.packet, txwi + 20) & 0x7fU) == 4);
  assert(mcu.rocAcquires.empty());
  const auto encodedFrame =
      std::span<const std::byte>(sink.packet)
          .subspan(alfa::Mt7921TxwiEncoder::kSdioHeaderSize +
                       alfa::Mt7921TxwiEncoder::kTxwiSize,
                   probe->size());
  assert(std::ranges::equal(encodedFrame, *probe));

  const auto authentication =
      alfa::StationManagementFrameBuilder::openAuthenticationRequest(kStation,
                                                                     kBssid, 2);
  assert(authentication);
  assert(!transmitter.transmitManagementFrame(
      kChannel, alfa::StationManagementFrameKind::authenticationRequest,
      *authentication));
  assert(sink.sends == 2);
  assert(sink.controlSends == 2);
  assert((read32(sink.packet, txwi + 4) & 0x03ffU) == 1);
  assert((read32(sink.packet, txwi + 12) & 1U) == 0);
  assert((read32(sink.packet, txwi + 20) & 0x7fU) == 5);
  assert(mcu.rocAcquires.size() == 1);
  const auto &acquire = mcu.rocAcquires.back();
  assert(acquire.size() == 28);
  assert(read16(acquire, 4) == 0);
  assert(read16(acquire, 6) == 24);
  assert(acquire[8] == std::byte{0});
  assert(acquire[9] == std::byte{1});
  assert(acquire[10] == std::byte{6});
  assert(acquire[12] == std::byte{1});
  assert(acquire[14] == std::byte{6});
  assert(acquire[19] == std::byte{0});
  assert(read32(acquire, 20) ==
         alfa::Mt7921StationJoinController::kJoinDurationMilliseconds);
  assert(acquire[24] == std::byte{0xff});
  assert(!transmitter.completeManagementExchange());
  assert(mcu.rocAborts.size() == 1);
  assert(mcu.rocAborts.back().size() == 16);
  assert(read16(mcu.rocAborts.back(), 4) == 1);
  assert(read16(mcu.rocAborts.back(), 6) == 12);
  assert(mcu.rocAborts.back()[8] == std::byte{0});
  assert(mcu.rocAborts.back()[9] == std::byte{1});
  assert(mcu.rocAborts.back()[10] == std::byte{0xff});

  assert(transmitter.transmitManagementFrame(
             kChannel, alfa::StationManagementFrameKind::associationRequest,
             *authentication) == std::errc::invalid_argument);
  assert(!radio.setChannel(kChannel5GHz));
  assert(!transmitter.transmitManagementFrame(
      kChannel5GHz, alfa::StationManagementFrameKind::authenticationRequest,
      *authentication));
  assert(sink.sends == 3);
  assert(sink.controlSends == 3);
  assert((read32(sink.packet, txwi + 4) & 0x03ffU) == 1);
  assert(((read32(sink.packet, txwi + 24) >> 16U) & 0xffffU) == 0x004b);
  assert(mcu.rocAcquires.size() == 2);
  assert(mcu.rocAcquires.back()[12] == std::byte{2});
  assert(!transmitter.completeManagementExchange());
  assert(transmitter.transmitManagementFrame(
             {35, alfa::RadioBand::band5GHz},
             alfa::StationManagementFrameKind::authenticationRequest,
             *authentication) == std::errc::invalid_argument);
  assert(transmitter.transmitManagementFrame(
             {11, alfa::RadioBand::band2GHz},
             alfa::StationManagementFrameKind::authenticationRequest,
             *authentication) == std::errc::permission_denied);
  assert(!radio.setChannel(kChannel));

  alfa::Mt7921StationManagementTransmitter invalidTransmitter{radio, sink, 0,
                                                              channelAccess};
  assert(invalidTransmitter.transmitManagementFrame(
             kChannel, alfa::StationManagementFrameKind::authenticationRequest,
             *authentication) == std::errc::invalid_argument);
  assert(sink.sends == 3);

  const std::size_t abortsBeforeInvalidGrant = mcu.rocAborts.size();
  mcu.grantValid = false;
  assert(transmitter.transmitManagementFrame(
             kChannel, alfa::StationManagementFrameKind::authenticationRequest,
             *authentication) == std::errc::bad_message);
  assert(sink.sends == 3);
  assert(mcu.rocAborts.size() == abortsBeforeInvalidGrant + 1);
  mcu.grantValid = true;

  sink.error = std::make_error_code(std::errc::io_error);
  assert(transmitter.transmitManagementFrame(
             kChannel, alfa::StationManagementFrameKind::authenticationRequest,
             *authentication) == sink.error);
  assert(sink.sends == 4);
  assert(sink.controlSends == 4);

  sink.error.clear();
  const auto blockAckRequest =
      alfa::StationManagementFrameBuilder::addBlockAckRequest(
          kStation, kBssid, 7, 3, 123, 64, 19, true, 1);
  assert(blockAckRequest);
  assert(!transmitter.transmitManagementFrame(
      kChannel, alfa::StationManagementFrameKind::blockAckAction,
      *blockAckRequest));
  assert(statusSource.observations == 1);
  assert(statusSource.transmission.action ==
         alfa::Mt7921BlockAckActionType::request);
  assert(statusSource.transmission.baselineSequence == 91);
  assert(statusSource.transmission.frameSequenceNumber == 19);
  assert(statusSource.transmission.startingSequenceNumber == 123);
  assert(statusSource.transmission.windowSize == 64);
  assert(statusSource.transmission.dialogToken == 7);
  assert(statusSource.transmission.trafficIdentifier == 3);
  assert(statusSource.transmission.amsduSupported);
  assert(statusSource.transmission.extensionPresent);
  assert(statusSource.transmission.extensionData == 1);

  const auto blockAckResponse =
      alfa::StationManagementFrameBuilder::addBlockAckResponse(
          kStation, kBssid, 8, 0, 2, 32, 20, false);
  assert(blockAckResponse);
  assert(!transmitter.transmitManagementFrame(
      kChannel, alfa::StationManagementFrameKind::blockAckAction,
      *blockAckResponse));
  assert(statusSource.observations == 2);
  assert(statusSource.transmission.action ==
         alfa::Mt7921BlockAckActionType::response);
  assert(statusSource.transmission.frameSequenceNumber == 20);
  assert(statusSource.transmission.statusCode == 0);
  assert(statusSource.transmission.startingSequenceNumber == 0);
  assert(statusSource.transmission.windowSize == 32);
  assert(statusSource.transmission.dialogToken == 8);
  assert(statusSource.transmission.trafficIdentifier == 2);
  assert(!statusSource.transmission.amsduSupported);
  assert(!statusSource.transmission.extensionPresent);
}
