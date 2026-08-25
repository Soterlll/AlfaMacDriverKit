#include "Mt7921BluetoothFirmwareSession.hpp"

#include <cassert>
#include <cstddef>
#include <vector>

namespace {

alfa::Mt7921BluetoothWmtEvent patchEvent(std::uint8_t flag) {
  return alfa::Mt7921BluetoothWmtEvent{
      2, alfa::Mt7921BluetoothWmtOperation::patchDownload, flag, {}};
}

alfa::Mt7921BluetoothFirmwareDownloadPlan makePlan() {
  return alfa::Mt7921BluetoothFirmwareDownloadPlan{
      {{4,
        {{100, 250, alfa::Mt7921BluetoothWmtChunkPosition::first},
         {350, 10, alfa::Mt7921BluetoothWmtChunkPosition::last}}},
       {7, {{500, 20, alfa::Mt7921BluetoothWmtChunkPosition::first}}}},
      280,
      3};
}

} // namespace

int main() {
  const auto plan = makePlan();
  alfa::Mt7921BluetoothFirmwareSession session(plan);
  assert(session.state() == alfa::Mt7921BluetoothFirmwareSessionState::active);
  assert(session.error() == alfa::Mt7921BluetoothFirmwareSessionError::none);

  auto step = session.currentStep();
  assert(step.has_value());
  assert(step->kind == alfa::Mt7921BluetoothFirmwareStepKind::sectionMetadata);
  assert(step->sectionIndex == 4);
  assert(step->flag == 0);

  assert(session.accept(patchEvent(0)));
  step = session.currentStep();
  assert(step.has_value());
  assert(step->kind == alfa::Mt7921BluetoothFirmwareStepKind::sectionData);
  assert(step->sectionIndex == 4);
  assert(step->sourceOffset == 100);
  assert(step->sourceLength == 250);
  assert(step->flag == 1);

  assert(session.accept(patchEvent(0)));
  step = session.currentStep();
  assert(step.has_value());
  assert(step->sourceOffset == 350);
  assert(step->sourceLength == 10);
  assert(step->flag == 3);

  assert(session.accept(patchEvent(2)));
  step = session.currentStep();
  assert(step.has_value());
  assert(step->kind == alfa::Mt7921BluetoothFirmwareStepKind::sectionMetadata);
  assert(step->sectionIndex == 7);

  assert(session.accept(patchEvent(2)));
  assert(session.state() ==
         alfa::Mt7921BluetoothFirmwareSessionState::complete);
  assert(!session.currentStep());

  alfa::Mt7921BluetoothFirmwareSession progressSession(plan);
  for (std::size_t index = 1;
       index < alfa::Mt7921BluetoothFirmwareSession::maximumProgressResponses;
       ++index) {
    assert(progressSession.accept(patchEvent(1)));
    assert(progressSession.currentStep()->kind ==
           alfa::Mt7921BluetoothFirmwareStepKind::sectionMetadata);
  }
  assert(!progressSession.accept(patchEvent(1)));
  assert(progressSession.state() ==
         alfa::Mt7921BluetoothFirmwareSessionState::failed);
  assert(progressSession.error() ==
         alfa::Mt7921BluetoothFirmwareSessionError::progressRetryLimit);

  alfa::Mt7921BluetoothFirmwareSession badOperationSession(plan);
  assert(!badOperationSession.accept(alfa::Mt7921BluetoothWmtEvent{
      2, alfa::Mt7921BluetoothWmtOperation::functionControl, 0, {}}));
  assert(badOperationSession.error() ==
         alfa::Mt7921BluetoothFirmwareSessionError::unexpectedEvent);

  alfa::Mt7921BluetoothFirmwareSession badChunkSession(plan);
  assert(badChunkSession.accept(patchEvent(0)));
  assert(!badChunkSession.accept(patchEvent(1)));
  assert(badChunkSession.state() ==
         alfa::Mt7921BluetoothFirmwareSessionState::failed);

  const alfa::Mt7921BluetoothFirmwareDownloadPlan emptyPlan{{}, 0, 0};
  alfa::Mt7921BluetoothFirmwareSession emptySession(emptyPlan);
  assert(emptySession.state() ==
         alfa::Mt7921BluetoothFirmwareSessionState::failed);
  assert(!emptySession.currentStep());
  return 0;
}
