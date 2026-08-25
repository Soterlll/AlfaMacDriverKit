#include "Mt7921InjectionControl.hpp"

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
  for (std::size_t index = 0; index < 4; ++index) {
    value |= std::to_integer<std::uint32_t>(input[offset + index])
             << (index * 8U);
  }
  return value;
}

void write32(std::span<std::byte> output, std::size_t offset,
             std::uint32_t value) noexcept {
  for (std::size_t index = 0; index < 4; ++index) {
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
  for (std::size_t index = 0; index < 8; ++index) {
    output[offset + index] = static_cast<std::byte>(value >> (index * 8U));
  }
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

std::optional<Mt7921TxPhyMode> decodePhyMode(std::byte raw) noexcept {
  const auto value = std::to_integer<std::uint8_t>(raw);
  if (value > static_cast<std::uint8_t>(Mt7921TxPhyMode::heMu)) {
    return std::nullopt;
  }
  return static_cast<Mt7921TxPhyMode>(value);
}

std::optional<Mt7921TxBandwidth> decodeBandwidth(std::byte raw) noexcept {
  const auto value = std::to_integer<std::uint8_t>(raw);
  if (value > static_cast<std::uint8_t>(Mt7921TxBandwidth::mhz80)) {
    return std::nullopt;
  }
  return static_cast<Mt7921TxBandwidth>(value);
}

std::optional<Mt7921TxGuardInterval>
decodeGuardInterval(std::byte raw) noexcept {
  const auto value = std::to_integer<std::uint8_t>(raw);
  if (value > static_cast<std::uint8_t>(Mt7921TxGuardInterval::ns3200)) {
    return std::nullopt;
  }
  return static_cast<Mt7921TxGuardInterval>(value);
}

} // namespace

std::optional<Mt7921InjectionRequest> Mt7921InjectionControlWire::decodeRequest(
    std::span<const std::byte> input) noexcept {
  if (input.size() < kInjectionRequestHeaderWireSize ||
      input.size() > kMaximumInjectionRequestWireSize ||
      read32(input, 0) != kInjectionControlVersion) {
    return std::nullopt;
  }
  if (!std::ranges::all_of(input.subspan(18, 6), [](std::byte value) {
        return value == std::byte{0};
      })) {
    return std::nullopt;
  }

  const auto band = decodeBand(input[6]);
  const auto mode = decodePhyMode(input[7]);
  const auto bandwidth = decodeBandwidth(input[10]);
  const auto guardInterval = decodeGuardInterval(input[11]);
  const std::uint8_t flags = std::to_integer<std::uint8_t>(input[15]);
  const std::uint16_t frameLength = read16(input, 16);
  if (!band || !mode || !bandwidth || !guardInterval || (flags & 0x80U) != 0 ||
      frameLength == 0 ||
      input.size() != kInjectionRequestHeaderWireSize + frameLength) {
    return std::nullopt;
  }

  Mt7921InjectionRequest request;
  request.options.channel = {read16(input, 4), *band};
  request.options.rate = {
      .mode = *mode,
      .index = std::to_integer<std::uint8_t>(input[8]),
      .spatialStreams = std::to_integer<std::uint8_t>(input[9]),
  };
  request.options.bandwidth = *bandwidth;
  request.options.guardInterval = *guardInterval;
  request.options.retryLimit = std::to_integer<std::uint8_t>(input[12]);
  request.options.packetIdentifier = std::to_integer<std::uint8_t>(input[13]);
  request.options.heLtf = std::to_integer<std::uint8_t>(input[14]);
  request.options.requestAcknowledgement = (flags & (1U << 0U)) != 0;
  request.options.requestTxStatus = (flags & (1U << 1U)) != 0;
  request.options.preserveSequenceNumber = (flags & (1U << 2U)) != 0;
  request.options.ldpc = (flags & (1U << 3U)) != 0;
  request.options.stbc = (flags & (1U << 4U)) != 0;
  request.options.protectExchange = (flags & (1U << 5U)) != 0;
  request.options.dynamicBandwidth = (flags & (1U << 6U)) != 0;
  request.frame = input.subspan(kInjectionRequestHeaderWireSize, frameLength);
  return request;
}

std::array<std::byte, kInjectionReceiptWireSize>
Mt7921InjectionControlWire::encodeReceipt(
    const Mt7921InjectionReceipt &receipt) noexcept {
  std::array<std::byte, kInjectionReceiptWireSize> output{};
  write32(output, 0, kInjectionControlVersion);
  output[4] = static_cast<std::byte>(receipt.packetIdentifier);
  output[5] = static_cast<std::byte>(receipt.queue);
  write32(output, 8, receipt.usbPacketLength);
  write64(output, 16, receipt.submissionSequence);
  return output;
}

std::array<std::byte, kInjectionStatisticsWireSize>
Mt7921InjectionControlWire::encodeStatistics(
    const Mt7921InjectionStatistics &statistics) noexcept {
  std::array<std::byte, kInjectionStatisticsWireSize> output{};
  write32(output, 0, kInjectionControlVersion);
  write32(output, 4, 6);
  write64(output, 8, statistics.submissions);
  write64(output, 16, statistics.failures);
  write32(output, 24, statistics.lastUsbPacketLength);
  write32(output, 28, static_cast<std::uint32_t>(statistics.lastError));
  output[32] = static_cast<std::byte>(statistics.lastPacketIdentifier);
  output[33] = static_cast<std::byte>(statistics.lastQueue);
  return output;
}

std::optional<std::uint8_t> Mt7921InjectionControlWire::decodeTxStatusRequest(
    std::span<const std::byte> input) noexcept {
  if (input.size() != kInjectionTxStatusRequestWireSize ||
      read32(input, 0) != kInjectionControlVersion ||
      !std::ranges::all_of(input.subspan(5, 3), [](std::byte value) {
        return value == std::byte{0};
      })) {
    return std::nullopt;
  }
  const auto packetIdentifier = std::to_integer<std::uint8_t>(input[4]);
  if (packetIdentifier < 3 || packetIdentifier > 127) {
    return std::nullopt;
  }
  return packetIdentifier;
}

std::array<std::byte, kInjectionTxStatusWireSize>
Mt7921InjectionControlWire::encodeTxStatus(
    const Mt7921TxStatusSnapshot *snapshot) noexcept {
  std::array<std::byte, kInjectionTxStatusWireSize> output{};
  write32(output, 0, kInjectionControlVersion);
  if (snapshot == nullptr) {
    return output;
  }

  const auto &status = snapshot->status;
  output[4] = std::byte{1};
  output[5] = status.acknowledged ? std::byte{1} : std::byte{0};
  output[6] = static_cast<std::byte>(status.state);
  output[7] = static_cast<std::byte>(status.transmissionCount);
  write16(output, 8, status.packetIdentifier);
  write16(output, 10, status.finalRate);
  write32(output, 12, status.timestampMicroseconds);
  write16(output, 16, status.airtimeMicroseconds);
  output[18] = static_cast<std::byte>(status.queue);
  output[19] = static_cast<std::byte>(status.finalBandwidth);
  output[20] = static_cast<std::byte>(status.finalGuardInterval);
  write16(output, 22, status.wirelessClientIndex);
  write64(output, 24, snapshot->sequence);
  output[32] = static_cast<std::byte>((status.ampdu ? 1U : 0U) |
                                      (status.blockAckError ? 2U : 0U));
  return output;
}

Mt7921InjectionControl::Mt7921InjectionControl(
    Mt7921InjectionService &service,
    Mt7921TxStatusSource &statusSource) noexcept
    : service_(service), statusSource_(statusSource) {}

std::error_code Mt7921InjectionControl::handle(std::uint64_t selector,
                                               std::span<const std::byte> input,
                                               std::span<std::byte> output) {
  switch (selector) {
  case kInjectionSubmitSelector: {
    if (output.size() != kInjectionReceiptWireSize) {
      return std::make_error_code(std::errc::message_size);
    }
    const auto request = Mt7921InjectionControlWire::decodeRequest(input);
    if (!request) {
      return std::make_error_code(std::errc::invalid_argument);
    }
    Mt7921InjectionReceipt receipt;
    if (const auto error =
            service_.inject(request->frame, request->options, receipt)) {
      return error;
    }
    const auto encoded = Mt7921InjectionControlWire::encodeReceipt(receipt);
    std::copy(encoded.begin(), encoded.end(), output.begin());
    return {};
  }
  case kInjectionStatisticsSelector: {
    if (!input.empty() || output.size() != kInjectionStatisticsWireSize) {
      return std::make_error_code(std::errc::invalid_argument);
    }
    const auto encoded =
        Mt7921InjectionControlWire::encodeStatistics(service_.statistics());
    std::copy(encoded.begin(), encoded.end(), output.begin());
    return {};
  }
  case kInjectionTxStatusSelector: {
    if (output.size() != kInjectionTxStatusWireSize) {
      return std::make_error_code(std::errc::message_size);
    }
    const auto packetIdentifier =
        Mt7921InjectionControlWire::decodeTxStatusRequest(input);
    if (!packetIdentifier) {
      return std::make_error_code(std::errc::invalid_argument);
    }
    Mt7921TxStatusSnapshot snapshot;
    const bool found = statusSource_.copyTxStatus(*packetIdentifier, snapshot);
    const auto encoded =
        Mt7921InjectionControlWire::encodeTxStatus(found ? &snapshot : nullptr);
    std::copy(encoded.begin(), encoded.end(), output.begin());
    return {};
  }
  default:
    return std::make_error_code(std::errc::function_not_supported);
  }
}

} // namespace alfa
