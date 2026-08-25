#include "PcapngEncoder.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>

namespace {

std::uint16_t read16(std::span<const std::byte> bytes,
                     std::size_t offset) {
  return std::to_integer<std::uint16_t>(bytes[offset]) |
         (std::to_integer<std::uint16_t>(bytes[offset + 1]) << 8U);
}

std::uint32_t read32(std::span<const std::byte> bytes,
                     std::size_t offset) {
  return read16(bytes, offset) |
         (static_cast<std::uint32_t>(read16(bytes, offset + 2)) << 16U);
}

} // namespace

int main() {
  const auto header = alfa::PcapngEncoder::sectionHeader("wlan1");
  assert(header);
  assert(read32(header.bytes, 0) == 0x0a0d0d0aU);
  assert(read32(header.bytes, 4) == 28);
  assert(read32(header.bytes, 8) == 0x1a2b3c4dU);
  assert(read32(header.bytes, 24) == 28);

  const std::size_t interfaceOffset = 28;
  assert(read32(header.bytes, interfaceOffset) == 1);
  const auto interfaceLength = read32(header.bytes, interfaceOffset + 4);
  assert(interfaceLength == 44);
  assert(read16(header.bytes, interfaceOffset + 8) ==
         alfa::PcapngEncoder::kRadiotapLinkType);
  assert(read32(header.bytes, interfaceOffset + 12) ==
         alfa::PcapngEncoder::kDefaultSnapLength);
  assert(read16(header.bytes, interfaceOffset + 16) == 2);
  assert(read16(header.bytes, interfaceOffset + 18) == 5);
  assert(header.bytes[interfaceOffset + 20] == std::byte{'w'});
  assert(read16(header.bytes, interfaceOffset + 28) == 9);
  assert(header.bytes[interfaceOffset + 32] == std::byte{6});
  assert(read32(header.bytes,
                interfaceOffset + interfaceLength - 4) == interfaceLength);

  const std::array<std::byte, 5> packet{
      std::byte{1}, std::byte{2}, std::byte{3}, std::byte{4}, std::byte{5}};
  const auto enhanced =
      alfa::PcapngEncoder::enhancedPacket(packet, 0x1122334455667788ULL);
  assert(enhanced);
  assert(read32(enhanced.bytes, 0) == 6);
  assert(read32(enhanced.bytes, 4) == 40);
  assert(read32(enhanced.bytes, 8) == 0);
  assert(read32(enhanced.bytes, 12) == 0x11223344U);
  assert(read32(enhanced.bytes, 16) == 0x55667788U);
  assert(read32(enhanced.bytes, 20) == packet.size());
  assert(read32(enhanced.bytes, 24) == packet.size());
  assert(enhanced.bytes[28] == packet[0]);
  assert(enhanced.bytes[32] == packet[4]);
  assert(enhanced.bytes[33] == std::byte{0});
  assert(read32(enhanced.bytes, 36) == 40);

  assert(alfa::PcapngEncoder::sectionHeader("", 0).error ==
         alfa::PcapngEncodeError::invalidSnapLength);
  assert(alfa::PcapngEncoder::enhancedPacket(packet, 0, 4).error ==
         alfa::PcapngEncodeError::invalidOriginalLength);
  return 0;
}
