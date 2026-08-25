#include "Mt7921BluetoothFirmwareDownloadPlan.hpp"

#include <limits>
#include <utility>

namespace alfa {

namespace {

bool checkedAdd(std::size_t left, std::size_t right,
                std::size_t &result) noexcept {
  if (right > std::numeric_limits<std::size_t>::max() - left) {
    return false;
  }
  result = left + right;
  return true;
}

} // namespace

std::optional<Mt7921BluetoothFirmwareDownloadPlan>
Mt7921BluetoothFirmwareDownloadPlan::create(
    const Mt7921BluetoothFirmwareImage &image, std::size_t firmwareSize) {
  Mt7921BluetoothFirmwareDownloadPlan plan{{}, 0, 0};

  for (std::size_t sectionIndex = 0; sectionIndex < image.sections.size();
       ++sectionIndex) {
    const Mt7921BluetoothFirmwareSection &section =
        image.sections[sectionIndex];
    if (!section.downloadable) {
      continue;
    }

    std::size_t sectionEnd = 0;
    std::size_t updatedTotalBytes = 0;
    if (section.downloadSize == 0 ||
        !checkedAdd(section.dataOffset, section.downloadSize, sectionEnd) ||
        sectionEnd > firmwareSize ||
        !checkedAdd(plan.totalBytes, section.downloadSize, updatedTotalBytes)) {
      return std::nullopt;
    }

    Mt7921BluetoothFirmwareSectionPlan sectionPlan{sectionIndex, {}};
    const std::size_t chunkCount =
        (section.downloadSize + Mt7921BluetoothWmt::maximumDataSize - 1) /
        Mt7921BluetoothWmt::maximumDataSize;
    sectionPlan.chunks.reserve(chunkCount);

    std::size_t consumed = 0;
    for (std::size_t chunkIndex = 0; chunkIndex < chunkCount; ++chunkIndex) {
      const std::size_t remaining = section.downloadSize - consumed;
      const std::size_t length = remaining < Mt7921BluetoothWmt::maximumDataSize
                                     ? remaining
                                     : Mt7921BluetoothWmt::maximumDataSize;
      Mt7921BluetoothWmtChunkPosition position =
          Mt7921BluetoothWmtChunkPosition::middle;
      if (chunkIndex == 0) {
        position = Mt7921BluetoothWmtChunkPosition::first;
      } else if (chunkIndex + 1 == chunkCount) {
        position = Mt7921BluetoothWmtChunkPosition::last;
      }

      sectionPlan.chunks.push_back(Mt7921BluetoothFirmwareChunk{
          section.dataOffset + consumed, length, position});
      consumed += length;
    }

    std::size_t updatedTotalChunks = 0;
    if (!checkedAdd(plan.totalChunks, chunkCount, updatedTotalChunks)) {
      return std::nullopt;
    }
    plan.totalBytes = updatedTotalBytes;
    plan.totalChunks = updatedTotalChunks;
    plan.sections.push_back(std::move(sectionPlan));
  }

  return plan.sections.empty()
             ? std::nullopt
             : std::optional<Mt7921BluetoothFirmwareDownloadPlan>{
                   std::move(plan)};
}

} // namespace alfa
