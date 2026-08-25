#include "Mt7921BluetoothUsbInterface.hpp"

namespace alfa {

std::optional<Mt7921BluetoothUsbEndpointLayout>
Mt7921BluetoothUsbInterface::validate(
    const Mt7921BluetoothUsbInterfaceDescriptor &descriptor) noexcept {
  constexpr std::uint8_t kBluetoothInterfaceClass = 0xe0;
  constexpr std::uint8_t kBluetoothInterfaceSubclass = 0x01;
  constexpr std::uint8_t kBluetoothInterfaceProtocol = 0x01;
  constexpr std::uint8_t kDirectionIn = 0x80;
  constexpr std::uint8_t kEndpointNumberMask = 0x0f;

  if (descriptor.number != 0 ||
      descriptor.interfaceClass != kBluetoothInterfaceClass ||
      descriptor.interfaceSubclass != kBluetoothInterfaceSubclass ||
      descriptor.interfaceProtocol != kBluetoothInterfaceProtocol ||
      descriptor.endpoints.size() != 3) {
    return std::nullopt;
  }

  Mt7921BluetoothUsbEndpointLayout layout{};
  bool hasEventIn = false;
  bool hasAclIn = false;
  bool hasAclOut = false;
  for (const Mt7921BluetoothUsbEndpointDescriptor &endpoint :
       descriptor.endpoints) {
    if ((endpoint.address & kEndpointNumberMask) == 0) {
      return std::nullopt;
    }
    const bool input = (endpoint.address & kDirectionIn) != 0;
    if (endpoint.type == Mt7921BluetoothUsbEndpointType::interrupt && input &&
        !hasEventIn) {
      layout.eventIn = endpoint.address;
      hasEventIn = true;
    } else if (endpoint.type == Mt7921BluetoothUsbEndpointType::bulk && input &&
               !hasAclIn) {
      layout.aclIn = endpoint.address;
      hasAclIn = true;
    } else if (endpoint.type == Mt7921BluetoothUsbEndpointType::bulk &&
               !input && !hasAclOut) {
      layout.aclOut = endpoint.address;
      hasAclOut = true;
    } else {
      return std::nullopt;
    }
  }

  return hasEventIn && hasAclIn && hasAclOut
             ? std::optional<Mt7921BluetoothUsbEndpointLayout>{layout}
             : std::nullopt;
}

} // namespace alfa
