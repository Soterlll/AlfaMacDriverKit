#pragma once

#include "FirmwareParser.hpp"

#include <cstdint>
#include <optional>

namespace alfa {

class Mt7921FirmwareDownloadMode {
public:
  static std::optional<std::uint32_t>
  generate(FirmwareKind kind, std::uint32_t downloadInfo) noexcept;
};

} // namespace alfa
