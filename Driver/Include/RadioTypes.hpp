#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace alfa {

struct UsbIdentifier {
  std::uint16_t vendor;
  std::uint16_t product;

  constexpr bool operator==(const UsbIdentifier &) const = default;
};

inline constexpr UsbIdentifier kMt7921AuIdentifier{0x0E8D, 0x7961};
inline constexpr std::uint16_t kMaximumStationBlockAckWindowSize = 256;

enum class DriverState : std::uint8_t {
  stopped,
  usbOpened,
  firmwareReady,
  radioReady,
  associated,
};

enum class RadioBand : std::uint8_t {
  band2GHz,
  band5GHz,
  band6GHz,
};

struct Channel {
  std::uint16_t number;
  RadioBand band;
};

enum class ChannelWidth : std::uint8_t {
  mhz20,
  mhz40,
  mhz80,
};

struct StationChannelDefinition {
  Channel primary{1, RadioBand::band2GHz};
  std::uint16_t centerChannel{1};
  ChannelWidth width{ChannelWidth::mhz20};
};

inline constexpr StationChannelDefinition
stationChannelDefinition(Channel channel) noexcept {
  return {.primary = channel,
          .centerChannel = channel.number,
          .width = ChannelWidth::mhz20};
}

inline constexpr bool isManagedStationChannel(Channel channel) noexcept {
  if (channel.band == RadioBand::band2GHz) {
    return channel.number >= 1 && channel.number <= 14;
  }
  if (channel.band == RadioBand::band5GHz) {
    switch (channel.number) {
    case 36:
    case 40:
    case 44:
    case 48:
    case 52:
    case 56:
    case 60:
    case 64:
    case 100:
    case 104:
    case 108:
    case 112:
    case 116:
    case 120:
    case 124:
    case 128:
    case 132:
    case 136:
    case 140:
    case 144:
    case 149:
    case 153:
    case 157:
    case 161:
    case 165:
    case 169:
    case 173:
    case 177:
      return true;
    default:
      return false;
    }
  }
  return false;
}

inline constexpr bool isManagedStationChannelDefinition(
    StationChannelDefinition definition) noexcept {
  if (!isManagedStationChannel(definition.primary)) {
    return false;
  }
  const int primary = definition.primary.number;
  const int center = definition.centerChannel;
  switch (definition.width) {
  case ChannelWidth::mhz20:
    return primary == center;
  case ChannelWidth::mhz40:
    return definition.primary.band != RadioBand::band6GHz &&
           (primary - center == 2 || center - primary == 2);
  case ChannelWidth::mhz80:
    return definition.primary.band == RadioBand::band5GHz &&
           (primary - center == 6 || primary - center == 2 ||
            center - primary == 2 || center - primary == 6);
  }
  return false;
}

struct MacAddress {
  std::array<std::uint8_t, 6> bytes{};
};

struct ReceivedFrame {
  std::span<const std::byte> payload;
  Channel channel;
  std::int8_t signalDbm;
};

} // namespace alfa
