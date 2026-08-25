#include "StationDataPlane.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace alfa {
namespace {

constexpr std::array<std::byte, 6> kLlcSnapPrefix{
    std::byte{0xaa}, std::byte{0xaa}, std::byte{0x03},
    std::byte{0x00}, std::byte{0x00}, std::byte{0x00},
};

std::uint16_t read16(std::span<const std::byte> bytes,
                     std::size_t offset) noexcept {
  return std::to_integer<std::uint16_t>(bytes[offset]) |
         (std::to_integer<std::uint16_t>(bytes[offset + 1]) << 8U);
}

std::uint16_t readBigEndian16(std::span<const std::byte> bytes,
                              std::size_t offset) noexcept {
  return (std::to_integer<std::uint16_t>(bytes[offset]) << 8U) |
         std::to_integer<std::uint16_t>(bytes[offset + 1]);
}

void write16(std::span<std::byte> bytes, std::size_t offset,
             std::uint16_t value) noexcept {
  bytes[offset] = static_cast<std::byte>(value);
  bytes[offset + 1] = static_cast<std::byte>(value >> 8U);
}

void copyAddress(std::span<std::byte> output, std::size_t offset,
                 const MacAddress &address) noexcept {
  std::transform(
      address.bytes.begin(), address.bytes.end(), output.begin() + offset,
      [](std::uint8_t byte) { return static_cast<std::byte>(byte); });
}

void copyAddress(std::span<std::byte> output, std::size_t offset,
                 std::span<const std::byte> address) noexcept {
  std::copy_n(address.begin(), 6, output.begin() + offset);
}

bool matches(std::span<const std::byte> frame, std::size_t offset,
             const MacAddress &address) noexcept {
  return std::equal(address.bytes.begin(), address.bytes.end(),
                    frame.begin() + offset,
                    [](std::uint8_t left, std::byte right) {
                      return left == std::to_integer<std::uint8_t>(right);
                    });
}

bool multicast(std::span<const std::byte> address) noexcept {
  return (std::to_integer<std::uint8_t>(address[0]) & 1U) != 0;
}

std::uint8_t trafficIdentifier(std::span<const std::byte> ethernet) noexcept {
  const std::uint16_t etherType = readBigEndian16(ethernet, 12);
  if (etherType == 0x0800 && ethernet.size() >= 16) {
    return static_cast<std::uint8_t>(
        (std::to_integer<std::uint8_t>(ethernet[15]) >> 5U) & 0x07U);
  }
  if (etherType == 0x86dd && ethernet.size() >= 16) {
    const std::uint8_t first = std::to_integer<std::uint8_t>(ethernet[14]);
    const std::uint8_t second = std::to_integer<std::uint8_t>(ethernet[15]);
    return static_cast<std::uint8_t>(
        (((first & 0x0fU) << 2U) | (second >> 6U)) >> 3U);
  }
  return 0;
}

StationDataPlaneResult failure(StationDataPlaneError error) {
  return {
      .error = error,
  };
}

} // namespace

StationDataPlaneResult
StationDataPlane::ethernetToWireless(std::span<const std::byte> ethernetFrame,
                                     const StationDataPlaneTarget &target,
                                     std::uint16_t sequenceNumber,
                                     bool protectedFrame, bool qosEnabled) {
  if (ethernetFrame.size() < kEthernetHeaderSize) {
    return failure(StationDataPlaneError::frameTooShort);
  }
  if (ethernetFrame.size() > kMaximumEthernetFrameSize) {
    return failure(StationDataPlaneError::frameTooLarge);
  }
  const std::uint16_t etherType = readBigEndian16(ethernetFrame, 12);
  if (etherType < 0x0600) {
    return failure(StationDataPlaneError::invalidEtherType);
  }
  if (!matches(ethernetFrame, 6, target.stationAddress)) {
    return failure(StationDataPlaneError::invalidSource);
  }

  const std::size_t headerSize = qosEnabled ? 26 : 24;
  const std::size_t payloadSize = ethernetFrame.size() - kEthernetHeaderSize;
  StationDataPlaneResult output;
  output.frame.resize(headerSize + kLlcSnapSize + payloadSize);
  output.multicast = multicast(ethernetFrame.first(6));
  output.trafficIdentifier = qosEnabled ? trafficIdentifier(ethernetFrame) : 0;

  std::uint16_t frameControl =
      static_cast<std::uint16_t>((qosEnabled ? 0x0088U : 0x0008U) | 0x0100U);
  if (protectedFrame) {
    frameControl |= 0x4000U;
  }
  write16(output.frame, 0, frameControl);
  copyAddress(output.frame, 4, target.bssid);
  copyAddress(output.frame, 10, target.stationAddress);
  copyAddress(output.frame, 16, ethernetFrame.first(6));
  write16(output.frame, 22,
          static_cast<std::uint16_t>((sequenceNumber & 0x0fffU) << 4U));
  if (qosEnabled) {
    write16(output.frame, 24, output.trafficIdentifier);
  }

  std::copy(kLlcSnapPrefix.begin(), kLlcSnapPrefix.end(),
            output.frame.begin() + headerSize);
  output.frame[headerSize + 6] = ethernetFrame[12];
  output.frame[headerSize + 7] = ethernetFrame[13];
  std::copy(ethernetFrame.begin() + kEthernetHeaderSize, ethernetFrame.end(),
            output.frame.begin() + headerSize + kLlcSnapSize);
  return output;
}

StationDataPlaneResult
StationDataPlane::wirelessToEthernet(std::span<const std::byte> wirelessFrame,
                                     const StationDataPlaneTarget &target,
                                     bool hardwareDecrypted) {
  if (wirelessFrame.size() < 24) {
    return failure(StationDataPlaneError::frameTooShort);
  }
  const std::uint16_t control = read16(wirelessFrame, 0);
  const std::uint8_t type = static_cast<std::uint8_t>((control >> 2U) & 0x03U);
  const std::uint8_t subtype =
      static_cast<std::uint8_t>((control >> 4U) & 0x0fU);
  if ((control & 0x0003U) != 0 || type != 2) {
    return failure(StationDataPlaneError::unsupportedFrame);
  }
  const bool toDistributionSystem = (control & 0x0100U) != 0;
  const bool fromDistributionSystem = (control & 0x0200U) != 0;
  if (toDistributionSystem || !fromDistributionSystem) {
    return failure(StationDataPlaneError::wrongDistributionDirection);
  }
  if ((control & 0x0400U) != 0) {
    return failure(StationDataPlaneError::fragmentedFrame);
  }
  if ((control & 0x4000U) != 0 && !hardwareDecrypted) {
    return failure(StationDataPlaneError::protectedFrameNotDecrypted);
  }
  if (!matches(wirelessFrame, 10, target.bssid)) {
    return failure(StationDataPlaneError::wrongBssid);
  }
  if (!matches(wirelessFrame, 4, target.stationAddress) &&
      !multicast(wirelessFrame.subspan(4, 6))) {
    return failure(StationDataPlaneError::invalidDestination);
  }

  const bool qos = (subtype & 0x08U) != 0;
  const bool order = (control & 0x8000U) != 0;
  const std::size_t headerSize = 24 + (qos ? 2 : 0) + (qos && order ? 4 : 0);
  if (wirelessFrame.size() < headerSize + kLlcSnapSize) {
    return failure(StationDataPlaneError::frameTooShort);
  }
  if (qos && (std::to_integer<std::uint8_t>(wirelessFrame[24]) & 0x80U) != 0) {
    return failure(StationDataPlaneError::aggregatedFrame);
  }
  if (!std::equal(kLlcSnapPrefix.begin(), kLlcSnapPrefix.end(),
                  wirelessFrame.begin() + headerSize)) {
    return failure(StationDataPlaneError::invalidLlcSnap);
  }

  const std::size_t payloadSize =
      wirelessFrame.size() - headerSize - kLlcSnapSize;
  StationDataPlaneResult output;
  output.frame.resize(kEthernetHeaderSize + payloadSize);
  output.multicast = multicast(wirelessFrame.subspan(4, 6));
  output.trafficIdentifier =
      qos ? std::to_integer<std::uint8_t>(wirelessFrame[24]) & 0x0fU : 0;
  copyAddress(output.frame, 0, wirelessFrame.subspan(4, 6));
  copyAddress(output.frame, 6, wirelessFrame.subspan(16, 6));
  output.frame[12] = wirelessFrame[headerSize + 6];
  output.frame[13] = wirelessFrame[headerSize + 7];
  std::copy(wirelessFrame.begin() + headerSize + kLlcSnapSize,
            wirelessFrame.end(), output.frame.begin() + kEthernetHeaderSize);
  return output;
}

StationDataPlaneBatchResult StationDataPlane::wirelessToEthernetFrames(
    std::span<const std::byte> wirelessFrame,
    const StationDataPlaneTarget &target, bool hardwareDecrypted,
    bool mt7921AmsduPadding) {
  auto single = wirelessToEthernet(wirelessFrame, target, hardwareDecrypted);
  if (single) {
    StationDataPlaneBatchResult output;
    output.trafficIdentifier = single.trafficIdentifier;
    output.frames.push_back(std::move(single.frame));
    return output;
  }
  if (single.error != StationDataPlaneError::aggregatedFrame) {
    return {.error = single.error};
  }

  const std::uint16_t control = read16(wirelessFrame, 0);
  const bool order = (control & 0x8000U) != 0;
  const std::size_t headerSize = 26 + (order ? 4 : 0);
  const std::size_t payloadOffset = headerSize + (mt7921AmsduPadding ? 2U : 0U);
  if (wirelessFrame.size() <
      payloadOffset + kEthernetHeaderSize + kLlcSnapSize) {
    return {.error = StationDataPlaneError::frameTooShort};
  }

  StationDataPlaneBatchResult output;
  output.trafficIdentifier =
      std::to_integer<std::uint8_t>(wirelessFrame[24]) & 0x0fU;
  std::size_t offset = payloadOffset;
  constexpr std::size_t kMaximumSubframes = 64;
  while (offset < wirelessFrame.size()) {
    if (output.frames.size() >= kMaximumSubframes ||
        wirelessFrame.size() - offset < kEthernetHeaderSize) {
      return {.error = StationDataPlaneError::frameTooShort};
    }
    const auto subframe = wirelessFrame.subspan(offset);
    if (!matches(subframe, 0, target.stationAddress) &&
        !multicast(subframe.first(6))) {
      return {.error = StationDataPlaneError::invalidDestination};
    }
    const std::size_t msduLength = readBigEndian16(subframe, 12);
    if (msduLength < kLlcSnapSize ||
        msduLength >
            kMaximumEthernetFrameSize - kEthernetHeaderSize + kLlcSnapSize ||
        msduLength > subframe.size() - kEthernetHeaderSize) {
      return {.error = StationDataPlaneError::frameTooLarge};
    }
    const auto msdu = subframe.subspan(kEthernetHeaderSize, msduLength);
    if (!std::equal(kLlcSnapPrefix.begin(), kLlcSnapPrefix.end(),
                    msdu.begin())) {
      return {.error = StationDataPlaneError::invalidLlcSnap};
    }

    std::vector<std::byte> ethernet(kEthernetHeaderSize + msduLength -
                                    kLlcSnapSize);
    std::copy_n(subframe.begin(), 12, ethernet.begin());
    ethernet[12] = msdu[6];
    ethernet[13] = msdu[7];
    std::copy(msdu.begin() + kLlcSnapSize, msdu.end(),
              ethernet.begin() + kEthernetHeaderSize);
    output.frames.push_back(std::move(ethernet));

    const std::size_t subframeSize = kEthernetHeaderSize + msduLength;
    if (subframeSize == subframe.size()) {
      break;
    }
    const std::size_t paddedSize = (subframeSize + 3U) & ~std::size_t{3U};
    if (paddedSize > subframe.size()) {
      return {.error = StationDataPlaneError::frameTooShort};
    }
    offset += paddedSize;
  }
  if (output.frames.empty()) {
    return {.error = StationDataPlaneError::frameTooShort};
  }
  return output;
}

std::uint16_t StationSequenceCounter::next() noexcept {
  const std::uint16_t output = sequenceNumber_;
  sequenceNumber_ =
      static_cast<std::uint16_t>((sequenceNumber_ + 1U) & 0x0fffU);
  return output;
}

void StationSequenceCounter::reset() noexcept { sequenceNumber_ = 0; }

} // namespace alfa
