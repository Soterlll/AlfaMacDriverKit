#pragma once

#include "Mt7921BluetoothWmt.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace alfa {

struct Mt7921BluetoothUsbControlRequest {
  std::uint8_t requestType;
  std::uint8_t request;
  std::uint16_t value;
  std::uint16_t index;
  std::uint16_t length;
};

class Mt7921BluetoothUsbIo {
public:
  virtual ~Mt7921BluetoothUsbIo() = default;

  virtual bool controlOut(const Mt7921BluetoothUsbControlRequest &request,
                          std::span<const std::byte> data) = 0;
  virtual std::optional<std::vector<std::byte>>
  controlIn(const Mt7921BluetoothUsbControlRequest &request) = 0;
};

class Mt7921BluetoothUsbTransport {
public:
  static constexpr std::size_t maximumWmtEventSize = 64;

  explicit Mt7921BluetoothUsbTransport(Mt7921BluetoothUsbIo &io) noexcept;

  bool sendHciCommand(std::span<const std::byte> command);
  bool sendWmtCommand(Mt7921BluetoothWmtOperation operation, std::uint8_t flag,
                      std::span<const std::byte> data = {});
  std::optional<Mt7921BluetoothWmtEvent> receiveWmtEvent();
  std::optional<std::uint32_t> readRegister(std::uint32_t address);
  std::optional<std::uint32_t> readUhwRegister(std::uint32_t address);
  bool writeUhwRegister(std::uint32_t address, std::uint32_t value);

private:
  std::optional<std::uint32_t> readRegisterWithRequest(std::uint32_t address,
                                                       std::uint8_t requestType,
                                                       std::uint8_t request);

  Mt7921BluetoothUsbIo &io_;
};

} // namespace alfa
