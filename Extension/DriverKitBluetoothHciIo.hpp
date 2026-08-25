#pragma once

#include "DriverKitIoBuffer.hpp"

#include <DriverKit/IOService.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>
#include <system_error>

class IOUSBHostInterface;
class IOUSBHostPipe;
class IODispatchQueue;
class IOTimerDispatchSource;
class OSAction;
class AlfaBluetoothDriver;

class DriverKitBluetoothHciIo final {
public:
  static constexpr std::size_t maximumEventSize = 257;
  static constexpr std::size_t eventQueueCapacity = 64;

  DriverKitBluetoothHciIo(AlfaBluetoothDriver &owner,
                          IOUSBHostInterface &usbInterface,
                          std::uint8_t eventInEndpoint,
                          std::uint8_t aclInEndpoint,
                          std::uint8_t aclOutEndpoint,
                          OSAction *eventReadTimerAction) noexcept;
  ~DriverKitBluetoothHciIo();

  DriverKitBluetoothHciIo(const DriverKitBluetoothHciIo &) = delete;
  DriverKitBluetoothHciIo &operator=(const DriverKitBluetoothHciIo &) = delete;

  std::error_code initialize();
  std::error_code beginEventOperation(bool cancelableRead) noexcept;
  void endEventOperation() noexcept;
  std::error_code readEvent(std::span<std::byte> destination,
                            std::size_t &transferred,
                            std::uint32_t timeoutMilliseconds);
  std::error_code readCommandEvent(std::uint16_t opcode,
                                   std::span<std::byte> destination,
                                   std::size_t &transferred,
                                   std::uint32_t timeoutMilliseconds);
  std::error_code readAcl(std::span<std::byte> destination,
                          std::size_t &transferred,
                          std::uint32_t timeoutMilliseconds);
  std::error_code writeAcl(std::span<const std::byte> packet,
                           std::uint32_t timeoutMilliseconds);
  bool completeAclWrite(OSAction *action, IOReturn status,
                        std::uint32_t actualByteCount) noexcept;
  std::error_code beginAclReadOperation() noexcept;
  void endAclReadOperation() noexcept;
  std::error_code cancelEventRead() noexcept;
  std::error_code cancelAclRead() noexcept;
  void eventReadTimerOccurred(std::uint64_t time) noexcept;
  void cancel() noexcept;

private:
  enum class EventOperationKind : std::uint8_t {
    none,
    command,
    cancelableRead,
  };

  static std::error_code translateError(kern_return_t result) noexcept;
  std::error_code initializeAclWritePool() noexcept;
  void releaseAclWritePool() noexcept;
  void lockAclWrites() noexcept;
  void unlockAclWrites() noexcept;
  std::error_code initializeEventReadTimer() noexcept;
  void cancelEventReadTimer() noexcept;
  std::error_code armEventReadTimer(std::uint32_t timeoutMilliseconds,
                                    std::uint64_t &generation) noexcept;
  bool finishEventReadTimer(std::uint64_t generation) noexcept;
  std::error_code readRawEvent(std::span<std::byte> destination,
                               std::size_t &transferred,
                               std::uint32_t timeoutMilliseconds);
  std::error_code read(IOUSBHostPipe *pipe, std::span<std::byte> destination,
                       std::size_t &transferred,
                       std::uint32_t timeoutMilliseconds);
  bool queueEvent(std::span<const std::byte> event) noexcept;
  bool dequeueEvent(std::span<std::byte> destination,
                    std::size_t &transferred) noexcept;

  static constexpr std::size_t aclWriteSlotCount = 16;
  static constexpr std::size_t maximumAclPacketSize = 4096;

  struct AclWriteActionReference {
    std::uint32_t slot{};
  };

  struct AclWriteSlot {
    DriverKitIoBuffer buffer;
    OSAction *action{nullptr};
    std::uint32_t requestedBytes{};
    bool inFlight{};
    bool abortExpected{};
  };

  AlfaBluetoothDriver &owner_;
  IOUSBHostInterface &usbInterface_;
  std::uint8_t eventInEndpoint_;
  std::uint8_t aclInEndpoint_;
  std::uint8_t aclOutEndpoint_;
  IOUSBHostPipe *eventInPipe_{nullptr};
  IOUSBHostPipe *aclInPipe_{nullptr};
  IOUSBHostPipe *aclOutPipe_{nullptr};
  IODispatchQueue *eventReadTimerQueue_{nullptr};
  IOTimerDispatchSource *eventReadTimer_{nullptr};
  OSAction *eventReadTimerAction_{nullptr};
  std::atomic<std::uint64_t> eventReadTimerSequence_{0};
  std::atomic<std::uint64_t> activeEventReadGeneration_{0};
  std::atomic<std::uint64_t> activeEventReadDeadlineNanoseconds_{0};
  std::atomic<std::uint64_t> timedOutEventReadGeneration_{0};
  std::atomic_flag eventOperationInProgress_ = ATOMIC_FLAG_INIT;
  std::atomic<EventOperationKind> eventOperationKind_{EventOperationKind::none};
  std::atomic_flag aclReadOperationInProgress_ = ATOMIC_FLAG_INIT;
  std::array<AclWriteSlot, aclWriteSlotCount> aclWriteSlots_{};
  std::atomic<std::uint32_t> nextAclWriteSlot_{0};
  std::atomic<bool> aclWriteCanceled_{false};
  std::atomic<bool> aclWriteFailed_{false};
  std::atomic_flag aclWriteLock_ = ATOMIC_FLAG_INIT;
  std::array<std::array<std::byte, maximumEventSize>, eventQueueCapacity>
      eventQueue_{};
  std::array<std::size_t, eventQueueCapacity> eventLengths_{};
  std::size_t eventQueueHead_{};
  std::size_t eventQueueCount_{};
};
