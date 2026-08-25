#include "DriverKitMcuResponseSource.hpp"

#include "DriverKitIoBuffer.hpp"
#include "DriverKitUsbEndpoints.hpp"

#include <DriverKit/IOLib.h>
#include <USBDriverKit/IOUSBHostInterface.h>
#include <USBDriverKit/IOUSBHostPipe.h>
#include <USBDriverKit/USBDriverKitDefs.h>

#include <cstring>

DriverKitMcuResponseSource::DriverKitMcuResponseSource(
    IOUSBHostInterface &usbInterface) noexcept
    : usbInterface_(usbInterface) {}

DriverKitMcuResponseSource::~DriverKitMcuResponseSource() {
  cancel();
  OSSafeReleaseNULL(dataInPipe_);
}

std::error_code DriverKitMcuResponseSource::initialize() {
  if (dataInPipe_ != nullptr) {
    return std::make_error_code(std::errc::operation_in_progress);
  }

  IOUSBHostPipe *pipe = nullptr;
  const kern_return_t result =
      usbInterface_.CopyPipe(alfa::usb::kCommandResponseInEndpoint, &pipe);
  if (result != kIOReturnSuccess || pipe == nullptr) {
    OSSafeReleaseNULL(pipe);
    return result == kIOReturnSuccess
               ? std::make_error_code(std::errc::no_such_device)
               : translateError(result);
  }
  dataInPipe_ = pipe;
  canceled_.store(false, std::memory_order_release);
  return {};
}

std::error_code
DriverKitMcuResponseSource::read(std::span<std::byte> destination,
                                 std::size_t &transferred,
                                 std::uint32_t timeoutMilliseconds) {
  transferred = 0;
  if (canceled_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (dataInPipe_ == nullptr) {
    return std::make_error_code(std::errc::not_connected);
  }
  if (destination.empty() || destination.size() > UINT32_MAX ||
      timeoutMilliseconds == 0) {
    return std::make_error_code(std::errc::invalid_argument);
  }

  DriverKitIoBuffer ioBuffer;
  if (const std::error_code error = ioBuffer.prepare(destination.size())) {
    return error;
  }

  std::uint32_t actual = 0;
  const kern_return_t result = dataInPipe_->IO(
      ioBuffer.memory(), static_cast<std::uint32_t>(destination.size()),
      &actual, timeoutMilliseconds);
  if (result == kIOReturnSuccess) {
    if (actual > destination.size() || actual > ioBuffer.length()) {
      return std::make_error_code(std::errc::message_size);
    }
    if (actual == 0) {
      return std::make_error_code(std::errc::timed_out);
    }
    std::memcpy(destination.data(), ioBuffer.bytes(), actual);
    transferred = actual;
  }
  return translateError(result);
}

void DriverKitMcuResponseSource::cancel() noexcept {
  canceled_.store(true, std::memory_order_release);
  if (dataInPipe_ != nullptr) {
    dataInPipe_->Abort(kIOUSBAbortSynchronous, kIOReturnAborted, nullptr);
  }
}

std::error_code
DriverKitMcuResponseSource::translateError(kern_return_t result) noexcept {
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
  if (result == kIOReturnNoMemory) {
    return std::make_error_code(std::errc::not_enough_memory);
  }
  return std::make_error_code(std::errc::io_error);
}
