#include "Mt7921BluetoothFirmwareParser.hpp"

#include <algorithm>
#include <limits>
#include <utility>

namespace alfa {

namespace {

constexpr std::size_t kMaximumFirmwareSize = 16 * 1024 * 1024;
constexpr std::size_t kMaximumSectionCount = 64;
constexpr std::size_t kPatchHeaderSize = 32;
constexpr std::size_t kGlobalDescriptorSize = 64;
constexpr std::size_t kSectionMapSize = 64;
constexpr std::size_t kSectionMapCommonSize = 12;
constexpr std::size_t kSectionMapMetadataSize = 52;
constexpr std::size_t kSectionMapsOffset =
    kPatchHeaderSize + kGlobalDescriptorSize;

bool checkedAdd(std::size_t left, std::size_t right,
                std::size_t &result) noexcept {
  if (right > std::numeric_limits<std::size_t>::max() - left) {
    return false;
  }
  result = left + right;
  return true;
}

bool checkedMultiply(std::size_t left, std::size_t right,
                     std::size_t &result) noexcept {
  if (left != 0 && right > std::numeric_limits<std::size_t>::max() / left) {
    return false;
  }
  result = left * right;
  return true;
}

std::uint8_t byteAt(std::span<const std::byte> data,
                    std::size_t offset) noexcept {
  return std::to_integer<std::uint8_t>(data[offset]);
}

std::uint16_t readLittleEndian16(std::span<const std::byte> data,
                                 std::size_t offset) noexcept {
  return static_cast<std::uint16_t>(byteAt(data, offset)) |
         (static_cast<std::uint16_t>(byteAt(data, offset + 1)) << 8);
}

std::uint32_t readLittleEndian32(std::span<const std::byte> data,
                                 std::size_t offset) noexcept {
  return static_cast<std::uint32_t>(byteAt(data, offset)) |
         (static_cast<std::uint32_t>(byteAt(data, offset + 1)) << 8) |
         (static_cast<std::uint32_t>(byteAt(data, offset + 2)) << 16) |
         (static_cast<std::uint32_t>(byteAt(data, offset + 3)) << 24);
}

bool isRangeInside(std::size_t offset, std::size_t length,
                   std::size_t limit) noexcept {
  std::size_t end = 0;
  return checkedAdd(offset, length, end) && end <= limit;
}

bool isTargetRangeValid(std::uint32_t address, std::uint32_t length) noexcept {
  return address != 0 && length != 0 &&
         length <= std::numeric_limits<std::uint32_t>::max() - address;
}

bool overlapsExistingSection(
    const std::vector<Mt7921BluetoothFirmwareSection> &sections,
    std::size_t offset, std::size_t length) noexcept {
  const std::size_t end = offset + length;
  for (const Mt7921BluetoothFirmwareSection &section : sections) {
    const std::size_t existingEnd = section.dataOffset + section.sectionSize;
    if (offset < existingEnd && section.dataOffset < end) {
      return true;
    }
  }
  return false;
}

template <std::size_t Size>
std::array<std::byte, Size> copyArray(std::span<const std::byte> data,
                                      std::size_t offset) noexcept {
  std::array<std::byte, Size> result{};
  std::copy_n(data.begin() + static_cast<std::ptrdiff_t>(offset), Size,
              result.begin());
  return result;
}

} // namespace

std::optional<Mt7921BluetoothFirmwareImage>
Mt7921BluetoothFirmwareParser::parse(std::span<const std::byte> firmware) {
  if (firmware.size() < kSectionMapsOffset ||
      firmware.size() > kMaximumFirmwareSize) {
    return std::nullopt;
  }

  const std::uint32_t sectionCount32 = readLittleEndian32(firmware, 44);
  if (sectionCount32 == 0 || sectionCount32 > kMaximumSectionCount) {
    return std::nullopt;
  }
  const std::size_t sectionCount = sectionCount32;

  std::size_t sectionMapBytes = 0;
  std::size_t descriptorEnd = 0;
  if (!checkedMultiply(sectionCount, kSectionMapSize, sectionMapBytes) ||
      !checkedAdd(kSectionMapsOffset, sectionMapBytes, descriptorEnd) ||
      descriptorEnd > firmware.size()) {
    return std::nullopt;
  }

  Mt7921BluetoothFirmwareImage image{copyArray<16>(firmware, 0),
                                     copyArray<4>(firmware, 16),
                                     readLittleEndian16(firmware, 20),
                                     readLittleEndian16(firmware, 22),
                                     readLittleEndian32(firmware, 24),
                                     readLittleEndian32(firmware, 32),
                                     readLittleEndian32(firmware, 36),
                                     readLittleEndian32(firmware, 40),
                                     {}};
  image.sections.reserve(sectionCount);

  bool hasDownloadableSection = false;
  for (std::size_t index = 0; index < sectionCount; ++index) {
    const std::size_t descriptorOffset =
        kSectionMapsOffset + index * kSectionMapSize;
    const std::size_t dataOffset =
        readLittleEndian32(firmware, descriptorOffset + 4);
    const std::uint32_t sectionSize =
        readLittleEndian32(firmware, descriptorOffset + 8);
    const std::uint32_t downloadAddress =
        readLittleEndian32(firmware, descriptorOffset + 12);
    const std::uint32_t downloadSize =
        readLittleEndian32(firmware, descriptorOffset + 16);
    const bool downloadable = downloadSize != 0;

    if (sectionSize == 0 || dataOffset < descriptorEnd ||
        !isRangeInside(dataOffset, sectionSize, firmware.size()) ||
        overlapsExistingSection(image.sections, dataOffset, sectionSize) ||
        (downloadable &&
         (downloadSize > sectionSize ||
          !isTargetRangeValid(downloadAddress, downloadSize)))) {
      return std::nullopt;
    }

    image.sections.push_back(Mt7921BluetoothFirmwareSection{
        descriptorOffset, dataOffset, sectionSize, downloadAddress,
        downloadSize, readLittleEndian32(firmware, descriptorOffset + 20),
        readLittleEndian32(firmware, descriptorOffset + 24),
        readLittleEndian32(firmware, descriptorOffset + 28),
        readLittleEndian32(firmware, descriptorOffset + 32),
        readLittleEndian32(firmware, descriptorOffset + 36), downloadable});
    hasDownloadableSection |= downloadable;
  }

  return hasDownloadableSection
             ? std::optional<Mt7921BluetoothFirmwareImage>{std::move(image)}
             : std::nullopt;
}

std::optional<
    std::array<std::byte, Mt7921BluetoothFirmwareParser::downloadMetadataSize>>
Mt7921BluetoothFirmwareParser::makeDownloadMetadata(
    std::span<const std::byte> firmware,
    const Mt7921BluetoothFirmwareSection &section) noexcept {
  std::size_t metadataOffset = 0;
  if (!section.downloadable ||
      !checkedAdd(section.descriptorOffset, kSectionMapCommonSize,
                  metadataOffset) ||
      !isRangeInside(metadataOffset, kSectionMapMetadataSize,
                     firmware.size())) {
    return std::nullopt;
  }

  std::array<std::byte, downloadMetadataSize> metadata{};
  metadata[0] = std::byte{0};
  std::copy_n(firmware.begin() + static_cast<std::ptrdiff_t>(metadataOffset),
              kSectionMapMetadataSize, metadata.begin() + 1);
  return metadata;
}

} // namespace alfa
