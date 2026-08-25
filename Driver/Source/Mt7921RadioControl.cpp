#include "Mt7921RadioControl.hpp"

#include <algorithm>

namespace alfa {
namespace {

std::uint16_t read16(std::span<const std::byte> input,
                     std::size_t offset) noexcept {
  return std::to_integer<std::uint16_t>(input[offset]) |
         (std::to_integer<std::uint16_t>(input[offset + 1]) << 8U);
}

std::uint32_t read32(std::span<const std::byte> input,
                     std::size_t offset) noexcept {
  return std::to_integer<std::uint32_t>(input[offset]) |
         (std::to_integer<std::uint32_t>(input[offset + 1]) << 8U) |
         (std::to_integer<std::uint32_t>(input[offset + 2]) << 16U) |
         (std::to_integer<std::uint32_t>(input[offset + 3]) << 24U);
}

void write16(std::span<std::byte> output, std::size_t offset,
             std::uint16_t value) noexcept {
  output[offset] = static_cast<std::byte>(value);
  output[offset + 1] = static_cast<std::byte>(value >> 8U);
}

void write32(std::span<std::byte> output, std::size_t offset,
             std::uint32_t value) noexcept {
  output[offset] = static_cast<std::byte>(value);
  output[offset + 1] = static_cast<std::byte>(value >> 8U);
  output[offset + 2] = static_cast<std::byte>(value >> 16U);
  output[offset + 3] = static_cast<std::byte>(value >> 24U);
}

std::optional<RadioBand> decodeBand(std::byte raw) noexcept {
  switch (std::to_integer<std::uint8_t>(raw)) {
  case 0:
    return RadioBand::band2GHz;
  case 1:
    return RadioBand::band5GHz;
  case 2:
    return RadioBand::band6GHz;
  default:
    return std::nullopt;
  }
}

} // namespace

std::optional<RadioInitializeRequest>
Mt7921RadioControlWire::decodeInitialize(
    std::span<const std::byte> input) {
  if (input.size() < kRadioInitializeHeaderWireSize ||
      input.size() > kMaximumRadioInitializeWireSize ||
      read32(input, 0) != kRadioControlVersion) {
    return std::nullopt;
  }
  const std::uint16_t channelCount = read16(input, 18);
  if (channelCount == 0 || channelCount > kMaximumRadioChannels ||
      input.size() != kRadioInitializeHeaderWireSize +
                          channelCount * kRadioChannelWireSize) {
    return std::nullopt;
  }
  if (input[15] != std::byte{0} || input[20] != std::byte{0} ||
      input[21] != std::byte{0} || input[22] != std::byte{0} ||
      input[23] != std::byte{0}) {
    return std::nullopt;
  }

  const auto initialBand = decodeBand(input[14]);
  if (!initialBand) {
    return std::nullopt;
  }
  RadioInitializeRequest request{};
  request.countryCode = {
      static_cast<char>(std::to_integer<std::uint8_t>(input[4])),
      static_cast<char>(std::to_integer<std::uint8_t>(input[5]))};
  request.antennas.txMask =
      std::to_integer<std::uint8_t>(input[6]);
  request.antennas.rxMask =
      std::to_integer<std::uint8_t>(input[7]);
  for (std::size_t index = 0; index < request.address.bytes.size();
       ++index) {
    request.address.bytes[index] =
        std::to_integer<std::uint8_t>(input[8 + index]);
  }
  request.initialChannel = {read16(input, 16), *initialBand};
  request.allowedChannels.reserve(channelCount);
  for (std::size_t index = 0; index < channelCount; ++index) {
    const std::size_t offset =
        kRadioInitializeHeaderWireSize + index * kRadioChannelWireSize;
    const auto band = decodeBand(input[offset]);
    const std::uint8_t flags =
        std::to_integer<std::uint8_t>(input[offset + 1]);
    if (!band || (flags & ~std::uint8_t{1}) != 0) {
      return std::nullopt;
    }
    const Channel channel{read16(input, offset + 2), *band};
    request.allowedChannels.push_back(channel);
    if ((flags & 1U) != 0) {
      request.injectionChannels.push_back(channel);
    }
  }
  return request;
}

std::optional<Channel>
Mt7921RadioControlWire::decodeChannel(
    std::span<const std::byte> input) noexcept {
  if (input.size() != kRadioSetChannelWireSize ||
      read32(input, 0) != kRadioControlVersion ||
      input[5] != std::byte{0}) {
    return std::nullopt;
  }
  const auto band = decodeBand(input[4]);
  if (!band) {
    return std::nullopt;
  }
  return Channel{read16(input, 6), *band};
}

std::array<std::byte, kRadioStatusWireSize>
Mt7921RadioControlWire::encodeStatus(Mt7921RadioState state,
                                     Channel channel) noexcept {
  std::array<std::byte, kRadioStatusWireSize> output{};
  write32(output, 0, kRadioControlVersion);
  write32(output, 4, static_cast<std::uint32_t>(state));
  write16(output, 8, channel.number);
  output[10] = static_cast<std::byte>(channel.band);
  return output;
}

bool Mt7921RadioControlWire::encodeChannelPermissions(
    std::span<const RadioChannelPermission> permissions,
    std::span<std::byte> output) noexcept {
  if (permissions.size() > kMaximumRadioChannels ||
      output.size() != kRadioChannelsWireSize) {
    return false;
  }
  std::fill(output.begin(), output.end(), std::byte{0});
  write32(output, 0, kRadioControlVersion);
  write16(output, 4,
          static_cast<std::uint16_t>(permissions.size()));
  for (std::size_t index = 0; index < permissions.size(); ++index) {
    const std::size_t offset =
        kRadioChannelsHeaderWireSize +
        index * kRadioChannelPermissionWireSize;
    output[offset] =
        static_cast<std::byte>(permissions[index].channel.band);
    output[offset + 1] =
        permissions[index].injectionAllowed ? std::byte{1}
                                            : std::byte{0};
    write16(output, offset + 2,
            permissions[index].channel.number);
  }
  return true;
}

Mt7921RadioControl::Mt7921RadioControl(
    Mt7921RadioController &controller,
    Mt7921FirmwareStagingService &firmware,
    RadioChannelObserver &channelObserver) noexcept
    : controller_(controller), firmware_(firmware),
      channelObserver_(channelObserver) {}

std::error_code Mt7921RadioControl::handle(
    std::uint64_t selector, std::span<const std::byte> input,
    std::span<std::byte> output) {
  switch (selector) {
  case kRadioInitializeSelector: {
    if (!output.empty()) {
      return std::make_error_code(std::errc::message_size);
    }
    const auto request = Mt7921RadioControlWire::decodeInitialize(input);
    if (!request) {
      return std::make_error_code(std::errc::invalid_argument);
    }
    if (const auto error = prepareController()) {
      return error;
    }
    const auto error = controller_.initialize(
        request->address, request->antennas, request->countryCode,
        request->allowedChannels, request->initialChannel,
        request->injectionChannels);
    if (!error) {
      channelObserver_.radioChannelChanged(request->initialChannel);
    }
    return error;
  }
  case kRadioEnableMonitorSelector:
    if (!input.empty() || !output.empty()) {
      return std::make_error_code(std::errc::invalid_argument);
    }
    return controller_.enableMonitor();
  case kRadioDisableMonitorSelector:
    if (!input.empty() || !output.empty()) {
      return std::make_error_code(std::errc::invalid_argument);
    }
    return controller_.disableMonitor();
  case kRadioSetChannelSelector: {
    if (!output.empty()) {
      return std::make_error_code(std::errc::message_size);
    }
    const auto channel = Mt7921RadioControlWire::decodeChannel(input);
    if (!channel) {
      return std::make_error_code(std::errc::invalid_argument);
    }
    const auto error = controller_.setChannel(*channel);
    if (!error) {
      channelObserver_.radioChannelChanged(*channel);
    }
    return error;
  }
  case kRadioStatusSelector: {
    if (!input.empty()) {
      return std::make_error_code(std::errc::invalid_argument);
    }
    if (output.size() != kRadioStatusWireSize) {
      return std::make_error_code(std::errc::message_size);
    }
    const auto status = Mt7921RadioControlWire::encodeStatus(
        controller_.state(), controller_.currentChannel());
    std::copy(status.begin(), status.end(), output.begin());
    return {};
  }
  case kRadioChannelsSelector: {
    if (!input.empty()) {
      return std::make_error_code(std::errc::invalid_argument);
    }
    if (output.size() != kRadioChannelsWireSize) {
      return std::make_error_code(std::errc::message_size);
    }
    std::vector<RadioChannelPermission> permissions;
    if (const auto error =
            controller_.channelPermissions(permissions)) {
      return error;
    }
    if (!Mt7921RadioControlWire::encodeChannelPermissions(
            permissions, output)) {
      return std::make_error_code(std::errc::message_size);
    }
    return {};
  }
  default:
    return std::make_error_code(std::errc::function_not_supported);
  }
}

std::error_code Mt7921RadioControl::prepareController() {
  const auto state = controller_.state();
  if (state != Mt7921RadioState::idle) {
    return state == Mt7921RadioState::recoveryRequired
               ? std::make_error_code(std::errc::state_not_recoverable)
               : std::error_code{};
  }
  if (firmware_.status().state != FirmwareStagingState::initialized) {
    return std::make_error_code(std::errc::operation_not_permitted);
  }
  return controller_.markFirmwareReady();
}

} // namespace alfa
