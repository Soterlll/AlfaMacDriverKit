#include "Mt7921StationFirmwareProtocol.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <system_error>
#include <vector>

namespace {

constexpr alfa::MacAddress kStation{{0x02, 0x11, 0x22, 0x33, 0x44, 0x55}};
constexpr alfa::MacAddress kBssid{{0x10, 0x20, 0x30, 0x40, 0x50, 0x60}};

alfa::StationFirmwareTarget target() {
  return {
      .channel = {6, alfa::RadioBand::band2GHz},
      .stationAddress = kStation,
      .bssid = kBssid,
      .beaconInterval = 100,
      .dtimPeriod = 2,
      .qosEnabled = true,
      .basicRateMask = 0x015f,
      .supportedRateMask = 0x0fff,
      .rcpi = 100,
  };
}

alfa::StationFirmwareTarget target5GHz() {
  auto output = target();
  output.channel = {36, alfa::RadioBand::band5GHz};
  output.basicRateMask = 0x0150;
  output.supportedRateMask = 0x0ff0;
  return output;
}

alfa::StationFirmwareTarget highThroughputTarget5GHz() {
  auto output = target5GHz();
  output.channel = {100, alfa::RadioBand::band5GHz};
  output.channelDefinition = {
      {100, alfa::RadioBand::band5GHz}, 106, alfa::ChannelWidth::mhz80};
  output.htSupported = true;
  output.htCapabilities = 0x19ef;
  output.htAmpduParameters = 0x13;
  output.htMcsReceiveMask[0] = 0xff;
  output.htMcsReceiveMask[1] = 0xff;
  output.vhtSupported = true;
  output.vhtCapabilities = 0x338b7992;
  output.vhtReceiveMcsMap = 0xffaa;
  output.vhtTransmitMcsMap = 0xffaa;
  return output;
}

alfa::StationFirmwareTarget heTarget5GHz() {
  auto output = highThroughputTarget5GHz();
  output.heSupported = true;
  output.heMacCapabilities = {0x01, 0x08, 0x08, 0x1a, 0x44, 0x00};
  output.hePhyCapabilities = {0x44, 0x70, 0xce, 0x12, 0x0d, 0xc0,
                              0xb3, 0x06, 0x42, 0xbf, 0x00};
  output.heReceiveMcsMap80 = 0xfffa;
  output.heTransmitMcsMap80 = 0xfffa;
  output.heRtsThreshold = 341;
  output.heDefaultPeDuration = 4;
  output.heBssColor = 17;
  output.heBssColorEnabled = true;
  return output;
}

alfa::StationFirmwareTarget heTarget2GHz() {
  auto output = target();
  output.htSupported = true;
  output.htCapabilities = 0x09f3;
  output.htAmpduParameters = 0x13;
  output.htMcsReceiveMask[0] = 0xff;
  output.htMcsReceiveMask[1] = 0xff;
  output.heSupported = true;
  output.heMacCapabilities = {0x01, 0x08, 0x08, 0x1a, 0x44, 0x00};
  output.hePhyCapabilities = {0x44, 0x70, 0xce, 0x12, 0x0d, 0xc0,
                              0xb3, 0x06, 0x42, 0xbf, 0x00};
  output.heReceiveMcsMap80 = 0xfffa;
  output.heTransmitMcsMap80 = 0xfffa;
  output.heRtsThreshold = 341;
  output.heDefaultPeDuration = 4;
  output.heBssColor = 17;
  output.heBssColorEnabled = true;
  return output;
}

std::uint16_t read16(const std::vector<std::byte> &bytes, std::size_t offset) {
  return std::to_integer<std::uint16_t>(bytes[offset]) |
         (std::to_integer<std::uint16_t>(bytes[offset + 1]) << 8U);
}

std::uint32_t read32(const std::vector<std::byte> &bytes, std::size_t offset) {
  return std::to_integer<std::uint32_t>(bytes[offset]) |
         (std::to_integer<std::uint32_t>(bytes[offset + 1]) << 8U) |
         (std::to_integer<std::uint32_t>(bytes[offset + 2]) << 16U) |
         (std::to_integer<std::uint32_t>(bytes[offset + 3]) << 24U);
}

struct RecordedCommand {
  alfa::Mt7921RuntimeCommand command;
  std::vector<std::byte> payload;
  bool responseRequested{};
};

class FakeMcu final : public alfa::RuntimeMcuCommandTransport {
public:
  std::error_code executeRuntime(alfa::Mt7921RuntimeCommand command,
                                 std::span<const std::byte> payload,
                                 alfa::OwnedMcuResponse *response) override {
    commands.push_back(
        {command, {payload.begin(), payload.end()}, response != nullptr});
    if (commands.size() == failAt) {
      return failure;
    }
    return {};
  }

  std::vector<RecordedCommand> commands;
  std::size_t failAt{};
  std::error_code failure{std::make_error_code(std::errc::io_error)};
};

class FakeBssRlmObserver final : public alfa::StationBssRlmDiagnosticsObserver {
public:
  void observedStationBssRlm(const alfa::StationBssRlmDiagnosticsSnapshot
                                 &snapshot) noexcept override {
    snapshots.push_back(snapshot);
  }

  std::vector<alfa::StationBssRlmDiagnosticsSnapshot> snapshots;
};

} // namespace

int main() {
  {
    alfa::Mt7921RadioCommand command;
    assert(!alfa::Mt7921StationFirmwareProtocol::bssUpdate(
        target(), {}, alfa::Mt7921StationBssState::associated, command));
    assert(command.command.kind == alfa::Mt7921RuntimeCommandKind::unified);
    assert(command.command.identifier == 0x02);
    assert(command.expectsResponse);
    assert(command.payload.size() == 44);
    assert(read16(command.payload, 4) == 0);
    assert(read16(command.payload, 6) == 32);
    assert(command.payload[8] == std::byte{1});
    assert(read32(command.payload, 12) == 0x00010001);
    assert(command.payload[16] == std::byte{0});
    assert(read16(command.payload, 24) == 19);
    assert(read16(command.payload, 26) == 100);
    assert(command.payload[28] == std::byte{2});
    assert(command.payload[29] == std::byte{0x06});
    assert(read16(command.payload, 30) == 19);
    assert(read16(command.payload, 32) == 0x0003);
    assert(read16(command.payload, 36) == 15);
    assert(read16(command.payload, 38) == 8);
    assert(command.payload[40] == std::byte{1});

    assert(!alfa::Mt7921StationFirmwareProtocol::bssUpdate(
        target(), {}, alfa::Mt7921StationBssState::preAssociation, command));
    assert(command.payload.size() == 36);
    assert(command.payload[8] == std::byte{1});
    assert(command.payload[16] == std::byte{1});
    assert(std::all_of(command.payload.begin() + 18,
                       command.payload.begin() + 24,
                       [](std::byte value) { return value == std::byte{0}; }));
    assert(read16(command.payload, 24) == 19);
    assert(read16(command.payload, 26) == 0);
    assert(command.payload[28] == std::byte{0});
    assert(command.payload[29] == std::byte{0});
    assert(read16(command.payload, 30) == 19);
    assert(read16(command.payload, 32) == 0);

    assert(!alfa::Mt7921StationFirmwareProtocol::bssUpdate(
        target(), {}, alfa::Mt7921StationBssState::removed, command));
    assert(command.payload.size() == 36);
    assert(command.payload[8] == std::byte{0});
    assert(command.payload[16] == std::byte{1});
    assert(std::all_of(command.payload.begin() + 18,
                       command.payload.begin() + 24,
                       [](std::byte value) { return value == std::byte{0}; }));
  }

  {
    alfa::Mt7921RadioCommand command;
    assert(!alfa::Mt7921StationFirmwareProtocol::channelContextUpdate(
        target(), {}, command));
    assert(command.command.kind == alfa::Mt7921RuntimeCommandKind::unified);
    assert(command.command.identifier == 0x02);
    assert(command.expectsResponse);
    assert(command.payload.size() == 20);
    assert(command.payload[0] == std::byte{0});
    assert(read16(command.payload, 4) == 2);
    assert(read16(command.payload, 6) == 16);
    assert(command.payload[8] == std::byte{6});
    assert(command.payload[9] == std::byte{6});
    assert(command.payload[10] == std::byte{0});
    assert(command.payload[11] == std::byte{0});
    assert(command.payload[12] == std::byte{2});
    assert(command.payload[13] == std::byte{3});
    assert(command.payload[14] == std::byte{1});
    assert(command.payload[15] == std::byte{0});
    assert(command.payload[16] == std::byte{0});
    assert(command.payload[17] == std::byte{0});

    assert(!alfa::Mt7921StationFirmwareProtocol::channelContextUpdate(
        highThroughputTarget5GHz(), {}, command));
    assert(command.payload[8] == std::byte{100});
    assert(command.payload[9] == std::byte{106});
    assert(command.payload[11] == std::byte{2});
    assert(command.payload[15] == std::byte{4});
    assert(command.payload[16] == std::byte{1});
    assert(command.payload[17] == std::byte{1});
  }

  {
    alfa::Mt7921RadioCommand command;
    assert(!alfa::Mt7921StationFirmwareProtocol::bssUpdate(
        target5GHz(), {}, alfa::Mt7921StationBssState::associated, command));
    assert(command.payload[29] == std::byte{0x01});
    assert(read16(command.payload, 32) == 0x0008);

    assert(!alfa::Mt7921StationFirmwareProtocol::peerUpdate(
        target5GHz(), {}, alfa::Mt7921StationPeerState::connected, 42, false,
        command));
    assert(read16(command.payload, 32) == 0x0015);
    assert(command.payload[34] == std::byte{0x08});
    assert(read16(command.payload, 44) == 0x3fc0);
  }

  {
    alfa::Mt7921RadioCommand command;
    const auto highThroughput = highThroughputTarget5GHz();
    assert(!alfa::Mt7921StationFirmwareProtocol::bssUpdate(
        highThroughput, {}, alfa::Mt7921StationBssState::associated, command));
    assert(command.payload[29] == std::byte{0x31});
    assert(read16(command.payload, 32) == 0x0038);

    assert(!alfa::Mt7921StationFirmwareProtocol::peerUpdate(
        highThroughput, {}, alfa::Mt7921StationPeerState::connected, 42, false,
        command));
    assert(command.payload.size() == 184);
    assert(read16(command.payload, 2) == 8);
    assert(read16(command.payload, 28) == 9);
    assert(read16(command.payload, 32) == 0x19ef);
    assert(read16(command.payload, 36) == 10);
    assert(read32(command.payload, 40) == 0x338b7992);
    assert(read16(command.payload, 44) == 0xffaa);
    assert(read16(command.payload, 52) == 15);
    assert(read16(command.payload, 54) == 8);
    assert(command.payload[56] == std::byte{8});
    assert(command.payload[57] == std::byte{1});
    assert(command.payload[58] == std::byte{1});
    assert(read16(command.payload, 60) == 0x15);
    assert(command.payload[66] == std::byte{0x38});
    assert(command.payload[67] == std::byte{0x13});
    assert(read16(command.payload, 72) == 1);
    assert(command.payload[78] == std::byte{0xff});
    assert(command.payload[79] == std::byte{0xff});
    assert(command.payload[97] == std::byte{0x12});
    assert(read16(command.payload, 100) == 13);
    assert(read16(command.payload, 106) == 6);
    assert(read16(command.payload, 152) == 2);
    assert(command.payload[156] == std::byte{1});
    assert(command.payload[158] == std::byte{3});
    assert(command.payload[159] == std::byte{4});
    assert(read16(command.payload, 164) == 3);
    assert(command.payload[170] == std::byte{1});

    const auto he = heTarget5GHz();
    assert(!alfa::Mt7921StationFirmwareProtocol::bssUpdate(
        he, {}, alfa::Mt7921StationBssState::associated, command));
    assert(command.payload[29] == std::byte{0xb1});
    assert(read16(command.payload, 32) == 0x0078);

    assert(!alfa::Mt7921StationFirmwareProtocol::peerUpdate(
        he, {}, alfa::Mt7921StationPeerState::connected, 42, false, command));
    assert(command.payload.size() == 240);
    assert(read16(command.payload, 2) == 10);
    assert(read16(command.payload, 52) == 15);
    assert(read16(command.payload, 54) == 8);
    assert(command.payload[56] == std::byte{8});
    assert(command.payload[57] == std::byte{1});
    assert(command.payload[58] == std::byte{1});
    assert(read16(command.payload, 60) == 14);
    assert(read16(command.payload, 62) == 28);
    assert(read32(command.payload, 64) == 0x001e67df);
    assert(command.payload[68] == std::byte{2});
    assert(command.payload[69] == std::byte{3});
    assert(command.payload[70] == std::byte{0x22});
    assert(command.payload[71] == std::byte{1});
    assert(command.payload[72] == std::byte{2});
    assert(command.payload[74] == std::byte{2});
    assert(command.payload[76] == std::byte{1});
    assert(command.payload[78] == std::byte{2});
    assert(read16(command.payload, 80) == 0xfffa);
    assert(read16(command.payload, 88) == 25);
    assert(read16(command.payload, 90) == 28);
    assert(command.payload[92] == std::byte{0x01});
    assert(command.payload[95] == std::byte{0x1a});
    assert(command.payload[98] == std::byte{0x44});
    assert(command.payload[104] == std::byte{0xb3});
    assert(command.payload[109] == std::byte{2});
    assert(read16(command.payload, 110) == 0xfffa);
    assert(read16(command.payload, 116) == 0x15);
    assert(command.payload[122] == std::byte{0x78});
    assert(read16(command.payload, 156) == 13);
    assert(read16(command.payload, 158) == 84);

    const auto he2GHz = heTarget2GHz();
    assert(!alfa::Mt7921StationFirmwareProtocol::bssUpdate(
        he2GHz, {}, alfa::Mt7921StationBssState::associated, command));
    assert(command.payload[29] == std::byte{0x4e});
    assert(read16(command.payload, 32) == 0x0053);
    assert(!alfa::Mt7921StationFirmwareProtocol::heBssUpdate(he, {}, true,
                                                             command));
    assert(command.payload.size() == 28);
    assert(read16(command.payload, 4) == 5);
    assert(read16(command.payload, 6) == 16);
    assert(read16(command.payload, 8) == 341);
    assert(command.payload[10] == std::byte{4});
    assert(read16(command.payload, 12) == 0xfffa);
    assert(read16(command.payload, 20) == 4);
    assert(read16(command.payload, 22) == 8);
    assert(command.payload[24] == std::byte{1});
    assert(command.payload[25] == std::byte{17});
    assert(!alfa::Mt7921StationFirmwareProtocol::heBssUpdate(he, {}, false,
                                                             command));
    assert(command.payload[24] == std::byte{0});
    assert(command.payload[25] == std::byte{0});
    assert(!alfa::Mt7921StationFirmwareProtocol::peerUpdate(
        he2GHz, {}, alfa::Mt7921StationPeerState::connected, 42, false,
        command));
    assert(command.payload.size() == 212);
    assert(read16(command.payload, 36) == 15);
    assert(command.payload[40] == std::byte{8});
    assert(command.payload[41] == std::byte{0});
    assert(command.payload[42] == std::byte{1});

    std::array<alfa::Mt7921RadioCommand, 2> blockAck;
    assert(!alfa::Mt7921StationFirmwareProtocol::blockAckUpdate(
        he, {},
        {.direction = alfa::StationBlockAckDirection::receive,
         .trafficIdentifier = 3,
         .startingSequenceNumber = 42,
         .windowSize = 256,
         .amsdu = true,
         .enabled = true},
        blockAck));
    assert(blockAck[0].payload.size() == 52);
    assert(read16(blockAck[0].payload, 8) == 13);
    assert(blockAck[0].payload[13] == std::byte{2});
    assert(read16(blockAck[0].payload, 20) == 8);
    assert(blockAck[0].payload[24] == std::byte{3});
    assert(blockAck[0].payload[25] == std::byte{2});
    assert(blockAck[0].payload[31] == std::byte{0});
    assert(read16(blockAck[0].payload, 32) == 256);
    assert(blockAck[1].payload.size() == 20);
    assert(read16(blockAck[1].payload, 8) == 6);
    assert(blockAck[1].payload[12] == std::byte{3});
    assert(blockAck[1].payload[13] == std::byte{2});
    assert(blockAck[1].payload[14] == std::byte{1});
    assert(blockAck[1].payload[15] == std::byte{8});
    assert(read16(blockAck[1].payload, 16) == 42);
    assert(read16(blockAck[1].payload, 18) == 256);
    assert(alfa::Mt7921StationFirmwareProtocol::blockAckUpdate(
               he, {},
               {.direction = alfa::StationBlockAckDirection::receive,
                .trafficIdentifier = 3,
                .startingSequenceNumber = 42,
                .windowSize = 257,
                .enabled = true},
               blockAck) == std::errc::invalid_argument);
  }

  {
    alfa::Mt7921RadioCommand command;
    assert(!alfa::Mt7921StationFirmwareProtocol::peerUpdate(
        target(), {}, alfa::Mt7921StationPeerState::connected, 42, false,
        command));
    assert(command.command.identifier == 0x03);
    assert(command.payload.size() == 128);
    assert(command.payload[0] == std::byte{0});
    assert(command.payload[1] == std::byte{1});
    assert(read16(command.payload, 2) == 5);
    assert(command.payload[4] == std::byte{1});
    assert(command.payload[5] == std::byte{0});
    assert(command.payload[6] == std::byte{0});

    assert(read16(command.payload, 8) == 0);
    assert(read16(command.payload, 10) == 20);
    assert(read32(command.payload, 12) == 0x00010002);
    assert(command.payload[16] == std::byte{2});
    assert(command.payload[17] == std::byte{1});
    assert(read16(command.payload, 18) == 42);
    assert(read16(command.payload, 26) == 1);

    assert(read16(command.payload, 28) == 0x15);
    assert(read16(command.payload, 30) == 12);
    assert(read16(command.payload, 32) == 0x015f);
    assert(command.payload[34] == std::byte{0x03});
    assert(command.payload[37] == std::byte{100});

    assert(read16(command.payload, 40) == 1);
    assert(read16(command.payload, 42) == 16);
    assert(read16(command.payload, 44) == 0x3fcf);
    assert(read16(command.payload, 56) == 7);
    assert(read16(command.payload, 58) == 12);
    assert(command.payload[64] == std::byte{2});

    assert(read16(command.payload, 68) == 13);
    assert(read16(command.payload, 70) == 60);
    assert(command.payload[72] == std::byte{1});
    assert(command.payload[73] == std::byte{1});
    assert(read16(command.payload, 74) == 4);
    assert(read16(command.payload, 80) == 0);
    assert(read16(command.payload, 82) == 20);
    assert(read16(command.payload, 96) == 42);
    assert(read16(command.payload, 100) == 1);
    assert(command.payload[105] == std::byte{1});
    assert(command.payload[106] == std::byte{1});
    assert(command.payload[107] == std::byte{1});
    assert(read16(command.payload, 112) == 6);
    assert(command.payload[116] == std::byte{1});
    assert(command.payload[118] == std::byte{1});
    assert(read16(command.payload, 120) == 13);
    assert(read16(command.payload, 122) == 8);

    assert(!alfa::Mt7921StationFirmwareProtocol::peerUpdate(
        target(), {}, alfa::Mt7921StationPeerState::portSecure, 42, false,
        command));
    assert(command.payload[16] == std::byte{2});

    assert(!alfa::Mt7921StationFirmwareProtocol::peerUpdate(
        target(), {}, alfa::Mt7921StationPeerState::removed, 42, false,
        command));
    assert(command.payload.size() == 40);
    assert(read16(command.payload, 2) == 2);
    assert(command.payload[16] == std::byte{0});
    assert(read16(command.payload, 28) == 13);
    assert(read16(command.payload, 30) == 12);
    assert(command.payload[33] == std::byte{1});
    assert(read16(command.payload, 34) == 0);
  }

  {
    auto invalid = target();
    invalid.basicRateMask = 0x1000;
    alfa::Mt7921RadioCommand command;
    assert(alfa::Mt7921StationFirmwareProtocol::bssUpdate(
               invalid, {}, alfa::Mt7921StationBssState::associated, command) ==
           std::errc::invalid_argument);
    invalid = target5GHz();
    invalid.supportedRateMask |= 0x0001;
    assert(alfa::Mt7921StationFirmwareProtocol::bssUpdate(
               invalid, {}, alfa::Mt7921StationBssState::associated, command) ==
           std::errc::invalid_argument);
    auto resources = alfa::Mt7921StationResourceLayout{};
    resources.peerWcid = resources.broadcastWcid;
    assert(
        !alfa::Mt7921StationFirmwareProtocol::validResourceLayout(resources));
    resources = {};
    resources.broadcastWcid = 543;
    assert(
        !alfa::Mt7921StationFirmwareProtocol::validResourceLayout(resources));
    resources = {};
    resources.peerWcid =
        alfa::Mt7921StationResourceLayout::kGlobalManagementWcid;
    assert(
        !alfa::Mt7921StationFirmwareProtocol::validResourceLayout(resources));
    assert(alfa::Mt7921StationFirmwareProtocol::peerUpdate(
               target(), {}, alfa::Mt7921StationPeerState::portSecure, 0, false,
               command) == std::errc::invalid_argument);
    invalid = highThroughputTarget5GHz();
    invalid.heSupported = true;
    assert(alfa::Mt7921StationFirmwareProtocol::peerUpdate(
               invalid, {}, alfa::Mt7921StationPeerState::connected, 42, false,
               command) == std::errc::invalid_argument);
  }

  {
    const std::array<std::byte, 16> key{
        std::byte{0x00}, std::byte{0x01}, std::byte{0x02}, std::byte{0x03},
        std::byte{0x04}, std::byte{0x05}, std::byte{0x06}, std::byte{0x07},
        std::byte{0x08}, std::byte{0x09}, std::byte{0x0a}, std::byte{0x0b},
        std::byte{0x0c}, std::byte{0x0d}, std::byte{0x0e}, std::byte{0x0f},
    };
    alfa::Mt7921RadioCommand command;
    assert(!alfa::Mt7921StationFirmwareProtocol::keyUpdate(
        {}, alfa::StationTemporalKeyKind::group, true, 2, key, command));
    assert(command.command.kind == alfa::Mt7921RuntimeCommandKind::unified);
    assert(command.command.identifier == 0x03);
    assert(command.expectsResponse);
    assert(command.payload.size() == 88);
    assert(command.payload[1] == std::byte{0x13});
    assert(command.payload[6] == std::byte{0});
    assert(read16(command.payload, 2) == 1);
    assert(read16(command.payload, 8) == 17);
    assert(read16(command.payload, 10) == 44);
    assert(command.payload[12] == std::byte{0});
    assert(command.payload[13] == std::byte{1});
    assert(command.payload[16] == std::byte{5});
    assert(command.payload[17] == std::byte{36});
    assert(command.payload[18] == std::byte{2});
    assert(command.payload[19] == std::byte{16});
    assert(std::equal(key.begin(), key.end(), command.payload.begin() + 20));

    assert(!alfa::Mt7921StationFirmwareProtocol::keyUpdate(
        {}, alfa::StationTemporalKeyKind::pairwise, true, 0, key, command));
    assert(command.payload[1] == std::byte{1});
    assert(command.payload[6] == std::byte{0});

    assert(!alfa::Mt7921StationFirmwareProtocol::keyUpdate(
        {}, alfa::StationTemporalKeyKind::pairwise, false, 0, {}, command));
    assert(command.payload.size() == 88);
    assert(read16(command.payload, 10) == 8);
    assert(command.payload[12] == std::byte{1});
    assert(command.payload[13] == std::byte{0});
    assert(alfa::Mt7921StationFirmwareProtocol::keyUpdate(
               {}, alfa::StationTemporalKeyKind::group, true, 4, key,
               command) == std::errc::invalid_argument);
  }

  {
    FakeMcu mcu;
    alfa::Mt7921StationFirmwareBackend backend{mcu};
    assert(!backend.prepareBss(target()));
    assert(!backend.preparePeers(target()));
    assert(!backend.activateAssociation(target(), 42));
    const std::array<std::byte, 16> key{};
    assert(!backend.installKey(target(), 42,
                               alfa::StationTemporalKeyKind::pairwise, 0, key));
    assert(!backend.installKey(target(), 42,
                               alfa::StationTemporalKeyKind::group, 1, key));
    assert(!backend.setPortSecured(target(), 42, true));
    assert(!backend.replaceGroupKey(target(), 42, 2, key));
    assert(!backend.setPortSecured(target(), 42, false));
    assert(!backend.removeKeys(target(), 42));
    assert(!backend.deactivateAssociation(target()));
    assert(!backend.removePeers(target()));
    assert(!backend.removeBss(target()));
    assert(mcu.commands.size() == 14);
    for (const auto &entry : mcu.commands) {
      assert(entry.responseRequested);
    }
    assert(mcu.commands[0].command.identifier == 0x02);
    assert(mcu.commands[0].payload[8] == std::byte{1});
    assert(mcu.commands[0].payload[16] == std::byte{1});
    assert(read16(mcu.commands[1].payload, 4) == 2);
    assert(mcu.commands[2].command.identifier == 0x03);
    assert(mcu.commands[2].payload[16] == std::byte{2});
    assert(mcu.commands[3].payload[16] == std::byte{0});
    assert(mcu.commands[4].payload[16] == std::byte{2});
    assert(read16(mcu.commands[5].payload, 8) == 17);
    assert(mcu.commands[5].payload[18] == std::byte{0});
    assert(mcu.commands[5].payload[1] == std::byte{1});
    assert(read16(mcu.commands[6].payload, 8) == 17);
    assert(mcu.commands[6].payload[18] == std::byte{1});
    assert(mcu.commands[6].payload[1] == std::byte{0x13});
    assert(mcu.commands[6].payload[6] == std::byte{0});
    assert(read16(mcu.commands[7].payload, 8) == 17);
    assert(mcu.commands[7].payload[18] == std::byte{2});
    assert(mcu.commands[7].payload[1] == std::byte{0x13});
    assert(mcu.commands[8].payload[16] == std::byte{2});
    assert(read16(mcu.commands[9].payload, 8) == 17);
    assert(mcu.commands[9].payload[12] == std::byte{1});
    assert(mcu.commands[9].payload[1] == std::byte{1});
    assert(read16(mcu.commands[10].payload, 8) == 17);
    assert(mcu.commands[10].payload[12] == std::byte{1});
    assert(mcu.commands[10].payload[1] == std::byte{0x13});
    assert(mcu.commands[10].payload[6] == std::byte{0});
    assert(mcu.commands[11].payload[16] == std::byte{0});
    assert(mcu.commands[12].payload[8] == std::byte{1});
    assert(mcu.commands[12].payload[16] == std::byte{1});
    assert(mcu.commands[13].payload[8] == std::byte{0});
    assert(mcu.commands[13].payload[16] == std::byte{1});
  }

  {
    FakeMcu mcu;
    alfa::Mt7921StationFirmwareBackend backend{mcu};
    const auto he = heTarget5GHz();
    assert(!backend.prepareBss(he));
    assert(!backend.preparePeers(he));
    assert(!backend.activateAssociation(he, 42));
    assert(mcu.commands.size() == 6);
    assert(read16(mcu.commands[4].payload, 4) == 5);
    assert(mcu.commands[4].payload[24] == std::byte{1});
    assert(!backend.deactivateAssociation(he));
    assert(mcu.commands.size() == 9);
    assert(read16(mcu.commands[8].payload, 4) == 5);
    assert(mcu.commands[8].payload[24] == std::byte{0});
    assert(!backend.removeBss(he));
  }

  {
    FakeMcu mcu;
    mcu.failAt = 5;
    alfa::Mt7921StationFirmwareBackend backend{mcu};
    const auto he = heTarget5GHz();
    assert(!backend.prepareBss(he));
    assert(!backend.preparePeers(he));
    assert(backend.activateAssociation(he, 42) == mcu.failure);
    assert(mcu.commands.size() == 6);
    assert(read16(mcu.commands[4].payload, 4) == 5);
    assert(mcu.commands[5].payload[8] == std::byte{1});
    assert(mcu.commands[5].payload[16] == std::byte{1});
  }

  {
    FakeMcu mcu;
    FakeBssRlmObserver observer;
    alfa::Mt7921StationFirmwareBackend backend{mcu, {}, &observer};
    const auto target = highThroughputTarget5GHz();
    assert(!backend.prepareBss(target));
    assert(mcu.commands.size() == 2);
    assert(observer.snapshots.size() == 1);
    const auto &snapshot = observer.snapshots[0];
    const auto &payload = mcu.commands[1].payload;
    assert(snapshot.valid);
    assert(snapshot.firmwareAccepted);
    assert(snapshot.firmwareError == 0);
    assert(snapshot.sequence == 1);
    assert(snapshot.channelDefinition.primary.number == 100);
    assert(snapshot.channelDefinition.centerChannel == 106);
    assert(snapshot.channelDefinition.width == alfa::ChannelWidth::mhz80);
    assert(snapshot.encodedPrimaryChannel ==
           std::to_integer<std::uint8_t>(payload[8]));
    assert(snapshot.encodedCenterChannel ==
           std::to_integer<std::uint8_t>(payload[9]));
    assert(snapshot.encodedBandwidth ==
           std::to_integer<std::uint8_t>(payload[11]));
    assert(snapshot.encodedHtOperation ==
           std::to_integer<std::uint8_t>(payload[15]));
    assert(snapshot.encodedSecondaryOffset ==
           std::to_integer<std::uint8_t>(payload[16]));
    assert(snapshot.encodedBand == std::to_integer<std::uint8_t>(payload[17]));
    assert(snapshot.encodedBandwidth == 2);
  }

  {
    FakeMcu mcu;
    mcu.failAt = 2;
    FakeBssRlmObserver observer;
    alfa::Mt7921StationFirmwareBackend backend{mcu, {}, &observer};
    assert(backend.prepareBss(highThroughputTarget5GHz()) == mcu.failure);
    assert(mcu.commands.size() == 3);
    assert(observer.snapshots.size() == 1);
    const auto &snapshot = observer.snapshots[0];
    assert(snapshot.valid);
    assert(!snapshot.firmwareAccepted);
    assert(snapshot.firmwareError == mcu.failure.value());
    assert(snapshot.encodedBandwidth == 2);
  }

  {
    FakeMcu mcu;
    mcu.failAt = 1;
    alfa::Mt7921StationFirmwareBackend backend{mcu};
    assert(backend.prepareBss(target()) == mcu.failure);
    assert(mcu.commands.size() == 1);
    assert(mcu.commands[0].payload[8] == std::byte{1});
  }

  {
    FakeMcu mcu;
    mcu.failAt = 5;
    alfa::Mt7921StationFirmwareBackend backend{mcu};
    assert(!backend.prepareBss(target()));
    assert(!backend.preparePeers(target()));
    assert(backend.activateAssociation(target(), 42) == mcu.failure);
    assert(mcu.commands.size() == 6);
    assert(mcu.commands[5].command.identifier == 0x02);
    assert(mcu.commands[5].payload[8] == std::byte{1});
    assert(mcu.commands[5].payload[16] == std::byte{1});
  }
}
