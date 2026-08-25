#include "DriverKitUsbControlTransfer.hpp"

#include "DriverKitIoBuffer.hpp"

#include <DriverKit/IOLib.h>
#include <USBDriverKit/IOUSBHostInterface.h>

#include <cstring>

namespace {

constexpr std::uint32_t kControlTimeoutMilliseconds = 500;

} // namespace

DriverKitUsbControlTransfer::DriverKitUsbControlTransfer(
    IOUSBHostInterface &usbInterface) noexcept
    : usbInterface_(usbInterface) {}

std::error_code
DriverKitUsbControlTransfer::read(const alfa::UsbControlSetup &setup,
                                  std::span<std::byte> buffer,
                                  std::size_t &transferred) {
  transferred = 0;
  if (setup.length != buffer.size()) {
    return std::make_error_code(std::errc::invalid_argument);
  }

  DriverKitIoBuffer ioBuffer;
  if (const std::error_code error = ioBuffer.prepare(buffer.size())) {
    return error;
  }

  uint16_t actual = 0;
  const kern_return_t result = usbInterface_.DeviceRequest(
      setup.requestType, setup.request, setup.value, setup.index, setup.length,
      ioBuffer.memory(), &actual, kControlTimeoutMilliseconds);
  if (result == kIOReturnSuccess && actual > buffer.size()) {
    return std::make_error_code(std::errc::message_size);
  }
  if (result == kIOReturnSuccess) {
    std::memcpy(buffer.data(), ioBuffer.bytes(), actual);
    transferred = actual;
  }
  return translateError(result);
}

std::error_code
DriverKitUsbControlTransfer::write(const alfa::UsbControlSetup &setup,
                                   std::span<const std::byte> buffer,
                                   std::size_t &transferred) {
  transferred = 0;
  if (setup.length != buffer.size()) {
    return std::make_error_code(std::errc::invalid_argument);
  }

  if (buffer.empty()) {
    uint16_t actual = 0;
    const kern_return_t result = usbInterface_.DeviceRequest(
        setup.requestType, setup.request, setup.value, setup.index, 0, nullptr,
        &actual, kControlTimeoutMilliseconds);
    if (result == kIOReturnSuccess) {
      transferred = actual;
    }
    return translateError(result);
  }

  DriverKitIoBuffer ioBuffer;
  if (const std::error_code error = ioBuffer.prepare(buffer.size())) {
    return error;
  }
  std::memcpy(ioBuffer.bytes(), buffer.data(), buffer.size());

  uint16_t actual = 0;
  const kern_return_t result = usbInterface_.DeviceRequest(
      setup.requestType, setup.request, setup.value, setup.index, setup.length,
      ioBuffer.memory(), &actual, kControlTimeoutMilliseconds);
  if (result == kIOReturnSuccess && actual > buffer.size()) {
    return std::make_error_code(std::errc::message_size);
  }
  if (result == kIOReturnSuccess) {
    transferred = actual;
  }
  return translateError(result);
}

void DriverKitUsbControlTransfer::waitBeforeRetry() noexcept { IOSleep(5); }

void DriverKitUsbControlTransfer::waitBeforeRegisterPoll() noexcept {
  IODelay(10);
}

void DriverKitUsbControlTransfer::waitMicroseconds(
    std::uint32_t microseconds) noexcept {
  IODelay(microseconds);
}

void DriverKitUsbControlTransfer::waitMilliseconds(
    std::uint32_t milliseconds) noexcept {
  IOSleep(milliseconds);
}

std::error_code
DriverKitUsbControlTransfer::translateError(kern_return_t result) noexcept {
  if (result == kIOReturnSuccess) {
    return {};
  }
  if (result == kIOReturnTimeout) {
    return std::make_error_code(std::errc::timed_out);
  }
  if (result == kIOReturnAborted) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (result == kIOReturnNoDevice || result == kIOReturnNotOpen) {
    return std::make_error_code(std::errc::not_connected);
  }
  return std::make_error_code(std::errc::io_error);
}
