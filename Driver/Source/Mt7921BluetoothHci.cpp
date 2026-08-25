#include "Mt7921BluetoothHci.hpp"

#include <algorithm>
#include <limits>

namespace alfa {

namespace {

constexpr std::uint8_t kCommandCompleteEventCode = 0x0e;
constexpr std::uint8_t kCommandStatusEventCode = 0x0f;

std::uint8_t byteAt(std::span<const std::byte> data,
                    std::size_t offset) noexcept {
  return std::to_integer<std::uint8_t>(data[offset]);
}

std::uint16_t readLittleEndian16(std::span<const std::byte> data,
                                 std::size_t offset) noexcept {
  return static_cast<std::uint16_t>(byteAt(data, offset)) |
         (static_cast<std::uint16_t>(byteAt(data, offset + 1)) << 8);
}

bool isSuccessfulCompletion(const Mt7921BluetoothHciEvent &event,
                            std::uint16_t opcode,
                            std::size_t parameterCount) noexcept {
  return event.kind == Mt7921BluetoothHciEventKind::commandComplete &&
         event.opcode == opcode && event.status.has_value() &&
         *event.status == 0 && event.parameters.size() == parameterCount;
}

} // namespace

std::optional<std::vector<std::byte>>
Mt7921BluetoothHci::makeCommand(std::uint16_t opcode,
                                std::span<const std::byte> parameters) {
  if (parameters.size() > std::numeric_limits<std::uint8_t>::max()) {
    return std::nullopt;
  }

  std::vector<std::byte> command;
  command.reserve(3 + parameters.size());
  command.push_back(static_cast<std::byte>(opcode));
  command.push_back(static_cast<std::byte>(opcode >> 8));
  command.push_back(static_cast<std::byte>(parameters.size()));
  command.insert(command.end(), parameters.begin(), parameters.end());
  return command;
}

std::optional<std::uint16_t>
Mt7921BluetoothHci::commandOpcode(
    std::span<const std::byte> command) noexcept {
  if (command.size() < 3 || command.size() != 3 + byteAt(command, 2)) {
    return std::nullopt;
  }
  return readLittleEndian16(command, 0);
}

bool Mt7921BluetoothHci::isAclPacket(
    std::span<const std::byte> packet) noexcept {
  return packet.size() >= 4 &&
         packet.size() == 4 + readLittleEndian16(packet, 2);
}

std::vector<std::byte> Mt7921BluetoothHci::makeResetCommand() {
  return *makeCommand(resetOpcode);
}

std::vector<std::byte> Mt7921BluetoothHci::makeSetEventMaskCommand() {
  constexpr std::array mask{
      std::byte{0xff}, std::byte{0xe0}, std::byte{0xe4}, std::byte{0x0c},
      std::byte{0x06}, std::byte{0x58}, std::byte{0x3f}, std::byte{0x3c}};
  return *makeCommand(setEventMaskOpcode, mask);
}

std::vector<std::byte> Mt7921BluetoothHci::makeLeSetEventMaskCommand() {
  constexpr std::array mask{std::byte{0xdf}, std::byte{0x1b}, std::byte{0},
                            std::byte{0},    std::byte{0},    std::byte{0},
                            std::byte{0},    std::byte{0}};
  return *makeCommand(leSetEventMaskOpcode, mask);
}

std::vector<std::byte> Mt7921BluetoothHci::makeReadLocalVersionCommand() {
  return *makeCommand(readLocalVersionOpcode);
}

std::vector<std::byte> Mt7921BluetoothHci::makeReadBdAddressCommand() {
  return *makeCommand(readBdAddressOpcode);
}

std::optional<Mt7921BluetoothHciEvent>
Mt7921BluetoothHci::parseEvent(std::span<const std::byte> packet) {
  if (packet.size() < 2 || packet.size() != 2 + byteAt(packet, 1)) {
    return std::nullopt;
  }

  const std::uint8_t eventCode = byteAt(packet, 0);
  if (eventCode == kCommandCompleteEventCode) {
    if (packet.size() < 6) {
      return std::nullopt;
    }
    return Mt7921BluetoothHciEvent{
        Mt7921BluetoothHciEventKind::commandComplete,
        eventCode,
        byteAt(packet, 2),
        readLittleEndian16(packet, 3),
        byteAt(packet, 5),
        std::vector<std::byte>(packet.begin() + 6, packet.end())};
  }

  if (eventCode == kCommandStatusEventCode) {
    if (packet.size() != 6) {
      return std::nullopt;
    }
    return Mt7921BluetoothHciEvent{Mt7921BluetoothHciEventKind::commandStatus,
                                   eventCode,
                                   byteAt(packet, 3),
                                   readLittleEndian16(packet, 4),
                                   byteAt(packet, 2),
                                   {}};
  }

  return Mt7921BluetoothHciEvent{
      Mt7921BluetoothHciEventKind::other,
      eventCode,
      0,
      0,
      std::nullopt,
      std::vector<std::byte>(packet.begin() + 2, packet.end())};
}

std::optional<Mt7921BluetoothLocalVersion>
Mt7921BluetoothHci::parseLocalVersion(
    const Mt7921BluetoothHciEvent &event) noexcept {
  if (!isSuccessfulCompletion(event, readLocalVersionOpcode, 8)) {
    return std::nullopt;
  }

  return Mt7921BluetoothLocalVersion{
      std::to_integer<std::uint8_t>(event.parameters[0]),
      readLittleEndian16(event.parameters, 1),
      std::to_integer<std::uint8_t>(event.parameters[3]),
      readLittleEndian16(event.parameters, 4),
      readLittleEndian16(event.parameters, 6)};
}

std::optional<Mt7921BluetoothAddress> Mt7921BluetoothHci::parseBdAddress(
    const Mt7921BluetoothHciEvent &event) noexcept {
  if (!isSuccessfulCompletion(event, readBdAddressOpcode, 6)) {
    return std::nullopt;
  }

  Mt7921BluetoothAddress address{};
  std::copy(event.parameters.begin(), event.parameters.end(),
            address.littleEndian.begin());
  return address;
}

} // namespace alfa
