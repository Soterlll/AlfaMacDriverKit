#include "Mt7921McuResponse.hpp"

namespace alfa {
namespace {

std::uint32_t readLittleEndian32(std::span<const std::byte> bytes,
                                 std::size_t offset) {
  return std::to_integer<std::uint32_t>(bytes[offset]) |
         (std::to_integer<std::uint32_t>(bytes[offset + 1]) << 8) |
         (std::to_integer<std::uint32_t>(bytes[offset + 2]) << 16) |
         (std::to_integer<std::uint32_t>(bytes[offset + 3]) << 24);
}

McuResponse result(McuResponseDisposition disposition) {
  return McuResponse{disposition, 0, 0, 0, 0, {}};
}

} // namespace

McuResponse
Mt7921McuResponseParser::parse(std::span<const std::byte> packet,
                               std::uint8_t expectedSequence) noexcept {
  if (expectedSequence == 0 || expectedSequence > 15 ||
      packet.size() < kHeaderSize) {
    return result(McuResponseDisposition::malformed);
  }

  const std::uint32_t descriptorWord0 = readLittleEndian32(packet, 0);
  const std::size_t packetLength = descriptorWord0 & 0xffffU;
  if (packetLength < kHeaderSize || packetLength > packet.size()) {
    return result(McuResponseDisposition::malformed);
  }

  const std::uint8_t packetType =
      static_cast<std::uint8_t>((descriptorWord0 >> 27) & 0x1fU);
  if (packetType != 7) {
    return result(McuResponseDisposition::unrelatedPacket);
  }

  const std::uint8_t eventId = std::to_integer<std::uint8_t>(packet[28]);
  if (eventId == kLegacyCoredumpEvent || eventId == kUnifiedCoredumpEvent) {
    return result(McuResponseDisposition::firmwareCoredump);
  }

  const std::uint8_t option = std::to_integer<std::uint8_t>(packet[30]);
  if ((option & kUnsolicitedEventOption) != 0) {
    return result(McuResponseDisposition::unrelatedPacket);
  }

  const std::uint8_t sequence = std::to_integer<std::uint8_t>(packet[29]);
  if (sequence != expectedSequence) {
    McuResponse response = result(McuResponseDisposition::sequenceMismatch);
    response.sequence = sequence;
    return response;
  }

  return McuResponse{
      McuResponseDisposition::matched,
      eventId,
      sequence,
      option,
      std::to_integer<std::uint8_t>(packet[32]),
      packet.subspan(kHeaderSize, packetLength - kHeaderSize),
  };
}

McuResponse Mt7921McuResponseParser::parseUnsolicited(
    std::span<const std::byte> packet, std::uint8_t expectedEventId) noexcept {
  if (packet.size() < kHeaderSize) {
    return result(McuResponseDisposition::malformed);
  }

  const std::uint32_t descriptorWord0 = readLittleEndian32(packet, 0);
  const std::size_t packetLength = descriptorWord0 & 0xffffU;
  if (packetLength < kHeaderSize || packetLength > packet.size()) {
    return result(McuResponseDisposition::malformed);
  }

  const std::uint8_t packetType =
      static_cast<std::uint8_t>((descriptorWord0 >> 27) & 0x1fU);
  if (packetType != 7) {
    return result(McuResponseDisposition::unrelatedPacket);
  }

  const std::uint8_t eventId = std::to_integer<std::uint8_t>(packet[28]);
  if (eventId == kLegacyCoredumpEvent || eventId == kUnifiedCoredumpEvent) {
    return result(McuResponseDisposition::firmwareCoredump);
  }

  const std::uint8_t option = std::to_integer<std::uint8_t>(packet[30]);
  if ((option & kUnsolicitedEventOption) == 0 || eventId != expectedEventId) {
    return result(McuResponseDisposition::unrelatedPacket);
  }

  return McuResponse{
      McuResponseDisposition::matched,
      eventId,
      std::to_integer<std::uint8_t>(packet[29]),
      option,
      std::to_integer<std::uint8_t>(packet[32]),
      packet.subspan(kHeaderSize, packetLength - kHeaderSize),
  };
}

} // namespace alfa
