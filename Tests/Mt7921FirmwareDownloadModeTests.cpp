#include "Mt7921FirmwareDownloadMode.hpp"

#include <cassert>

int main() {
  constexpr std::uint32_t needsResponse = 1U << 31;

  assert(alfa::Mt7921FirmwareDownloadMode::generate(
             alfa::FirmwareKind::romPatch, 0) == needsResponse);
  assert(alfa::Mt7921FirmwareDownloadMode::generate(
             alfa::FirmwareKind::romPatch, 0x01000006) ==
         (needsResponse | 0x0d));
  assert(alfa::Mt7921FirmwareDownloadMode::generate(
             alfa::FirmwareKind::romPatch, 0x01000001) ==
         (needsResponse | 0x0b));
  assert(alfa::Mt7921FirmwareDownloadMode::generate(
             alfa::FirmwareKind::romPatch, 0x01000003) ==
         (needsResponse | 0x0f));
  assert(alfa::Mt7921FirmwareDownloadMode::generate(
             alfa::FirmwareKind::romPatch, 0x02000000) ==
         (needsResponse | 0x49));
  assert(!alfa::Mt7921FirmwareDownloadMode::generate(
      alfa::FirmwareKind::romPatch, 0x03000000));

  assert(alfa::Mt7921FirmwareDownloadMode::generate(alfa::FirmwareKind::wmRam,
                                                    0) == needsResponse);
  assert(alfa::Mt7921FirmwareDownloadMode::generate(
             alfa::FirmwareKind::wmRam, 0x17) == (needsResponse | 0x4f));
  assert(!alfa::Mt7921FirmwareDownloadMode::generate(alfa::FirmwareKind::wmRam,
                                                     0x40));
  assert(!alfa::Mt7921FirmwareDownloadMode::generate(alfa::FirmwareKind::wmRam,
                                                     0x100));
  return 0;
}
