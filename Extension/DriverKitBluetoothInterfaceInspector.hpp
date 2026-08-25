#pragma once

#include "../Driver/Include/Mt7921BluetoothUsbInterface.hpp"

#include <optional>

class IOUSBHostInterface;

class DriverKitBluetoothInterfaceInspector {
public:
  static std::optional<alfa::Mt7921BluetoothUsbEndpointLayout>
  inspect(IOUSBHostInterface &usbInterface);
};
