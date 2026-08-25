#include "FirmwareDownloadPlan.hpp"

#include <algorithm>
#include <limits>
#include <utility>

namespace alfa {

namespace {

constexpr std::size_t kMaximumFirmwareSize = 16 * 1024 * 1024;
constexpr std::size_t kMaximumChunkCount = 8192;

bool checkedAdd(std::size_t left, std::size_t right, std::size_t &result) {
  if (right > std::numeric_limits<std::size_t>::max() - left) {
    return false;
  }
  result = left + right;
  return true;
}

bool targetRangeIsValid(std::uint32_t address, std::uint32_t length) {
  return address != 0 && length != 0 &&
         length <= std::numeric_limits<std::uint32_t>::max() - address;
}

bool overlaps(const FirmwareRegion &left, const FirmwareRegion &right) {
  const std::size_t leftEnd = left.dataOffset + left.length;
  const std::size_t rightEnd = right.dataOffset + right.length;
  return left.dataOffset < rightEnd && right.dataOffset < leftEnd;
}

} // namespace

std::optional<FirmwareDownloadPlan>
FirmwareDownloadPlan::create(const FirmwareImage &image,
                             std::size_t firmwareSize,
                             std::size_t maximumChunkSize) {
  if (firmwareSize == 0 || firmwareSize > kMaximumFirmwareSize ||
      maximumChunkSize == 0 || maximumChunkSize > UINT16_MAX ||
      image.regions.empty()) {
    return std::nullopt;
  }

  FirmwareDownloadPlan plan{image.kind, {}, 0, 0};
  plan.regions.reserve(image.regions.size());

  for (std::size_t index = 0; index < image.regions.size(); ++index) {
    const FirmwareRegion &region = image.regions[index];
    if (!region.downloadable) {
      continue;
    }
    if (!targetRangeIsValid(region.targetAddress, region.length)) {
      return std::nullopt;
    }

    std::size_t regionEnd = 0;
    if (!checkedAdd(region.dataOffset, region.length, regionEnd) ||
        regionEnd > firmwareSize) {
      return std::nullopt;
    }
    for (std::size_t otherIndex = index + 1; otherIndex < image.regions.size();
         ++otherIndex) {
      if (image.regions[otherIndex].downloadable &&
          overlaps(region, image.regions[otherIndex])) {
        return std::nullopt;
      }
    }

    FirmwareRegionPlan regionPlan{
        region.targetAddress, region.length, region.downloadInfo, {}};
    const std::size_t chunkCount =
        (static_cast<std::size_t>(region.length) + maximumChunkSize - 1) /
        maximumChunkSize;
    if (chunkCount == 0 || chunkCount > kMaximumChunkCount - plan.totalChunks) {
      return std::nullopt;
    }
    regionPlan.chunks.reserve(chunkCount);

    std::size_t consumed = 0;
    while (consumed < region.length) {
      const std::size_t remaining = region.length - consumed;
      const std::size_t chunkLength = std::min(remaining, maximumChunkSize);
      const std::size_t fileOffset = region.dataOffset + consumed;
      const std::uint32_t targetAddress =
          region.targetAddress + static_cast<std::uint32_t>(consumed);
      regionPlan.chunks.push_back(FirmwareChunk{
          fileOffset, targetAddress, static_cast<std::uint32_t>(chunkLength)});
      consumed += chunkLength;
    }

    std::size_t newTotalBytes = 0;
    if (!checkedAdd(plan.totalBytes, region.length, newTotalBytes)) {
      return std::nullopt;
    }
    plan.totalBytes = newTotalBytes;
    plan.totalChunks += regionPlan.chunks.size();
    plan.regions.push_back(std::move(regionPlan));
  }

  return plan.regions.empty()
             ? std::nullopt
             : std::optional<FirmwareDownloadPlan>{std::move(plan)};
}

} // namespace alfa
