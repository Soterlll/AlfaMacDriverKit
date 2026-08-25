#include "Mt7921RadioProtocol.hpp"

#include <algorithm>
#include <array>
#include <limits>

namespace alfa {
namespace {

constexpr std::uint32_t kConnectionInfrastructureAp = (1U << 1U) | (1U << 16U);

constexpr std::uint32_t bit(unsigned index) { return 1U << index; }

constexpr std::uint32_t kMonitorDropBits =
    bit(0) | bit(1) | bit(3) | bit(4) | bit(5) | bit(6) | bit(7) | bit(8) |
    bit(9) | bit(10) | bit(11) | bit(12) | bit(13) | bit(14) | bit(15) |
    bit(16) | bit(17) | bit(18) | bit(19) | bit(20) | bit(21);

Mt7921RadioCommand command(Mt7921RuntimeCommandKind kind,
                           std::uint16_t identifier, std::size_t payloadSize,
                           bool expectsResponse) {
  return {{kind, identifier, false},
          std::vector<std::byte>(payloadSize),
          expectsResponse};
}

void write16(std::span<std::byte> output, std::size_t offset,
             std::uint16_t value) {
  output[offset] = static_cast<std::byte>(value);
  output[offset + 1] = static_cast<std::byte>(value >> 8U);
}

void write32(std::span<std::byte> output, std::size_t offset,
             std::uint32_t value) {
  output[offset] = static_cast<std::byte>(value);
  output[offset + 1] = static_cast<std::byte>(value >> 8U);
  output[offset + 2] = static_cast<std::byte>(value >> 16U);
  output[offset + 3] = static_cast<std::byte>(value >> 24U);
}

bool validCountryCode(std::array<char, 2> countryCode) {
  if (countryCode == std::array<char, 2>{'0', '0'}) {
    return true;
  }
  return std::ranges::all_of(
      countryCode, [](char value) { return value >= 'A' && value <= 'Z'; });
}

bool containsChannel(std::span<const Channel> channels, std::size_t end,
                     Channel channel) {
  return std::ranges::any_of(channels.first(end), [channel](Channel value) {
    return value.number == channel.number && value.band == channel.band;
  });
}

std::uint8_t monitorPhyMode(RadioBand band) noexcept {
  switch (band) {
  case RadioBand::band2GHz:
    return 0x4e;
  case RadioBand::band5GHz:
  case RadioBand::band6GHz:
    return 0xb1;
  }
  return 0;
}

std::uint16_t monitorBasicPhy(RadioBand band) noexcept {
  switch (band) {
  case RadioBand::band2GHz:
    return 0x53;
  case RadioBand::band5GHz:
  case RadioBand::band6GHz:
    return 0x78;
  }
  return 0;
}

} // namespace

bool Mt7921RadioProtocol::isValid20MHzChannel(Channel channel) noexcept {
  switch (channel.band) {
  case RadioBand::band2GHz:
    return channel.number >= 1 && channel.number <= 14;
  case RadioBand::band5GHz: {
    constexpr std::array<std::uint16_t, 28> channels{
        36,  40,  44,  48,  52,  56,  60,  64,  100, 104, 108, 112, 116, 120,
        124, 128, 132, 136, 140, 144, 149, 153, 157, 161, 165, 169, 173, 177};
    return std::ranges::find(channels, channel.number) != channels.end();
  }
  case RadioBand::band6GHz:
    return channel.number >= 1 && channel.number <= 233 &&
           ((channel.number - 1U) % 4U) == 0;
  }
  return false;
}

bool Mt7921RadioProtocol::isValidUnicastMacAddress(
    MacAddress address) noexcept {
  const bool allZero = std::ranges::all_of(
      address.bytes, [](std::uint8_t value) { return value == 0; });
  return !allZero && (address.bytes[0] & 0x01U) == 0;
}

Mt7921RadioCommand Mt7921RadioProtocol::eepromCalibration() {
  auto output = command(Mt7921RuntimeCommandKind::extended, 0x21, 4, true);
  output.payload[1] = std::byte{1};
  return output;
}

Mt7921RadioCommand Mt7921RadioProtocol::macEnable(bool enable) {
  auto output = command(Mt7921RuntimeCommandKind::extended, 0x46, 4, true);
  output.payload[0] = static_cast<std::byte>(enable ? 1U : 0U);
  return output;
}

Mt7921RadioCommand Mt7921RadioProtocol::rtsThreshold() {
  auto output = command(Mt7921RuntimeCommandKind::extended, 0x3e, 12, true);
  write32(output.payload, 4, 2347);
  return output;
}

std::error_code
Mt7921RadioProtocol::channelDomain(std::array<char, 2> countryCode,
                                   std::span<const Channel> allowedChannels,
                                   Mt7921RadioCommand &output) {
  output = {};
  if (!validCountryCode(countryCode) || allowedChannels.empty()) {
    return std::make_error_code(std::errc::invalid_argument);
  }

  std::array<std::uint8_t, 3> counts{};
  for (std::size_t index = 0; index < allowedChannels.size(); ++index) {
    const Channel channel = allowedChannels[index];
    if (!isValid20MHzChannel(channel) ||
        containsChannel(allowedChannels, index, channel)) {
      return std::make_error_code(std::errc::invalid_argument);
    }
    auto &count = counts[bandIndex(channel.band)];
    if (count == std::numeric_limits<std::uint8_t>::max()) {
      return std::make_error_code(std::errc::value_too_large);
    }
    ++count;
  }

  constexpr std::size_t headerSize = 12;
  constexpr std::size_t channelEntrySize = 8;
  output =
      command(Mt7921RuntimeCommandKind::ce, 0x0f,
              headerSize + allowedChannels.size() * channelEntrySize, false);
  output.payload[0] = static_cast<std::byte>(countryCode[0]);
  output.payload[1] = static_cast<std::byte>(countryCode[1]);
  // Match the MT7921 firmware bandwidth policy used by the upstream driver.
  output.payload[4] = std::byte{0};
  output.payload[5] = std::byte{3};
  output.payload[6] = std::byte{3};
  output.payload[8] = static_cast<std::byte>(counts[0]);
  output.payload[9] = static_cast<std::byte>(counts[1]);
  output.payload[10] = static_cast<std::byte>(counts[2]);

  std::size_t offset = headerSize;
  for (RadioBand band :
       {RadioBand::band2GHz, RadioBand::band5GHz, RadioBand::band6GHz}) {
    for (Channel channel : allowedChannels) {
      if (channel.band != band) {
        continue;
      }
      write16(output.payload, offset, channel.number);
      offset += channelEntrySize;
    }
  }
  return {};
}

std::error_code Mt7921RadioProtocol::channelInfo(
    Channel channel, Mt7921AntennaConfiguration antennas,
    Mt7921ChannelOperation operation, Mt7921RadioCommand &output) {
  return channelDefinitionInfo(stationChannelDefinition(channel), antennas,
                               operation, output);
}

std::error_code Mt7921RadioProtocol::channelDefinitionInfo(
    StationChannelDefinition channel, Mt7921AntennaConfiguration antennas,
    Mt7921ChannelOperation operation, Mt7921RadioCommand &output) {
  output = {};
  const std::uint8_t txStreams = streamCount(antennas.txMask);
  const std::uint8_t rxStreams = streamCount(antennas.rxMask);
  const bool validDefinition =
      channel.width == ChannelWidth::mhz20
          ? channel.centerChannel == channel.primary.number
          : isManagedStationChannelDefinition(channel);
  if (!isValid20MHzChannel(channel.primary) || !validDefinition ||
      txStreams == 0 || rxStreams == 0) {
    return std::make_error_code(std::errc::invalid_argument);
  }

  const bool initialize = operation == Mt7921ChannelOperation::initializeRxPath;
  output = command(Mt7921RuntimeCommandKind::extended, initialize ? 0x4e : 0x08,
                   80, true);
  output.payload[0] = static_cast<std::byte>(channel.primary.number);
  output.payload[1] = static_cast<std::byte>(channel.centerChannel);
  output.payload[2] = static_cast<std::byte>(channel.width);
  output.payload[3] = static_cast<std::byte>(txStreams);
  output.payload[4] =
      static_cast<std::byte>(initialize ? antennas.rxMask : rxStreams);
  output.payload[5] = std::byte{0};
  output.payload[6] = std::byte{0};
  output.payload[7] = std::byte{0};
  output.payload[10] = static_cast<std::byte>(bandIndex(channel.primary.band));
  return {};
}

Mt7921RadioCommand Mt7921RadioProtocol::exitPowerManagement() {
  auto output = command(Mt7921RuntimeCommandKind::extended, 0x07, 32, true);
  output.payload[0] = std::byte{5};
  output.payload[1] = std::byte{2};
  return output;
}

Mt7921RadioCommand Mt7921RadioProtocol::setPowerSaveAwake() {
  return command(Mt7921RuntimeCommandKind::ce, 0x05, 2, false);
}

Mt7921RadioCommand Mt7921RadioProtocol::setDeepSleep(bool enable) {
  auto output = command(Mt7921RuntimeCommandKind::ce, 0xca, 328, false);
  constexpr std::array disabledMessage{'K', 'e', 'e', 'p', 'F', 'u', 'l',
                                       'l', 'P', 'w', 'r', ' ', '1'};
  constexpr std::array enabledMessage{'K', 'e', 'e', 'p', 'F', 'u', 'l',
                                      'l', 'P', 'w', 'r', ' ', '0'};
  const auto &message = enable ? enabledMessage : disabledMessage;
  std::transform(message.begin(), message.end(), output.payload.begin() + 8,
                 [](char value) { return static_cast<std::byte>(value); });
  return output;
}

Mt7921RadioCommand Mt7921RadioProtocol::deviceInfo(MacAddress address,
                                                   bool active) {
  auto output = command(Mt7921RuntimeCommandKind::unified, 0x01, 16, true);
  write16(output.payload, 4, 0);
  write16(output.payload, 6, 12);
  output.payload[8] = static_cast<std::byte>(active ? 1U : 0U);
  std::transform(
      address.bytes.begin(), address.bytes.end(), output.payload.begin() + 10,
      [](std::uint8_t value) { return static_cast<std::byte>(value); });
  return output;
}

Mt7921RadioCommand Mt7921RadioProtocol::bssBasicAndQos(RadioBand band,
                                                       bool active) {
  const std::size_t payloadSize = active ? 44 : 36;
  auto output =
      command(Mt7921RuntimeCommandKind::unified, 0x02, payloadSize, true);
  constexpr std::size_t tlv = 4;
  write16(output.payload, tlv, 0);
  write16(output.payload, tlv + 2, 32);
  output.payload[tlv + 4] = static_cast<std::byte>(active ? 1U : 0U);
  if (!active) {
    return output;
  }

  write32(output.payload, tlv + 8, kConnectionInfrastructureAp);
  write16(output.payload, tlv + 20, kBroadcastWcid);
  write16(output.payload, tlv + 22, 100);
  output.payload[tlv + 24] = std::byte{1};
  output.payload[tlv + 25] = static_cast<std::byte>(monitorPhyMode(band));
  write16(output.payload, tlv + 26, kBroadcastWcid);
  write16(output.payload, tlv + 28, monitorBasicPhy(band));
  output.payload[tlv + 30] = static_cast<std::byte>(
      band == RadioBand::band6GHz ? 1U : 0U);

  constexpr std::size_t qos = tlv + 32;
  write16(output.payload, qos, 15);
  write16(output.payload, qos + 2, 8);
  output.payload[qos + 4] = std::byte{1};
  return output;
}

std::error_code
Mt7921RadioProtocol::bssRadioLink(Channel channel,
                                  Mt7921AntennaConfiguration antennas,
                                  Mt7921RadioCommand &output) {
  return bssRadioLinkDefinition(stationChannelDefinition(channel), antennas,
                                output);
}

std::error_code
Mt7921RadioProtocol::bssRadioLinkDefinition(StationChannelDefinition channel,
                                            Mt7921AntennaConfiguration antennas,
                                            Mt7921RadioCommand &output) {
  output = {};
  const std::uint8_t txStreams = streamCount(antennas.txMask);
  const std::uint8_t rxStreams = streamCount(antennas.rxMask);
  const bool validDefinition =
      channel.width == ChannelWidth::mhz20
          ? channel.centerChannel == channel.primary.number
          : isManagedStationChannelDefinition(channel);
  if (!isValid20MHzChannel(channel.primary) || !validDefinition ||
      txStreams == 0 || rxStreams == 0) {
    return std::make_error_code(std::errc::invalid_argument);
  }

  output = command(Mt7921RuntimeCommandKind::unified, 0x02, 20, true);
  constexpr std::size_t tlv = 4;
  write16(output.payload, tlv, 2);
  write16(output.payload, tlv + 2, 16);
  output.payload[tlv + 4] = static_cast<std::byte>(channel.primary.number);
  output.payload[tlv + 5] = static_cast<std::byte>(channel.centerChannel);
  output.payload[tlv + 7] = static_cast<std::byte>(channel.width);
  output.payload[tlv + 8] = static_cast<std::byte>(txStreams);
  output.payload[tlv + 9] = static_cast<std::byte>(antennas.rxMask);
  output.payload[tlv + 10] = std::byte{1};
  output.payload[tlv + 11] = static_cast<std::byte>(
      channel.width == ChannelWidth::mhz20 ? 0U : 4U);
  if (channel.primary.number < channel.centerChannel) {
    output.payload[tlv + 12] = std::byte{1};
  } else if (channel.primary.number > channel.centerChannel) {
    output.payload[tlv + 12] = std::byte{3};
  }
  output.payload[tlv + 13] =
      static_cast<std::byte>(bandIndex(channel.primary.band));
  return {};
}

Mt7921RadioCommand Mt7921RadioProtocol::bssHeCapabilities() {
  auto output = command(Mt7921RuntimeCommandKind::unified, 0x02, 12, true);
  write16(output.payload, 4, 20);
  write16(output.payload, 6, 8);
  write16(output.payload, 8, 4);
  return output;
}

Mt7921RadioCommand Mt7921RadioProtocol::bssBasicRates() {
  auto output = command(Mt7921RuntimeCommandKind::unified, 0x02, 12, true);
  write16(output.payload, 4, 11);
  write16(output.payload, 6, 8);
  write16(output.payload, 8, 0x015f);
  return output;
}

Mt7921RadioCommand Mt7921RadioProtocol::edca() {
  auto output = command(Mt7921RuntimeCommandKind::ce, 0x1d, 44, false);
  constexpr std::array<std::array<std::uint16_t, 4>, 4> parameters{{
      {15, 1023, 0, 3},
      {15, 1023, 0, 7},
      {7, 15, 94, 2},
      {3, 7, 47, 2},
  }};
  for (std::size_t index = 0; index < parameters.size(); ++index) {
    const std::size_t offset = index * 10;
    write16(output.payload, offset, parameters[index][0]);
    write16(output.payload, offset + 2, parameters[index][1]);
    write16(output.payload, offset + 4, parameters[index][2]);
    write16(output.payload, offset + 6, parameters[index][3]);
  }
  output.payload[41] = std::byte{1};
  return output;
}

Mt7921RadioCommand Mt7921RadioProtocol::snifferEnable(bool enable) {
  auto output = command(Mt7921RuntimeCommandKind::unified, 0x24, 12, true);
  write16(output.payload, 4, 0);
  write16(output.payload, 6, 8);
  output.payload[8] = static_cast<std::byte>(enable ? 1U : 0U);
  return output;
}

std::error_code
Mt7921RadioProtocol::snifferChannel(Channel channel,
                                    Mt7921RadioCommand &output) {
  return snifferChannelDefinition(stationChannelDefinition(channel), output);
}

std::error_code
Mt7921RadioProtocol::snifferChannelDefinition(StationChannelDefinition channel,
                                              Mt7921RadioCommand &output) {
  output = {};
  const bool validDefinition =
      channel.width == ChannelWidth::mhz20
          ? channel.centerChannel == channel.primary.number
          : isManagedStationChannelDefinition(channel);
  if (!isValid20MHzChannel(channel.primary) || !validDefinition) {
    return std::make_error_code(std::errc::invalid_argument);
  }
  output = command(Mt7921RuntimeCommandKind::unified, 0x24, 20, true);
  write16(output.payload, 4, 1);
  write16(output.payload, 6, 16);
  output.payload[10] =
      static_cast<std::byte>(bandIndex(channel.primary.band) + 1U);
  output.payload[11] = static_cast<std::byte>(
      channel.width == ChannelWidth::mhz80 ? 1U : 0U);
  output.payload[12] = static_cast<std::byte>(channel.primary.number);
  if (channel.primary.number < channel.centerChannel) {
    output.payload[13] = std::byte{1};
  } else if (channel.primary.number > channel.centerChannel) {
    output.payload[13] = std::byte{3};
  }
  output.payload[14] = static_cast<std::byte>(channel.centerChannel);
  output.payload[16] = std::byte{0};
  return {};
}

Mt7921RadioCommand Mt7921RadioProtocol::openReceiveFilter() {
  auto output = command(Mt7921RuntimeCommandKind::ce, 0x0a, 68, false);
  output.payload[4] = std::byte{2};
  write32(output.payload, 12, kMonitorDropBits);
  output.payload[16] = std::byte{2};
  return output;
}

Mt7921RadioCommand Mt7921RadioProtocol::stationReceiveFilter() {
  auto output = command(Mt7921RuntimeCommandKind::ce, 0x0a, 68, false);
  output.payload[4] = std::byte{1};
  write32(output.payload, 8, bit(31));
  return output;
}

Mt7921RadioCommand Mt7921RadioProtocol::disableBeaconFilter() {
  auto output = command(Mt7921RuntimeCommandKind::unified, 0x02, 12, true);
  write16(output.payload, 4, 6);
  write16(output.payload, 6, 8);
  return output;
}

Mt7921RadioCommand Mt7921RadioProtocol::abortBssFiltering() {
  return command(Mt7921RuntimeCommandKind::ce, 0x17, 4, false);
}

std::uint8_t Mt7921RadioProtocol::bandIndex(RadioBand band) noexcept {
  switch (band) {
  case RadioBand::band2GHz:
    return 0;
  case RadioBand::band5GHz:
    return 1;
  case RadioBand::band6GHz:
    return 2;
  }
  return 0xff;
}

std::uint8_t
Mt7921RadioProtocol::streamCount(std::uint8_t antennaMask) noexcept {
  std::uint8_t count = 0;
  while (antennaMask != 0) {
    count += antennaMask & 1U;
    antennaMask >>= 1U;
  }
  return count;
}

} // namespace alfa
