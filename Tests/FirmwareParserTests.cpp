#include "FirmwareParser.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

void writeBigEndian32(std::vector<std::byte> &data, std::size_t offset,
                      std::uint32_t value) {
  data[offset] = static_cast<std::byte>(value >> 24);
  data[offset + 1] = static_cast<std::byte>(value >> 16);
  data[offset + 2] = static_cast<std::byte>(value >> 8);
  data[offset + 3] = static_cast<std::byte>(value);
}

void writeLittleEndian32(std::vector<std::byte> &data, std::size_t offset,
                         std::uint32_t value) {
  data[offset] = static_cast<std::byte>(value);
  data[offset + 1] = static_cast<std::byte>(value >> 8);
  data[offset + 2] = static_cast<std::byte>(value >> 16);
  data[offset + 3] = static_cast<std::byte>(value >> 24);
}

std::vector<std::byte> makeRomPatch() {
  std::vector<std::byte> data(164);
  writeBigEndian32(data, 36, 4);
  writeBigEndian32(data, 44, 1);
  writeBigEndian32(data, 96, 2);
  writeBigEndian32(data, 100, 160);
  writeBigEndian32(data, 108, 0x900000);
  writeBigEndian32(data, 112, 4);
  writeBigEndian32(data, 116, 0x01000006);
  return data;
}

std::vector<std::byte> makeWmRam() {
  std::vector<std::byte> data(80);
  constexpr std::size_t regionOffset = 4;
  constexpr std::size_t trailerOffset = 44;
  writeLittleEndian32(data, regionOffset + 16, 0x100000);
  writeLittleEndian32(data, regionOffset + 20, 4);
  data[trailerOffset + 2] = std::byte{1};
  return data;
}

} // namespace

int main() {
  const auto patch = makeRomPatch();
  const auto parsedPatch = alfa::FirmwareParser::parseRomPatch(patch);
  assert(parsedPatch.has_value());
  assert(parsedPatch->kind == alfa::FirmwareKind::romPatch);
  assert(parsedPatch->regions.size() == 1);
  assert(parsedPatch->regions[0].dataOffset == 160);
  assert(parsedPatch->regions[0].targetAddress == 0x900000);
  assert(parsedPatch->regions[0].length == 4);
  assert(parsedPatch->regions[0].downloadInfo == 0x01000006);

  auto excessivePatchRegions = patch;
  writeBigEndian32(excessivePatchRegions, 44, 65);
  assert(!alfa::FirmwareParser::parseRomPatch(excessivePatchRegions));

  auto overlappingPatchData = patch;
  writeBigEndian32(overlappingPatchData, 100, 100);
  assert(!alfa::FirmwareParser::parseRomPatch(overlappingPatchData));

  auto oversizedPatchRegion = patch;
  writeBigEndian32(oversizedPatchRegion, 112, 5);
  assert(!alfa::FirmwareParser::parseRomPatch(oversizedPatchRegion));

  auto wrappedPatchTarget = patch;
  writeBigEndian32(wrappedPatchTarget, 108, 0xfffffffe);
  assert(!alfa::FirmwareParser::parseRomPatch(wrappedPatchTarget));

  auto overlappingPatchRegions = patch;
  overlappingPatchRegions.resize(232);
  writeBigEndian32(overlappingPatchRegions, 44, 2);
  writeBigEndian32(overlappingPatchRegions, 100, 224);
  writeBigEndian32(overlappingPatchRegions, 160, 2);
  writeBigEndian32(overlappingPatchRegions, 164, 226);
  writeBigEndian32(overlappingPatchRegions, 172, 0x910000);
  writeBigEndian32(overlappingPatchRegions, 176, 4);
  writeBigEndian32(overlappingPatchRegions, 112, 4);
  assert(!alfa::FirmwareParser::parseRomPatch(overlappingPatchRegions));

  const auto wmRam = makeWmRam();
  const auto parsedWmRam = alfa::FirmwareParser::parseWmRam(wmRam);
  assert(parsedWmRam.has_value());
  assert(parsedWmRam->kind == alfa::FirmwareKind::wmRam);
  assert(parsedWmRam->regions.size() == 1);
  assert(parsedWmRam->regions[0].targetAddress == 0x100000);
  assert(parsedWmRam->regions[0].length == 4);
  assert(parsedWmRam->regions[0].downloadInfo == 0);

  auto excessiveWmRegions = wmRam;
  excessiveWmRegions[46] = std::byte{65};
  assert(!alfa::FirmwareParser::parseWmRam(excessiveWmRegions));

  auto zeroLengthRegion = wmRam;
  writeLittleEndian32(zeroLengthRegion, 24, 0);
  assert(!alfa::FirmwareParser::parseWmRam(zeroLengthRegion));

  auto oversizedWmRegion = wmRam;
  writeLittleEndian32(oversizedWmRegion, 24, 5);
  assert(!alfa::FirmwareParser::parseWmRam(oversizedWmRegion));

  auto wrappedWmTarget = wmRam;
  writeLittleEndian32(wrappedWmTarget, 20, 0xfffffffe);
  assert(!alfa::FirmwareParser::parseWmRam(wrappedWmTarget));

  auto nonDownloadableOnly = wmRam;
  nonDownloadableOnly[28] = std::byte{0x40};
  assert(!alfa::FirmwareParser::parseWmRam(nonDownloadableOnly));

  assert(!alfa::FirmwareParser::parseRomPatch(
      std::span<const std::byte>{patch.data(), 95}));
  assert(!alfa::FirmwareParser::parseWmRam(
      std::span<const std::byte>{wmRam.data(), 35}));
  return 0;
}
