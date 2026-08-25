#pragma once

#include "Mt7921BluetoothInitializer.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>
#include <system_error>
#include <vector>

namespace alfa {

enum class Mt7921BluetoothFirmwareStagingState : std::uint8_t {
  empty,
  receiving,
  ready,
  initializing,
  initialized,
  failed,
  canceled,
};

struct Mt7921BluetoothFirmwareStagingStatus {
  Mt7921BluetoothFirmwareStagingState state{
      Mt7921BluetoothFirmwareStagingState::empty};
  std::size_t expectedBytes{0};
  std::size_t receivedBytes{0};
  Mt7921BluetoothInitializationError initializationError{
      Mt7921BluetoothInitializationError::none};
  Mt7921BluetoothIdentity identity{};
};

class Mt7921BluetoothFirmwareStagingService final {
public:
  static constexpr std::size_t maximumFirmwareSize = 16 * 1024 * 1024;
  static constexpr std::size_t maximumChunkSize = 4096;

  explicit Mt7921BluetoothFirmwareStagingService(
      Mt7921BluetoothInitialization &initializer) noexcept;

  std::error_code begin(std::size_t totalBytes);
  std::error_code append(std::size_t offset,
                         std::span<const std::byte> bytes);
  std::error_code initialize();
  Mt7921BluetoothFirmwareStagingStatus status() const noexcept;
  void cancel() noexcept;

private:
  std::error_code enterOperation() noexcept;
  void leaveOperation() noexcept;
  void releaseFirmwareMemory() noexcept;

  Mt7921BluetoothInitialization &initializer_;
  std::vector<std::byte> firmware_;
  std::atomic<std::size_t> expectedBytes_{0};
  std::atomic<std::size_t> receivedBytes_{0};
  std::atomic<Mt7921BluetoothInitializationError> initializationError_{
      Mt7921BluetoothInitializationError::none};
  std::atomic<std::uint32_t> deviceIdentifier_{0};
  std::atomic<std::uint32_t> firmwareVersion_{0};
  std::atomic<std::uint32_t> firmwareFlavor_{0};
  std::atomic_flag operationInProgress_ = ATOMIC_FLAG_INIT;
  std::atomic<Mt7921BluetoothFirmwareStagingState> state_{
      Mt7921BluetoothFirmwareStagingState::empty};
};

} // namespace alfa
