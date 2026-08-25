#pragma once

#include "FirmwareParser.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace alfa {

struct FirmwareChunk {
  std::size_t fileOffset;
  std::uint32_t targetAddress;
  std::uint32_t length;
};

struct FirmwareRegionPlan {
  std::uint32_t targetAddress;
  std::uint32_t length;
  std::uint32_t downloadInfo;
  std::vector<FirmwareChunk> chunks;
};

struct FirmwareDownloadPlan {
  FirmwareKind kind;
  std::vector<FirmwareRegionPlan> regions;
  std::size_t totalBytes;
  std::size_t totalChunks;

  static std::optional<FirmwareDownloadPlan>
  create(const FirmwareImage &image, std::size_t firmwareSize,
         std::size_t maximumChunkSize = 4096);
};

} // namespace alfa
