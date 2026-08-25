#include "Mt7921HardwareAssessment.hpp"

#include <cassert>

namespace {

alfa::Mt7921HardwareReport baseReport() {
  alfa::Mt7921HardwareReport report;
  report.chipIdentifier = 0x7921;
  report.hardwareRevision = 0x10;
  return report;
}

void testUsbProductStyleIdentifierRemainsAccepted() {
  auto report = baseReport();
  report.chipIdentifier = 0x7961;
  const auto assessment = alfa::Mt7921HardwareReportAssessor::assess(report);
  assert(assessment.chipIdentifierValid);
  assert(assessment.readiness == alfa::HardwareReadiness::quiescent);
}

void testQuiescentReportIsSafe() {
  const auto assessment =
      alfa::Mt7921HardwareReportAssessor::assess(baseReport());
  assert(assessment.readiness == alfa::HardwareReadiness::quiescent);
  assert(assessment.chipIdentifierValid);
  assert(assessment.hardwareRevisionValid);
  assert(assessment.registerValuesValid);
  assert(assessment.reinitializationRequested);
  assert(assessment.safeForDmaConfiguration);
}

void testBusyDmaIsActiveAndUnsafe() {
  auto report = baseReport();
  report.dmaGlobalConfiguration = (1U << 1) | (1U << 3);
  const auto assessment = alfa::Mt7921HardwareReportAssessor::assess(report);
  assert(assessment.readiness == alfa::HardwareReadiness::active);
  assert(assessment.txDmaBusy);
  assert(assessment.rxDmaBusy);
  assert(!assessment.safeForDmaConfiguration);
}

void testFullyConfiguredState() {
  auto report = baseReport();
  report.dmaGlobalConfiguration = (1U << 0) | (1U << 2);
  report.dmaHostConfiguration = 1U << 6;
  report.udmaWirelessConfiguration = (1U << 22) | (1U << 23);
  report.dmaDummyControl = 1U << 1;
  const auto assessment = alfa::Mt7921HardwareReportAssessor::assess(report);
  assert(assessment.readiness == alfa::HardwareReadiness::configured);
  assert(!assessment.reinitializationRequested);
  assert(!assessment.safeForDmaConfiguration);
}

void testPartialConfigurationIsUnsafe() {
  auto report = baseReport();
  report.dmaGlobalConfiguration = 1U << 0;
  const auto assessment = alfa::Mt7921HardwareReportAssessor::assess(report);
  assert(assessment.readiness == alfa::HardwareReadiness::partiallyConfigured);
  assert(!assessment.safeForDmaConfiguration);
}

void testBootstrapUdmaStateIsSafe() {
  auto report = baseReport();
  report.udmaWirelessConfiguration = 0x00e40000;
  const auto assessment = alfa::Mt7921HardwareReportAssessor::assess(report);
  assert(assessment.readiness == alfa::HardwareReadiness::partiallyConfigured);
  assert(assessment.udmaTxEnabled);
  assert(assessment.udmaRxEnabled);
  assert(assessment.safeForDmaConfiguration);
}

void testUnknownUdmaStateIsUnsafe() {
  auto report = baseReport();
  report.udmaWirelessConfiguration = (1U << 22);
  auto assessment = alfa::Mt7921HardwareReportAssessor::assess(report);
  assert(assessment.readiness == alfa::HardwareReadiness::partiallyConfigured);
  assert(!assessment.safeForDmaConfiguration);

  report.udmaWirelessConfiguration = 0x00e40001;
  assessment = alfa::Mt7921HardwareReportAssessor::assess(report);
  assert(assessment.readiness == alfa::HardwareReadiness::partiallyConfigured);
  assert(!assessment.safeForDmaConfiguration);
}

void testCompletedInitializationBitClearsReinitializationRequest() {
  auto report = baseReport();
  report.dmaDummyControl = 1U << 1;
  const auto assessment = alfa::Mt7921HardwareReportAssessor::assess(report);
  assert(assessment.readiness == alfa::HardwareReadiness::quiescent);
  assert(!assessment.reinitializationRequested);
  assert(assessment.safeForDmaConfiguration);
}

void testInvalidIdentityAndSentinelRegisters() {
  auto wrongChip = baseReport();
  wrongChip.chipIdentifier = 0x7922;
  auto assessment = alfa::Mt7921HardwareReportAssessor::assess(wrongChip);
  assert(assessment.readiness == alfa::HardwareReadiness::invalid);
  assert(!assessment.chipIdentifierValid);

  auto invalidRegister = baseReport();
  invalidRegister.dmaHostConfiguration = 0xffffffffU;
  assessment = alfa::Mt7921HardwareReportAssessor::assess(invalidRegister);
  assert(assessment.readiness == alfa::HardwareReadiness::invalid);
  assert(!assessment.registerValuesValid);
  assert(!assessment.safeForDmaConfiguration);
}

} // namespace

int main() {
  testQuiescentReportIsSafe();
  testUsbProductStyleIdentifierRemainsAccepted();
  testBusyDmaIsActiveAndUnsafe();
  testFullyConfiguredState();
  testPartialConfigurationIsUnsafe();
  testBootstrapUdmaStateIsSafe();
  testUnknownUdmaStateIsUnsafe();
  testCompletedInitializationBitClearsReinitializationRequest();
  testInvalidIdentityAndSentinelRegisters();
  return 0;
}
