#pragma once

#include <DriverKit/IOBufferMemoryDescriptor.h>
#include <DriverKit/IOLib.h>
#include <DriverKit/IOMemoryMap.h>

#include <cstddef>
#include <cstdint>
#include <system_error>

class DriverKitIoBuffer final {
public:
  DriverKitIoBuffer() = default;
  ~DriverKitIoBuffer() { reset(); }

  DriverKitIoBuffer(const DriverKitIoBuffer &) = delete;
  DriverKitIoBuffer &operator=(const DriverKitIoBuffer &) = delete;

  std::error_code prepare(std::size_t length) noexcept {
    if (memory_ != nullptr || mapping_ != nullptr || length == 0) {
      return std::make_error_code(std::errc::invalid_argument);
    }

    kern_return_t result = IOBufferMemoryDescriptor::Create(
        kIOMemoryDirectionOutIn, length, 0, &memory_);
    if (result != kIOReturnSuccess || memory_ == nullptr) {
      reset();
      return result == kIOReturnNoMemory
                 ? std::make_error_code(std::errc::not_enough_memory)
                 : std::make_error_code(std::errc::io_error);
    }

    result = memory_->SetLength(length);
    if (result == kIOReturnSuccess) {
      result = memory_->CreateMapping(0, 0, 0, 0, 0, &mapping_);
    }
    if (result != kIOReturnSuccess || mapping_ == nullptr) {
      reset();
      return result == kIOReturnNoMemory
                 ? std::make_error_code(std::errc::not_enough_memory)
                 : std::make_error_code(std::errc::bad_address);
    }

    const std::uint64_t address = mapping_->GetAddress();
    const std::uint64_t mappedLength = mapping_->GetLength();
    if (address == 0 || mappedLength < length ||
        mappedLength > static_cast<std::uint64_t>(SIZE_MAX)) {
      reset();
      return std::make_error_code(std::errc::bad_address);
    }

    bytes_ =
        reinterpret_cast<std::byte *>(static_cast<std::uintptr_t>(address));
    length_ = static_cast<std::size_t>(mappedLength);
    return {};
  }

  void reset() noexcept {
    bytes_ = nullptr;
    length_ = 0;
    OSSafeReleaseNULL(mapping_);
    OSSafeReleaseNULL(memory_);
  }

  [[nodiscard]] IOBufferMemoryDescriptor *memory() const noexcept {
    return memory_;
  }

  [[nodiscard]] std::byte *bytes() const noexcept { return bytes_; }

  [[nodiscard]] std::size_t length() const noexcept { return length_; }

private:
  IOBufferMemoryDescriptor *memory_{nullptr};
  IOMemoryMap *mapping_{nullptr};
  std::byte *bytes_{nullptr};
  std::size_t length_{0};
};
