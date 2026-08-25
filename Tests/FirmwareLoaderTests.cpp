#include "FirmwareLoader.hpp"

#include <cassert>
#include <cstddef>
#include <system_error>
#include <vector>

namespace {

class FakeFirmwareTransport final : public alfa::FirmwareLoadTransport {
public:
  std::error_code injectedError{};
  std::size_t failAtChunk{0};
  std::size_t chunksSent{0};
  std::size_t regionsBegun{0};
  std::size_t regionsFinished{0};
  std::size_t acquireCalls{0};
  std::size_t releaseCalls{0};
  std::size_t abortCalls{0};
  std::size_t startPatchCalls{0};
  std::size_t startRamCalls{0};
  std::uint32_t ramOverrideAddress{0};
  bool reportPatchAlreadyLoaded{false};

  std::error_code acquirePatchSemaphore(bool &patchAlreadyLoaded) override {
    ++acquireCalls;
    patchAlreadyLoaded = reportPatchAlreadyLoaded;
    return {};
  }
  std::error_code releasePatchSemaphore() override {
    ++releaseCalls;
    return {};
  }
  std::error_code beginRegion(alfa::FirmwareKind,
                              const alfa::FirmwareRegionPlan &) override {
    ++regionsBegun;
    return {};
  }
  std::error_code sendChunk(alfa::FirmwareKind, const alfa::FirmwareChunk &,
                            std::span<const std::byte>) override {
    ++chunksSent;
    if (failAtChunk != 0 && chunksSent == failAtChunk) {
      return injectedError;
    }
    return {};
  }
  std::error_code finishRegion(alfa::FirmwareKind) override {
    ++regionsFinished;
    return {};
  }
  std::error_code startPatch() override {
    ++startPatchCalls;
    return {};
  }
  std::error_code startRam(std::uint32_t overrideAddress) override {
    ++startRamCalls;
    ramOverrideAddress = overrideAddress;
    return {};
  }
  void abort() noexcept override { ++abortCalls; }
};

alfa::FirmwareDownloadPlan makePatchPlan() {
  return alfa::FirmwareDownloadPlan{
      alfa::FirmwareKind::romPatch,
      {alfa::FirmwareRegionPlan{0x900000,
                                8,
                                0,
                                {alfa::FirmwareChunk{0, 0x900000, 4},
                                 alfa::FirmwareChunk{4, 0x900004, 4}}}},
      8,
      2};
}

alfa::FirmwareDownloadPlan makeRamPlan() {
  return alfa::FirmwareDownloadPlan{
      alfa::FirmwareKind::wmRam,
      {alfa::FirmwareRegionPlan{
          0x100000, 4, 0x20, {alfa::FirmwareChunk{0, 0x100000, 4}}}},
      4,
      1};
}

} // namespace

int main() {
  std::vector<std::byte> patchBytes(8);
  std::vector<std::byte> ramBytes(4);

  FakeFirmwareTransport transport;
  alfa::FirmwareLoader loader{transport};
  assert(loader.state() == alfa::FirmwareLoadState::idle);
  assert(loader.loadRam(makeRamPlan(), ramBytes) ==
         std::make_error_code(std::errc::operation_not_permitted));
  assert(!loader.loadPatch(makePatchPlan(), patchBytes));
  assert(loader.state() == alfa::FirmwareLoadState::patchLoaded);
  assert(transport.acquireCalls == 1);
  assert(transport.releaseCalls == 1);
  assert(transport.chunksSent == 2);
  assert(transport.startPatchCalls == 1);
  assert(!loader.loadRam(makeRamPlan(), ramBytes));
  assert(loader.state() == alfa::FirmwareLoadState::started);
  assert(transport.startRamCalls == 1);
  assert(transport.ramOverrideAddress == 0x100000);

  FakeFirmwareTransport alreadyLoadedTransport;
  alreadyLoadedTransport.reportPatchAlreadyLoaded = true;
  alfa::FirmwareLoader alreadyLoadedLoader{alreadyLoadedTransport};
  assert(!alreadyLoadedLoader.loadPatch(makePatchPlan(), patchBytes));
  assert(alreadyLoadedLoader.state() == alfa::FirmwareLoadState::patchLoaded);
  assert(alreadyLoadedTransport.acquireCalls == 1);
  assert(alreadyLoadedTransport.chunksSent == 0);
  assert(alreadyLoadedTransport.startPatchCalls == 0);
  assert(alreadyLoadedTransport.releaseCalls == 0);
  assert(!alreadyLoadedLoader.loadRam(makeRamPlan(), ramBytes));
  assert(alreadyLoadedLoader.state() == alfa::FirmwareLoadState::started);

  FakeFirmwareTransport failingTransport;
  failingTransport.failAtChunk = 2;
  failingTransport.injectedError = std::make_error_code(std::errc::timed_out);
  alfa::FirmwareLoader failingLoader{failingTransport};
  assert(failingLoader.loadPatch(makePatchPlan(), patchBytes) ==
         std::make_error_code(std::errc::timed_out));
  assert(failingLoader.state() == alfa::FirmwareLoadState::failed);
  assert(failingTransport.abortCalls == 1);
  assert(failingTransport.releaseCalls == 1);
  assert(failingTransport.startPatchCalls == 0);
  assert(failingLoader.loadRam(makeRamPlan(), ramBytes) ==
         std::make_error_code(std::errc::operation_not_permitted));
  failingLoader.reset();
  assert(failingLoader.state() == alfa::FirmwareLoadState::idle);

  FakeFirmwareTransport shortDataTransport;
  alfa::FirmwareLoader shortDataLoader{shortDataTransport};
  assert(
      shortDataLoader.loadPatch(
          makePatchPlan(), std::span<const std::byte>{patchBytes.data(), 7}) ==
      std::make_error_code(std::errc::message_size));
  assert(shortDataTransport.acquireCalls == 0);
  assert(shortDataTransport.abortCalls == 0);
  assert(shortDataTransport.releaseCalls == 0);

  auto duplicatedChunkPlan = makePatchPlan();
  duplicatedChunkPlan.regions[0].chunks[1].fileOffset = 0;
  FakeFirmwareTransport duplicatedChunkTransport;
  alfa::FirmwareLoader duplicatedChunkLoader{duplicatedChunkTransport};
  assert(duplicatedChunkLoader.loadPatch(duplicatedChunkPlan, patchBytes) ==
         std::make_error_code(std::errc::operation_not_permitted));
  assert(duplicatedChunkTransport.acquireCalls == 0);
  assert(duplicatedChunkTransport.chunksSent == 0);

  auto incorrectTotalsPlan = makePatchPlan();
  incorrectTotalsPlan.totalBytes = 7;
  FakeFirmwareTransport incorrectTotalsTransport;
  alfa::FirmwareLoader incorrectTotalsLoader{incorrectTotalsTransport};
  assert(incorrectTotalsLoader.loadPatch(incorrectTotalsPlan, patchBytes) ==
         std::make_error_code(std::errc::operation_not_permitted));
  assert(incorrectTotalsTransport.acquireCalls == 0);

  auto overlappingRegionsPlan = makePatchPlan();
  overlappingRegionsPlan.regions.push_back(alfa::FirmwareRegionPlan{
      0x900004, 4, 0, {alfa::FirmwareChunk{4, 0x900004, 4}}});
  overlappingRegionsPlan.totalBytes = 12;
  overlappingRegionsPlan.totalChunks = 3;
  FakeFirmwareTransport overlappingRegionsTransport;
  alfa::FirmwareLoader overlappingRegionsLoader{overlappingRegionsTransport};
  assert(
      overlappingRegionsLoader.loadPatch(overlappingRegionsPlan, patchBytes) ==
      std::make_error_code(std::errc::operation_not_permitted));
  assert(overlappingRegionsTransport.acquireCalls == 0);

  auto excessiveChunksPlan = makePatchPlan();
  excessiveChunksPlan.totalChunks = 8193;
  FakeFirmwareTransport excessiveChunksTransport;
  alfa::FirmwareLoader excessiveChunksLoader{excessiveChunksTransport};
  assert(excessiveChunksLoader.loadPatch(excessiveChunksPlan, patchBytes) ==
         std::make_error_code(std::errc::operation_not_permitted));
  assert(excessiveChunksTransport.acquireCalls == 0);

  std::vector<std::byte> oversizedFirmware(16 * 1024 * 1024 + 1);
  FakeFirmwareTransport oversizedFirmwareTransport;
  alfa::FirmwareLoader oversizedFirmwareLoader{oversizedFirmwareTransport};
  assert(
      oversizedFirmwareLoader.loadPatch(makePatchPlan(), oversizedFirmware) ==
      std::make_error_code(std::errc::message_size));
  assert(oversizedFirmwareTransport.acquireCalls == 0);
  return 0;
}
