#include "Mt7921BluetoothWmt.hpp"

#include "Mt7921BluetoothHci.hpp"

namespace alfa {

namespace {

std::uint8_t byteAt(std::span<const std::byte> data,
                    std::size_t offset) noexcept {
  return std::to_integer<std::uint8_t>(data[offset]);
}

} // namespace

std::optional<std::vector<std::byte>>
Mt7921BluetoothWmt::makeCommand(Mt7921BluetoothWmtOperation operation,
                                std::uint8_t flag,
                                std::span<const std::byte> data) {
  if (data.size() > maximumDataSize) {
    return std::nullopt;
  }

  std::vector<std::byte> parameters;
  parameters.reserve(5 + data.size());
  parameters.push_back(std::byte{1});
  parameters.push_back(static_cast<std::byte>(operation));
  const std::uint16_t wmtLength = static_cast<std::uint16_t>(data.size() + 1);
  parameters.push_back(static_cast<std::byte>(wmtLength));
  parameters.push_back(static_cast<std::byte>(wmtLength >> 8));
  parameters.push_back(static_cast<std::byte>(flag));
  parameters.insert(parameters.end(), data.begin(), data.end());
  return Mt7921BluetoothHci::makeCommand(hciOpcode, parameters);
}

std::optional<Mt7921BluetoothWmtEvent>
Mt7921BluetoothWmt::parseEvent(std::span<const std::byte> packet) {
  if (packet.size() < 7 || byteAt(packet, 0) != eventCode ||
      packet.size() != 2 + byteAt(packet, 1)) {
    return std::nullopt;
  }

  const std::uint16_t wmtLength =
      static_cast<std::uint16_t>(byteAt(packet, 4)) |
      (static_cast<std::uint16_t>(byteAt(packet, 5)) << 8);
  if (wmtLength == 0 || packet.size() != 6 + wmtLength) {
    return std::nullopt;
  }

  return Mt7921BluetoothWmtEvent{
      byteAt(packet, 2),
      static_cast<Mt7921BluetoothWmtOperation>(byteAt(packet, 3)),
      byteAt(packet, 6),
      std::vector<std::byte>(packet.begin() + 7, packet.end())};
}

} // namespace alfa
