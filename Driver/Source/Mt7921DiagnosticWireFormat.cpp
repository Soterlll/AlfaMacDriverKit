#include "Mt7921DiagnosticWireFormat.hpp"

namespace alfa {
namespace {

DiagnosticWireReadiness encodeReadiness(HardwareReadiness readiness) noexcept {
  switch (readiness) {
  case HardwareReadiness::quiescent:
    return DiagnosticWireReadiness::quiescent;
  case HardwareReadiness::active:
    return DiagnosticWireReadiness::active;
  case HardwareReadiness::partiallyConfigured:
    return DiagnosticWireReadiness::partiallyConfigured;
  case HardwareReadiness::configured:
    return DiagnosticWireReadiness::configured;
  case HardwareReadiness::invalid:
    return DiagnosticWireReadiness::invalid;
  }
  return DiagnosticWireReadiness::invalid;
}

void setFlag(std::uint32_t &flags, DiagnosticWireFlag flag,
             bool enabled) noexcept {
  if (enabled) {
    flags |= static_cast<std::uint32_t>(flag);
  }
}

} // namespace

Mt7921DiagnosticWireSnapshot Mt7921DiagnosticWireEncoder::encode(
    const Mt7921DiagnosticSnapshot &snapshot) noexcept {
  Mt7921DiagnosticWireSnapshot wire;
  wire.chipIdentifier = snapshot.report.chipIdentifier;
  wire.hardwareRevision = snapshot.report.hardwareRevision;
  wire.dmaGlobalConfiguration = snapshot.report.dmaGlobalConfiguration;
  wire.dmaHostConfiguration = snapshot.report.dmaHostConfiguration;
  wire.udmaWirelessConfiguration = snapshot.report.udmaWirelessConfiguration;
  wire.dmaDummyControl = snapshot.report.dmaDummyControl;
  wire.readiness = encodeReadiness(snapshot.assessment.readiness);

  setFlag(wire.flags, diagnosticChipIdentifierValid,
          snapshot.assessment.chipIdentifierValid);
  setFlag(wire.flags, diagnosticHardwareRevisionValid,
          snapshot.assessment.hardwareRevisionValid);
  setFlag(wire.flags, diagnosticRegisterValuesValid,
          snapshot.assessment.registerValuesValid);
  setFlag(wire.flags, diagnosticTxDmaEnabled, snapshot.assessment.txDmaEnabled);
  setFlag(wire.flags, diagnosticRxDmaEnabled, snapshot.assessment.rxDmaEnabled);
  setFlag(wire.flags, diagnosticTxDmaBusy, snapshot.assessment.txDmaBusy);
  setFlag(wire.flags, diagnosticRxDmaBusy, snapshot.assessment.rxDmaBusy);
  setFlag(wire.flags, diagnosticEventRouteEnabled,
          snapshot.assessment.eventRouteEnabled);
  setFlag(wire.flags, diagnosticUdmaTxEnabled,
          snapshot.assessment.udmaTxEnabled);
  setFlag(wire.flags, diagnosticUdmaRxEnabled,
          snapshot.assessment.udmaRxEnabled);
  setFlag(wire.flags, diagnosticReinitializationRequested,
          snapshot.assessment.reinitializationRequested);
  setFlag(wire.flags, diagnosticSafeForDmaConfiguration,
          snapshot.assessment.safeForDmaConfiguration);
  return wire;
}

} // namespace alfa
