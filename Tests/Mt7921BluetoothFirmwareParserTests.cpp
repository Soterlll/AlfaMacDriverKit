#include "Mt7921BluetoothFirmwareParser.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace {

constexpr std::size_t kSectionMapsOffset = 96;
constexpr std::size_t kSectionMapSize = 64;

void writeLittleEndian16(std::vector<std::byte> &data, std::size_t offset,
                         std::uint16_t value) {
  data[offset] = static_cast<std::byte>(value);
  data[offset + 1] = static_cast<std::byte>(value >> 8);
}

void writeLittleEndian32(std::vector<std::byte> &data, std::size_t offset,
                         std::uint32_t value) {
  data[offset] = static_cast<std::byte>(value);
  data[offset + 1] = static_cast<std::byte>(value >> 8);
  data[offset + 2] = static_cast<std::byte>(value >> 16);
  data[offset + 3] = static_cast<std::byte>(value >> 24);
}

std::vector<std::byte> makeFirmware() {
  std::vector<std::byte> firmware(240);
  constexpr char buildTime[] = "20260224111243";
  constexpr char platform[] = "ALPS";
  for (std::size_t index = 0; index < sizeof(buildTime) - 1; ++index) {
    firmware[index] = static_cast<std::byte>(buildTime[index]);
  }
  for (std::size_t index = 0; index < sizeof(platform) - 1; ++index) {
    firmware[16 + index] = static_cast<std::byte>(platform[index]);
  }

  writeLittleEndian16(firmware, 20, 0x008a);
  writeLittleEndian16(firmware, 22, 0x008b);
  writeLittleEndian32(firmware, 24, 0xffffffff);
  writeLittleEndian32(firmware, 32, 3);
  writeLittleEndian32(firmware, 36, 4);
  writeLittleEndian32(firmware, 40, 5);
  writeLittleEndian32(firmware, 44, 2);

  writeLittleEndian32(firmware, kSectionMapsOffset, 0x00010002);
  writeLittleEndian32(firmware, kSectionMapsOffset + 4, 224);
  writeLittleEndian32(firmware, kSectionMapsOffset + 8, 8);
  writeLittleEndian32(firmware, kSectionMapsOffset + 12, 0x00900000);
  writeLittleEndian32(firmware, kSectionMapsOffset + 16, 8);
  writeLittleEndian32(firmware, kSectionMapsOffset + 20, 0xffffffff);
  writeLittleEndian32(firmware, kSectionMapsOffset + 24, 4);
  writeLittleEndian32(firmware, kSectionMapsOffset + 28, 2);
  writeLittleEndian32(firmware, kSectionMapsOffset + 32, 0x100);
  writeLittleEndian32(firmware, kSectionMapsOffset + 36, 0x12345678);

  constexpr std::size_t informationSection =
      kSectionMapsOffset + kSectionMapSize;
  writeLittleEndian32(firmware, informationSection, 1);
  writeLittleEndian32(firmware, informationSection + 4, 232);
  writeLittleEndian32(firmware, informationSection + 8, 8);
  return firmware;
}

} // namespace

int main() {
  const auto firmware = makeFirmware();
  const auto image = alfa::Mt7921BluetoothFirmwareParser::parse(firmware);
  assert(image.has_value());
  assert(image->hardwareVersion == 0x008a);
  assert(image->softwareVersion == 0x008b);
  assert(image->magic == 0xffffffff);
  assert(image->patchVersion == 3);
  assert(image->subsystem == 4);
  assert(image->featureOptions == 5);
  assert(image->sections.size() == 2);

  const auto &binarySection = image->sections[0];
  assert(binarySection.descriptorOffset == 96);
  assert(binarySection.dataOffset == 224);
  assert(binarySection.sectionSize == 8);
  assert(binarySection.downloadAddress == 0x00900000);
  assert(binarySection.downloadSize == 8);
  assert(binarySection.keyIndex == 0xffffffff);
  assert(binarySection.alignment == 4);
  assert(binarySection.sectionType == 2);
  assert(binarySection.downloadModeCrcType == 0x100);
  assert(binarySection.crc == 0x12345678);
  assert(binarySection.downloadable);
  assert(!image->sections[1].downloadable);

  const auto metadata =
      alfa::Mt7921BluetoothFirmwareParser::makeDownloadMetadata(firmware,
                                                                binarySection);
  assert(metadata.has_value());
  assert((*metadata)[0] == std::byte{0});
  assert(std::equal(metadata->begin() + 1, metadata->end(),
                    firmware.begin() + 108));
  assert(!alfa::Mt7921BluetoothFirmwareParser::makeDownloadMetadata(
      firmware, image->sections[1]));
  auto invalidMetadataSection = binarySection;
  invalidMetadataSection.descriptorOffset =
      std::numeric_limits<std::size_t>::max();
  assert(!alfa::Mt7921BluetoothFirmwareParser::makeDownloadMetadata(
      firmware, invalidMetadataSection));

  auto zeroSections = firmware;
  writeLittleEndian32(zeroSections, 44, 0);
  assert(!alfa::Mt7921BluetoothFirmwareParser::parse(zeroSections));

  auto excessiveSections = firmware;
  writeLittleEndian32(excessiveSections, 44, 65);
  assert(!alfa::Mt7921BluetoothFirmwareParser::parse(excessiveSections));

  auto descriptorOverlap = firmware;
  writeLittleEndian32(descriptorOverlap, kSectionMapsOffset + 4, 200);
  assert(!alfa::Mt7921BluetoothFirmwareParser::parse(descriptorOverlap));

  auto dataOverflow = firmware;
  writeLittleEndian32(dataOverflow, kSectionMapsOffset + 8, 17);
  assert(!alfa::Mt7921BluetoothFirmwareParser::parse(dataOverflow));

  auto downloadLargerThanSection = firmware;
  writeLittleEndian32(downloadLargerThanSection, kSectionMapsOffset + 16, 9);
  assert(
      !alfa::Mt7921BluetoothFirmwareParser::parse(downloadLargerThanSection));

  auto wrappedTarget = firmware;
  writeLittleEndian32(wrappedTarget, kSectionMapsOffset + 12, 0xfffffffc);
  assert(!alfa::Mt7921BluetoothFirmwareParser::parse(wrappedTarget));

  auto overlappingSections = firmware;
  writeLittleEndian32(overlappingSections,
                      kSectionMapsOffset + kSectionMapSize + 4, 228);
  assert(!alfa::Mt7921BluetoothFirmwareParser::parse(overlappingSections));

  auto noDownloadableSection = firmware;
  writeLittleEndian32(noDownloadableSection, kSectionMapsOffset + 16, 0);
  assert(!alfa::Mt7921BluetoothFirmwareParser::parse(noDownloadableSection));

  assert(!alfa::Mt7921BluetoothFirmwareParser::parse(
      std::span<const std::byte>{firmware.data(), 95}));
  return 0;
}
