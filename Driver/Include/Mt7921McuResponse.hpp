#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace alfa {

enum class McuResponseDisposition : std::uint8_t {
  malformed,
  unrelatedPacket,
  sequenceMismatch,
  firmwareCoredump,
  matched,
};

struct McuResponse {
  McuResponseDisposition disposition;
  std::uint8_t eventId;
  std::uint8_t sequence;
  std::uint8_t option;
  std::uint8_t extendedEventId;
  std::span<const std::byte> payload;
};

class Mt7921McuResponseParser {
public:
  static constexpr std::size_t kHeaderSize = 36;
  static constexpr std::uint8_t kUnsolicitedEventOption = 1U << 2;
  static constexpr std::uint8_t kLegacyCoredumpEvent = 0xf0;
  static constexpr std::uint8_t kUnifiedCoredumpEvent = 0x0a;

  static McuResponse parse(std::span<const std::byte> packet,
                           std::uint8_t expectedSequence) noexcept;
  static McuResponse parseUnsolicited(std::span<const std::byte> packet,
                                      std::uint8_t expectedEventId) noexcept;
};

} // namespace alfa
