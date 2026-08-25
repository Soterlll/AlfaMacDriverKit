#include "DriverKitBluetoothUsbIo.hpp"

#include <cstddef>
#include <vector>

DriverKitBluetoothUsbIo::DriverKitBluetoothUsbIo(
    IOUSBHostInterface &usbInterface) noexcept
    : controlTransfer_(usbInterface) {}

bool DriverKitBluetoothUsbIo::controlOut(
    const alfa::Mt7921BluetoothUsbControlRequest &request,
    std::span<const std::byte> data) {
  if (request.length != data.size()) {
    return false;
  }

  const alfa::UsbControlSetup setup{request.requestType, request.request,
                                    request.value, request.index,
                                    request.length};
  std::size_t transferred = 0;
  const std::error_code error =
      controlTransfer_.write(setup, data, transferred);
  return !error && transferred == data.size();
}

std::optional<std::vector<std::byte>> DriverKitBluetoothUsbIo::controlIn(
    const alfa::Mt7921BluetoothUsbControlRequest &request) {
  if (request.length == 0) {
    return std::nullopt;
  }

  std::vector<std::byte> data(request.length);
  const alfa::UsbControlSetup setup{request.requestType, request.request,
                                    request.value, request.index,
                                    request.length};
  std::size_t transferred = 0;
  const std::error_code error = controlTransfer_.read(setup, data, transferred);
  if (error || transferred > data.size()) {
    return std::nullopt;
  }
  data.resize(transferred);
  return data;
}
