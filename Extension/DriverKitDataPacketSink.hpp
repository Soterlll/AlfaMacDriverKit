#pragma once

#include "../Driver/Include/Mt7921DataPacketSink.hpp"
#include "DriverKitIoBuffer.hpp"

#include <DriverKit/IOService.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

class AlfaUsbDriver;
class IOUSBHostInterface;
class IOUSBHostPipe;
class OSAction;

inline constexpr std::uint64_t kDataPacketSinkDiagnosticsSelector = 38;
inline constexpr std::uint32_t kDataPacketSinkDiagnosticsVersion = 2;
inline constexpr std::size_t kDataPacketSinkDiagnosticsWireSize = 80;

struct DriverKitDataPacketSinkDiagnostics {
  std::uint32_t version{kDataPacketSinkDiagnosticsVersion};
  std::uint32_t size{kDataPacketSinkDiagnosticsWireSize};
  std::uint64_t submittedTransfers{};
  std::uint64_t completedTransfers{};
  std::uint64_t failedTransfers{};
  std::uint32_t lastCompletionError{};
  std::uint32_t lastExpectedBytes{};
  std::uint32_t lastActualBytes{};
  std::uint32_t lastFailedSlot{};
  std::uint32_t activeSlot{};
  std::uint32_t pendingCount{};
  std::uint32_t flags{};
  std::uint32_t activeTransferCount{};
  std::uint32_t peakActiveTransferCount{};
  std::uint32_t peakPendingCount{};
  std::uint32_t noBufferRejections{};
  std::uint32_t maximumConcurrentTransfers{};
};

static_assert(sizeof(DriverKitDataPacketSinkDiagnostics) ==
              kDataPacketSinkDiagnosticsWireSize);

class DriverKitDataPacketSink final : public alfa::Mt7921DataPacketSink {
public:
  DriverKitDataPacketSink(AlfaUsbDriver &owner,
                          IOUSBHostInterface &usbInterface) noexcept;
  ~DriverKitDataPacketSink() override;

  std::error_code initialize();
  std::error_code send(alfa::Mt7921TxQueue queue,
                       std::span<const std::byte> packet) override;
  std::error_code sendControl(alfa::Mt7921TxQueue queue,
                              std::span<const std::byte> packet) override;
  void resetConnection() noexcept override;
  DriverKitDataPacketSinkDiagnostics diagnostics() noexcept;
  bool complete(OSAction *action, IOReturn status,
                std::uint32_t actualByteCount) noexcept;
  void cancel() noexcept;

private:
  static constexpr std::size_t kQueueCount = 4;
  static constexpr std::size_t kTransferSlotCount = 256;
  static constexpr std::size_t kMaximumConcurrentTransfers = 128;
  static constexpr std::size_t kTransferSize = 12 * 1024;
  static constexpr std::size_t kNoActiveSlot = kTransferSlotCount;

  enum class TransferState : std::uint8_t {
    free,
    queued,
    inFlight,
  };

  struct TransferSlot {
    DriverKitIoBuffer buffer;
    OSAction *action{nullptr};
    std::uint32_t requestedBytes{};
    std::uint8_t queue{};
    TransferState state{TransferState::free};
    bool abortExpected{};
  };

  struct ActionReference {
    std::uint32_t slot{0};
  };

  static std::size_t queueIndex(alfa::Mt7921TxQueue queue) noexcept;
  static std::error_code translateError(kern_return_t result) noexcept;
  void submitNext() noexcept;
  void reportDataPathFailure() noexcept;
  void discardPendingLocked() noexcept;
  void releaseResources() noexcept;
  void lock() noexcept;
  void unlock() noexcept;

  AlfaUsbDriver &owner_;
  IOUSBHostInterface &usbInterface_;
  std::array<IOUSBHostPipe *, kQueueCount> pipes_{};
  std::array<TransferSlot, kTransferSlotCount> slots_{};
  std::array<std::uint16_t, kTransferSlotCount> pendingSlots_{};
  std::atomic<std::uint32_t> nextSlot_{0};
  std::atomic<bool> canceled_{false};
  std::atomic<bool> resettingConnection_{false};
  std::atomic<bool> dataPathFailed_{false};
  std::atomic_flag queueLock_ = ATOMIC_FLAG_INIT;
  std::size_t pendingHead_{};
  std::size_t pendingTail_{};
  std::size_t pendingCount_{};
  std::size_t activeTransferCount_{};
  std::size_t peakPendingCount_{};
  std::size_t peakActiveTransferCount_{};
  bool submissionInProgress_{};
  bool controlTransferInProgress_{};
  std::atomic<std::uint64_t> submittedTransfers_{0};
  std::atomic<std::uint64_t> completedTransfers_{0};
  std::atomic<std::uint64_t> failedTransfers_{0};
  std::atomic<std::uint32_t> noBufferRejections_{0};
  std::atomic<IOReturn> lastCompletionError_{kIOReturnSuccess};
  std::atomic<std::uint32_t> lastExpectedBytes_{0};
  std::atomic<std::uint32_t> lastActualBytes_{0};
  std::atomic<std::uint32_t> lastFailedSlot_{0};
};
