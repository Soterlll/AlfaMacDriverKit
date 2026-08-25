#include "Mt7921TxwiEncoder.hpp"

#include <algorithm>
#include <array>
#include <optional>

namespace alfa {
namespace {

std::uint16_t readLittleEndian16(std::span<const std::byte> bytes,
                                 std::size_t offset) noexcept {
  return std::to_integer<std::uint16_t>(bytes[offset]) |
         (std::to_integer<std::uint16_t>(bytes[offset + 1]) << 8U);
}

void writeLittleEndian32(std::vector<std::byte> &bytes, std::size_t offset,
                         std::uint32_t value) {
  bytes[offset] = static_cast<std::byte>(value);
  bytes[offset + 1] = static_cast<std::byte>(value >> 8U);
  bytes[offset + 2] = static_cast<std::byte>(value >> 16U);
  bytes[offset + 3] = static_cast<std::byte>(value >> 24U);
}

std::optional<std::size_t>
macHeaderLength(std::span<const std::byte> frame,
                std::uint16_t frameControl) noexcept {
  const std::uint8_t type =
      static_cast<std::uint8_t>((frameControl >> 2U) & 0x03U);
  const std::uint8_t subtype =
      static_cast<std::uint8_t>((frameControl >> 4U) & 0x0fU);

  std::size_t length = 0;
  switch (type) {
  case 0:
    length = 24;
    break;
  case 1:
    length = subtype == 12 || subtype == 13 ? 10 : 16;
    break;
  case 2: {
    const bool toDistributionSystem = (frameControl & (1U << 8U)) != 0;
    const bool fromDistributionSystem = (frameControl & (1U << 9U)) != 0;
    const bool qos = (subtype & 0x08U) != 0;
    const bool order = (frameControl & (1U << 15U)) != 0;
    length = toDistributionSystem && fromDistributionSystem ? 30 : 24;
    if (qos) {
      length += 2;
      if (order) {
        length += 4;
      }
    }
    break;
  }
  default:
    return std::nullopt;
  }
  if (length > frame.size()) {
    return std::nullopt;
  }
  return length;
}

bool validOfdmIndex(std::uint8_t index) noexcept {
  constexpr std::array<std::uint8_t, 8> indices{11, 15, 10, 14, 9, 13, 8, 12};
  return std::ranges::find(indices, index) != indices.end();
}

std::optional<std::uint16_t>
encodeRate(const Mt7921InjectionOptions &options) noexcept {
  const auto &rate = options.rate;
  const bool shortGuard = options.guardInterval == Mt7921TxGuardInterval::ns400;
  const bool extendedGuard =
      options.guardInterval == Mt7921TxGuardInterval::ns1600 ||
      options.guardInterval == Mt7921TxGuardInterval::ns3200;

  switch (rate.mode) {
  case Mt7921TxPhyMode::cck:
    if (rate.index > 3 || rate.spatialStreams != 1 ||
        options.bandwidth != Mt7921TxBandwidth::mhz20 || shortGuard ||
        extendedGuard) {
      return std::nullopt;
    }
    return rate.index;
  case Mt7921TxPhyMode::ofdm:
    if (!validOfdmIndex(rate.index) || rate.spatialStreams != 1 || shortGuard ||
        extendedGuard) {
      return std::nullopt;
    }
    return static_cast<std::uint16_t>((1U << 6U) | rate.index);
  case Mt7921TxPhyMode::ht:
    if (rate.index > 15 || rate.spatialStreams < 1 || rate.spatialStreams > 2 ||
        options.bandwidth == Mt7921TxBandwidth::mhz80 || extendedGuard) {
      return std::nullopt;
    }
    if (rate.spatialStreams !=
        static_cast<std::uint8_t>((rate.index / 8U) + 1U)) {
      return std::nullopt;
    }
    return static_cast<std::uint16_t>(
        (2U << 6U) | ((rate.spatialStreams - 1U) << 10U) | (rate.index % 8U));
  case Mt7921TxPhyMode::vht:
    if (rate.index > 9 || rate.spatialStreams < 1 || rate.spatialStreams > 2 ||
        extendedGuard) {
      return std::nullopt;
    }
    return static_cast<std::uint16_t>(
        (3U << 6U) | ((rate.spatialStreams - 1U) << 10U) | rate.index);
  case Mt7921TxPhyMode::heSu:
  case Mt7921TxPhyMode::heExtendedSu:
  case Mt7921TxPhyMode::heTriggerBased:
  case Mt7921TxPhyMode::heMu: {
    if (rate.index > 11 || rate.spatialStreams < 1 || rate.spatialStreams > 2 ||
        shortGuard) {
      return std::nullopt;
    }
    const auto mode = static_cast<std::uint16_t>(rate.mode);
    return static_cast<std::uint16_t>(
        (mode << 6U) | ((rate.spatialStreams - 1U) << 10U) | rate.index);
  }
  }
  return std::nullopt;
}

std::uint8_t guardIntervalCode(Mt7921TxGuardInterval interval) noexcept {
  switch (interval) {
  case Mt7921TxGuardInterval::ns400:
  case Mt7921TxGuardInterval::ns1600:
    return 1;
  case Mt7921TxGuardInterval::ns3200:
    return 2;
  case Mt7921TxGuardInterval::ns800:
    return 0;
  }
  return 0;
}

struct QueueSelection {
  Mt7921TxQueue queue;
  std::uint8_t hardwareIndex;
  std::uint8_t trafficIdentifier;
};

QueueSelection selectQueue(std::span<const std::byte> frame,
                           std::uint16_t frameControl,
                           std::size_t headerLength) noexcept {
  const std::uint8_t type =
      static_cast<std::uint8_t>((frameControl >> 2U) & 0x03U);
  const std::uint8_t subtype =
      static_cast<std::uint8_t>((frameControl >> 4U) & 0x0fU);
  if (type == 0) {
    return {Mt7921TxQueue::bestEffort, 0x10, 0};
  }
  if (type == 1) {
    return {Mt7921TxQueue::voice, 0, 0};
  }
  if ((subtype & 0x08U) == 0 || headerLength < 26) {
    return {Mt7921TxQueue::bestEffort, 0, 0};
  }

  const std::size_t qosOffset =
      headerLength - (((frameControl & (1U << 15U)) != 0) ? 6U : 2U);
  const std::uint8_t tid =
      std::to_integer<std::uint8_t>(frame[qosOffset]) & 0x0fU;
  switch (tid) {
  case 1:
  case 2:
    return {Mt7921TxQueue::background, 0, tid};
  case 4:
  case 5:
    return {Mt7921TxQueue::video, 2, tid};
  case 6:
  case 7:
    return {Mt7921TxQueue::voice, 3, tid};
  default:
    return {Mt7921TxQueue::bestEffort, 1, tid};
  }
}

bool isAddBlockAckRequest(std::span<const std::byte> frame,
                          std::uint16_t frameControl,
                          std::size_t headerLength) noexcept {
  constexpr std::uint8_t kManagementType = 0;
  constexpr std::uint8_t kActionSubtype = 13;
  constexpr std::uint8_t kBlockAckCategory = 3;
  constexpr std::uint8_t kAddBlockAckRequestAction = 0;
  constexpr std::size_t kMinimumActionBodySize = 5;

  const auto type = static_cast<std::uint8_t>((frameControl >> 2U) & 0x03U);
  const auto subtype = static_cast<std::uint8_t>((frameControl >> 4U) & 0x0fU);
  return type == kManagementType && subtype == kActionSubtype &&
         frame.size() >= headerLength + kMinimumActionBodySize &&
         std::to_integer<std::uint8_t>(frame[headerLength]) ==
             kBlockAckCategory &&
         std::to_integer<std::uint8_t>(frame[headerLength + 1]) ==
             kAddBlockAckRequestAction;
}

bool isHe(Mt7921TxPhyMode mode) noexcept {
  return mode == Mt7921TxPhyMode::heSu ||
         mode == Mt7921TxPhyMode::heExtendedSu ||
         mode == Mt7921TxPhyMode::heTriggerBased ||
         mode == Mt7921TxPhyMode::heMu;
}

} // namespace

Mt7921TxEncodeResult
Mt7921TxwiEncoder::encode(std::span<const std::byte> ieee80211Frame,
                          const Mt7921InjectionOptions &options) {
  if (ieee80211Frame.size() < 2) {
    return {Mt7921TxEncodeError::frameTooShort, {}, {}};
  }
  if (ieee80211Frame.size() > kMaximumFrameSize) {
    return {Mt7921TxEncodeError::frameTooLarge, {}, {}};
  }

  const std::uint16_t frameControl = readLittleEndian16(ieee80211Frame, 0);
  if ((frameControl & 0x03U) != 0 || ((frameControl >> 2U) & 0x03U) == 3) {
    return {Mt7921TxEncodeError::unsupportedFrame, {}, {}};
  }
  const auto headerLength = macHeaderLength(ieee80211Frame, frameControl);
  if (!headerLength.has_value()) {
    return {Mt7921TxEncodeError::invalidHeaderLength, {}, {}};
  }
  if (options.retryLimit > 31) {
    return {Mt7921TxEncodeError::invalidRetryLimit, {}, {}};
  }
  if (options.packetIdentifier == 0 || options.packetIdentifier > 127 ||
      (options.requestTxStatus && options.packetIdentifier < 3)) {
    return {Mt7921TxEncodeError::invalidPacketIdentifier, {}, {}};
  }
  if (options.wirelessClientIndex > 0x03ffU) {
    return {Mt7921TxEncodeError::invalidWirelessClientIndex, {}, {}};
  }
  if (options.heLtf > 2) {
    return {Mt7921TxEncodeError::invalidHeLtf, {}, {}};
  }
  if (options.rate.mode == Mt7921TxPhyMode::cck &&
      options.channel.band != RadioBand::band2GHz) {
    return {Mt7921TxEncodeError::invalidChannelForRate, {}, {}};
  }
  if (options.rate.mode == Mt7921TxPhyMode::vht &&
      options.channel.band == RadioBand::band2GHz) {
    return {Mt7921TxEncodeError::invalidChannelForRate, {}, {}};
  }

  const auto encodedRate = encodeRate(options);
  if (!encodedRate.has_value()) {
    const bool guardMismatch =
        (isHe(options.rate.mode) &&
         options.guardInterval == Mt7921TxGuardInterval::ns400) ||
        (!isHe(options.rate.mode) &&
         (options.guardInterval == Mt7921TxGuardInterval::ns1600 ||
          options.guardInterval == Mt7921TxGuardInterval::ns3200));
    return {guardMismatch ? Mt7921TxEncodeError::invalidGuardInterval
                          : Mt7921TxEncodeError::invalidRate,
            {},
            {}};
  }

  const bool multicast =
      ieee80211Frame.size() >= 10 &&
      (std::to_integer<std::uint8_t>(ieee80211Frame[4]) & 1U) != 0;
  if (multicast && options.requestAcknowledgement) {
    return {Mt7921TxEncodeError::acknowledgementForMulticast, {}, {}};
  }

  const QueueSelection queue =
      selectQueue(ieee80211Frame, frameControl, *headerLength);
  const std::size_t unpaddedLength =
      kSdioHeaderSize + kTxwiSize + ieee80211Frame.size();
  const std::size_t paddedLength = (unpaddedLength + 3U) & ~std::size_t{3U};
  std::vector<std::byte> packet(paddedLength + kUsbTailSize);

  const auto txBytes =
      static_cast<std::uint32_t>(kTxwiSize + ieee80211Frame.size());
  writeLittleEndian32(packet, 0, txBytes);

  const std::size_t txwi = kSdioHeaderSize;
  const std::uint32_t word0 =
      txBytes | (1U << 23U) |
      (static_cast<std::uint32_t>(queue.hardwareIndex) << 25U);
  writeLittleEndian32(packet, txwi, word0);

  const std::uint32_t word1 =
      (1U << 31U) | (2U << 16U) |
      ((static_cast<std::uint32_t>(*headerLength / 2U) & 0x1fU) << 11U) |
      ((static_cast<std::uint32_t>(queue.trafficIdentifier) & 0x07U) << 20U) |
      options.wirelessClientIndex;
  writeLittleEndian32(packet, txwi + 4, word1);

  const std::uint32_t type = (frameControl >> 2U) & 0x03U;
  const std::uint32_t subtype = (frameControl >> 4U) & 0x0fU;
  std::uint32_t word2 = (type << 4U) | subtype;
  if (options.fixedRate) {
    word2 |= (1U << 13U) | (1U << 31U);
  }
  if (multicast) {
    word2 |= 1U << 10U;
  }
  if (options.protectExchange) {
    word2 |= 1U << 9U;
  }
  writeLittleEndian32(packet, txwi + 8, word2);

  std::uint32_t word3 = static_cast<std::uint32_t>(options.retryLimit) << 11U;
  if (options.fixedRate || options.disableBlockAcknowledgement) {
    word3 |= 1U << 28U;
  }
  if (!options.requestAcknowledgement) {
    word3 |= 1U;
  }
  if (options.hardwareEncryption) {
    word3 |= 1U << 1U;
  }
  if (options.preserveSequenceNumber && *headerLength >= 24) {
    const std::uint16_t sequenceControl =
        readLittleEndian16(ieee80211Frame, 22);
    word3 |= 1U << 31U;
    word3 |= static_cast<std::uint32_t>((sequenceControl >> 4U) & 0x0fffU)
             << 16U;
  }
  writeLittleEndian32(packet, txwi + 12, word3);

  std::uint32_t word5 = options.packetIdentifier;
  if (options.requestTxStatus) {
    word5 |= 1U << 10U;
  }
  if (isAddBlockAckRequest(ieee80211Frame, frameControl, *headerLength)) {
    word5 |= 1U << 14U;
  }
  writeLittleEndian32(packet, txwi + 20, word5);

  std::uint32_t word6 = 0;
  if (options.fixedRate) {
    word6 = static_cast<std::uint32_t>(*encodedRate) << 16U;
    word6 |= 1U << 2U;
    word6 |= static_cast<std::uint32_t>(options.bandwidth);
    word6 |=
        static_cast<std::uint32_t>(guardIntervalCode(options.guardInterval))
        << 14U;
    if (isHe(options.rate.mode)) {
      word6 |= static_cast<std::uint32_t>(options.heLtf) << 12U;
    }
    if (options.ldpc) {
      word6 |= 1U << 11U;
    }
    if (options.dynamicBandwidth) {
      word6 |= 1U << 3U;
    }
    if (options.stbc) {
      word6 |= 1U << 29U;
    }
  }
  writeLittleEndian32(packet, txwi + 24, word6);

  std::uint32_t word7 = 0;
  const bool qosData = type == 2U && (subtype & 0x08U) != 0;
  if (options.hardwareAmsdu && qosData && !multicast &&
      !options.requestTxStatus && !options.fixedRate) {
    word7 |= 1U << 10U;
  }
  writeLittleEndian32(packet, txwi + 28, word7);

  writeLittleEndian32(packet, txwi + 32, (type << 4U) | subtype);

  std::copy(ieee80211Frame.begin(), ieee80211Frame.end(),
            packet.begin() + kSdioHeaderSize + kTxwiSize);
  return {Mt7921TxEncodeError::none, queue.queue, std::move(packet)};
}

} // namespace alfa
