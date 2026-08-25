#include "Mt7921FirmwareDownloadMode.hpp"

namespace alfa {
namespace {

constexpr std::uint32_t kEncrypt = 1U << 0;
constexpr std::uint32_t kKeyIndex = 0x3U << 1;
constexpr std::uint32_t kPatchAesKeyIndex = 0xffU;
constexpr std::uint32_t kResetSecurityIv = 1U << 3;
constexpr std::uint32_t kEncryptionModeSelect = 1U << 6;
constexpr std::uint32_t kNeedsResponse = 1U << 31;
constexpr std::uint32_t kWmNonDownloadable = 1U << 6;

} // namespace

std::optional<std::uint32_t>
Mt7921FirmwareDownloadMode::generate(FirmwareKind kind,
                                     std::uint32_t downloadInfo) noexcept {
  std::uint32_t mode = kNeedsResponse;
  if (kind == FirmwareKind::romPatch) {
    const std::uint32_t encryptionType = (downloadInfo >> 24) & 0xffU;
    switch (encryptionType) {
    case 0:
      return mode;
    case 1:
      return mode | kEncrypt | kResetSecurityIv |
             (((downloadInfo & kPatchAesKeyIndex) << 1U) & kKeyIndex);
    case 2:
      return mode | kEncrypt | kResetSecurityIv | kEncryptionModeSelect;
    default:
      return std::nullopt;
    }
  }

  if (downloadInfo > UINT8_MAX || (downloadInfo & kWmNonDownloadable) != 0) {
    return std::nullopt;
  }
  if ((downloadInfo & 0x01U) != 0) {
    mode |= kEncrypt | kResetSecurityIv;
  }
  mode |= downloadInfo & kKeyIndex;
  if ((downloadInfo & 0x10U) != 0) {
    mode |= kEncryptionModeSelect;
  }
  return mode;
}

} // namespace alfa
