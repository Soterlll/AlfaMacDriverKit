#include "RadiotapEncoder.hpp"

#include <algorithm>
#include <array>
#include <limits>

namespace alfa {
namespace {

constexpr std::uint32_t bit(unsigned index) { return 1U << index; }

void appendByte(std::vector<std::byte> &bytes, std::uint8_t value) {
  bytes.push_back(static_cast<std::byte>(value));
}

void appendLittleEndian16(std::vector<std::byte> &bytes,
                          std::uint16_t value) {
  appendByte(bytes, static_cast<std::uint8_t>(value));
  appendByte(bytes, static_cast<std::uint8_t>(value >> 8U));
}

void appendLittleEndian32(std::vector<std::byte> &bytes,
                          std::uint32_t value) {
  appendLittleEndian16(bytes, static_cast<std::uint16_t>(value));
  appendLittleEndian16(bytes, static_cast<std::uint16_t>(value >> 16U));
}

void appendLittleEndian64(std::vector<std::byte> &bytes,
                          std::uint64_t value) {
  appendLittleEndian32(bytes, static_cast<std::uint32_t>(value));
  appendLittleEndian32(bytes, static_cast<std::uint32_t>(value >> 32U));
}

void align(std::vector<std::byte> &bytes, std::size_t alignment) {
  while ((bytes.size() % alignment) != 0) {
    bytes.push_back(std::byte{0});
  }
}

std::optional<std::uint8_t>
legacyRate(const Mt7921RxFrameView &frame) noexcept {
  if (frame.phyMode == RxPhyMode::cck) {
    constexpr std::array<std::uint8_t, 4> rates{2, 4, 11, 22};
    return rates[frame.encodedRate & 0x03U];
  }
  if (frame.phyMode != RxPhyMode::ofdm) {
    return std::nullopt;
  }

  switch (frame.encodedRate) {
  case 11:
    return 12;
  case 15:
    return 18;
  case 10:
    return 24;
  case 14:
    return 36;
  case 9:
    return 48;
  case 13:
    return 72;
  case 8:
    return 96;
  case 12:
    return 108;
  default:
    return std::nullopt;
  }
}

std::uint16_t channelFlags(const Mt7921RxFrameView &frame) noexcept {
  constexpr std::uint16_t kCck = 0x0020;
  constexpr std::uint16_t kOfdm = 0x0040;
  constexpr std::uint16_t kTwoGHz = 0x0080;
  constexpr std::uint16_t kFiveGHz = 0x0100;

  std::uint16_t flags =
      frame.phyMode == RxPhyMode::cck ? kCck : kOfdm;
  if (frame.channel.band == RadioBand::band2GHz) {
    flags |= kTwoGHz;
  } else if (frame.channel.band == RadioBand::band5GHz) {
    flags |= kFiveGHz;
  }
  return flags;
}

void appendMcs(std::vector<std::byte> &bytes,
               const Mt7921RxFrameView &frame) {
  constexpr std::uint8_t kKnownBandwidth = 0x01;
  constexpr std::uint8_t kKnownMcs = 0x02;
  constexpr std::uint8_t kKnownGuardInterval = 0x04;
  constexpr std::uint8_t kKnownFec = 0x10;
  constexpr std::uint8_t kKnownStbc = 0x20;
  constexpr std::uint8_t kShortGuardInterval = 0x04;
  constexpr std::uint8_t kLdpc = 0x10;
  constexpr std::uint8_t kOneStbcStream = 0x20;

  appendByte(bytes, kKnownBandwidth | kKnownMcs | kKnownGuardInterval |
                        kKnownFec | kKnownStbc);

  std::uint8_t flags = frame.bandwidth == RxBandwidth::mhz40 ? 1U : 0U;
  if (frame.guardInterval == RxGuardInterval::ns400) {
    flags |= kShortGuardInterval;
  }
  if (frame.ldpc) {
    flags |= kLdpc;
  }
  if (frame.stbc) {
    flags |= kOneStbcStream;
  }
  appendByte(bytes, flags);

  const std::uint16_t encodedMcs =
      frame.encodedRate >= 0x80U ? frame.encodedRate - 0x80U
                                 : frame.encodedRate;
  appendByte(bytes, static_cast<std::uint8_t>(
                        std::min<std::uint16_t>(encodedMcs, 76U)));
}

void appendVht(std::vector<std::byte> &bytes,
               const Mt7921RxFrameView &frame) {
  constexpr std::uint16_t kKnownStbc = 0x0001;
  constexpr std::uint16_t kKnownGuardInterval = 0x0004;
  constexpr std::uint16_t kKnownBeamformed = 0x0020;
  constexpr std::uint16_t kKnownBandwidth = 0x0040;
  constexpr std::uint8_t kStbc = 0x01;
  constexpr std::uint8_t kShortGuardInterval = 0x04;
  constexpr std::uint8_t kBeamformed = 0x20;

  appendLittleEndian16(bytes, kKnownStbc | kKnownGuardInterval |
                                  kKnownBeamformed | kKnownBandwidth);

  std::uint8_t flags = 0;
  if (frame.stbc) {
    flags |= kStbc;
  }
  if (frame.guardInterval == RxGuardInterval::ns400) {
    flags |= kShortGuardInterval;
  }
  if (frame.beamformed) {
    flags |= kBeamformed;
  }
  appendByte(bytes, flags);

  std::uint8_t bandwidth = 0;
  switch (frame.bandwidth) {
  case RxBandwidth::mhz40:
    bandwidth = 1;
    break;
  case RxBandwidth::mhz80:
    bandwidth = 4;
    break;
  case RxBandwidth::mhz160:
    bandwidth = 11;
    break;
  case RxBandwidth::mhz20:
    break;
  }
  appendByte(bytes, bandwidth);

  const std::uint8_t mcs =
      static_cast<std::uint8_t>(frame.encodedRate & 0x0fU);
  const std::uint8_t nss =
      std::clamp<std::uint8_t>(frame.spatialStreams, 1, 8);
  appendByte(bytes, static_cast<std::uint8_t>((mcs << 4U) | nss));
  appendByte(bytes, 0);
  appendByte(bytes, 0);
  appendByte(bytes, 0);
  appendByte(bytes, frame.ldpc ? 1U : 0U);
  appendByte(bytes, 0);
  appendLittleEndian16(bytes, 0);
}

} // namespace

std::optional<std::uint16_t>
RadiotapEncoder::channelFrequencyMHz(Channel channel) noexcept {
  switch (channel.band) {
  case RadioBand::band2GHz:
    if (channel.number == 14) {
      return 2484;
    }
    if (channel.number >= 1 && channel.number <= 13) {
      return static_cast<std::uint16_t>(2407U + (channel.number * 5U));
    }
    return std::nullopt;
  case RadioBand::band5GHz:
    if (channel.number >= 1 && channel.number <= 196) {
      return static_cast<std::uint16_t>(5000U + (channel.number * 5U));
    }
    return std::nullopt;
  case RadioBand::band6GHz:
    if (channel.number == 2) {
      return 5935;
    }
    if (channel.number >= 1 && channel.number <= 233) {
      return static_cast<std::uint16_t>(5950U + (channel.number * 5U));
    }
    return std::nullopt;
  }
  return std::nullopt;
}

RadiotapEncodeResult
RadiotapEncoder::encode(const Mt7921RxFrameView &frame) {
  const auto frequency = channelFrequencyMHz(frame.channel);
  if (!frequency.has_value()) {
    return {RadiotapEncodeError::invalidChannel, {}};
  }
  if (frame.bytes.size() > kMaximumFrameSize) {
    return {RadiotapEncodeError::frameTooLarge, {}};
  }

  const auto rate = legacyRate(frame);
  const bool hasTsft = frame.timestampMicroseconds != 0;
  const bool hasMcs = frame.phyMode == RxPhyMode::ht;
  const bool hasVht = frame.phyMode == RxPhyMode::vht;

  std::uint32_t present = bit(1) | bit(3) | bit(5) | bit(11);
  if (hasTsft) {
    present |= bit(0);
  }
  if (rate.has_value()) {
    present |= bit(2);
  }
  if (hasMcs) {
    present |= bit(19);
  }
  if (hasVht) {
    present |= bit(21);
  }

  std::vector<std::byte> header;
  header.reserve(40);
  appendByte(header, 0);
  appendByte(header, 0);
  appendLittleEndian16(header, 0);
  appendLittleEndian32(header, present);

  if (hasTsft) {
    align(header, 8);
    appendLittleEndian64(header, frame.timestampMicroseconds);
  }

  appendByte(header, frame.fcsError ? 0x40U : 0U);
  if (rate.has_value()) {
    appendByte(header, *rate);
  }

  align(header, 2);
  appendLittleEndian16(header, *frequency);
  appendLittleEndian16(header, channelFlags(frame));
  appendByte(header, static_cast<std::uint8_t>(frame.signalDbm));
  appendByte(header, 0);

  if (hasMcs) {
    appendMcs(header, frame);
  }
  if (hasVht) {
    align(header, 2);
    appendVht(header, frame);
  }

  if (header.size() > std::numeric_limits<std::uint16_t>::max()) {
    return {RadiotapEncodeError::frameTooLarge, {}};
  }
  const auto headerLength = static_cast<std::uint16_t>(header.size());
  header[2] = static_cast<std::byte>(headerLength);
  header[3] = static_cast<std::byte>(headerLength >> 8U);

  header.insert(header.end(), frame.bytes.begin(), frame.bytes.end());
  return {RadiotapEncodeError::none, std::move(header)};
}

} // namespace alfa
