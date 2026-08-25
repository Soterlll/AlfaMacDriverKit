#include "Mt7921BluetoothFirmwareSession.hpp"

#include <utility>

namespace alfa {

Mt7921BluetoothFirmwareSession::Mt7921BluetoothFirmwareSession(
    Mt7921BluetoothFirmwareDownloadPlan plan) noexcept
    : plan_(std::move(plan)),
      state_(plan_.sections.empty()
                 ? Mt7921BluetoothFirmwareSessionState::failed
                 : Mt7921BluetoothFirmwareSessionState::active),
      error_(plan_.sections.empty()
                 ? Mt7921BluetoothFirmwareSessionError::unexpectedEvent
                 : Mt7921BluetoothFirmwareSessionError::none),
      phase_(Phase::sectionMetadata), sectionPlanIndex_(0), chunkIndex_(0),
      progressResponses_(0) {}

Mt7921BluetoothFirmwareSessionState
Mt7921BluetoothFirmwareSession::state() const noexcept {
  return state_;
}

Mt7921BluetoothFirmwareSessionError
Mt7921BluetoothFirmwareSession::error() const noexcept {
  return error_;
}

std::optional<Mt7921BluetoothFirmwareStep>
Mt7921BluetoothFirmwareSession::currentStep() const noexcept {
  if (state_ != Mt7921BluetoothFirmwareSessionState::active ||
      sectionPlanIndex_ >= plan_.sections.size()) {
    return std::nullopt;
  }

  const Mt7921BluetoothFirmwareSectionPlan &sectionPlan =
      plan_.sections[sectionPlanIndex_];
  if (phase_ == Phase::sectionMetadata) {
    return Mt7921BluetoothFirmwareStep{
        Mt7921BluetoothFirmwareStepKind::sectionMetadata,
        sectionPlan.sectionIndex, 0, 0, 0};
  }

  if (chunkIndex_ >= sectionPlan.chunks.size()) {
    return std::nullopt;
  }
  const Mt7921BluetoothFirmwareChunk &chunk = sectionPlan.chunks[chunkIndex_];
  return Mt7921BluetoothFirmwareStep{
      Mt7921BluetoothFirmwareStepKind::sectionData, sectionPlan.sectionIndex,
      chunk.dataOffset, chunk.length,
      static_cast<std::uint8_t>(chunk.position)};
}

bool Mt7921BluetoothFirmwareSession::accept(
    const Mt7921BluetoothWmtEvent &event) noexcept {
  if (state_ != Mt7921BluetoothFirmwareSessionState::active ||
      event.operation != Mt7921BluetoothWmtOperation::patchDownload) {
    fail(Mt7921BluetoothFirmwareSessionError::unexpectedEvent);
    return false;
  }

  if (phase_ == Phase::sectionMetadata) {
    if (event.flag == 0) {
      phase_ = Phase::sectionData;
      chunkIndex_ = 0;
      progressResponses_ = 0;
      return true;
    }
    if (event.flag == 1) {
      ++progressResponses_;
      if (progressResponses_ >= maximumProgressResponses) {
        fail(Mt7921BluetoothFirmwareSessionError::progressRetryLimit);
        return false;
      }
      return true;
    }
    if (event.flag == 2) {
      advanceSection();
      return true;
    }

    fail(Mt7921BluetoothFirmwareSessionError::unexpectedEvent);
    return false;
  }

  if (event.flag == 1 || event.flag > 2) {
    fail(Mt7921BluetoothFirmwareSessionError::unexpectedEvent);
    return false;
  }

  const Mt7921BluetoothFirmwareSectionPlan &sectionPlan =
      plan_.sections[sectionPlanIndex_];
  ++chunkIndex_;
  if (chunkIndex_ >= sectionPlan.chunks.size()) {
    advanceSection();
  }
  return true;
}

void Mt7921BluetoothFirmwareSession::advanceSection() noexcept {
  ++sectionPlanIndex_;
  chunkIndex_ = 0;
  progressResponses_ = 0;
  phase_ = Phase::sectionMetadata;
  if (sectionPlanIndex_ >= plan_.sections.size()) {
    state_ = Mt7921BluetoothFirmwareSessionState::complete;
  }
}

void Mt7921BluetoothFirmwareSession::fail(
    Mt7921BluetoothFirmwareSessionError error) noexcept {
  state_ = Mt7921BluetoothFirmwareSessionState::failed;
  error_ = error;
}

} // namespace alfa
