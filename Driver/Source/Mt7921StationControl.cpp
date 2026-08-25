#include "Mt7921StationControl.hpp"

#include <algorithm>

namespace alfa {
namespace {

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

void write64(std::span<std::byte> output, std::size_t offset,
             std::uint64_t value) noexcept {
  for (std::size_t index = 0; index < sizeof(value); ++index) {
    output[offset + index] = static_cast<std::byte>(value >> (index * 8U));
  }
}

} // namespace

std::array<std::byte, kStationCapabilitiesWireSize>
Mt7921StationControlWire::encodeCapabilities(
    StationConnectionState state) noexcept {
  std::array<std::byte, kStationCapabilitiesWireSize> output{};
  write32(output, 0, kStationControlVersion);
  write32(output, 4, static_cast<std::uint32_t>(kStationCapabilitiesWireSize));
  write64(output, 8, kImplementedStationCapabilities);
  write64(output, 16, kPlannedStationCapabilities);
  write32(output, 24, static_cast<std::uint32_t>(state));
  write16(output, 28, 1);
  write16(output, 30, 1);
  return output;
}

std::error_code
Mt7921StationControl::handle(std::uint64_t selector,
                             std::span<const std::byte> input,
                             std::span<std::byte> output) noexcept {
  if (shuttingDown_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (selector != kStationCapabilitiesSelector) {
    return std::make_error_code(std::errc::function_not_supported);
  }
  if (!input.empty()) {
    return std::make_error_code(std::errc::invalid_argument);
  }
  if (output.size() != kStationCapabilitiesWireSize) {
    return std::make_error_code(std::errc::message_size);
  }

  const auto encoded = Mt7921StationControlWire::encodeCapabilities(state());
  std::copy(encoded.begin(), encoded.end(), output.begin());
  return {};
}

void Mt7921StationControl::beginShutdown() noexcept {
  shuttingDown_.store(true, std::memory_order_release);
  state_.store(StationConnectionState::idle, std::memory_order_release);
}

void Mt7921StationControl::setState(StationConnectionState state) noexcept {
  if (!shuttingDown_.load(std::memory_order_acquire)) {
    state_.store(state, std::memory_order_release);
  }
}

StationConnectionState Mt7921StationControl::state() const noexcept {
  return state_.load(std::memory_order_acquire);
}

} // namespace alfa
