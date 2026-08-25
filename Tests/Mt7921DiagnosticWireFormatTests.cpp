#include "Mt7921DiagnosticWireFormat.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>

namespace {

bool hasFlag(std::uint32_t flags, alfa::DiagnosticWireFlag flag) {
  return (flags & static_cast<std::uint32_t>(flag)) != 0;
}

void testStableLayoutAndHeader() {
  static_assert(offsetof(alfa::Mt7921DiagnosticWireSnapshot, version) == 0);
  static_assert(offsetof(alfa::Mt7921DiagnosticWireSnapshot, size) == 4);
  static_assert(offsetof(alfa::Mt7921DiagnosticWireSnapshot, chipIdentifier) ==
                8);
  static_assert(offsetof(alfa::Mt7921DiagnosticWireSnapshot, readiness) == 32);
  static_assert(offsetof(alfa::Mt7921DiagnosticWireSnapshot, flags) == 36);
  static_assert(offsetof(alfa::Mt7921DiagnosticWireSnapshot, reserved) == 40);

  alfa::Mt7921DiagnosticSnapshot snapshot;
  const auto wire = alfa::Mt7921DiagnosticWireEncoder::encode(snapshot);

  assert(sizeof(wire) == 64);
  assert(wire.version == alfa::kDiagnosticWireVersion);
  assert(wire.size == 64);
  assert(std::all_of(wire.reserved.begin(), wire.reserved.end(),
                     [](std::uint32_t value) { return value == 0; }));
}

void testEncodesReportAndAssessment() {
  alfa::Mt7921DiagnosticSnapshot snapshot;
  snapshot.report = {0x7921, 0x10, 0x01, 0x40, 0x00c00000, 0x02};
  snapshot.assessment.readiness = alfa::HardwareReadiness::configured;
  snapshot.assessment.chipIdentifierValid = true;
  snapshot.assessment.hardwareRevisionValid = true;
  snapshot.assessment.registerValuesValid = true;
  snapshot.assessment.txDmaEnabled = true;
  snapshot.assessment.rxDmaEnabled = true;
  snapshot.assessment.eventRouteEnabled = true;
  snapshot.assessment.udmaTxEnabled = true;
  snapshot.assessment.udmaRxEnabled = true;
  snapshot.assessment.reinitializationRequested = true;

  const auto wire = alfa::Mt7921DiagnosticWireEncoder::encode(snapshot);
  assert(wire.chipIdentifier == 0x7921);
  assert(wire.hardwareRevision == 0x10);
  assert(wire.dmaGlobalConfiguration == 0x01);
  assert(wire.dmaHostConfiguration == 0x40);
  assert(wire.udmaWirelessConfiguration == 0x00c00000);
  assert(wire.dmaDummyControl == 0x02);
  assert(wire.readiness == alfa::DiagnosticWireReadiness::configured);
  assert(hasFlag(wire.flags, alfa::diagnosticChipIdentifierValid));
  assert(hasFlag(wire.flags, alfa::diagnosticHardwareRevisionValid));
  assert(hasFlag(wire.flags, alfa::diagnosticRegisterValuesValid));
  assert(hasFlag(wire.flags, alfa::diagnosticTxDmaEnabled));
  assert(hasFlag(wire.flags, alfa::diagnosticRxDmaEnabled));
  assert(hasFlag(wire.flags, alfa::diagnosticEventRouteEnabled));
  assert(hasFlag(wire.flags, alfa::diagnosticUdmaTxEnabled));
  assert(hasFlag(wire.flags, alfa::diagnosticUdmaRxEnabled));
  assert(hasFlag(wire.flags, alfa::diagnosticReinitializationRequested));
  assert(!hasFlag(wire.flags, alfa::diagnosticSafeForDmaConfiguration));
}

void testEncodesSafeQuiescentFlag() {
  alfa::Mt7921DiagnosticSnapshot snapshot;
  snapshot.assessment.readiness = alfa::HardwareReadiness::quiescent;
  snapshot.assessment.safeForDmaConfiguration = true;

  const auto wire = alfa::Mt7921DiagnosticWireEncoder::encode(snapshot);
  assert(wire.readiness == alfa::DiagnosticWireReadiness::quiescent);
  assert(hasFlag(wire.flags, alfa::diagnosticSafeForDmaConfiguration));
}

} // namespace

int main() {
  testStableLayoutAndHeader();
  testEncodesReportAndAssessment();
  testEncodesSafeQuiescentFlag();
  return 0;
}
