#pragma once

#include "Mt7921UsbProtocol.hpp"

#include <cstdint>

namespace alfa {

struct Mt7921UhwProtocol {
  static constexpr std::uint8_t kRead = 0x01;
  static constexpr std::uint8_t kWrite = 0x02;
  static constexpr std::uint8_t kVendorReadType = 0xde;
  static constexpr std::uint8_t kVendorWriteType = 0x5e;

  static constexpr UsbControlSetup readRegister(std::uint32_t address) {
    return UsbControlSetup{kVendorReadType, kRead,
                           static_cast<std::uint16_t>(address >> 16),
                           static_cast<std::uint16_t>(address), 4};
  }

  static constexpr UsbControlSetup writeRegister(std::uint32_t address) {
    return UsbControlSetup{kVendorWriteType, kWrite,
                           static_cast<std::uint16_t>(address >> 16),
                           static_cast<std::uint16_t>(address), 4};
  }
};

} // namespace alfa
