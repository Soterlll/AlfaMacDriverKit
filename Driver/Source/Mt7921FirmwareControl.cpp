#include "Mt7921FirmwareControl.hpp"

#include <algorithm>
#include <limits>

namespace alfa {
namespace {

std::uint32_t readLittleEndian32(std::span<const std::byte> input,
                                 std::size_t offset) noexcept {
  return std::to_integer<std::uint32_t>(input[offset]) |
         (std::to_integer<std::uint32_t>(input[offset + 1]) << 8U) |
         (std::to_integer<std::uint32_t>(input[offset + 2]) << 16U) |
         (std::to_integer<std::uint32_t>(input[offset + 3]) << 24U);
}

std::uint64_t readLittleEndian64(std::span<const std::byte> input,
                                 std::size_t offset) noexcept {
  std::uint64_t value = 0;
  for (std::size_t index = 0; index < 8; ++index) {
    value |= std::to_integer<std::uint64_t>(input[offset + index])
             << (index * 8U);
  }
  return value;
}

void writeLittleEndian32(std::span<std::byte> output, std::size_t offset,
                         std::uint32_t value) noexcept {
  for (std::size_t index = 0; index < 4; ++index) {
    output[offset + index] = static_cast<std::byte>(value >> (index * 8U));
  }
}

void writeLittleEndian64(std::span<std::byte> output, std::size_t offset,
                         std::uint64_t value) noexcept {
  for (std::size_t index = 0; index < 8; ++index) {
    output[offset + index] = static_cast<std::byte>(value >> (index * 8U));
  }
}

std::optional<FirmwareKind> decodeKind(std::uint32_t raw) noexcept {
  switch (raw) {
  case 0:
    return FirmwareKind::romPatch;
  case 1:
    return FirmwareKind::wmRam;
  default:
    return std::nullopt;
  }
}

} // namespace

std::optional<FirmwareBeginRequest>
Mt7921FirmwareControlWire::decodeBegin(
    std::span<const std::byte> input) noexcept {
  if (input.size() != kFirmwareBeginWireSize ||
      readLittleEndian32(input, 0) != kFirmwareControlVersion) {
    return std::nullopt;
  }
  const auto kind = decodeKind(readLittleEndian32(input, 4));
  const std::uint64_t totalBytes = readLittleEndian64(input, 8);
  if (!kind || totalBytes == 0 ||
      totalBytes > Mt7921FirmwareStagingService::kMaximumFirmwareSize ||
      totalBytes > std::numeric_limits<std::size_t>::max()) {
    return std::nullopt;
  }
  return FirmwareBeginRequest{*kind, static_cast<std::size_t>(totalBytes)};
}

std::optional<FirmwareAppendRequest>
Mt7921FirmwareControlWire::decodeAppend(
    std::span<const std::byte> input) noexcept {
  if (input.size() <= kFirmwareAppendHeaderWireSize ||
      input.size() > kMaximumFirmwareAppendWireSize ||
      readLittleEndian32(input, 0) != kFirmwareControlVersion) {
    return std::nullopt;
  }
  const auto kind = decodeKind(readLittleEndian32(input, 4));
  const std::uint64_t offset = readLittleEndian64(input, 8);
  if (!kind || offset > std::numeric_limits<std::size_t>::max()) {
    return std::nullopt;
  }
  return FirmwareAppendRequest{
      *kind, static_cast<std::size_t>(offset),
      input.subspan(kFirmwareAppendHeaderWireSize)};
}

std::array<std::byte, kFirmwareStatusWireSize>
Mt7921FirmwareControlWire::encodeStatus(
    const FirmwareStagingStatus &status) noexcept {
  std::array<std::byte, kFirmwareStatusWireSize> output{};
  writeLittleEndian32(output, 0, kFirmwareControlVersion);
  writeLittleEndian32(output, 4, static_cast<std::uint32_t>(status.state));
  writeLittleEndian64(output, 8, status.expectedPatchBytes);
  writeLittleEndian64(output, 16, status.receivedPatchBytes);
  writeLittleEndian64(output, 24, status.expectedRamBytes);
  writeLittleEndian64(output, 32, status.receivedRamBytes);
  writeLittleEndian32(output, 40,
                      static_cast<std::uint32_t>(status.initializationPhase));
  writeLittleEndian32(output, 44,
                      static_cast<std::uint32_t>(status.initializationError));
  return output;
}

Mt7921FirmwareControl::Mt7921FirmwareControl(
    Mt7921FirmwareStagingService &stagingService) noexcept
    : stagingService_(stagingService) {}

std::error_code Mt7921FirmwareControl::handle(
    std::uint64_t selector, std::span<const std::byte> input,
    std::span<std::byte> output) {
  switch (selector) {
  case kFirmwareBeginSelector: {
    if (!output.empty()) {
      return std::make_error_code(std::errc::message_size);
    }
    const auto request = Mt7921FirmwareControlWire::decodeBegin(input);
    return request
               ? stagingService_.begin(request->kind, request->totalBytes)
               : std::make_error_code(std::errc::invalid_argument);
  }
  case kFirmwareAppendSelector: {
    if (!output.empty()) {
      return std::make_error_code(std::errc::message_size);
    }
    const auto request = Mt7921FirmwareControlWire::decodeAppend(input);
    return request ? stagingService_.append(request->kind, request->offset,
                                            request->bytes)
                   : std::make_error_code(std::errc::invalid_argument);
  }
  case kFirmwareCommitSelector:
    if (!input.empty() || !output.empty()) {
      return std::make_error_code(std::errc::invalid_argument);
    }
    return stagingService_.commit();
  case kFirmwareAdoptSelector:
    if (!input.empty() || !output.empty()) {
      return std::make_error_code(std::errc::invalid_argument);
    }
    return stagingService_.adopt();
  case kFirmwareStatusSelector: {
    if (!input.empty()) {
      return std::make_error_code(std::errc::invalid_argument);
    }
    if (output.size() != kFirmwareStatusWireSize) {
      return std::make_error_code(std::errc::message_size);
    }
    const auto status =
        Mt7921FirmwareControlWire::encodeStatus(stagingService_.status());
    std::copy(status.begin(), status.end(), output.begin());
    return {};
  }
  default:
    return std::make_error_code(std::errc::function_not_supported);
  }
}

} // namespace alfa
