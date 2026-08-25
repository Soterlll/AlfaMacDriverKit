#include "Mt7921FirmwareResponse.hpp"

#include <cassert>
#include <cstddef>

int main() {
  alfa::OwnedMcuResponse response;

  response.extendedEventId = 0;
  assert(alfa::Mt7921FirmwareResponse::interpretPatchSemaphoreAcquire(
             response) == alfa::PatchSemaphoreAcquireResult::retry);
  assert(alfa::Mt7921FirmwareResponse::patchFinishSucceeded(response));
  assert(
      !alfa::Mt7921FirmwareResponse::patchSemaphoreReleaseSucceeded(response));

  response.extendedEventId = 1;
  assert(alfa::Mt7921FirmwareResponse::interpretPatchSemaphoreAcquire(
             response) == alfa::PatchSemaphoreAcquireResult::alreadyLoaded);
  assert(!alfa::Mt7921FirmwareResponse::patchFinishSucceeded(response));

  response.extendedEventId = 2;
  assert(alfa::Mt7921FirmwareResponse::interpretPatchSemaphoreAcquire(
             response) == alfa::PatchSemaphoreAcquireResult::acquired);

  response.extendedEventId = 3;
  assert(alfa::Mt7921FirmwareResponse::interpretPatchSemaphoreAcquire(
             response) == alfa::PatchSemaphoreAcquireResult::invalid);
  assert(
      alfa::Mt7921FirmwareResponse::patchSemaphoreReleaseSucceeded(response));

  response.extendedEventId = 0xff;
  response.payload = {std::byte{3}};
  assert(alfa::Mt7921FirmwareResponse::interpretPatchSemaphoreAcquire(
             response) == alfa::PatchSemaphoreAcquireResult::invalid);
  assert(
      !alfa::Mt7921FirmwareResponse::patchSemaphoreReleaseSucceeded(response));
  assert(!alfa::Mt7921FirmwareResponse::patchFinishSucceeded(response));
  assert(alfa::Mt7921FirmwareResponse::ordinaryCommandSucceeded(response));
  return 0;
}
