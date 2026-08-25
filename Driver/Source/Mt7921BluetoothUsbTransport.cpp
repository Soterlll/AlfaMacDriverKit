#include "Mt7921BluetoothUsbTransport.hpp"

#include <array>

namespace alfa {

namespace {

constexpr std::uint8_t kHostToDeviceClassDevice = 0x20;
constexpr std::uint8_t kDeviceToHostVendorDevice = 0xc0;
constexpr std::uint8_t kDeviceToHostUhw = 0xde;
constexpr std::uint8_t kHostToDeviceUhw = 0x5e;

std::uint8_t byteAt(std::span<const std::byte> data,
                    std::size_t offset) noexcept {
  return std::to_integer<std::uint8_t>(data[offset]);
}

std::uint32_t readLittleEndian32(std::span<const std::byte> data) noexcept {
  return static_cast<std::uint32_t>(byteAt(data, 0)) |
         (static_cast<std::uint32_t>(byteAt(data, 1)) << 8) |
         (static_cast<std::uint32_t>(byteAt(data, 2)) << 16) |
         (static_cast<std::uint32_t>(byteAt(data, 3)) << 24);
}

} // namespace

Mt7921BluetoothUsbTransport::Mt7921BluetoothUsbTransport(
    Mt7921BluetoothUsbIo &io) noexcept
    : io_(io) {}

bool Mt7921BluetoothUsbTransport::sendHciCommand(
    std::span<const std::byte> command) {
  if (command.size() < 3 || command.size() != 3 + byteAt(command, 2)) {
    return false;
  }

  const auto length = static_cast<std::uint16_t>(command.size());
  return io_.controlOut(
      Mt7921BluetoothUsbControlRequest{kHostToDeviceClassDevice, 0, 0, 0,
                                       length},
      command);
}

bool Mt7921BluetoothUsbTransport::sendWmtCommand(
    Mt7921BluetoothWmtOperation operation, std::uint8_t flag,
    std::span<const std::byte> data) {
  const auto command = Mt7921BluetoothWmt::makeCommand(operation, flag, data);
  return command.has_value() && sendHciCommand(*command);
}

std::optional<Mt7921BluetoothWmtEvent>
Mt7921BluetoothUsbTransport::receiveWmtEvent() {
  const auto packet = io_.controlIn(Mt7921BluetoothUsbControlRequest{
      kDeviceToHostVendorDevice, 1, 48, 0,
      static_cast<std::uint16_t>(maximumWmtEventSize)});
  if (!packet || packet->size() > maximumWmtEventSize) {
    return std::nullopt;
  }
  return Mt7921BluetoothWmt::parseEvent(*packet);
}

std::optional<std::uint32_t>
Mt7921BluetoothUsbTransport::readRegister(std::uint32_t address) {
  return readRegisterWithRequest(address, kDeviceToHostVendorDevice, 0x63);
}

std::optional<std::uint32_t>
Mt7921BluetoothUsbTransport::readUhwRegister(std::uint32_t address) {
  return readRegisterWithRequest(address, kDeviceToHostUhw, 0x01);
}

bool Mt7921BluetoothUsbTransport::writeUhwRegister(std::uint32_t address,
                                                   std::uint32_t value) {
  const std::array data{
      static_cast<std::byte>(value), static_cast<std::byte>(value >> 8),
      static_cast<std::byte>(value >> 16), static_cast<std::byte>(value >> 24)};
  return io_.controlOut(
      Mt7921BluetoothUsbControlRequest{
          kHostToDeviceUhw, 0x02, static_cast<std::uint16_t>(address >> 16),
          static_cast<std::uint16_t>(address),
          static_cast<std::uint16_t>(data.size())},
      data);
}

std::optional<std::uint32_t>
Mt7921BluetoothUsbTransport::readRegisterWithRequest(std::uint32_t address,
                                                     std::uint8_t requestType,
                                                     std::uint8_t request) {
  const auto data = io_.controlIn(Mt7921BluetoothUsbControlRequest{
      requestType, request, static_cast<std::uint16_t>(address >> 16),
      static_cast<std::uint16_t>(address), 4});
  if (!data || data->size() != 4) {
    return std::nullopt;
  }
  return readLittleEndian32(*data);
}

} // namespace alfa
