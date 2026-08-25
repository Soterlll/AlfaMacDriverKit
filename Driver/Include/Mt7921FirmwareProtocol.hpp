#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace alfa {

enum class FirmwarePacketRoute : std::uint8_t {
  mcuCommand,
  firmwareScatter,
};

struct EncodedFirmwarePacket {
  FirmwarePacketRoute route;
  std::vector<std::byte> bytes;
};

enum class Mt7921RuntimeCommandKind : std::uint8_t {
  ce,
  extended,
  unified,
};

struct Mt7921RuntimeCommand {
  Mt7921RuntimeCommandKind kind{Mt7921RuntimeCommandKind::ce};
  std::uint16_t identifier{0};
  bool query{false};
};

class Mt7921FirmwareProtocol {
public:
  static constexpr std::uint8_t kTargetAddressLengthRequest = 0x01;
  static constexpr std::uint8_t kFirmwareStartRequest = 0x02;
  static constexpr std::uint8_t kPatchStartRequest = 0x05;
  static constexpr std::uint8_t kPatchFinishRequest = 0x07;
  static constexpr std::uint8_t kPatchSemaphoreControl = 0x10;
  static constexpr std::uint32_t kDownloadNeedsResponse = 1U << 31;
  static constexpr std::uint32_t kFirmwareStartOverride = 1U;
  static constexpr std::size_t kMaximumScatterLength = 4096;

  static std::optional<EncodedFirmwarePacket>
  encodeCommand(std::uint8_t command, std::uint8_t sequence,
                std::span<const std::byte> payload);

  static std::optional<EncodedFirmwarePacket>
  encodeRuntimeCommand(Mt7921RuntimeCommand command,
                       std::uint8_t sequence,
                       std::span<const std::byte> payload,
                       bool requestResponse);

  static std::optional<EncodedFirmwarePacket>
  encodeScatter(std::span<const std::byte> firmware);

  static std::array<std::byte, 4> patchSemaphorePayload(bool acquire);
  static std::array<std::byte, 12> regionPayload(std::uint32_t address,
                                                 std::uint32_t length,
                                                 std::uint32_t mode);
  static std::array<std::byte, 4> patchFinishPayload();
  static std::array<std::byte, 8> firmwareStartPayload(std::uint32_t address,
                                                       bool overrideAddress);
};

} // namespace alfa
