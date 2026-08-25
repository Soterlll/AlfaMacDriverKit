#include "Mt7921StationControl.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <span>
#include <system_error>

namespace {

std::uint16_t read16(std::span<const std::byte> bytes, std::size_t offset) {
  return std::to_integer<std::uint16_t>(bytes[offset]) |
         (std::to_integer<std::uint16_t>(bytes[offset + 1]) << 8U);
}

std::uint32_t read32(std::span<const std::byte> bytes, std::size_t offset) {
  return std::to_integer<std::uint32_t>(bytes[offset]) |
         (std::to_integer<std::uint32_t>(bytes[offset + 1]) << 8U) |
         (std::to_integer<std::uint32_t>(bytes[offset + 2]) << 16U) |
         (std::to_integer<std::uint32_t>(bytes[offset + 3]) << 24U);
}

std::uint64_t read64(std::span<const std::byte> bytes, std::size_t offset) {
  std::uint64_t value = 0;
  for (std::size_t index = 0; index < 8; ++index) {
    value |= std::to_integer<std::uint64_t>(bytes[offset + index])
             << (index * 8U);
  }
  return value;
}

} // namespace

int main() {
  const auto encoded = alfa::Mt7921StationControlWire::encodeCapabilities(
      alfa::StationConnectionState::idle);
  assert(read32(encoded, 0) == alfa::kStationControlVersion);
  assert(read32(encoded, 4) == alfa::kStationCapabilitiesWireSize);
  assert(read64(encoded, 8) == alfa::kImplementedStationCapabilities);
  assert(read64(encoded, 16) == alfa::kPlannedStationCapabilities);
  assert(read32(encoded, 24) ==
         static_cast<std::uint32_t>(alfa::StationConnectionState::idle));
  assert(read16(encoded, 28) == 1);
  assert(read16(encoded, 30) == 1);
  for (std::size_t index = 32; index < encoded.size(); ++index) {
    assert(encoded[index] == std::byte{0});
  }

  alfa::Mt7921StationControl control;
  std::array<std::byte, alfa::kStationCapabilitiesWireSize> output{};
  assert(!control.handle(alfa::kStationCapabilitiesSelector, {}, output));
  assert(read64(output, 8) &
         alfa::capabilityMask(alfa::StationCapability::passiveScan));
  assert(read64(output, 8) &
         alfa::capabilityMask(alfa::StationCapability::stationManagement));
  assert(!(read64(output, 16) &
           alfa::capabilityMask(alfa::StationCapability::stationManagement)));

  const std::array input{std::byte{1}};
  assert(control.handle(alfa::kStationCapabilitiesSelector, input, output) ==
         std::make_error_code(std::errc::invalid_argument));
  assert(control.handle(alfa::kStationCapabilitiesSelector, {},
                        std::span(output).first(output.size() - 1)) ==
         std::make_error_code(std::errc::message_size));
  assert(control.handle(999, {}, output) ==
         std::make_error_code(std::errc::function_not_supported));

  control.beginShutdown();
  assert(control.state() == alfa::StationConnectionState::idle);
  assert(control.handle(alfa::kStationCapabilitiesSelector, {}, output) ==
         std::make_error_code(std::errc::operation_canceled));
}
