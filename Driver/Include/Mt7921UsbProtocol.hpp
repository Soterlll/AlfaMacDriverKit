#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace alfa {

struct UsbControlSetup {
  std::uint8_t requestType;
  std::uint8_t request;
  std::uint16_t value;
  std::uint16_t index;
  std::uint16_t length;
};

struct Mt7921UsbProtocol {
  static constexpr std::uint8_t kReadExtended = 0x63;
  static constexpr std::uint8_t kWriteExtended = 0x66;
  static constexpr std::uint8_t kVendorReadType = 0xdf;
  static constexpr std::uint8_t kVendorWriteType = 0x5f;
  static constexpr std::uint8_t kPowerOn = 0x04;

  static constexpr UsbControlSetup readRegister(std::uint32_t address) {
    return UsbControlSetup{kVendorReadType, kReadExtended,
                           static_cast<std::uint16_t>(address >> 16),
                           static_cast<std::uint16_t>(address), 4};
  }

  static constexpr UsbControlSetup writeRegister(std::uint32_t address) {
    return UsbControlSetup{kVendorWriteType, kWriteExtended,
                           static_cast<std::uint16_t>(address >> 16),
                           static_cast<std::uint16_t>(address), 4};
  }

  static constexpr UsbControlSetup powerOnMcu() {
    return UsbControlSetup{kVendorWriteType, kPowerOn, 0, 1, 0};
  }

  static constexpr std::array<std::byte, 4>
  encodeRegisterValue(std::uint32_t value) {
    return {static_cast<std::byte>(value), static_cast<std::byte>(value >> 8),
            static_cast<std::byte>(value >> 16),
            static_cast<std::byte>(value >> 24)};
  }

  static constexpr std::uint32_t
  decodeRegisterValue(const std::array<std::byte, 4> &bytes) {
    return std::to_integer<std::uint32_t>(bytes[0]) |
           (std::to_integer<std::uint32_t>(bytes[1]) << 8) |
           (std::to_integer<std::uint32_t>(bytes[2]) << 16) |
           (std::to_integer<std::uint32_t>(bytes[3]) << 24);
  }
};

} // namespace alfa
