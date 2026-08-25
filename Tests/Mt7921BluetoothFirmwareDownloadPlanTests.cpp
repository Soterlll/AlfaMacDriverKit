#include "Mt7921BluetoothFirmwareDownloadPlan.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <limits>
#include <vector>

namespace {

alfa::Mt7921BluetoothFirmwareSection
makeSection(std::size_t dataOffset, std::uint32_t size, bool downloadable) {
  return alfa::Mt7921BluetoothFirmwareSection{
      96, dataOffset, size, 0x900000,    downloadable ? size : 0, 0, 0,
      2,  0,          0,    downloadable};
}

alfa::Mt7921BluetoothFirmwareImage makeImage() {
  return alfa::Mt7921BluetoothFirmwareImage{
      {},
      {},
      0x8a,
      0x8a,
      0xffffffff,
      0,
      0,
      0,
      {makeSection(400, 501, true), makeSection(901, 20, false)}};
}

} // namespace

int main() {
  const auto image = makeImage();
  const auto plan =
      alfa::Mt7921BluetoothFirmwareDownloadPlan::create(image, 921);
  assert(plan.has_value());
  assert(plan->sections.size() == 1);
  assert(plan->totalBytes == 501);
  assert(plan->totalChunks == 3);
  assert(plan->sections[0].sectionIndex == 0);

  const auto &chunks = plan->sections[0].chunks;
  assert(chunks.size() == 3);
  assert(chunks[0].dataOffset == 400);
  assert(chunks[0].length == 250);
  assert(chunks[0].position == alfa::Mt7921BluetoothWmtChunkPosition::first);
  assert(chunks[1].dataOffset == 650);
  assert(chunks[1].length == 250);
  assert(chunks[1].position == alfa::Mt7921BluetoothWmtChunkPosition::middle);
  assert(chunks[2].dataOffset == 900);
  assert(chunks[2].length == 1);
  assert(chunks[2].position == alfa::Mt7921BluetoothWmtChunkPosition::last);

  auto oneChunkImage = image;
  oneChunkImage.sections[0] = makeSection(400, 100, true);
  const auto oneChunkPlan =
      alfa::Mt7921BluetoothFirmwareDownloadPlan::create(oneChunkImage, 500);
  assert(oneChunkPlan.has_value());
  assert(oneChunkPlan->sections[0].chunks.size() == 1);
  assert(oneChunkPlan->sections[0].chunks[0].position ==
         alfa::Mt7921BluetoothWmtChunkPosition::first);

  auto outOfBoundsImage = image;
  outOfBoundsImage.sections[0].dataOffset = 500;
  assert(!alfa::Mt7921BluetoothFirmwareDownloadPlan::create(outOfBoundsImage,
                                                            921));

  auto wrappedOffsetImage = image;
  wrappedOffsetImage.sections[0].dataOffset =
      std::numeric_limits<std::size_t>::max();
  assert(!alfa::Mt7921BluetoothFirmwareDownloadPlan::create(
      wrappedOffsetImage, std::numeric_limits<std::size_t>::max()));

  auto noDownloadableImage = image;
  noDownloadableImage.sections[0] = makeSection(400, 501, false);
  assert(!alfa::Mt7921BluetoothFirmwareDownloadPlan::create(noDownloadableImage,
                                                            921));
  return 0;
}
