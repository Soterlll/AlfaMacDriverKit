#include "StationOperationWire.hpp"

#include <algorithm>
#include <utility>

namespace alfa {
namespace {

std::uint16_t read16(std::span<const std::byte> input,
                     std::size_t offset) noexcept {
  return std::to_integer<std::uint16_t>(input[offset]) |
         (std::to_integer<std::uint16_t>(input[offset + 1]) << 8U);
}

std::uint32_t read32(std::span<const std::byte> input,
                     std::size_t offset) noexcept {
  std::uint32_t value = 0;
  for (std::size_t index = 0; index < sizeof(value); ++index) {
    value |= std::to_integer<std::uint32_t>(input[offset + index])
             << (index * 8U);
  }
  return value;
}

void write16(std::span<std::byte> output, std::size_t offset,
             std::uint16_t value) noexcept {
  output[offset] = static_cast<std::byte>(value);
  output[offset + 1] = static_cast<std::byte>(value >> 8U);
}

void write32(std::span<std::byte> output, std::size_t offset,
             std::uint32_t value) noexcept {
  for (std::size_t index = 0; index < sizeof(value); ++index) {
    output[offset + index] = static_cast<std::byte>(value >> (index * 8U));
  }
}

void write64(std::span<std::byte> output, std::size_t offset,
             std::uint64_t value) noexcept {
  for (std::size_t index = 0; index < sizeof(value); ++index) {
    output[offset + index] = static_cast<std::byte>(value >> (index * 8U));
  }
}

MacAddress readAddress(std::span<const std::byte> input,
                       std::size_t offset) noexcept {
  MacAddress address;
  for (std::size_t index = 0; index < address.bytes.size(); ++index) {
    address.bytes[index] = std::to_integer<std::uint8_t>(input[offset + index]);
  }
  return address;
}

void writeAddress(std::span<std::byte> output, std::size_t offset,
                  const MacAddress &address) noexcept {
  for (std::size_t index = 0; index < address.bytes.size(); ++index) {
    output[offset + index] = static_cast<std::byte>(address.bytes[index]);
  }
}

bool validRate(std::uint8_t value) noexcept { return (value & 0x7fU) != 0; }

bool validRequest(const StationManagementSessionTarget &target) {
  if (!isManagedStationChannel(target.channel) ||
      target.management.ssid.empty() ||
      (target.management.capabilityInformation & 0x0010U) == 0 ||
      target.management.rsnInformation.empty()) {
    return false;
  }
  if (!std::ranges::all_of(target.management.supportedRates, validRate) ||
      !std::ranges::all_of(target.management.extendedSupportedRates,
                           validRate)) {
    return false;
  }

  StationManagementStateMachine validator;
  const auto transition =
      validator.begin(target.management, target.retryLimits);
  return transition.outcome == StationManagementOutcome::transmitFrame;
}

} // namespace

std::optional<StationManagementSessionTarget>
StationOperationWire::decodeStartRequest(std::span<const std::byte> input) {
  if (input.size() < kStationStartRequestHeaderWireSize ||
      input.size() > kMaximumStationStartRequestWireSize ||
      read32(input, 0) != kStationOperationWireVersion ||
      read32(input, 4) != input.size()) {
    return std::nullopt;
  }

  const std::uint8_t band = std::to_integer<std::uint8_t>(input[10]);
  const std::uint8_t flags = std::to_integer<std::uint8_t>(input[11]);
  if ((band != static_cast<std::uint8_t>(RadioBand::band2GHz) &&
       band != static_cast<std::uint8_t>(RadioBand::band5GHz)) ||
      (flags & ~std::uint8_t{1}) != 0 ||
      !std::ranges::all_of(input.subspan(36, 12), [](std::byte value) {
        return value == std::byte{0};
      })) {
    return std::nullopt;
  }

  const std::size_t ssidLength = std::to_integer<std::uint8_t>(input[32]);
  const std::size_t supportedRateCount =
      std::to_integer<std::uint8_t>(input[33]);
  const std::size_t extendedRateCount =
      std::to_integer<std::uint8_t>(input[34]);
  const std::size_t rsnLength = std::to_integer<std::uint8_t>(input[35]);
  if (ssidLength == 0 || ssidLength > 32 || supportedRateCount == 0 ||
      supportedRateCount > 8 ||
      input.size() != kStationStartRequestHeaderWireSize + ssidLength +
                          supportedRateCount + extendedRateCount + rsnLength) {
    return std::nullopt;
  }

  std::size_t offset = kStationStartRequestHeaderWireSize;
  StationManagementSessionTarget target{
      .channel =
          {
              read16(input, 8),
              static_cast<RadioBand>(band),
          },
      .management =
          {
              .stationAddress = readAddress(input, 12),
              .bssid = readAddress(input, 18),
              .channel =
                  {
                      read16(input, 8),
                      static_cast<RadioBand>(band),
                  },
              .capabilityInformation = read16(input, 24),
              .listenInterval = read16(input, 26),
              .activeProbeRequired = (flags & 1U) != 0,
          },
      .retryLimits =
          {
              .probeAttempts = std::to_integer<std::uint8_t>(input[28]),
              .authenticationAttempts =
                  std::to_integer<std::uint8_t>(input[29]),
              .associationAttempts = std::to_integer<std::uint8_t>(input[30]),
              .disconnectAttempts = std::to_integer<std::uint8_t>(input[31]),
          },
  };
  target.management.ssid.assign(input.begin() + offset,
                                input.begin() + offset + ssidLength);
  offset += ssidLength;
  target.management.supportedRates.reserve(supportedRateCount);
  for (std::size_t index = 0; index < supportedRateCount; ++index) {
    target.management.supportedRates.push_back(
        std::to_integer<std::uint8_t>(input[offset + index]));
  }
  offset += supportedRateCount;
  target.management.extendedSupportedRates.reserve(extendedRateCount);
  for (std::size_t index = 0; index < extendedRateCount; ++index) {
    target.management.extendedSupportedRates.push_back(
        std::to_integer<std::uint8_t>(input[offset + index]));
  }
  offset += extendedRateCount;
  target.management.rsnInformation.assign(input.begin() + offset, input.end());

  if (!validRequest(target)) {
    return std::nullopt;
  }
  return target;
}

std::array<std::byte, kStationOperationStatusWireSize>
StationOperationWire::encodeStatus(
    const StationManagementSessionStatus &status) noexcept {
  std::array<std::byte, kStationOperationStatusWireSize> output{};
  write32(output, 0, kStationOperationWireVersion);
  write32(output, 4,
          static_cast<std::uint32_t>(kStationOperationStatusWireSize));
  write32(output, 8, static_cast<std::uint32_t>(status.connectionState));
  output[12] = static_cast<std::byte>(status.phase);
  output[13] = static_cast<std::byte>(status.lastOutcome);
  output[14] = static_cast<std::byte>(status.lastFailure);
  output[15] = static_cast<std::byte>(status.lastFrameKind);
  output[16] = static_cast<std::byte>(status.currentAttempt);
  output[17] = status.active ? std::byte{1} : std::byte{0};
  output[18] = status.shuttingDown ? std::byte{1} : std::byte{0};
  write16(output, 20, status.statusCode);
  write16(output, 22, status.associationIdentifier);
  write16(output, 24, status.reasonCode);
  write16(output, 26, status.channel.number);
  output[28] = static_cast<std::byte>(status.channel.band);
  writeAddress(output, 32, status.bssid);
  writeAddress(output, 38, status.stationAddress);
  write64(output, 44, status.operationSequence);
  write32(output, 52, status.transmittedFrames);
  write32(output, 56, status.timeoutEvents);
  return output;
}

} // namespace alfa
