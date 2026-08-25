#include "Mt7921BluetoothUsbInterface.hpp"

#include <cassert>

namespace {

alfa::Mt7921BluetoothUsbInterfaceDescriptor makeDescriptor() {
  return alfa::Mt7921BluetoothUsbInterfaceDescriptor{
      0,
      0xe0,
      0x01,
      0x01,
      {{0x81, alfa::Mt7921BluetoothUsbEndpointType::interrupt},
       {0x82, alfa::Mt7921BluetoothUsbEndpointType::bulk},
       {0x02, alfa::Mt7921BluetoothUsbEndpointType::bulk}}};
}

} // namespace

int main() {
  const auto descriptor = makeDescriptor();
  const auto layout = alfa::Mt7921BluetoothUsbInterface::validate(descriptor);
  assert(layout.has_value());
  assert(layout->eventIn == 0x81);
  assert(layout->aclIn == 0x82);
  assert(layout->aclOut == 0x02);

  auto wifiInterface = descriptor;
  wifiInterface.number = 3;
  wifiInterface.interfaceClass = 0xff;
  wifiInterface.interfaceSubclass = 0xff;
  wifiInterface.interfaceProtocol = 0xff;
  assert(!alfa::Mt7921BluetoothUsbInterface::validate(wifiInterface));

  auto scoInterface = descriptor;
  scoInterface.number = 1;
  scoInterface.endpoints.pop_back();
  assert(!alfa::Mt7921BluetoothUsbInterface::validate(scoInterface));

  auto duplicateInput = descriptor;
  duplicateInput.endpoints[2].address = 0x83;
  assert(!alfa::Mt7921BluetoothUsbInterface::validate(duplicateInput));

  auto interruptOutput = descriptor;
  interruptOutput.endpoints[0].address = 0x01;
  assert(!alfa::Mt7921BluetoothUsbInterface::validate(interruptOutput));

  auto endpointZero = descriptor;
  endpointZero.endpoints[2].address = 0;
  assert(!alfa::Mt7921BluetoothUsbInterface::validate(endpointZero));

  auto extraEndpoint = descriptor;
  extraEndpoint.endpoints.push_back(
      {0x83, alfa::Mt7921BluetoothUsbEndpointType::bulk});
  assert(!alfa::Mt7921BluetoothUsbInterface::validate(extraEndpoint));
  return 0;
}
