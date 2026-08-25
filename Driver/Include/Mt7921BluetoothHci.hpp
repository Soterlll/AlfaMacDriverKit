#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace alfa {

enum class Mt7921BluetoothHciEventKind : std::uint8_t {
  commandComplete,
  commandStatus,
  other,
};

struct Mt7921BluetoothHciEvent {
  Mt7921BluetoothHciEventKind kind;
  std::uint8_t eventCode;
  std::uint8_t availableCommandPackets;
  std::uint16_t opcode;
  std::optional<std::uint8_t> status;
  std::vector<std::byte> parameters;
};

struct Mt7921BluetoothLocalVersion {
  std::uint8_t hciVersion;
  std::uint16_t hciRevision;
  std::uint8_t lmpVersion;
  std::uint16_t manufacturer;
  std::uint16_t lmpSubversion;
};

struct Mt7921BluetoothAddress {
  std::array<std::byte, 6> littleEndian;
};

class Mt7921BluetoothHci {
public:
  static constexpr std::uint16_t resetOpcode = 0x0c03;
  static constexpr std::uint16_t setEventMaskOpcode = 0x0c01;
  static constexpr std::uint16_t readLocalVersionOpcode = 0x1001;
  static constexpr std::uint16_t readBdAddressOpcode = 0x1009;
  static constexpr std::uint16_t leSetEventMaskOpcode = 0x2001;

  static std::optional<std::vector<std::byte>>
  makeCommand(std::uint16_t opcode, std::span<const std::byte> parameters = {});
  static std::optional<std::uint16_t>
  commandOpcode(std::span<const std::byte> command) noexcept;
  static bool isAclPacket(std::span<const std::byte> packet) noexcept;
  static std::vector<std::byte> makeResetCommand();
  static std::vector<std::byte> makeSetEventMaskCommand();
  static std::vector<std::byte> makeLeSetEventMaskCommand();
  static std::vector<std::byte> makeReadLocalVersionCommand();
  static std::vector<std::byte> makeReadBdAddressCommand();

  static std::optional<Mt7921BluetoothHciEvent>
  parseEvent(std::span<const std::byte> packet);
  static std::optional<Mt7921BluetoothLocalVersion>
  parseLocalVersion(const Mt7921BluetoothHciEvent &event) noexcept;
  static std::optional<Mt7921BluetoothAddress>
  parseBdAddress(const Mt7921BluetoothHciEvent &event) noexcept;
};

} // namespace alfa
