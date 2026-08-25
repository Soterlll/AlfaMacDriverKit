#include "DriverKitBluetoothInterfaceInspector.hpp"

#include <USBDriverKit/AppleUSBDescriptorParsing.h>
#include <USBDriverKit/IOUSBHostInterface.h>
#include <USBDriverKit/USBDriverKitDefs.h>

#include <vector>

std::optional<alfa::Mt7921BluetoothUsbEndpointLayout>
DriverKitBluetoothInterfaceInspector::inspect(
    IOUSBHostInterface &usbInterface) {
  const IOUSBConfigurationDescriptor *configuration =
      usbInterface.CopyConfigurationDescriptor();
  if (configuration == nullptr) {
    return std::nullopt;
  }

  const IOUSBInterfaceDescriptor *interfaceDescriptor =
      usbInterface.GetInterfaceDescriptor(configuration);
  if (interfaceDescriptor == nullptr) {
    IOUSBHostFreeDescriptor(configuration);
    return std::nullopt;
  }

  alfa::Mt7921BluetoothUsbInterfaceDescriptor descriptor{
      interfaceDescriptor->bInterfaceNumber,
      interfaceDescriptor->bInterfaceClass,
      interfaceDescriptor->bInterfaceSubClass,
      interfaceDescriptor->bInterfaceProtocol,
      {}};
  descriptor.endpoints.reserve(interfaceDescriptor->bNumEndpoints);

  const IOUSBEndpointDescriptor *endpoint = nullptr;
  while ((endpoint = IOUSBGetNextEndpointDescriptor(
              configuration, interfaceDescriptor,
              reinterpret_cast<const IOUSBDescriptorHeader *>(endpoint))) !=
         nullptr) {
    const std::uint8_t type = IOUSBGetEndpointType(endpoint);
    if (type > static_cast<std::uint8_t>(
                   alfa::Mt7921BluetoothUsbEndpointType::interrupt)) {
      IOUSBHostFreeDescriptor(configuration);
      return std::nullopt;
    }
    descriptor.endpoints.push_back(alfa::Mt7921BluetoothUsbEndpointDescriptor{
        IOUSBGetEndpointAddress(endpoint),
        static_cast<alfa::Mt7921BluetoothUsbEndpointType>(type)});
  }

  const bool countMatches =
      descriptor.endpoints.size() == interfaceDescriptor->bNumEndpoints;
  IOUSBHostFreeDescriptor(configuration);
  return countMatches ? alfa::Mt7921BluetoothUsbInterface::validate(descriptor)
                      : std::nullopt;
}
