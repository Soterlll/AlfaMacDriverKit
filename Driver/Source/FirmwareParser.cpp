#include "FirmwareParser.hpp"

#include <limits>
#include <utility>

namespace alfa {

namespace {

constexpr std::size_t kMaximumFirmwareSize = 16 * 1024 * 1024;
constexpr std::size_t kMaximumRegionCount = 64;
constexpr std::size_t kPatchHeaderSize = 96;
constexpr std::size_t kPatchSectionSize = 64;
constexpr std::size_t kWmTrailerSize = 36;
constexpr std::size_t kWmRegionSize = 40;
constexpr std::uint32_t kPatchSectionTypeInfo = 2;
constexpr std::uint8_t kFeatureNonDownloadable = 0x40;

bool checkedAdd(std::size_t left, std::size_t right, std::size_t &result) {
  if (right > std::numeric_limits<std::size_t>::max() - left) {
    return false;
  }
  result = left + right;
  return true;
}

bool checkedMultiply(std::size_t left, std::size_t right, std::size_t &result) {
  if (left != 0 && right > std::numeric_limits<std::size_t>::max() / left) {
    return false;
  }
  result = left * right;
  return true;
}

std::uint8_t byteAt(std::span<const std::byte> data, std::size_t offset) {
  return std::to_integer<std::uint8_t>(data[offset]);
}

std::uint32_t readBigEndian32(std::span<const std::byte> data,
                              std::size_t offset) {
  return (static_cast<std::uint32_t>(byteAt(data, offset)) << 24) |
         (static_cast<std::uint32_t>(byteAt(data, offset + 1)) << 16) |
         (static_cast<std::uint32_t>(byteAt(data, offset + 2)) << 8) |
         static_cast<std::uint32_t>(byteAt(data, offset + 3));
}

std::uint32_t readLittleEndian32(std::span<const std::byte> data,
                                 std::size_t offset) {
  return static_cast<std::uint32_t>(byteAt(data, offset)) |
         (static_cast<std::uint32_t>(byteAt(data, offset + 1)) << 8) |
         (static_cast<std::uint32_t>(byteAt(data, offset + 2)) << 16) |
         (static_cast<std::uint32_t>(byteAt(data, offset + 3)) << 24);
}

bool isRangeInside(std::size_t offset, std::size_t length, std::size_t limit) {
  std::size_t end = 0;
  return checkedAdd(offset, length, end) && end <= limit;
}

bool hasUsableSize(std::span<const std::byte> data, std::size_t minimum) {
  return data.size() >= minimum && data.size() <= kMaximumFirmwareSize;
}

bool isTargetRangeValid(std::uint32_t address, std::uint32_t length) {
  return address != 0 && length != 0 &&
         length <= std::numeric_limits<std::uint32_t>::max() - address;
}

bool overlapsExistingRegion(const std::vector<FirmwareRegion> &regions,
                            std::size_t offset, std::size_t length) {
  const std::size_t end = offset + length;
  for (const FirmwareRegion &region : regions) {
    const std::size_t existingEnd = region.dataOffset + region.length;
    if (offset < existingEnd && region.dataOffset < end) {
      return true;
    }
  }
  return false;
}

} // namespace

std::optional<FirmwareImage>
FirmwareParser::parseRomPatch(std::span<const std::byte> data) {
  if (!hasUsableSize(data, kPatchHeaderSize)) {
    return std::nullopt;
  }

  const std::uint32_t regionCount32 = readBigEndian32(data, 44);
  if (regionCount32 == 0 || regionCount32 > kMaximumRegionCount) {
    return std::nullopt;
  }
  const std::size_t regionCount = regionCount32;

  std::size_t descriptorBytes = 0;
  std::size_t descriptorEnd = 0;
  if (!checkedMultiply(regionCount, kPatchSectionSize, descriptorBytes) ||
      !checkedAdd(kPatchHeaderSize, descriptorBytes, descriptorEnd) ||
      descriptorEnd > data.size()) {
    return std::nullopt;
  }

  FirmwareImage image{FirmwareKind::romPatch, {}};
  image.regions.reserve(regionCount);
  for (std::size_t index = 0; index < regionCount; ++index) {
    const std::size_t sectionOffset =
        kPatchHeaderSize + index * kPatchSectionSize;
    const std::uint32_t sectionType = readBigEndian32(data, sectionOffset);
    if ((sectionType & 0xffff) != kPatchSectionTypeInfo) {
      continue;
    }

    const std::size_t dataOffset = readBigEndian32(data, sectionOffset + 4);
    const std::uint32_t targetAddress =
        readBigEndian32(data, sectionOffset + 12);
    const std::uint32_t length = readBigEndian32(data, sectionOffset + 16);
    const std::uint32_t downloadInfo =
        readBigEndian32(data, sectionOffset + 20);
    if (!isTargetRangeValid(targetAddress, length) ||
        dataOffset < descriptorEnd ||
        !isRangeInside(dataOffset, length, data.size()) ||
        overlapsExistingRegion(image.regions, dataOffset, length)) {
      return std::nullopt;
    }

    image.regions.push_back(
        FirmwareRegion{dataOffset, targetAddress, length, downloadInfo, true});
  }

  return image.regions.empty() ? std::nullopt
                               : std::optional<FirmwareImage>{std::move(image)};
}

std::optional<FirmwareImage>
FirmwareParser::parseWmRam(std::span<const std::byte> data) {
  if (!hasUsableSize(data, kWmTrailerSize)) {
    return std::nullopt;
  }

  const std::size_t trailerOffset = data.size() - kWmTrailerSize;
  const std::size_t regionCount = byteAt(data, trailerOffset + 2);
  if (regionCount == 0 || regionCount > kMaximumRegionCount) {
    return std::nullopt;
  }

  std::size_t descriptorBytes = 0;
  if (!checkedMultiply(regionCount, kWmRegionSize, descriptorBytes) ||
      descriptorBytes > trailerOffset) {
    return std::nullopt;
  }
  const std::size_t descriptorStart = trailerOffset - descriptorBytes;

  FirmwareImage image{FirmwareKind::wmRam, {}};
  image.regions.reserve(regionCount);
  std::size_t dataOffset = 0;
  for (std::size_t index = 0; index < regionCount; ++index) {
    const std::size_t regionOffset = descriptorStart + index * kWmRegionSize;
    const std::uint32_t targetAddress =
        readLittleEndian32(data, regionOffset + 16);
    const std::uint32_t length = readLittleEndian32(data, regionOffset + 20);
    const std::uint8_t featureSet = byteAt(data, regionOffset + 24);
    const bool downloadable = (featureSet & kFeatureNonDownloadable) == 0;

    if (length == 0 ||
        (downloadable && !isTargetRangeValid(targetAddress, length)) ||
        !isRangeInside(dataOffset, length, descriptorStart)) {
      return std::nullopt;
    }

    image.regions.push_back(FirmwareRegion{dataOffset, targetAddress, length,
                                           featureSet, downloadable});
    dataOffset += length;
  }

  bool hasDownloadableRegion = false;
  for (const FirmwareRegion &region : image.regions) {
    hasDownloadableRegion |= region.downloadable;
  }
  return hasDownloadableRegion ? std::optional<FirmwareImage>{std::move(image)}
                               : std::nullopt;
}

} // namespace alfa
