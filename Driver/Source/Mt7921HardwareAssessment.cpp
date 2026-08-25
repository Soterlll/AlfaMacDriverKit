#include "Mt7921HardwareAssessment.hpp"

#include <array>
#include <cstdint>

namespace alfa {
namespace {

constexpr bool hasBit(std::uint32_t value, unsigned index) noexcept {
  return (value & (1U << index)) != 0;
}

constexpr std::uint32_t kBootstrapUdmaWirelessConfiguration = 0x00e40000U;

constexpr bool isExpectedChip(std::uint32_t identifier) noexcept {
  if (identifier == 0xffffffffU) {
    return false;
  }
  const auto model = static_cast<std::uint16_t>(identifier);
  return model == 0x7921 || model == 0x7961;
}

} // namespace

Mt7921HardwareAssessment Mt7921HardwareReportAssessor::assess(
    const Mt7921HardwareReport &report) noexcept {
  Mt7921HardwareAssessment assessment;
  assessment.chipIdentifierValid = isExpectedChip(report.chipIdentifier);
  assessment.hardwareRevisionValid =
      report.hardwareRevision != 0 && report.hardwareRevision != 0xffffffffU;

  const std::array statusRegisters{
      report.dmaGlobalConfiguration, report.dmaHostConfiguration,
      report.udmaWirelessConfiguration, report.dmaDummyControl};
  assessment.registerValuesValid = true;
  for (const auto value : statusRegisters) {
    if (value == 0xffffffffU) {
      assessment.registerValuesValid = false;
      break;
    }
  }

  assessment.txDmaEnabled = hasBit(report.dmaGlobalConfiguration, 0);
  assessment.txDmaBusy = hasBit(report.dmaGlobalConfiguration, 1);
  assessment.rxDmaEnabled = hasBit(report.dmaGlobalConfiguration, 2);
  assessment.rxDmaBusy = hasBit(report.dmaGlobalConfiguration, 3);
  assessment.eventRouteEnabled = hasBit(report.dmaHostConfiguration, 6);
  assessment.udmaRxEnabled = hasBit(report.udmaWirelessConfiguration, 22);
  assessment.udmaTxEnabled = hasBit(report.udmaWirelessConfiguration, 23);
  assessment.reinitializationRequested = !hasBit(report.dmaDummyControl, 1);

  if (!assessment.chipIdentifierValid || !assessment.hardwareRevisionValid ||
      !assessment.registerValuesValid) {
    assessment.readiness = HardwareReadiness::invalid;
    return assessment;
  }

  const bool busy = assessment.txDmaBusy || assessment.rxDmaBusy;
  const bool anyEnabled =
      assessment.txDmaEnabled || assessment.rxDmaEnabled ||
      assessment.udmaTxEnabled || assessment.udmaRxEnabled ||
      assessment.eventRouteEnabled;
  const bool fullyConfigured =
      assessment.txDmaEnabled && assessment.rxDmaEnabled &&
      assessment.udmaTxEnabled && assessment.udmaRxEnabled &&
      assessment.eventRouteEnabled;
  const bool udmaStateSupported =
      report.udmaWirelessConfiguration == 0 ||
      report.udmaWirelessConfiguration == kBootstrapUdmaWirelessConfiguration;
  assessment.safeForDmaConfiguration =
      !busy && !assessment.txDmaEnabled && !assessment.rxDmaEnabled &&
      !assessment.eventRouteEnabled && udmaStateSupported;

  if (busy) {
    assessment.readiness = HardwareReadiness::active;
  } else if (fullyConfigured) {
    assessment.readiness = HardwareReadiness::configured;
  } else if (anyEnabled) {
    assessment.readiness = HardwareReadiness::partiallyConfigured;
  } else {
    assessment.readiness = HardwareReadiness::quiescent;
  }
  return assessment;
}

} // namespace alfa
