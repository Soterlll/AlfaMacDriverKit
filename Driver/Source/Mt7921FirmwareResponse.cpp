#include "Mt7921FirmwareResponse.hpp"

namespace alfa {

PatchSemaphoreAcquireResult
Mt7921FirmwareResponse::interpretPatchSemaphoreAcquire(
    const OwnedMcuResponse &response) noexcept {
  switch (response.extendedEventId) {
  case 0:
    return PatchSemaphoreAcquireResult::retry;
  case 1:
    return PatchSemaphoreAcquireResult::alreadyLoaded;
  case 2:
    return PatchSemaphoreAcquireResult::acquired;
  default:
    return PatchSemaphoreAcquireResult::invalid;
  }
}

bool Mt7921FirmwareResponse::patchSemaphoreReleaseSucceeded(
    const OwnedMcuResponse &response) noexcept {
  return response.extendedEventId == 3;
}

bool Mt7921FirmwareResponse::patchFinishSucceeded(
    const OwnedMcuResponse &response) noexcept {
  return response.extendedEventId == 0;
}

bool Mt7921FirmwareResponse::ordinaryCommandSucceeded(
    const OwnedMcuResponse &) noexcept {
  return true;
}

} // namespace alfa
