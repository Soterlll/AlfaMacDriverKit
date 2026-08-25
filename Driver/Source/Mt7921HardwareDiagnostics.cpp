#include "Mt7921HardwareDiagnostics.hpp"

#include <utility>

namespace alfa {
namespace {

constexpr std::uint32_t kChipIdentifier = 0x70010200;
constexpr std::uint32_t kHardwareRevision = 0x70010204;
constexpr std::uint32_t kDmaGlobalConfiguration = 0x7c024208;
constexpr std::uint32_t kDmaHostConfiguration = 0x7c027030;
constexpr std::uint32_t kUdmaWirelessConfiguration = 0x74000018;
constexpr std::uint32_t kDmaDummyControl = 0x54000120;

} // namespace

Mt7921HardwareDiagnostics::Mt7921HardwareDiagnostics(
    RegisterTransport &transport) noexcept
    : transport_(transport) {}

std::error_code
Mt7921HardwareDiagnostics::readReport(Mt7921HardwareReport &report) {
  Mt7921HardwareReport candidate;
  const std::pair<std::uint32_t, std::uint32_t *> reads[]{
      {kChipIdentifier, &candidate.chipIdentifier},
      {kHardwareRevision, &candidate.hardwareRevision},
      {kDmaGlobalConfiguration, &candidate.dmaGlobalConfiguration},
      {kDmaHostConfiguration, &candidate.dmaHostConfiguration},
      {kUdmaWirelessConfiguration, &candidate.udmaWirelessConfiguration},
      {kDmaDummyControl, &candidate.dmaDummyControl},
  };

  for (const auto &[address, destination] : reads) {
    if (const auto error = transport_.readRegister(address, *destination)) {
      return error;
    }
  }

  report = candidate;
  return {};
}

} // namespace alfa
