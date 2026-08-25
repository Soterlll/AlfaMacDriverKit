#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace alfa {

enum class FirmwareKind : std::uint8_t {
  romPatch,
  wmRam,
};

struct FirmwareRegion {
  std::size_t dataOffset;
  std::uint32_t targetAddress;
  std::uint32_t length;
  std::uint32_t downloadInfo;
  bool downloadable;
};

struct FirmwareImage {
  FirmwareKind kind;
  std::vector<FirmwareRegion> regions;
};

class FirmwareParser {
public:
  static std::optional<FirmwareImage>
  parseRomPatch(std::span<const std::byte> data);
  static std::optional<FirmwareImage>
  parseWmRam(std::span<const std::byte> data);
};

} // namespace alfa
