#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace alfa {

enum class Mt7921BluetoothWmtOperation : std::uint8_t {
  patchDownload = 0x01,
  functionControl = 0x06,
  reset = 0x07,
  registerAccess = 0x08,
  semaphore = 0x17,
};

enum class Mt7921BluetoothWmtChunkPosition : std::uint8_t {
  first = 1,
  middle = 2,
  last = 3,
};

struct Mt7921BluetoothWmtEvent {
  std::uint8_t direction;
  Mt7921BluetoothWmtOperation operation;
  std::uint8_t flag;
  std::vector<std::byte> data;
};

class Mt7921BluetoothWmt {
public:
  static constexpr std::uint16_t hciOpcode = 0xfc6f;
  static constexpr std::size_t maximumDataSize = 250;
  static constexpr std::uint8_t eventCode = 0xe4;

  static std::optional<std::vector<std::byte>>
  makeCommand(Mt7921BluetoothWmtOperation operation, std::uint8_t flag,
              std::span<const std::byte> data = {});

  static std::optional<Mt7921BluetoothWmtEvent>
  parseEvent(std::span<const std::byte> packet);
};

} // namespace alfa
