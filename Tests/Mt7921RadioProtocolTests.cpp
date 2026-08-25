#include "Mt7921RadioProtocol.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <system_error>

namespace {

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

} // namespace

int main() {
  using alfa::Channel;
  using alfa::Mt7921RadioProtocol;
  using alfa::RadioBand;

  static_assert(Mt7921RadioProtocol::kWtblSize == 20);
  static_assert(Mt7921RadioProtocol::kBroadcastWcid == 19);

  assert(Mt7921RadioProtocol::isValid20MHzChannel({1, RadioBand::band2GHz}));
  assert(Mt7921RadioProtocol::isValid20MHzChannel({14, RadioBand::band2GHz}));
  assert(!Mt7921RadioProtocol::isValid20MHzChannel({15, RadioBand::band2GHz}));
  assert(Mt7921RadioProtocol::isValid20MHzChannel({177, RadioBand::band5GHz}));
  assert(!Mt7921RadioProtocol::isValid20MHzChannel({178, RadioBand::band5GHz}));
  assert(Mt7921RadioProtocol::isValid20MHzChannel({233, RadioBand::band6GHz}));
  assert(!Mt7921RadioProtocol::isValid20MHzChannel({2, RadioBand::band6GHz}));

  assert(
      Mt7921RadioProtocol::isValidUnicastMacAddress({{0x02, 0, 0, 0, 0, 1}}));
  assert(!Mt7921RadioProtocol::isValidUnicastMacAddress({{}}));
  assert(
      !Mt7921RadioProtocol::isValidUnicastMacAddress({{0x01, 0, 0, 0, 0, 1}}));

  const auto eeprom = Mt7921RadioProtocol::eepromCalibration();
  assert(eeprom.command.kind == alfa::Mt7921RuntimeCommandKind::extended);
  assert(eeprom.command.identifier == 0x21);
  assert(eeprom.expectsResponse);
  assert(eeprom.payload.size() == 4);
  assert(eeprom.payload[1] == std::byte{1});

  const auto mac = Mt7921RadioProtocol::macEnable(true);
  assert(mac.command.identifier == 0x46);
  assert(mac.payload[0] == std::byte{1});

  const auto rts = Mt7921RadioProtocol::rtsThreshold();
  assert(rts.command.identifier == 0x3e);
  assert(read32(rts.payload, 4) == 2347);

  alfa::Mt7921RadioCommand channelCommand;
  assert(!Mt7921RadioProtocol::channelInfo(
      {6, RadioBand::band2GHz}, {0x03, 0x03},
      alfa::Mt7921ChannelOperation::initializeRxPath, channelCommand));
  assert(channelCommand.command.identifier == 0x4e);
  assert(channelCommand.payload.size() == 80);
  assert(channelCommand.payload[0] == std::byte{6});
  assert(channelCommand.payload[1] == std::byte{6});
  assert(channelCommand.payload[3] == std::byte{2});
  assert(channelCommand.payload[4] == std::byte{3});
  assert(channelCommand.payload[10] == std::byte{0});

  assert(!Mt7921RadioProtocol::channelDefinitionInfo(
      {{100, RadioBand::band5GHz}, 106, alfa::ChannelWidth::mhz80},
      {0x03, 0x03}, alfa::Mt7921ChannelOperation::switchChannel,
      channelCommand));
  assert(channelCommand.payload[0] == std::byte{100});
  assert(channelCommand.payload[1] == std::byte{106});
  assert(channelCommand.payload[2] == std::byte{2});

  assert(!Mt7921RadioProtocol::channelInfo(
      {149, RadioBand::band5GHz}, {0x03, 0x01},
      alfa::Mt7921ChannelOperation::switchChannel, channelCommand));
  assert(channelCommand.command.identifier == 0x08);
  assert(channelCommand.payload[4] == std::byte{1});
  assert(channelCommand.payload[10] == std::byte{1});
  assert(Mt7921RadioProtocol::channelInfo(
             {35, RadioBand::band5GHz}, {0x03, 0x03},
             alfa::Mt7921ChannelOperation::switchChannel, channelCommand) ==
         std::make_error_code(std::errc::invalid_argument));
  assert(Mt7921RadioProtocol::channelInfo(
             {36, RadioBand::band5GHz}, {0, 0x03},
             alfa::Mt7921ChannelOperation::switchChannel, channelCommand) ==
         std::make_error_code(std::errc::invalid_argument));

  constexpr std::array<Channel, 4> allowed{{
      {1, RadioBand::band2GHz},
      {6, RadioBand::band2GHz},
      {36, RadioBand::band5GHz},
      {5, RadioBand::band6GHz},
  }};
  alfa::Mt7921RadioCommand domain;
  assert(!Mt7921RadioProtocol::channelDomain({'D', 'E'}, allowed, domain));
  assert(domain.command.identifier == 0x0f);
  assert(!domain.expectsResponse);
  assert(domain.payload.size() == 44);
  assert(domain.payload[0] == std::byte{'D'});
  assert(domain.payload[1] == std::byte{'E'});
  assert(domain.payload[4] == std::byte{0});
  assert(domain.payload[5] == std::byte{3});
  assert(domain.payload[6] == std::byte{3});
  assert(domain.payload[8] == std::byte{2});
  assert(domain.payload[9] == std::byte{1});
  assert(domain.payload[10] == std::byte{1});
  assert(read16(domain.payload, 12) == 1);
  assert(read16(domain.payload, 20) == 6);
  assert(read16(domain.payload, 28) == 36);
  assert(read16(domain.payload, 36) == 5);
  constexpr std::array duplicate{
      Channel{1, RadioBand::band2GHz},
      Channel{1, RadioBand::band2GHz},
  };
  assert(Mt7921RadioProtocol::channelDomain({'D', 'E'}, duplicate, domain) ==
         std::make_error_code(std::errc::invalid_argument));
  assert(Mt7921RadioProtocol::channelDomain({'d', 'e'}, allowed, domain) ==
         std::make_error_code(std::errc::invalid_argument));

  const auto pm = Mt7921RadioProtocol::exitPowerManagement();
  assert(pm.command.identifier == 0x07);
  assert(pm.payload.size() == 32);
  assert(pm.payload[0] == std::byte{5});
  assert(pm.payload[1] == std::byte{2});

  const auto awake = Mt7921RadioProtocol::setPowerSaveAwake();
  assert(awake.command.identifier == 0x05);
  assert(!awake.expectsResponse);

  const auto deepSleepDisabled = Mt7921RadioProtocol::setDeepSleep(false);
  assert(deepSleepDisabled.payload.size() == 328);
  constexpr std::array expectedFullPower{'K', 'e', 'e', 'p', 'F', 'u', 'l',
                                         'l', 'P', 'w', 'r', ' ', '1'};
  for (std::size_t index = 0; index < expectedFullPower.size(); ++index) {
    assert(deepSleepDisabled.payload[8 + index] ==
           static_cast<std::byte>(expectedFullPower[index]));
  }

  constexpr alfa::MacAddress address{{0x02, 0x11, 0x22, 0x33, 0x44, 0x55}};
  const auto device = Mt7921RadioProtocol::deviceInfo(address, true);
  assert(device.command.identifier == 0x01);
  assert(device.payload.size() == 16);
  assert(read16(device.payload, 6) == 12);
  assert(device.payload[8] == std::byte{1});
  assert(device.payload[10] == std::byte{0x02});
  assert(device.payload[15] == std::byte{0x55});

  const auto bss = Mt7921RadioProtocol::bssBasicAndQos(
      RadioBand::band2GHz, true);
  assert(bss.command.identifier == 0x02);
  assert(bss.payload.size() == 44);
  assert(read16(bss.payload, 6) == 32);
  assert(bss.payload[8] == std::byte{1});
  assert(read32(bss.payload, 12) == 0x10002);
  assert(read16(bss.payload, 24) == Mt7921RadioProtocol::kBroadcastWcid);
  assert(bss.payload[29] == std::byte{0x4e});
  assert(read16(bss.payload, 32) == 0x53);
  assert(bss.payload[34] == std::byte{0});
  assert(read16(bss.payload, 38) == 8);
  assert(bss.payload[40] == std::byte{1});

  const auto bss5GHz = Mt7921RadioProtocol::bssBasicAndQos(
      RadioBand::band5GHz, true);
  assert(bss5GHz.payload[29] == std::byte{0xb1});
  assert(read16(bss5GHz.payload, 32) == 0x78);
  assert(bss5GHz.payload[34] == std::byte{0});

  const auto bss6GHz = Mt7921RadioProtocol::bssBasicAndQos(
      RadioBand::band6GHz, true);
  assert(bss6GHz.payload[29] == std::byte{0xb1});
  assert(read16(bss6GHz.payload, 32) == 0x78);
  assert(bss6GHz.payload[34] == std::byte{1});

  alfa::Mt7921RadioCommand rlm;
  assert(!Mt7921RadioProtocol::bssRadioLink({36, RadioBand::band5GHz},
                                            {0x03, 0x03}, rlm));
  assert(rlm.payload.size() == 20);
  assert(read16(rlm.payload, 4) == 2);
  assert(rlm.payload[8] == std::byte{36});
  assert(rlm.payload[9] == std::byte{36});
  assert(rlm.payload[12] == std::byte{2});
  assert(rlm.payload[13] == std::byte{3});
  assert(rlm.payload[15] == std::byte{0});
  assert(rlm.payload[16] == std::byte{0});
  assert(rlm.payload[17] == std::byte{1});

  assert(!Mt7921RadioProtocol::bssRadioLinkDefinition(
      {{36, RadioBand::band5GHz}, 38, alfa::ChannelWidth::mhz40},
      {0x03, 0x03}, rlm));
  assert(rlm.payload[11] == std::byte{1});
  assert(rlm.payload[13] == std::byte{3});
  assert(rlm.payload[15] == std::byte{4});
  assert(rlm.payload[16] == std::byte{1});

  assert(!Mt7921RadioProtocol::bssRadioLinkDefinition(
      {{40, RadioBand::band5GHz}, 38, alfa::ChannelWidth::mhz40},
      {0x03, 0x03}, rlm));
  assert(rlm.payload[16] == std::byte{3});

  assert(!Mt7921RadioProtocol::bssRadioLinkDefinition(
      {{36, RadioBand::band5GHz}, 42, alfa::ChannelWidth::mhz80},
      {0x03, 0x03}, rlm));
  assert(rlm.payload[11] == std::byte{2});
  assert(rlm.payload[13] == std::byte{3});
  assert(rlm.payload[15] == std::byte{4});
  assert(rlm.payload[16] == std::byte{1});

  const auto edca = Mt7921RadioProtocol::edca();
  assert(edca.command.identifier == 0x1d);
  assert(edca.payload.size() == 44);
  assert(read16(edca.payload, 0) == 15);
  assert(read16(edca.payload, 4) == 0);
  assert(read16(edca.payload, 6) == 3);
  assert(edca.payload[41] == std::byte{1});

  const auto sniffer = Mt7921RadioProtocol::snifferEnable(true);
  assert(sniffer.command.identifier == 0x24);
  assert(sniffer.payload.size() == 12);
  assert(read16(sniffer.payload, 6) == 8);
  assert(sniffer.payload[8] == std::byte{1});

  alfa::Mt7921RadioCommand snifferConfig;
  assert(!Mt7921RadioProtocol::snifferChannel({5, RadioBand::band6GHz},
                                              snifferConfig));
  assert(snifferConfig.payload.size() == 20);
  assert(read16(snifferConfig.payload, 4) == 1);
  assert(snifferConfig.payload[10] == std::byte{3});
  assert(snifferConfig.payload[11] == std::byte{0});
  assert(snifferConfig.payload[12] == std::byte{5});
  assert(snifferConfig.payload[13] == std::byte{0});
  assert(snifferConfig.payload[14] == std::byte{5});
  assert(snifferConfig.payload[16] == std::byte{0});

  assert(!Mt7921RadioProtocol::snifferChannelDefinition(
      {{36, RadioBand::band5GHz}, 38, alfa::ChannelWidth::mhz40},
      snifferConfig));
  assert(snifferConfig.payload[11] == std::byte{0});
  assert(snifferConfig.payload[13] == std::byte{1});

  assert(!Mt7921RadioProtocol::snifferChannelDefinition(
      {{40, RadioBand::band5GHz}, 38, alfa::ChannelWidth::mhz40},
      snifferConfig));
  assert(snifferConfig.payload[11] == std::byte{0});
  assert(snifferConfig.payload[13] == std::byte{3});

  assert(!Mt7921RadioProtocol::snifferChannelDefinition(
      {{36, RadioBand::band5GHz}, 42, alfa::ChannelWidth::mhz80},
      snifferConfig));
  assert(snifferConfig.payload[11] == std::byte{1});
  assert(snifferConfig.payload[13] == std::byte{1});

  const auto filter = Mt7921RadioProtocol::openReceiveFilter();
  assert(filter.command.identifier == 0x0a);
  assert(filter.payload.size() == 68);
  assert(filter.payload[4] == std::byte{2});
  assert(read32(filter.payload, 12) == 0x003ffffb);
  assert(filter.payload[16] == std::byte{2});

  const auto beacon = Mt7921RadioProtocol::disableBeaconFilter();
  assert(read16(beacon.payload, 4) == 6);
  assert(read16(beacon.payload, 6) == 8);
  assert(Mt7921RadioProtocol::abortBssFiltering().command.identifier == 0x17);
  return 0;
}
