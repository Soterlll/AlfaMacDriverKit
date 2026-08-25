#include "Mt7921BluetoothControl.hpp"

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

} // namespace

std::optional<std::size_t> Mt7921BluetoothControlWire::decodeBegin(
    std::span<const std::byte> input) noexcept {
  if (input.size() != kBluetoothFirmwareBeginWireSize ||
      readLittleEndian32(input, 0) != kBluetoothControlVersion ||
      readLittleEndian32(input, 4) != 0) {
    return std::nullopt;
  }
  const std::uint64_t totalBytes = readLittleEndian64(input, 8);
  if (totalBytes == 0 ||
      totalBytes > Mt7921BluetoothFirmwareStagingService::maximumFirmwareSize ||
      totalBytes > std::numeric_limits<std::size_t>::max()) {
    return std::nullopt;
  }
  return static_cast<std::size_t>(totalBytes);
}

std::optional<Mt7921BluetoothFirmwareAppendRequest>
Mt7921BluetoothControlWire::decodeAppend(
    std::span<const std::byte> input) noexcept {
  if (input.size() <= kBluetoothFirmwareAppendHeaderWireSize ||
      input.size() > kMaximumBluetoothFirmwareAppendWireSize ||
      readLittleEndian32(input, 0) != kBluetoothControlVersion ||
      readLittleEndian32(input, 4) != 0) {
    return std::nullopt;
  }
  const std::uint64_t offset = readLittleEndian64(input, 8);
  if (offset > std::numeric_limits<std::size_t>::max()) {
    return std::nullopt;
  }
  return Mt7921BluetoothFirmwareAppendRequest{
      static_cast<std::size_t>(offset),
      input.subspan(kBluetoothFirmwareAppendHeaderWireSize)};
}

std::array<std::byte, kBluetoothFirmwareStatusWireSize>
Mt7921BluetoothControlWire::encodeStatus(
    const Mt7921BluetoothFirmwareStagingStatus &status) noexcept {
  std::array<std::byte, kBluetoothFirmwareStatusWireSize> output{};
  writeLittleEndian32(output, 0, kBluetoothControlVersion);
  writeLittleEndian32(output, 4, static_cast<std::uint32_t>(status.state));
  writeLittleEndian64(output, 8, status.expectedBytes);
  writeLittleEndian64(output, 16, status.receivedBytes);
  writeLittleEndian32(output, 24, status.identity.deviceIdentifier);
  writeLittleEndian32(output, 28, status.identity.firmwareVersion);
  writeLittleEndian32(output, 32, status.identity.firmwareFlavor);
  writeLittleEndian32(output, 36,
                      static_cast<std::uint32_t>(status.initializationError));
  return output;
}

Mt7921BluetoothControl::Mt7921BluetoothControl(
    Mt7921BluetoothFirmwareStagingService &stagingService) noexcept
    : stagingService_(stagingService) {}

std::error_code Mt7921BluetoothControl::handle(
    std::uint64_t selector, std::span<const std::byte> input,
    std::span<std::byte> output) {
  switch (selector) {
  case kBluetoothFirmwareBeginSelector: {
    if (!output.empty()) {
      return std::make_error_code(std::errc::message_size);
    }
    const auto totalBytes = Mt7921BluetoothControlWire::decodeBegin(input);
    return totalBytes ? stagingService_.begin(*totalBytes)
                      : std::make_error_code(std::errc::invalid_argument);
  }
  case kBluetoothFirmwareAppendSelector: {
    if (!output.empty()) {
      return std::make_error_code(std::errc::message_size);
    }
    const auto request = Mt7921BluetoothControlWire::decodeAppend(input);
    return request ? stagingService_.append(request->offset, request->bytes)
                   : std::make_error_code(std::errc::invalid_argument);
  }
  case kBluetoothFirmwareInitializeSelector:
    if (!input.empty() || !output.empty()) {
      return std::make_error_code(std::errc::invalid_argument);
    }
    return stagingService_.initialize();
  case kBluetoothFirmwareStatusSelector: {
    if (!input.empty() || output.size() != kBluetoothFirmwareStatusWireSize) {
      return std::make_error_code(std::errc::message_size);
    }
    const auto status =
        Mt7921BluetoothControlWire::encodeStatus(stagingService_.status());
    std::copy(status.begin(), status.end(), output.begin());
    return {};
  }
  default:
    return std::make_error_code(std::errc::function_not_supported);
  }
}

} // namespace alfa
