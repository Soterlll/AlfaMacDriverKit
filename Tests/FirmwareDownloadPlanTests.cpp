#include "FirmwareDownloadPlan.hpp"

#include <cassert>
#include <cstddef>

int main() {
  alfa::FirmwareImage image{
      alfa::FirmwareKind::romPatch,
      {alfa::FirmwareRegion{160, 0x900000, 92032, 0, true}}};
  const auto plan = alfa::FirmwareDownloadPlan::create(image, 92192);
  assert(plan.has_value());
  assert(plan->regions.size() == 1);
  assert(plan->totalBytes == 92032);
  assert(plan->totalChunks == 23);
  assert(plan->regions[0].chunks.front().fileOffset == 160);
  assert(plan->regions[0].chunks.front().targetAddress == 0x900000);
  assert(plan->regions[0].chunks.front().length == 4096);
  assert(plan->regions[0].downloadInfo == 0);
  assert(plan->regions[0].chunks.back().length == 1920);
  assert(plan->regions[0].chunks.back().fileOffset +
             plan->regions[0].chunks.back().length ==
         92192);
  std::size_t expectedFileOffset = 160;
  std::uint32_t expectedTargetAddress = 0x900000;
  std::size_t coveredBytes = 0;
  for (const alfa::FirmwareChunk &chunk : plan->regions[0].chunks) {
    assert(chunk.fileOffset == expectedFileOffset);
    assert(chunk.targetAddress == expectedTargetAddress);
    assert(chunk.length > 0 && chunk.length <= 4096);
    expectedFileOffset += chunk.length;
    expectedTargetAddress += chunk.length;
    coveredBytes += chunk.length;
  }
  assert(coveredBytes == plan->regions[0].length);

  const auto smallChunks = alfa::FirmwareDownloadPlan::create(image, 92192, 1);
  assert(!smallChunks.has_value());
  assert(!alfa::FirmwareDownloadPlan::create(image, 92191));
  assert(!alfa::FirmwareDownloadPlan::create(image, 92192, 0));
  assert(!alfa::FirmwareDownloadPlan::create(image, 92192, 65536));

  auto wrappedTarget = image;
  wrappedTarget.regions[0].targetAddress = 0xfffffffe;
  assert(!alfa::FirmwareDownloadPlan::create(wrappedTarget, 92192));

  alfa::FirmwareImage overlapping{
      alfa::FirmwareKind::wmRam,
      {alfa::FirmwareRegion{0, 0x1000, 16, 0, true},
       alfa::FirmwareRegion{8, 0x2000, 16, 0, true}}};
  assert(!alfa::FirmwareDownloadPlan::create(overlapping, 32));

  alfa::FirmwareImage mixed{alfa::FirmwareKind::wmRam,
                            {alfa::FirmwareRegion{0, 0x1000, 4, 0, true},
                             alfa::FirmwareRegion{4, 0, 8, 0x40, false}}};
  const auto mixedPlan = alfa::FirmwareDownloadPlan::create(mixed, 12);
  assert(mixedPlan.has_value());
  assert(mixedPlan->regions.size() == 1);
  assert(mixedPlan->totalBytes == 4);
  return 0;
}
