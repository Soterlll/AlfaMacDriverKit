#include "FirmwareLoader.hpp"

#include <limits>

namespace alfa {

namespace {

constexpr std::uint32_t kMaximumChunkLength = 4096;
constexpr std::size_t kMaximumFirmwareSize = 16 * 1024 * 1024;
constexpr std::size_t kMaximumRegionCount = 64;
constexpr std::size_t kMaximumChunkCount = 8192;

bool checkedAdd(std::size_t left, std::size_t right, std::size_t &result) {
  if (right > std::numeric_limits<std::size_t>::max() - left) {
    return false;
  }
  result = left + right;
  return true;
}

bool rangesOverlap(std::size_t leftOffset, std::size_t leftLength,
                   std::size_t rightOffset, std::size_t rightLength) {
  std::size_t leftEnd = 0;
  std::size_t rightEnd = 0;
  return !checkedAdd(leftOffset, leftLength, leftEnd) ||
         !checkedAdd(rightOffset, rightLength, rightEnd) ||
         (leftOffset < rightEnd && rightOffset < leftEnd);
}

bool validatePlan(const FirmwareDownloadPlan &plan) {
  if (plan.regions.empty() || plan.regions.size() > kMaximumRegionCount ||
      plan.totalBytes == 0 || plan.totalBytes > kMaximumFirmwareSize ||
      plan.totalChunks == 0 || plan.totalChunks > kMaximumChunkCount) {
    return false;
  }

  std::size_t totalBytes = 0;
  std::size_t totalChunks = 0;
  for (std::size_t regionIndex = 0; regionIndex < plan.regions.size();
       ++regionIndex) {
    const FirmwareRegionPlan &region = plan.regions[regionIndex];
    if (region.length == 0 || region.targetAddress == 0 ||
        region.length > UINT32_MAX - region.targetAddress ||
        region.chunks.empty()) {
      return false;
    }

    if (region.chunks.size() > kMaximumChunkCount - totalChunks) {
      return false;
    }

    const std::size_t regionFileOffset = region.chunks.front().fileOffset;
    for (std::size_t otherIndex = 0; otherIndex < regionIndex; ++otherIndex) {
      const FirmwareRegionPlan &other = plan.regions[otherIndex];
      if (rangesOverlap(regionFileOffset, region.length,
                        other.chunks.front().fileOffset, other.length) ||
          rangesOverlap(region.targetAddress, region.length,
                        other.targetAddress, other.length)) {
        return false;
      }
    }

    std::size_t covered = 0;
    const std::size_t firstFileOffset = region.chunks.front().fileOffset;
    for (const FirmwareChunk &chunk : region.chunks) {
      std::size_t expectedFileOffset = 0;
      if (!checkedAdd(firstFileOffset, covered, expectedFileOffset)) {
        return false;
      }
      if (chunk.length == 0 || chunk.length > kMaximumChunkLength ||
          chunk.fileOffset != expectedFileOffset ||
          chunk.targetAddress != region.targetAddress + covered ||
          chunk.length > region.length - covered) {
        return false;
      }
      covered += chunk.length;
    }
    if (covered != region.length) {
      return false;
    }
    if (!checkedAdd(totalBytes, covered, totalBytes)) {
      return false;
    }
    totalChunks += region.chunks.size();
  }
  return totalBytes == plan.totalBytes && totalChunks == plan.totalChunks;
}

bool firmwareContainsPlan(const FirmwareDownloadPlan &plan,
                          std::size_t firmwareSize) {
  if (firmwareSize == 0 || firmwareSize > kMaximumFirmwareSize) {
    return false;
  }
  for (const FirmwareRegionPlan &region : plan.regions) {
    for (const FirmwareChunk &chunk : region.chunks) {
      if (chunk.fileOffset > firmwareSize ||
          chunk.length > firmwareSize - chunk.fileOffset) {
        return false;
      }
    }
  }
  return true;
}

} // namespace

FirmwareLoader::FirmwareLoader(FirmwareLoadTransport &transport) noexcept
    : transport_(transport) {}

std::error_code FirmwareLoader::loadPatch(const FirmwareDownloadPlan &plan,
                                          std::span<const std::byte> firmware) {
  if (state_ != FirmwareLoadState::idle ||
      plan.kind != FirmwareKind::romPatch || !validatePlan(plan)) {
    return std::make_error_code(std::errc::operation_not_permitted);
  }
  if (!firmwareContainsPlan(plan, firmware.size())) {
    return std::make_error_code(std::errc::message_size);
  }
  bool patchAlreadyLoaded = false;
  if (const std::error_code error =
          transport_.acquirePatchSemaphore(patchAlreadyLoaded)) {
    return fail(error);
  }
  if (patchAlreadyLoaded) {
    state_ = FirmwareLoadState::patchLoaded;
    return {};
  }
  patchSemaphoreHeld_ = true;
  state_ = FirmwareLoadState::patchSemaphoreHeld;

  if (const std::error_code error = sendPlan(plan, firmware)) {
    return fail(error);
  }
  if (const std::error_code error = transport_.startPatch()) {
    return fail(error);
  }
  if (const std::error_code error = transport_.releasePatchSemaphore()) {
    return fail(error);
  }
  patchSemaphoreHeld_ = false;

  state_ = FirmwareLoadState::patchLoaded;
  return {};
}

std::error_code FirmwareLoader::loadRam(const FirmwareDownloadPlan &plan,
                                        std::span<const std::byte> firmware) {
  if (state_ != FirmwareLoadState::patchLoaded ||
      plan.kind != FirmwareKind::wmRam || !validatePlan(plan)) {
    return std::make_error_code(std::errc::operation_not_permitted);
  }
  if (!firmwareContainsPlan(plan, firmware.size())) {
    return std::make_error_code(std::errc::message_size);
  }

  if (const std::error_code error = sendPlan(plan, firmware)) {
    return fail(error);
  }
  state_ = FirmwareLoadState::ramLoaded;

  std::uint32_t overrideAddress = 0;
  for (const FirmwareRegionPlan &region : plan.regions) {
    if ((region.downloadInfo & 0x20) != 0) {
      overrideAddress = region.targetAddress;
    }
  }
  if (const std::error_code error = transport_.startRam(overrideAddress)) {
    return fail(error);
  }

  state_ = FirmwareLoadState::started;
  return {};
}

FirmwareLoadState FirmwareLoader::state() const noexcept { return state_; }

void FirmwareLoader::reset() noexcept {
  transport_.abort();
  if (patchSemaphoreHeld_) {
    transport_.releasePatchSemaphore();
    patchSemaphoreHeld_ = false;
  }
  state_ = FirmwareLoadState::idle;
}

std::error_code FirmwareLoader::sendPlan(const FirmwareDownloadPlan &plan,
                                         std::span<const std::byte> firmware) {
  for (const FirmwareRegionPlan &region : plan.regions) {
    if (const std::error_code error =
            transport_.beginRegion(plan.kind, region)) {
      return error;
    }
    for (const FirmwareChunk &chunk : region.chunks) {
      if (chunk.length == 0 || chunk.fileOffset > firmware.size() ||
          chunk.length > firmware.size() - chunk.fileOffset) {
        return std::make_error_code(std::errc::message_size);
      }
      const auto bytes = firmware.subspan(chunk.fileOffset, chunk.length);
      if (const std::error_code error =
              transport_.sendChunk(plan.kind, chunk, bytes)) {
        return error;
      }
    }
    if (const std::error_code error = transport_.finishRegion(plan.kind)) {
      return error;
    }
  }
  return {};
}

std::error_code FirmwareLoader::fail(std::error_code error) noexcept {
  transport_.abort();
  if (patchSemaphoreHeld_) {
    const std::error_code releaseError = transport_.releasePatchSemaphore();
    patchSemaphoreHeld_ = false;
    if (!error && releaseError) {
      error = releaseError;
    }
  }
  state_ = FirmwareLoadState::failed;
  return error ? error : std::make_error_code(std::errc::io_error);
}

} // namespace alfa
