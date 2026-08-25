#pragma once

#include "FirmwareDownloadPlan.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <system_error>

namespace alfa {

enum class FirmwareLoadState : std::uint8_t {
  idle,
  patchSemaphoreHeld,
  patchLoaded,
  ramLoaded,
  started,
  failed,
};

class FirmwareLoadTransport {
public:
  virtual ~FirmwareLoadTransport() = default;

  virtual std::error_code acquirePatchSemaphore(bool &patchAlreadyLoaded) = 0;
  virtual std::error_code releasePatchSemaphore() = 0;
  virtual std::error_code beginRegion(FirmwareKind kind,
                                      const FirmwareRegionPlan &region) = 0;
  virtual std::error_code sendChunk(FirmwareKind kind,
                                    const FirmwareChunk &chunk,
                                    std::span<const std::byte> data) = 0;
  virtual std::error_code finishRegion(FirmwareKind kind) = 0;
  virtual std::error_code startPatch() = 0;
  virtual std::error_code startRam(std::uint32_t overrideAddress) = 0;
  virtual void abort() noexcept = 0;
};

class FirmwareLoader {
public:
  explicit FirmwareLoader(FirmwareLoadTransport &transport) noexcept;

  std::error_code loadPatch(const FirmwareDownloadPlan &plan,
                            std::span<const std::byte> firmware);
  std::error_code loadRam(const FirmwareDownloadPlan &plan,
                          std::span<const std::byte> firmware);
  FirmwareLoadState state() const noexcept;
  void reset() noexcept;

private:
  std::error_code sendPlan(const FirmwareDownloadPlan &plan,
                           std::span<const std::byte> firmware);
  std::error_code fail(std::error_code error) noexcept;

  FirmwareLoadTransport &transport_;
  FirmwareLoadState state_{FirmwareLoadState::idle};
  bool patchSemaphoreHeld_{false};
};

} // namespace alfa
