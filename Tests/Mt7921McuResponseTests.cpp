#include "Mt7921McuResponse.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

void write32(std::vector<std::byte> &bytes, std::size_t offset,
             std::uint32_t value) {
  bytes[offset] = static_cast<std::byte>(value);
  bytes[offset + 1] = static_cast<std::byte>(value >> 8);
  bytes[offset + 2] = static_cast<std::byte>(value >> 16);
  bytes[offset + 3] = static_cast<std::byte>(value >> 24);
}

std::vector<std::byte> makeResponse(std::uint8_t sequence,
                                    std::uint8_t packetType = 7) {
  std::vector<std::byte> bytes(40);
  write32(bytes, 0, 40U | (static_cast<std::uint32_t>(packetType) << 27));
  bytes[28] = std::byte{0x01};
  bytes[29] = static_cast<std::byte>(sequence);
  bytes[30] = std::byte{0x02};
  bytes[32] = std::byte{0x10};
  bytes[36] = std::byte{0x78};
  bytes[37] = std::byte{0x56};
  bytes[38] = std::byte{0x34};
  bytes[39] = std::byte{0x12};
  return bytes;
}

} // namespace

int main() {
  auto bytes = makeResponse(9);
  const auto matched = alfa::Mt7921McuResponseParser::parse(bytes, 9);
  assert(matched.disposition == alfa::McuResponseDisposition::matched);
  assert(matched.eventId == 0x01);
  assert(matched.sequence == 9);
  assert(matched.option == 0x02);
  assert(matched.extendedEventId == 0x10);
  assert(matched.payload.size() == 4);
  assert(matched.payload[0] == std::byte{0x78});

  const auto mismatch = alfa::Mt7921McuResponseParser::parse(bytes, 8);
  assert(mismatch.disposition ==
         alfa::McuResponseDisposition::sequenceMismatch);
  assert(mismatch.sequence == 9);

  auto unrelatedBytes = makeResponse(9, 2);
  const auto unrelated =
      alfa::Mt7921McuResponseParser::parse(unrelatedBytes, 9);
  assert(unrelated.disposition ==
         alfa::McuResponseDisposition::unrelatedPacket);

  auto unsolicited = makeResponse(9);
  unsolicited[30] = static_cast<std::byte>(
      alfa::Mt7921McuResponseParser::kUnsolicitedEventOption);
  assert(alfa::Mt7921McuResponseParser::parse(unsolicited, 9).disposition ==
         alfa::McuResponseDisposition::unrelatedPacket);
  unsolicited[28] = std::byte{0x27};
  const auto matchedUnsolicited =
      alfa::Mt7921McuResponseParser::parseUnsolicited(unsolicited, 0x27);
  assert(matchedUnsolicited.disposition ==
         alfa::McuResponseDisposition::matched);
  assert(matchedUnsolicited.eventId == 0x27);
  assert(matchedUnsolicited.payload.size() == 4);
  assert(alfa::Mt7921McuResponseParser::parseUnsolicited(unsolicited, 0x28)
             .disposition == alfa::McuResponseDisposition::unrelatedPacket);
  unsolicited[30] = std::byte{0};
  assert(alfa::Mt7921McuResponseParser::parseUnsolicited(unsolicited, 0x27)
             .disposition == alfa::McuResponseDisposition::unrelatedPacket);

  auto legacyCoredump = makeResponse(4);
  legacyCoredump[28] = static_cast<std::byte>(
      alfa::Mt7921McuResponseParser::kLegacyCoredumpEvent);
  assert(alfa::Mt7921McuResponseParser::parse(legacyCoredump, 9).disposition ==
         alfa::McuResponseDisposition::firmwareCoredump);

  auto unifiedCoredump = makeResponse(4);
  unifiedCoredump[28] = static_cast<std::byte>(
      alfa::Mt7921McuResponseParser::kUnifiedCoredumpEvent);
  assert(alfa::Mt7921McuResponseParser::parse(unifiedCoredump, 9).disposition ==
         alfa::McuResponseDisposition::firmwareCoredump);

  const std::vector<std::byte> shortPacket(35);
  assert(alfa::Mt7921McuResponseParser::parse(shortPacket, 9).disposition ==
         alfa::McuResponseDisposition::malformed);
  assert(alfa::Mt7921McuResponseParser::parseUnsolicited(shortPacket, 0x27)
             .disposition == alfa::McuResponseDisposition::malformed);
  assert(alfa::Mt7921McuResponseParser::parse(bytes, 0).disposition ==
         alfa::McuResponseDisposition::malformed);
  assert(alfa::Mt7921McuResponseParser::parse(bytes, 16).disposition ==
         alfa::McuResponseDisposition::malformed);

  write32(bytes, 0, 41U | (7U << 27));
  assert(alfa::Mt7921McuResponseParser::parse(bytes, 9).disposition ==
         alfa::McuResponseDisposition::malformed);
  write32(bytes, 0, 35U | (7U << 27));
  assert(alfa::Mt7921McuResponseParser::parse(bytes, 9).disposition ==
         alfa::McuResponseDisposition::malformed);

  auto normalMcu = makeResponse(4, 8);
  assert(alfa::Mt7921McuResponseParser::parse(normalMcu, 4).disposition ==
         alfa::McuResponseDisposition::unrelatedPacket);
  return 0;
}
