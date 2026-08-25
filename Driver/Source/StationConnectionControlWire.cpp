#include "StationConnectionControl.hpp"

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
  std::uint32_t value = 0;
  for (std::size_t index = 0; index < sizeof(value); ++index) {
    value |= std::to_integer<std::uint32_t>(input[offset + index])
             << (index * 8U);
  }
  return value;
}

void write32(std::span<std::byte> output, std::size_t offset,
             std::uint32_t value) noexcept {
  for (std::size_t index = 0; index < sizeof(value); ++index) {
    output[offset + index] = static_cast<std::byte>(value >> (index * 8U));
  }
}

void write16(std::span<std::byte> output, std::size_t offset,
             std::uint16_t value) noexcept {
  output[offset] = static_cast<std::byte>(value);
  output[offset + 1] = static_cast<std::byte>(value >> 8U);
}

void write64(std::span<std::byte> output, std::size_t offset,
             std::uint64_t value) noexcept {
  for (std::size_t index = 0; index < sizeof(value); ++index) {
    output[offset + index] = static_cast<std::byte>(value >> (index * 8U));
  }
}

MacAddress readAddress(std::span<const std::byte> input,
                       std::size_t offset) noexcept {
  MacAddress output;
  for (std::size_t index = 0; index < output.bytes.size(); ++index) {
    output.bytes[index] = std::to_integer<std::uint8_t>(input[offset + index]);
  }
  return output;
}

bool allZero(std::span<const std::byte> bytes) noexcept {
  return std::ranges::all_of(
      bytes, [](std::byte value) { return value == std::byte{0}; });
}

bool validUnicast(const MacAddress &address) noexcept {
  return !std::ranges::all_of(address.bytes, [](std::uint8_t value) {
    return value == 0;
  }) && (address.bytes[0] & 1U) == 0;
}

} // namespace

void StationKeyMaterial::clear() noexcept {
  volatile std::byte *pairwise = pairwiseTemporalKey.data();
  for (std::size_t index = 0; index < pairwiseTemporalKey.size(); ++index) {
    pairwise[index] = std::byte{0};
  }
  volatile std::byte *group = groupTemporalKey.data();
  for (std::size_t index = 0; index < groupTemporalKey.size(); ++index) {
    group[index] = std::byte{0};
  }
  volatile std::byte *sequence = groupReceiveSequenceCounter.data();
  for (std::size_t index = 0; index < groupReceiveSequenceCounter.size();
       ++index) {
    sequence[index] = std::byte{0};
  }
  groupKeyIndex = 0;
}

void StationGroupKeyMaterial::clear() noexcept {
  volatile std::byte *key = temporalKey.data();
  for (std::size_t index = 0; index < temporalKey.size(); ++index) {
    key[index] = std::byte{0};
  }
  volatile std::byte *sequence = receiveSequenceCounter.data();
  for (std::size_t index = 0; index < receiveSequenceCounter.size(); ++index) {
    sequence[index] = std::byte{0};
  }
  keyIndex = 0;
}

bool StationConnectionControlWire::decodeConnectRequest(
    std::span<const std::byte> input,
    StationNetworkSelection &output) noexcept {
  output = {};
  if (input.size() < kStationConnectRequestHeaderWireSize ||
      input.size() > kMaximumStationConnectRequestWireSize ||
      read32(input, 0) != kStationConnectionControlVersion ||
      read32(input, 4) != input.size()) {
    return false;
  }

  const std::uint8_t band = std::to_integer<std::uint8_t>(input[10]);
  const std::uint8_t flags = std::to_integer<std::uint8_t>(input[11]);
  const std::size_t ssidLength = std::to_integer<std::uint8_t>(input[18]);
  if ((band != static_cast<std::uint8_t>(RadioBand::band2GHz) &&
       band != static_cast<std::uint8_t>(RadioBand::band5GHz)) ||
      (flags & ~std::uint8_t{1}) != 0 || ssidLength == 0 ||
      ssidLength > output.ssid.size() ||
      input.size() != kStationConnectRequestHeaderWireSize + ssidLength ||
      !allZero(input.subspan(19, 5))) {
    return false;
  }

  output.channel = {read16(input, 8), static_cast<RadioBand>(band)};
  output.bssid = readAddress(input, 12);
  output.ssidLength = static_cast<std::uint8_t>(ssidLength);
  output.activeProbeRequired = (flags & 1U) != 0;
  std::copy(input.begin() + kStationConnectRequestHeaderWireSize, input.end(),
            output.ssid.begin());
  return isManagedStationChannel(output.channel) && validUnicast(output.bssid);
}

bool StationConnectionControlWire::decodeEapolTransmitRequest(
    std::span<const std::byte> input,
    std::span<const std::byte> &ethernetFrame) noexcept {
  ethernetFrame = {};
  if (input.size() < 8 + StationDataPlane::kEthernetHeaderSize ||
      input.size() > 8 + kMaximumStationEapolFrameSize ||
      read32(input, 0) != kStationConnectionControlVersion ||
      read32(input, 4) != input.size() - 8) {
    return false;
  }
  ethernetFrame = input.subspan(8);
  return true;
}

bool StationConnectionControlWire::decodeKeyRequest(
    std::span<const std::byte> input, StationKeyMaterial &output) noexcept {
  output.clear();
  if ((input.size() != kLegacyStationKeyRequestWireSize &&
       input.size() != kStationKeyRequestWireSize) ||
      read32(input, 0) != kStationConnectionControlVersion ||
      read32(input, 4) != input.size() ||
      std::to_integer<std::uint8_t>(input[8]) > 3 ||
      !allZero(input.subspan(9, 7)) ||
      (input.size() == kStationKeyRequestWireSize &&
       !allZero(input.subspan(54, 2)))) {
    return false;
  }
  output.groupKeyIndex = std::to_integer<std::uint8_t>(input[8]);
  std::copy_n(input.begin() + 16, output.pairwiseTemporalKey.size(),
              output.pairwiseTemporalKey.begin());
  std::copy_n(input.begin() + 32, output.groupTemporalKey.size(),
              output.groupTemporalKey.begin());
  if (input.size() == kStationKeyRequestWireSize) {
    std::copy_n(input.begin() + 48, output.groupReceiveSequenceCounter.size(),
                output.groupReceiveSequenceCounter.begin());
  }
  return !allZero(output.pairwiseTemporalKey) &&
         !allZero(output.groupTemporalKey);
}

bool StationConnectionControlWire::decodeGroupKeyRequest(
    std::span<const std::byte> input,
    StationGroupKeyMaterial &output) noexcept {
  output.clear();
  if ((input.size() != kLegacyStationGroupKeyRequestWireSize &&
       input.size() != kStationGroupKeyRequestWireSize) ||
      read32(input, 0) != kStationConnectionControlVersion ||
      read32(input, 4) != input.size() ||
      std::to_integer<std::uint8_t>(input[8]) > 3 ||
      !allZero(input.subspan(9, 7)) ||
      (input.size() == kStationGroupKeyRequestWireSize &&
       !allZero(input.subspan(38, 2)))) {
    return false;
  }
  output.keyIndex = std::to_integer<std::uint8_t>(input[8]);
  std::copy_n(input.begin() + 16, output.temporalKey.size(),
              output.temporalKey.begin());
  if (input.size() == kStationGroupKeyRequestWireSize) {
    std::copy_n(input.begin() + 32, output.receiveSequenceCounter.size(),
                output.receiveSequenceCounter.begin());
  }
  return !allZero(output.temporalKey);
}

std::vector<std::byte> StationConnectionControlWire::encodeEapolFrame(
    std::span<const std::byte> ethernetFrame, std::uint64_t sequence) {
  std::vector<std::byte> output(kStationEapolHeaderWireSize +
                                ethernetFrame.size());
  write32(output, 0, kStationConnectionControlVersion);
  write32(output, 4, static_cast<std::uint32_t>(ethernetFrame.size()));
  write64(output, 8, sequence);
  std::copy(ethernetFrame.begin(), ethernetFrame.end(),
            output.begin() + kStationEapolHeaderWireSize);
  return output;
}

bool StationConnectionControlWire::encodeSecurityProfile(
    std::span<const std::byte> supplicantRsnInformation,
    std::span<const std::byte> authenticatorRsnInformation,
    std::vector<std::byte> &output) {
  output.clear();
  if (supplicantRsnInformation.empty() ||
      supplicantRsnInformation.size() >
          kStationSecurityProfileRsnSlotWireSize ||
      authenticatorRsnInformation.empty() ||
      authenticatorRsnInformation.size() >
          kStationSecurityProfileRsnSlotWireSize) {
    return false;
  }

  output.resize(kStationSecurityProfileWireSize, std::byte{0});
  write32(output, 0, kStationSecurityProfileWireVersion);
  write32(output, 4, kStationSecurityProfileWireSize);
  write16(output, 8,
          static_cast<std::uint16_t>(supplicantRsnInformation.size()));
  output[10] = std::byte{2};
  output[11] = std::byte{4};
  output[12] = std::byte{4};
  write16(output, 14,
          static_cast<std::uint16_t>(authenticatorRsnInformation.size()));
  std::copy(supplicantRsnInformation.begin(), supplicantRsnInformation.end(),
            output.begin() + kStationSecurityProfileHeaderWireSize);
  std::copy(authenticatorRsnInformation.begin(),
            authenticatorRsnInformation.end(),
            output.begin() + kStationSecurityProfileHeaderWireSize +
                kStationSecurityProfileRsnSlotWireSize);
  return true;
}

} // namespace alfa
