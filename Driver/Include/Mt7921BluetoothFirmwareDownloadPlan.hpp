#pragma once

#include "Mt7921BluetoothFirmwareParser.hpp"
#include "Mt7921BluetoothWmt.hpp"

#include <cstddef>
#include <optional>
#include <vector>

namespace alfa {

struct Mt7921BluetoothFirmwareChunk {
  std::size_t dataOffset;
  std::size_t length;
  Mt7921BluetoothWmtChunkPosition position;
};

struct Mt7921BluetoothFirmwareSectionPlan {
  std::size_t sectionIndex;
  std::vector<Mt7921BluetoothFirmwareChunk> chunks;
};

struct Mt7921BluetoothFirmwareDownloadPlan {
  std::vector<Mt7921BluetoothFirmwareSectionPlan> sections;
  std::size_t totalBytes;
  std::size_t totalChunks;

  static std::optional<Mt7921BluetoothFirmwareDownloadPlan>
  create(const Mt7921BluetoothFirmwareImage &image, std::size_t firmwareSize);
};

} // namespace alfa
