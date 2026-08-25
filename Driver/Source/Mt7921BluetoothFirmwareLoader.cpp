#include "Mt7921BluetoothFirmwareLoader.hpp"

#include "Mt7921BluetoothFirmwareDownloadPlan.hpp"
#include "Mt7921BluetoothFirmwareParser.hpp"
#include "Mt7921BluetoothFirmwareSession.hpp"

namespace alfa {

Mt7921BluetoothFirmwareLoader::Mt7921BluetoothFirmwareLoader(
    Mt7921BluetoothUsbTransport &transport,
    Mt7921BluetoothFirmwareTiming &timing) noexcept
    : transport_(transport), timing_(timing) {}

Mt7921BluetoothFirmwareLoadError
Mt7921BluetoothFirmwareLoader::load(std::span<const std::byte> firmware) {
  const auto image = Mt7921BluetoothFirmwareParser::parse(firmware);
  if (!image) {
    return Mt7921BluetoothFirmwareLoadError::invalidFirmware;
  }
  const auto plan =
      Mt7921BluetoothFirmwareDownloadPlan::create(*image, firmware.size());
  if (!plan) {
    return Mt7921BluetoothFirmwareLoadError::invalidFirmware;
  }

  Mt7921BluetoothFirmwareSession session(*plan);
  while (session.state() == Mt7921BluetoothFirmwareSessionState::active) {
    const auto step = session.currentStep();
    if (!step || step->sectionIndex >= image->sections.size()) {
      return Mt7921BluetoothFirmwareLoadError::sessionFailed;
    }

    std::optional<std::array<
        std::byte, Mt7921BluetoothFirmwareParser::downloadMetadataSize>>
        metadata;
    std::span<const std::byte> payload;
    if (step->kind == Mt7921BluetoothFirmwareStepKind::sectionMetadata) {
      metadata = Mt7921BluetoothFirmwareParser::makeDownloadMetadata(
          firmware, image->sections[step->sectionIndex]);
      if (!metadata) {
        return Mt7921BluetoothFirmwareLoadError::invalidFirmware;
      }
      payload = *metadata;
    } else {
      if (step->sourceOffset > firmware.size() ||
          step->sourceLength > firmware.size() - step->sourceOffset) {
        return Mt7921BluetoothFirmwareLoadError::invalidFirmware;
      }
      payload = firmware.subspan(step->sourceOffset, step->sourceLength);
    }

    if (!transport_.sendWmtCommand(Mt7921BluetoothWmtOperation::patchDownload,
                                   step->flag, payload)) {
      return Mt7921BluetoothFirmwareLoadError::transferFailed;
    }

    const auto event = receiveEvent();
    if (!event) {
      return Mt7921BluetoothFirmwareLoadError::responseTimeout;
    }
    const bool progressResponse =
        step->kind == Mt7921BluetoothFirmwareStepKind::sectionMetadata &&
        event->operation == Mt7921BluetoothWmtOperation::patchDownload &&
        event->flag == 1;
    if (!session.accept(*event)) {
      return Mt7921BluetoothFirmwareLoadError::sessionFailed;
    }
    if (progressResponse &&
        session.state() == Mt7921BluetoothFirmwareSessionState::active) {
      timing_.waitBeforeProgressRetry();
    }
  }

  if (session.state() != Mt7921BluetoothFirmwareSessionState::complete) {
    return Mt7921BluetoothFirmwareLoadError::sessionFailed;
  }
  timing_.waitForActivation();
  return Mt7921BluetoothFirmwareLoadError::none;
}

std::optional<Mt7921BluetoothWmtEvent>
Mt7921BluetoothFirmwareLoader::receiveEvent() {
  for (std::size_t attempt = 0; attempt < maximumEventPolls; ++attempt) {
    if (auto event = transport_.receiveWmtEvent()) {
      return event;
    }
    if (attempt + 1 < maximumEventPolls) {
      timing_.waitForEventPoll();
    }
  }
  return std::nullopt;
}

} // namespace alfa
