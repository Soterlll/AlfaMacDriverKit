#include "Mt7921FirmwareTransport.hpp"

#include "Mt7921FirmwareDownloadMode.hpp"
#include "Mt7921FirmwareProtocol.hpp"
#include "Mt7921FirmwareResponse.hpp"

namespace alfa {

Mt7921FirmwareTransport::Mt7921FirmwareTransport(
    McuCommandTransport &mcu) noexcept
    : mcu_(mcu) {}

std::error_code
Mt7921FirmwareTransport::acquirePatchSemaphore(bool &patchAlreadyLoaded) {
  patchAlreadyLoaded = false;
  const auto payload = Mt7921FirmwareProtocol::patchSemaphorePayload(true);
  OwnedMcuResponse response;
  if (const std::error_code error = execute(
          Mt7921FirmwareProtocol::kPatchSemaphoreControl, payload, response)) {
    return error;
  }

  switch (Mt7921FirmwareResponse::interpretPatchSemaphoreAcquire(response)) {
  case PatchSemaphoreAcquireResult::alreadyLoaded:
    patchAlreadyLoaded = true;
    return {};
  case PatchSemaphoreAcquireResult::acquired:
    return {};
  case PatchSemaphoreAcquireResult::retry:
    return std::make_error_code(std::errc::resource_unavailable_try_again);
  case PatchSemaphoreAcquireResult::invalid:
    return std::make_error_code(std::errc::bad_message);
  }
  return std::make_error_code(std::errc::bad_message);
}

std::error_code Mt7921FirmwareTransport::releasePatchSemaphore() {
  const auto payload = Mt7921FirmwareProtocol::patchSemaphorePayload(false);
  OwnedMcuResponse response;
  if (const std::error_code error = execute(
          Mt7921FirmwareProtocol::kPatchSemaphoreControl, payload, response)) {
    return error;
  }
  return Mt7921FirmwareResponse::patchSemaphoreReleaseSucceeded(response)
             ? std::error_code{}
             : std::make_error_code(std::errc::resource_unavailable_try_again);
}

std::error_code
Mt7921FirmwareTransport::beginRegion(FirmwareKind kind,
                                     const FirmwareRegionPlan &region) {
  const auto mode =
      Mt7921FirmwareDownloadMode::generate(kind, region.downloadInfo);
  if (!mode || region.targetAddress == 0 || region.length == 0) {
    return std::make_error_code(std::errc::invalid_argument);
  }

  const auto payload = Mt7921FirmwareProtocol::regionPayload(
      region.targetAddress, region.length, *mode);
  const std::uint8_t command =
      kind == FirmwareKind::romPatch && region.targetAddress == 0x900000
          ? Mt7921FirmwareProtocol::kPatchStartRequest
          : Mt7921FirmwareProtocol::kTargetAddressLengthRequest;
  OwnedMcuResponse response;
  return execute(command, payload, response);
}

std::error_code
Mt7921FirmwareTransport::sendChunk(FirmwareKind, const FirmwareChunk &chunk,
                                   std::span<const std::byte> data) {
  if (chunk.length == 0 || chunk.length != data.size() ||
      data.size() > Mt7921FirmwareProtocol::kMaximumScatterLength) {
    return std::make_error_code(std::errc::invalid_argument);
  }
  return mcu_.sendScatter(data);
}

std::error_code Mt7921FirmwareTransport::finishRegion(FirmwareKind) {
  return {};
}

std::error_code Mt7921FirmwareTransport::startPatch() {
  const auto payload = Mt7921FirmwareProtocol::patchFinishPayload();
  OwnedMcuResponse response;
  if (const std::error_code error = execute(
          Mt7921FirmwareProtocol::kPatchFinishRequest, payload, response)) {
    return error;
  }
  return Mt7921FirmwareResponse::patchFinishSucceeded(response)
             ? std::error_code{}
             : std::make_error_code(std::errc::io_error);
}

std::error_code
Mt7921FirmwareTransport::startRam(std::uint32_t overrideAddress) {
  const auto payload = Mt7921FirmwareProtocol::firmwareStartPayload(
      overrideAddress, overrideAddress != 0);
  OwnedMcuResponse response;
  return execute(Mt7921FirmwareProtocol::kFirmwareStartRequest, payload,
                 response);
}

void Mt7921FirmwareTransport::abort() noexcept {}

std::error_code
Mt7921FirmwareTransport::execute(std::uint8_t command,
                                 std::span<const std::byte> payload,
                                 OwnedMcuResponse &response) {
  return mcu_.execute(command, payload, response);
}

} // namespace alfa
