#pragma once

#include "Mt7921McuResponseWaiter.hpp"

#include <cstdint>

namespace alfa {

enum class PatchSemaphoreAcquireResult : std::uint8_t {
  retry,
  alreadyLoaded,
  acquired,
  invalid,
};

class Mt7921FirmwareResponse {
public:
  static PatchSemaphoreAcquireResult
  interpretPatchSemaphoreAcquire(const OwnedMcuResponse &response) noexcept;

  static bool
  patchSemaphoreReleaseSucceeded(const OwnedMcuResponse &response) noexcept;

  static bool patchFinishSucceeded(const OwnedMcuResponse &response) noexcept;

  static bool
  ordinaryCommandSucceeded(const OwnedMcuResponse &response) noexcept;
};

} // namespace alfa
