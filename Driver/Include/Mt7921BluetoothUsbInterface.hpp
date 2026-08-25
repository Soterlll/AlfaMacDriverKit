#pragma once

#include <cstdint>
#include <optional>
#include <vector>

namespace alfa {

enum class Mt7921BluetoothUsbEndpointType : std::uint8_t {
  control = 0,
  isochronous = 1,
  bulk = 2,
  interrupt = 3,
};

struct Mt7921BluetoothUsbEndpointDescriptor {
  std::uint8_t address;
  Mt7921BluetoothUsbEndpointType type;
};

struct Mt7921BluetoothUsbInterfaceDescriptor {
  std::uint8_t number;
  std::uint8_t interfaceClass;
  std::uint8_t interfaceSubclass;
  std::uint8_t interfaceProtocol;
  std::vector<Mt7921BluetoothUsbEndpointDescriptor> endpoints;
};

struct Mt7921BluetoothUsbEndpointLayout {
  std::uint8_t eventIn;
  std::uint8_t aclIn;
  std::uint8_t aclOut;
};

class Mt7921BluetoothUsbInterface {
public:
  static std::optional<Mt7921BluetoothUsbEndpointLayout>
  validate(const Mt7921BluetoothUsbInterfaceDescriptor &descriptor) noexcept;
};

} // namespace alfa
