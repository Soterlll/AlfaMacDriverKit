#include "Mt7921FirmwareProtocol.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

std::uint32_t read32(const std::vector<std::byte> &bytes, std::size_t offset) {
  return std::to_integer<std::uint32_t>(bytes[offset]) |
         (std::to_integer<std::uint32_t>(bytes[offset + 1]) << 8) |
         (std::to_integer<std::uint32_t>(bytes[offset + 2]) << 16) |
         (std::to_integer<std::uint32_t>(bytes[offset + 3]) << 24);
}

} // namespace

int main() {
  const auto region = alfa::Mt7921FirmwareProtocol::regionPayload(
      0x00900000, 0x00001234,
      alfa::Mt7921FirmwareProtocol::kDownloadNeedsResponse);
  assert(region[0] == std::byte{0x00});
  assert(region[2] == std::byte{0x90});
  assert(region[4] == std::byte{0x34});
  assert(region[5] == std::byte{0x12});
  assert(region[11] == std::byte{0x80});

  const auto command = alfa::Mt7921FirmwareProtocol::encodeCommand(
      alfa::Mt7921FirmwareProtocol::kPatchStartRequest, 15, region);
  assert(command);
  assert(command->route == alfa::FirmwarePacketRoute::mcuCommand);
  assert(command->bytes.size() == 84);
  assert(read32(command->bytes, 0) == 76);
  const std::uint32_t txDescriptorWord0 = read32(command->bytes, 4);
  assert((txDescriptorWord0 & 0xffffU) == 76);
  assert(((txDescriptorWord0 >> 23) & 0x3U) == 2);
  assert(((txDescriptorWord0 >> 25) & 0x7fU) == 0x20);
  assert(read32(command->bytes, 8) == ((1U << 16) | (1U << 31)));
  assert(command->bytes[36] == std::byte{44});
  assert(command->bytes[38] == std::byte{0x00});
  assert(command->bytes[39] == std::byte{0x80});
  assert(command->bytes[40] == std::byte{0x05});
  assert(command->bytes[41] == std::byte{0xa0});
  assert(command->bytes[42] == std::byte{3});
  assert(command->bytes[43] == std::byte{15});
  assert(command->bytes[68] == region[0]);
  assert(command->bytes[79] == region[11]);
  assert(command->bytes[80] == std::byte{0});
  assert(command->bytes[83] == std::byte{0});

  const std::array<std::byte, 4> runtimePayload{
      std::byte{1}, std::byte{2}, std::byte{3}, std::byte{4}};
  const auto ce = alfa::Mt7921FirmwareProtocol::encodeRuntimeCommand(
      {alfa::Mt7921RuntimeCommandKind::ce, 0x0a, false}, 4,
      runtimePayload, false);
  assert(ce);
  assert(ce->bytes[40] == std::byte{0x0a});
  assert(ce->bytes[42] == std::byte{1});
  assert(ce->bytes[43] == std::byte{4});
  assert(ce->bytes[68] == runtimePayload[0]);

  const auto extended =
      alfa::Mt7921FirmwareProtocol::encodeRuntimeCommand(
          {alfa::Mt7921RuntimeCommandKind::extended, 0x4e, false},
          5, runtimePayload, true);
  assert(extended);
  assert(extended->bytes[40] == std::byte{0xed});
  assert(extended->bytes[42] == std::byte{1});
  assert(extended->bytes[45] == std::byte{0x4e});
  assert(extended->bytes[47] == std::byte{1});

  const auto unified =
      alfa::Mt7921FirmwareProtocol::encodeRuntimeCommand(
          {alfa::Mt7921RuntimeCommandKind::unified, 0x24, false},
          6, runtimePayload, true);
  assert(unified);
  assert(unified->bytes.size() == 60);
  assert(read32(unified->bytes, 0) == 52);
  assert(unified->bytes[36] == std::byte{20});
  assert(unified->bytes[38] == std::byte{0x24});
  assert(unified->bytes[41] == std::byte{0xa0});
  assert(unified->bytes[43] == std::byte{6});
  assert(unified->bytes[47] == std::byte{7});
  assert(unified->bytes[52] == runtimePayload[0]);
  assert(unified->bytes[55] == runtimePayload[3]);
  assert(!alfa::Mt7921FirmwareProtocol::encodeRuntimeCommand(
      {alfa::Mt7921RuntimeCommandKind::extended, 0x100, false}, 1,
      {}, true));

  assert(!alfa::Mt7921FirmwareProtocol::encodeCommand(
      1, 0, std::span<const std::byte>{}));
  assert(!alfa::Mt7921FirmwareProtocol::encodeCommand(
      1, 16, std::span<const std::byte>{}));
  const std::vector<std::byte> oversizedCommand(UINT16_MAX - 63);
  assert(!alfa::Mt7921FirmwareProtocol::encodeCommand(1, 1, oversizedCommand));

  const std::array<std::byte, 5> firmware{
      std::byte{1}, std::byte{2}, std::byte{3}, std::byte{4}, std::byte{5}};
  const auto scatter = alfa::Mt7921FirmwareProtocol::encodeScatter(firmware);
  assert(scatter);
  assert(scatter->route == alfa::FirmwarePacketRoute::firmwareScatter);
  assert(scatter->bytes.size() == 16);
  assert(read32(scatter->bytes, 0) == 5);
  assert(scatter->bytes[4] == std::byte{1});
  assert(scatter->bytes[8] == std::byte{5});
  assert(scatter->bytes[9] == std::byte{0});
  assert(scatter->bytes[15] == std::byte{0});

  assert(!alfa::Mt7921FirmwareProtocol::encodeScatter({}));
  const std::vector<std::byte> oversized(4097);
  assert(!alfa::Mt7921FirmwareProtocol::encodeScatter(oversized));

  const auto acquire =
      alfa::Mt7921FirmwareProtocol::patchSemaphorePayload(true);
  const auto release =
      alfa::Mt7921FirmwareProtocol::patchSemaphorePayload(false);
  assert(acquire[0] == std::byte{1});
  assert(release[0] == std::byte{0});

  const auto start =
      alfa::Mt7921FirmwareProtocol::firmwareStartPayload(0x00123456, true);
  assert(start[0] == std::byte{1});
  assert(start[4] == std::byte{0x56});
  assert(start[6] == std::byte{0x12});
  return 0;
}
