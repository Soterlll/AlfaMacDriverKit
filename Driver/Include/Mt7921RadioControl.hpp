#pragma once

#include "Mt7921FirmwareStagingService.hpp"
#include "Mt7921RadioController.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <system_error>
#include <vector>

namespace alfa {

inline constexpr std::uint64_t kRadioInitializeSelector = 16;
inline constexpr std::uint64_t kRadioEnableMonitorSelector = 17;
inline constexpr std::uint64_t kRadioDisableMonitorSelector = 18;
inline constexpr std::uint64_t kRadioSetChannelSelector = 19;
inline constexpr std::uint64_t kRadioStatusSelector = 20;
inline constexpr std::uint64_t kRadioChannelsSelector = 26;
inline constexpr std::uint32_t kRadioControlVersion = 1;
inline constexpr std::size_t kRadioInitializeHeaderWireSize = 24;
inline constexpr std::size_t kRadioChannelWireSize = 4;
inline constexpr std::size_t kRadioSetChannelWireSize = 8;
inline constexpr std::size_t kRadioStatusWireSize = 16;
inline constexpr std::size_t kMaximumRadioChannels = 128;
inline constexpr std::size_t kRadioChannelsHeaderWireSize = 8;
inline constexpr std::size_t kRadioChannelPermissionWireSize = 4;
inline constexpr std::size_t kRadioChannelsWireSize =
    kRadioChannelsHeaderWireSize +
    kMaximumRadioChannels * kRadioChannelPermissionWireSize;
inline constexpr std::size_t kMaximumRadioInitializeWireSize =
    kRadioInitializeHeaderWireSize +
    kMaximumRadioChannels * kRadioChannelWireSize;

struct RadioInitializeRequest {
  MacAddress address;
  Mt7921AntennaConfiguration antennas;
  std::array<char, 2> countryCode;
  Channel initialChannel;
  std::vector<Channel> allowedChannels;
  std::vector<Channel> injectionChannels;
};

class RadioChannelObserver {
public:
  virtual ~RadioChannelObserver() = default;
  virtual void radioChannelChanged(Channel channel) noexcept = 0;
};

class Mt7921RadioControlWire {
public:
  static std::optional<RadioInitializeRequest>
  decodeInitialize(std::span<const std::byte> input);
  static std::optional<Channel>
  decodeChannel(std::span<const std::byte> input) noexcept;
  static std::array<std::byte, kRadioStatusWireSize>
  encodeStatus(Mt7921RadioState state, Channel channel) noexcept;
  static bool encodeChannelPermissions(
      std::span<const RadioChannelPermission> permissions,
      std::span<std::byte> output) noexcept;
};

class Mt7921RadioControl final {
public:
  Mt7921RadioControl(Mt7921RadioController &controller,
                     Mt7921FirmwareStagingService &firmware,
                     RadioChannelObserver &channelObserver) noexcept;

  std::error_code handle(std::uint64_t selector,
                         std::span<const std::byte> input,
                         std::span<std::byte> output);

private:
  std::error_code prepareController();

  Mt7921RadioController &controller_;
  Mt7921FirmwareStagingService &firmware_;
  RadioChannelObserver &channelObserver_;
};

} // namespace alfa
