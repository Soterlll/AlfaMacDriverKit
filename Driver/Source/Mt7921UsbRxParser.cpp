#include "Mt7921UsbRxParser.hpp"

#include <algorithm>
#include <limits>

namespace alfa {
namespace {

constexpr std::uint32_t bit(unsigned index) { return 1U << index; }

constexpr std::uint32_t kPacketLengthMask = 0x0000ffffU;
constexpr std::uint32_t kPacketFlagMask = 0x000f0000U;
constexpr std::uint32_t kPacketTypeMask = 0xf8000000U;
constexpr std::uint32_t kGroup1Present = bit(11);
constexpr std::uint32_t kGroup2Present = bit(12);
constexpr std::uint32_t kGroup3Present = bit(13);
constexpr std::uint32_t kGroup4Present = bit(14);
constexpr std::uint32_t kGroup5Present = bit(15);
constexpr std::uint32_t kFcsError = bit(27);
constexpr std::uint32_t kCipherModeMask = 0x001f0000U;
constexpr std::uint32_t kCipherModeMismatch = bit(23);
constexpr std::uint32_t kCipherLengthMismatch = bit(24);
constexpr std::uint32_t kIntegrityCheckError = bit(25);
constexpr std::uint32_t kTkipMicError = bit(26);
constexpr std::uint32_t kSecurityComplete = bit(31);
constexpr std::uint32_t kHeaderTranslated = bit(13);
constexpr std::uint32_t kAmsduError = bit(23);
constexpr std::uint32_t kMaximumLengthError = bit(24);
constexpr std::uint32_t kNonAmpdu = bit(30);

std::uint32_t readLittleEndian32(std::span<const std::byte> bytes,
                                 std::size_t offset) noexcept {
  return std::to_integer<std::uint32_t>(bytes[offset]) |
         (std::to_integer<std::uint32_t>(bytes[offset + 1]) << 8U) |
         (std::to_integer<std::uint32_t>(bytes[offset + 2]) << 16U) |
         (std::to_integer<std::uint32_t>(bytes[offset + 3]) << 24U);
}

std::uint16_t readLittleEndian16(std::span<const std::byte> bytes,
                                 std::size_t offset) noexcept {
  return std::to_integer<std::uint16_t>(bytes[offset]) |
         (std::to_integer<std::uint16_t>(bytes[offset + 1]) << 8U);
}

void increment(std::uint64_t &value) noexcept {
  if (value != std::numeric_limits<std::uint64_t>::max()) {
    ++value;
  }
}

void add(std::uint64_t &value, std::uint64_t amount) noexcept {
  if (amount > std::numeric_limits<std::uint64_t>::max() - value) {
    value = std::numeric_limits<std::uint64_t>::max();
  } else {
    value += amount;
  }
}

bool isDataFrame(const Mt7921RxFrameView &frame) noexcept {
  if (frame.bytes.size() < 24) {
    return false;
  }
  const std::uint16_t frameControl = readLittleEndian16(frame.bytes, 0);
  return ((frameControl >> 2U) & 0x03U) == 2;
}

std::size_t ampduBucket(std::uint64_t mpdus) noexcept {
  if (mpdus <= 2) {
    return static_cast<std::size_t>(mpdus - 1U);
  }
  if (mpdus <= 4) {
    return 2;
  }
  if (mpdus <= 8) {
    return 3;
  }
  if (mpdus <= 16) {
    return 4;
  }
  if (mpdus <= 32) {
    return 5;
  }
  if (mpdus <= 64) {
    return 6;
  }
  return 7;
}

bool advance(std::size_t &offset, std::size_t amount,
             std::size_t limit) noexcept {
  if (amount > limit || offset > limit - amount) {
    return false;
  }
  offset += amount;
  return true;
}

Mt7921RxParseResult malformed() noexcept {
  return Mt7921RxParseResult{Mt7921RxParseDisposition::malformed, {}};
}

Mt7921RxParseResult needMoreData() noexcept {
  return Mt7921RxParseResult{Mt7921RxParseDisposition::needMoreData, {}};
}

Mt7921RxPacketKind packetKind(std::uint8_t packetType) noexcept {
  switch (packetType) {
  case 0:
    return Mt7921RxPacketKind::txStatus;
  case 1:
    return Mt7921RxPacketKind::txRxVector;
  case 2:
  case 3:
    return Mt7921RxPacketKind::frame;
  case 4:
    return Mt7921RxPacketKind::timingMeasurement;
  case 5:
    return Mt7921RxPacketKind::bufferRelease;
  case 6:
    return Mt7921RxPacketKind::txFree;
  case 7:
    return Mt7921RxPacketKind::mcuEvent;
  case 8:
    return Mt7921RxPacketKind::frame;
  case 0x0c:
    return Mt7921RxPacketKind::firmwareMonitor;
  default:
    return Mt7921RxPacketKind::unknown;
  }
}

std::optional<Mt7921TxStatus>
parseTxStatusWords(std::span<const std::byte> packet,
                   std::size_t base) noexcept {
  constexpr std::size_t kRequiredWords = 6;
  if (base > packet.size() ||
      packet.size() - base < kRequiredWords * sizeof(std::uint32_t)) {
    return std::nullopt;
  }

  const std::uint32_t word0 = readLittleEndian32(packet, base);
  const std::uint32_t word2 = readLittleEndian32(packet, base + 8);
  const std::uint32_t word3 = readLittleEndian32(packet, base + 12);
  const std::uint32_t word4 = readLittleEndian32(packet, base + 16);
  const std::uint32_t word5 = readLittleEndian32(packet, base + 20);
  const std::uint8_t format = static_cast<std::uint8_t>((word0 >> 23U) & 0x03U);

  Mt7921TxStatus status;
  status.packetIdentifier = static_cast<std::uint16_t>((word3 >> 24U) & 0xffU);
  if (format > 1) {
    status.transmissionCount = static_cast<std::uint8_t>(
        std::min<std::uint32_t>((word5 >> 23U) & 0x01ffU,
                                std::numeric_limits<std::uint8_t>::max()));
  }
  status.state = static_cast<std::uint8_t>((word0 >> 16U) & 0x07U);
  status.queue = static_cast<std::uint8_t>((word0 >> 26U) & 0x07U);
  status.wirelessClientIndex =
      static_cast<std::uint16_t>((word2 >> 16U) & 0x03ffU);
  status.finalRate = static_cast<std::uint16_t>(word0 & 0x3fffU);
  status.timestampMicroseconds = word4;
  status.airtimeMicroseconds = static_cast<std::uint16_t>(word2 & 0xffffU);
  status.finalBandwidth = static_cast<std::uint8_t>((word0 >> 29U) & 0x03U);
  status.acknowledged = status.state == 0;
  status.ampdu = (word0 & (1U << 25U)) != 0;
  status.blockAckError = (word0 & (1U << 22U)) != 0;
  return status;
}

std::optional<Mt7921TxStatus>
parseHostTxStatus(std::span<const std::byte> packet) noexcept {
  constexpr std::size_t kHostPrefixSize = 8;
  constexpr std::size_t kStatusRecordSize = 32;
  if (packet.size() < kHostPrefixSize + kStatusRecordSize) {
    return std::nullopt;
  }
  return parseTxStatusWords(packet, kHostPrefixSize);
}

std::optional<Mt7921TxStatus>
parseMcuTxDone(std::span<const std::byte> packet) noexcept {
  constexpr std::uint8_t kTxDoneEventId = 0x0f;
  constexpr std::size_t kEventIdOffset = 28;
  constexpr std::size_t kTxStatusOffset = 64;
  if (packet.size() <= kEventIdOffset ||
      std::to_integer<std::uint8_t>(packet[kEventIdOffset]) != kTxDoneEventId) {
    return std::nullopt;
  }
  auto status = parseTxStatusWords(packet, kTxStatusOffset);
  if (status && packet.size() > 41) {
    status->transmissionCount = std::to_integer<std::uint8_t>(packet[41]);
  }
  return status;
}

Channel decodeChannel(std::uint8_t encoded, Channel fallback) noexcept {
  if (encoded > 180) {
    return Channel{static_cast<std::uint16_t>(
                       (static_cast<std::uint16_t>(encoded) - 181U) * 4U + 1U),
                   RadioBand::band6GHz};
  }
  if (encoded > 14) {
    return Channel{encoded, RadioBand::band5GHz};
  }
  if (encoded != 0) {
    return Channel{encoded, RadioBand::band2GHz};
  }
  return fallback;
}

RxPhyMode decodePhyMode(std::uint8_t mode) noexcept {
  switch (mode) {
  case 0:
    return RxPhyMode::cck;
  case 1:
    return RxPhyMode::ofdm;
  case 2:
  case 3:
    return RxPhyMode::ht;
  case 4:
    return RxPhyMode::vht;
  case 8:
  case 9:
    return RxPhyMode::heSu;
  case 10:
    return RxPhyMode::heMu;
  case 11:
    return RxPhyMode::heTriggerBased;
  default:
    return RxPhyMode::unknown;
  }
}

RxBandwidth decodeBandwidth(std::uint8_t bandwidth) noexcept {
  switch (bandwidth) {
  case 1:
    return RxBandwidth::mhz40;
  case 2:
    return RxBandwidth::mhz80;
  case 3:
    return RxBandwidth::mhz160;
  default:
    return RxBandwidth::mhz20;
  }
}

RxGuardInterval decodeGuardInterval(std::uint8_t phyMode,
                                    std::uint8_t interval) noexcept {
  if (phyMode >= 8 && phyMode <= 11) {
    switch (interval) {
    case 1:
      return RxGuardInterval::ns1600;
    case 2:
      return RxGuardInterval::ns3200;
    default:
      return RxGuardInterval::ns800;
    }
  }
  return interval == 0 ? RxGuardInterval::ns800 : RxGuardInterval::ns400;
}

void decodeRcpi(std::uint32_t value, std::uint8_t activeSignalPathMask,
                Mt7921RxFrameView &frame) noexcept {
  frame.enabledSignalPaths = 0;
  frame.signalPathDbm.fill(0);
  frame.signalDbm = std::numeric_limits<std::int8_t>::min();

  for (std::size_t index = 0; index < frame.signalPathDbm.size(); ++index) {
    const auto pathMask = static_cast<std::uint8_t>(1U << index);
    if ((activeSignalPathMask & pathMask) == 0) {
      continue;
    }
    const std::uint8_t rcpi =
        static_cast<std::uint8_t>((value >> (index * 8U)) & 0xffU);
    if (rcpi == 0 || rcpi == std::numeric_limits<std::uint8_t>::max()) {
      continue;
    }
    const auto signal =
        static_cast<std::int8_t>(static_cast<std::int16_t>(rcpi) / 2 - 110);
    frame.signalPathDbm[index] = signal;
    frame.enabledSignalPaths |= pathMask;
    frame.signalDbm = std::max(frame.signalDbm, signal);
  }
}

bool parseFrame(std::span<const std::byte> packet, Channel fallbackChannel,
                std::uint8_t activeSignalPathMask,
                Mt7921RxPacketView &result) noexcept {
  const std::uint32_t word1 = readLittleEndian32(packet, 4);
  const std::uint32_t word2 = readLittleEndian32(packet, 8);
  const std::uint32_t word3 = readLittleEndian32(packet, 12);
  const std::uint32_t word4 = readLittleEndian32(packet, 16);

  const bool group1 = (word1 & kGroup1Present) != 0;
  const bool group2 = (word1 & kGroup2Present) != 0;
  const bool group3 = (word1 & kGroup3Present) != 0;
  const bool group4 = (word1 & kGroup4Present) != 0;
  const bool group5 = (word1 & kGroup5Present) != 0;
  const bool headerTranslated = (word2 & kHeaderTranslated) != 0;
  if ((group5 && !group3) || (word2 & kAmsduError) != 0 ||
      (word2 & kMaximumLengthError) != 0 ||
      (headerTranslated && (word1 & kCipherModeMismatch) != 0)) {
    return false;
  }

  Mt7921RxFrameView frame;
  frame.wirelessClientIndex = static_cast<std::uint16_t>(word1 & 0x03ffU);
  frame.cipherMode =
      static_cast<std::uint8_t>((word1 & kCipherModeMask) >> 16U);
  frame.keyIndex = static_cast<std::uint8_t>((word1 >> 21U) & 0x03U);
  frame.channel = decodeChannel(
      static_cast<std::uint8_t>((word3 >> 8U) & 0xffU), fallbackChannel);
  frame.fcsError = (word1 & kFcsError) != 0;
  frame.securityProcessed = (word1 & kSecurityComplete) != 0;
  frame.cipherError =
      (word1 & (kCipherModeMismatch | kCipherLengthMismatch)) != 0;
  frame.integrityError = (word1 & (kIntegrityCheckError | kTkipMicError)) != 0;
  frame.hardwareDecrypted =
      frame.cipherMode != 0 && !frame.cipherError && !frame.integrityError;
  frame.amsduPosition = static_cast<Mt7921RxAmsduPosition>(word4 & 0x03U);
  frame.amsdu = frame.amsduPosition != Mt7921RxAmsduPosition::none;
  frame.ampdu = (word2 & kNonAmpdu) == 0;
  frame.ampduStatusPresent = true;

  std::size_t offset = Mt7921UsbRxParser::kBaseDescriptorSize;
  if (group4 && !advance(offset, 16, packet.size())) {
    return false;
  }
  if (group1) {
    if (offset > packet.size() || packet.size() - offset < 16) {
      return false;
    }
    if (frame.hardwareDecrypted &&
        frame.cipherMode == Mt7921UsbRxParser::kAesCcmpCipherMode) {
      std::uint64_t packetNumber = 0;
      for (std::size_t index = 0; index < 6; ++index) {
        packetNumber |= std::to_integer<std::uint64_t>(packet[offset + index])
                        << (index * 8U);
      }
      frame.packetNumber = packetNumber;
    }
    offset += 16;
  }
  if (group2) {
    if (offset > packet.size() - 8) {
      return false;
    }
    frame.timestampMicroseconds = readLittleEndian32(packet, offset);
    offset += 8;
  }
  if (group3) {
    if (offset > packet.size() - 8) {
      return false;
    }
    const std::uint32_t vector0 = readLittleEndian32(packet, offset);
    const std::uint32_t vector1 = readLittleEndian32(packet, offset + 4);
    const std::uint8_t rate = static_cast<std::uint8_t>(vector0 & 0x7fU);
    const std::uint8_t spatialStreams =
        static_cast<std::uint8_t>(((vector0 >> 7U) & 0x07U) + 1U);
    const std::uint8_t bandwidth =
        static_cast<std::uint8_t>((vector0 >> 12U) & 0x07U);
    const std::uint8_t guardInterval =
        static_cast<std::uint8_t>((vector0 >> 15U) & 0x03U);
    const std::uint8_t phyMode =
        static_cast<std::uint8_t>((vector0 >> 24U) & 0x0fU);

    frame.spatialStreams = spatialStreams;
    frame.rateVectorPresent = true;
    frame.bandwidth = decodeBandwidth(bandwidth);
    frame.guardInterval = decodeGuardInterval(phyMode, guardInterval);
    frame.phyMode = decodePhyMode(phyMode);
    frame.beamformed = (vector0 & bit(10)) != 0;
    frame.ldpc = (vector0 & bit(11)) != 0;
    frame.stbc = ((vector0 >> 22U) & 0x03U) != 0;
    frame.dcm = (vector0 & bit(4)) != 0;
    frame.encodedRate =
        phyMode <= 1
            ? rate
            : (phyMode <= 3
                   ? static_cast<std::uint16_t>(0x80U + rate)
                   : static_cast<std::uint16_t>(((spatialStreams - 1U) << 4U) |
                                                (rate & 0x0fU)));
    if (frame.phyMode == RxPhyMode::ht) {
      frame.modulationCodingScheme = rate;
      frame.modulationCodingSchemePresent = rate < 32;
    } else if (frame.phyMode == RxPhyMode::vht ||
               frame.phyMode == RxPhyMode::heSu ||
               frame.phyMode == RxPhyMode::heMu ||
               frame.phyMode == RxPhyMode::heTriggerBased) {
      frame.modulationCodingScheme = static_cast<std::uint8_t>(rate & 0x0fU);
      frame.modulationCodingSchemePresent = true;
    }
    decodeRcpi(vector1, activeSignalPathMask, frame);
    offset += 8;

    if (group5) {
      constexpr std::size_t kGroup5Size = 72;
      constexpr std::size_t kMonitorRcpiOffset = 24;
      if (offset > packet.size() - kGroup5Size) {
        return false;
      }
      const std::uint32_t monitorRcpi =
          readLittleEndian32(packet, offset + kMonitorRcpiOffset);
      if (monitorRcpi != 0) {
        decodeRcpi(monitorRcpi, activeSignalPathMask, frame);
      }
      offset += kGroup5Size;
    }
  }

  const std::size_t headerOffset =
      static_cast<std::size_t>((word2 >> 14U) & 0x03U) * 2U;
  if (!advance(offset, headerOffset, packet.size()) ||
      offset >= packet.size()) {
    return false;
  }

  frame.bytes = packet.subspan(offset);
  if (frame.bytes.size() < 10) {
    return false;
  }
  if (frame.bytes.size() >= 24) {
    frame.sequenceNumber = static_cast<std::uint16_t>(
        (readLittleEndian16(frame.bytes, 22) >> 4U) & 0x0fffU);
  }
  result.payload = frame.bytes;
  if (headerTranslated) {
    result.kind = Mt7921RxPacketKind::translatedFrame;
    return true;
  }

  result.frame = frame;
  return true;
}

} // namespace

Mt7921RxPhyDiagnosticsAccumulator::Mt7921RxPhyDiagnosticsAccumulator(
    std::uint16_t peerWcid) noexcept
    : peerWcid_(peerWcid) {}

void Mt7921RxPhyDiagnosticsAccumulator::reset() noexcept {
  statistics_ = {};
  currentAmpduSequences_.fill(0);
  currentAmpduActive_ = false;
}

void Mt7921RxPhyDiagnosticsAccumulator::beginAmpdu(
    std::uint32_t timestamp) noexcept {
  currentAmpduSequences_.fill(0);
  statistics_.currentAmpduTimestamp = timestamp;
  statistics_.currentAmpduDescriptorFrames = 0;
  statistics_.currentAmpduMpdus = 0;
  currentAmpduActive_ = true;
}

void Mt7921RxPhyDiagnosticsAccumulator::finalizeAmpdu() noexcept {
  if (!currentAmpduActive_ || statistics_.currentAmpduMpdus == 0) {
    currentAmpduActive_ = false;
    return;
  }

  increment(statistics_.ampduGroups);
  add(statistics_.ampduMpdus, statistics_.currentAmpduMpdus);
  add(statistics_.ampduDescriptorFrames,
      statistics_.currentAmpduDescriptorFrames);
  statistics_.maximumMpdusPerAmpdu =
      std::max(statistics_.maximumMpdusPerAmpdu, statistics_.currentAmpduMpdus);
  increment(
      statistics_.ampduGroupCounts[ampduBucket(statistics_.currentAmpduMpdus)]);
  currentAmpduActive_ = false;
}

void Mt7921RxPhyDiagnosticsAccumulator::observeAmpduSequence(
    std::uint16_t sequenceNumber) noexcept {
  const std::size_t word = sequenceNumber / 64U;
  const std::uint64_t mask = std::uint64_t{1}
                             << static_cast<unsigned>(sequenceNumber % 64U);
  if ((currentAmpduSequences_[word] & mask) == 0) {
    currentAmpduSequences_[word] |= mask;
    increment(statistics_.currentAmpduMpdus);
  }
}

void Mt7921RxPhyDiagnosticsAccumulator::observe(
    const Mt7921RxFrameView &frame) noexcept {
  increment(statistics_.observedFrameDescriptors);
  if (frame.fcsError) {
    increment(statistics_.fcsErrorFrames);
    if (frame.rateVectorPresent) {
      increment(statistics_.fcsErrorRateVectorFrames);
      const auto bandwidth = static_cast<std::size_t>(frame.bandwidth);
      if (bandwidth < statistics_.fcsErrorBandwidthCounts.size()) {
        increment(statistics_.fcsErrorBandwidthCounts[bandwidth]);
      }
      if (frame.modulationCodingSchemePresent &&
          frame.modulationCodingScheme < statistics_.fcsErrorMcsCounts.size()) {
        increment(statistics_.fcsErrorMcsCounts[frame.modulationCodingScheme]);
      }
    }
  }

  if (frame.wirelessClientIndex != peerWcid_) {
    return;
  }
  if (frame.fcsError) {
    increment(statistics_.peerFcsErrorFrames);
  }
  if (frame.bytes.size() < 2) {
    return;
  }

  const std::uint16_t frameControl = readLittleEndian16(frame.bytes, 0);
  const std::uint8_t frameType =
      static_cast<std::uint8_t>((frameControl >> 2U) & 0x03U);
  const std::uint8_t frameSubtype =
      static_cast<std::uint8_t>((frameControl >> 4U) & 0x0fU);
  const bool retry = (frameControl & 0x0800U) != 0;
  if (frameType == 1 && frameSubtype == 8) {
    increment(statistics_.blockAckRequestFrames);
    if (retry) {
      increment(statistics_.blockAckRequestRetryFrames);
    }
    return;
  }
  if (frameType == 1 && frameSubtype == 9) {
    increment(statistics_.blockAckFrames);
    return;
  }
  if (!isDataFrame(frame)) {
    return;
  }

  increment(statistics_.snapshotSequence);
  increment(statistics_.targetDataFrames);
  if (retry) {
    increment(statistics_.targetDataRetryFrames);
    if (frame.ampduStatusPresent && frame.ampdu) {
      increment(statistics_.targetAmpduRetryFrames);
    }
  }
  if ((frameSubtype & 0x08U) != 0 && frame.bytes.size() >= 26) {
    const std::uint8_t policy = static_cast<std::uint8_t>(
        (std::to_integer<std::uint8_t>(frame.bytes[24]) >> 5U) & 0x03U);
    increment(statistics_.qosAckPolicyCounts[policy]);
  }
  statistics_.lastHardwareTimestamp = frame.timestampMicroseconds;
  statistics_.lastEnabledSignalPaths = frame.enabledSignalPaths;
  statistics_.lastSignalPathDbm = frame.signalPathDbm;
  for (std::size_t index = 0; index < statistics_.signalPathSampleCounts.size();
       ++index) {
    const auto pathMask = static_cast<std::uint8_t>(1U << index);
    if ((frame.enabledSignalPaths & pathMask) == 0) {
      continue;
    }

    const std::int8_t signal = frame.signalPathDbm[index];
    if (statistics_.signalPathSampleCounts[index] == 0) {
      statistics_.signalPathMinimumDbm[index] = signal;
      statistics_.signalPathMaximumDbm[index] = signal;
    } else {
      statistics_.signalPathMinimumDbm[index] =
          std::min(statistics_.signalPathMinimumDbm[index], signal);
      statistics_.signalPathMaximumDbm[index] =
          std::max(statistics_.signalPathMaximumDbm[index], signal);
    }
    increment(statistics_.signalPathSampleCounts[index]);
    statistics_.signalPathDbmSums[index] += signal;
  }
  statistics_.lastSequenceNumberPresent = frame.sequenceNumber.has_value();
  if (frame.sequenceNumber.has_value()) {
    statistics_.lastSequenceNumber = *frame.sequenceNumber;
  } else {
    increment(statistics_.missingSequenceFrames);
  }

  if (!frame.ampduStatusPresent) {
    increment(statistics_.missingAmpduStatusFrames);
    statistics_.lastAmpduStatus = Mt7921RxAmpduStatus::unavailable;
  } else if (frame.ampdu) {
    increment(statistics_.ampduFrames);
    statistics_.lastAmpduStatus = Mt7921RxAmpduStatus::ampdu;
  } else {
    increment(statistics_.nonAmpduFrames);
    statistics_.lastAmpduStatus = Mt7921RxAmpduStatus::nonAmpdu;
  }

  statistics_.lastRateVectorPresent = frame.rateVectorPresent;
  if (frame.rateVectorPresent) {
    increment(statistics_.rateVectorFrames);
    statistics_.lastSpatialStreams = frame.spatialStreams;
    statistics_.lastMcs = frame.modulationCodingScheme;
    statistics_.lastBandwidth = frame.bandwidth;
    statistics_.lastPhyMode = frame.phyMode;

    const auto phyMode = static_cast<std::size_t>(frame.phyMode);
    const auto bandwidth = static_cast<std::size_t>(frame.bandwidth);
    if (phyMode < statistics_.phyModeCounts.size()) {
      increment(statistics_.phyModeCounts[phyMode]);
    }
    if (bandwidth < statistics_.bandwidthCounts.size()) {
      increment(statistics_.bandwidthCounts[bandwidth]);
    }
    if (frame.spatialStreams >= 1 &&
        frame.spatialStreams <= statistics_.spatialStreamCounts.size()) {
      increment(statistics_.spatialStreamCounts[frame.spatialStreams - 1U]);
    }
    if (frame.modulationCodingSchemePresent &&
        frame.modulationCodingScheme < statistics_.mcsCounts.size()) {
      increment(statistics_.mcsCounts[frame.modulationCodingScheme]);
    } else {
      increment(statistics_.uncountedMcsFrames);
    }
  } else {
    increment(statistics_.missingRateVectorFrames);
  }

  if (!frame.ampduStatusPresent || !frame.ampdu) {
    return;
  }
  if (frame.timestampMicroseconds == 0) {
    increment(statistics_.ampduFramesMissingTimestamp);
    return;
  }
  if (!frame.sequenceNumber.has_value()) {
    return;
  }
  if (!currentAmpduActive_ ||
      statistics_.currentAmpduTimestamp != frame.timestampMicroseconds) {
    finalizeAmpdu();
    beginAmpdu(frame.timestampMicroseconds);
  }
  increment(statistics_.currentAmpduDescriptorFrames);
  observeAmpduSequence(*frame.sequenceNumber);
}

Mt7921RxPhyDiagnosticsSnapshot
Mt7921RxPhyDiagnosticsAccumulator::snapshot() const noexcept {
  return statistics_;
}

Mt7921RxParseResult
Mt7921UsbRxParser::parseOne(std::span<const std::byte> transfer,
                            Channel fallbackChannel,
                            std::uint8_t activeSignalPathMask) noexcept {
  if (transfer.size() > kMaximumTransferSize) {
    return malformed();
  }
  if (transfer.size() < kBaseDescriptorSize) {
    return needMoreData();
  }

  const std::uint32_t word0 = readLittleEndian32(transfer, 0);
  const std::size_t packetLength = word0 & kPacketLengthMask;
  if (packetLength < kBaseDescriptorSize ||
      packetLength > kMaximumTransferSize) {
    return malformed();
  }
  if (packetLength > transfer.size()) {
    return needMoreData();
  }

  const std::size_t alignedLength = (packetLength + 3U) & ~std::size_t{3U};
  if (alignedLength > transfer.size() && packetLength != transfer.size()) {
    return needMoreData();
  }

  std::uint8_t packetType =
      static_cast<std::uint8_t>((word0 & kPacketTypeMask) >> 27U);
  const std::uint8_t packetFlag =
      static_cast<std::uint8_t>((word0 & kPacketFlagMask) >> 16U);
  if (packetType == 7 && packetFlag == 1) {
    packetType = 8;
  }

  Mt7921RxPacketView packet;
  packet.hardwarePacketType = packetType;
  packet.kind = packetKind(packetType);
  packet.consumedBytes =
      alignedLength <= transfer.size() ? alignedLength : packetLength;
  packet.rawPacket = transfer.first(packetLength);
  packet.payload = packet.rawPacket.subspan(kBaseDescriptorSize);

  if (packet.kind == Mt7921RxPacketKind::txStatus) {
    packet.txStatus = parseHostTxStatus(packet.rawPacket);
    if (!packet.txStatus) {
      return malformed();
    }
  } else if (packet.kind == Mt7921RxPacketKind::mcuEvent) {
    packet.txStatus = parseMcuTxDone(packet.rawPacket);
    if (packet.txStatus) {
      packet.kind = Mt7921RxPacketKind::txStatus;
    }
  } else if (packet.kind == Mt7921RxPacketKind::frame &&
             !parseFrame(packet.rawPacket, fallbackChannel,
                         activeSignalPathMask, packet)) {
    return malformed();
  }

  return Mt7921RxParseResult{Mt7921RxParseDisposition::complete, packet};
}

} // namespace alfa
