#pragma once

#include "FirmwareParser.hpp"
#include "Mt7921DeviceInitializer.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>
#include <system_error>
#include <vector>

namespace alfa {

enum class FirmwareStagingState : std::uint8_t {
  empty,
  receivingPatch,
  patchReady,
  receivingRam,
  readyToInitialize,
  initializing,
  initialized,
  failed,
  canceled,
};

struct FirmwareStagingStatus {
  FirmwareStagingState state{FirmwareStagingState::empty};
  std::size_t expectedPatchBytes{0};
  std::size_t receivedPatchBytes{0};
  std::size_t expectedRamBytes{0};
  std::size_t receivedRamBytes{0};
  Mt7921InitializationPhase initializationPhase{
      Mt7921InitializationPhase::idle};
  std::int32_t initializationError{0};
};

class Mt7921FirmwareStagingService final {
public:
  static constexpr std::size_t kMaximumFirmwareSize = 16 * 1024 * 1024;
  static constexpr std::size_t kMaximumChunkSize = 4096;

  explicit Mt7921FirmwareStagingService(
      DeviceFirmwareInitialization &initializer) noexcept;

  std::error_code begin(FirmwareKind kind, std::size_t totalBytes);
  std::error_code append(FirmwareKind kind, std::size_t offset,
                         std::span<const std::byte> bytes);
  std::error_code commit();
  std::error_code adopt();
  FirmwareStagingStatus status() const noexcept;
  void cancel() noexcept;

private:
  std::error_code enterOperation() noexcept;
  void leaveOperation() noexcept;
  void releaseFirmwareMemory() noexcept;

  DeviceFirmwareInitialization &initializer_;
  std::vector<std::byte> patch_;
  std::vector<std::byte> ram_;
  std::atomic<std::size_t> expectedPatchBytes_{0};
  std::atomic<std::size_t> receivedPatchBytes_{0};
  std::atomic<std::size_t> expectedRamBytes_{0};
  std::atomic<std::size_t> receivedRamBytes_{0};
  std::atomic_flag operationInProgress_ = ATOMIC_FLAG_INIT;
  std::atomic<FirmwareStagingState> state_{FirmwareStagingState::empty};
};

} // namespace alfa
