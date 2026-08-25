#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace alfa {

enum class PcapngEncodeError : std::uint8_t {
  none,
  invalidSnapLength,
  packetTooLarge,
  invalidOriginalLength,
};

struct PcapngEncodeResult {
  PcapngEncodeError error{PcapngEncodeError::none};
  std::vector<std::byte> bytes;

  explicit operator bool() const noexcept {
    return error == PcapngEncodeError::none;
  }
};

class PcapngEncoder {
public:
  static constexpr std::uint16_t kRadiotapLinkType = 127;
  static constexpr std::uint32_t kDefaultSnapLength = 65'535;

  static PcapngEncodeResult
  sectionHeader(std::string_view interfaceName = "wlan1",
                std::uint32_t snapLength = kDefaultSnapLength);

  static PcapngEncodeResult
  enhancedPacket(std::span<const std::byte> packet,
                 std::uint64_t timestampMicroseconds,
                 std::uint32_t originalLength = 0,
                 std::uint32_t interfaceIdentifier = 0);
};

} // namespace alfa
