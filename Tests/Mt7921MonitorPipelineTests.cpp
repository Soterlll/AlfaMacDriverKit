#include "Mt7921MonitorPipeline.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

void write32(std::vector<std::byte> &bytes, std::size_t offset,
             std::uint32_t value) {
  bytes[offset] = static_cast<std::byte>(value);
  bytes[offset + 1] = static_cast<std::byte>(value >> 8U);
  bytes[offset + 2] = static_cast<std::byte>(value >> 16U);
  bytes[offset + 3] = static_cast<std::byte>(value >> 24U);
}

std::vector<std::byte> packet(std::size_t length, std::uint8_t type) {
  std::vector<std::byte> bytes((length + 3U) & ~std::size_t{3U});
  write32(bytes, 0,
          static_cast<std::uint32_t>(length) |
              (static_cast<std::uint32_t>(type) << 27U));
  return bytes;
}

std::vector<std::byte> beaconPacket() {
  constexpr std::size_t frameSize = 42;
  auto bytes = packet(24 + frameSize, 2);
  write32(bytes, 12, 6U << 8U);
  const std::size_t frame = 24;
  bytes[frame] = std::byte{0x80};
  for (std::size_t index = 0; index < 6; ++index) {
    bytes[frame + 16 + index] = static_cast<std::byte>(0x20U + index);
  }
  bytes[frame + 32] = std::byte{100};
  bytes[frame + 36] = std::byte{0};
  bytes[frame + 37] = std::byte{4};
  bytes[frame + 38] = std::byte{'T'};
  bytes[frame + 39] = std::byte{'e'};
  bytes[frame + 40] = std::byte{'s'};
  bytes[frame + 41] = std::byte{'t'};
  return bytes;
}

class Sink final : public alfa::Mt7921MonitorSink {
public:
  void receivedFrame(const alfa::Mt7921RxFrameView &) override {
    ++receivedFrames;
  }

  bool wantsRadiotapPacket() const noexcept override { return captureEnabled; }

  void receivedRadiotapPacket(std::span<const std::byte> packet,
                              const alfa::Mt7921RxFrameView &) override {
    radiotap.assign(packet.begin(), packet.end());
    ++frames;
  }

  void receivedTxStatus(const alfa::Mt7921TxStatus &) override { ++statuses; }

  void receivedMcuEvent(std::span<const std::byte>) override { ++events; }

  void receivedAuxiliaryPacket(alfa::Mt7921RxPacketKind,
                               std::span<const std::byte>) override {
    ++auxiliary;
  }

  std::vector<std::byte> radiotap;
  bool captureEnabled{true};
  std::size_t receivedFrames{0};
  std::size_t frames{0};
  std::size_t statuses{0};
  std::size_t events{0};
  std::size_t auxiliary{0};
};

} // namespace

int main() {
  Sink sink;
  alfa::Mt7921MonitorPipeline pipeline(sink);
  const alfa::Channel fallback{1, alfa::RadioBand::band2GHz};

  assert(pipeline.process(beaconPacket(), fallback) ==
         alfa::Mt7921MonitorPipelineError::none);
  assert(sink.frames == 1);
  assert(sink.receivedFrames == 1);
  assert(sink.events == 0);
  assert(!sink.radiotap.empty());
  assert(sink.radiotap[0] == std::byte{0});
  assert(pipeline.scanDatabase().size() == 1);
  assert(pipeline.statistics().frames == 1);
  assert(pipeline.statistics().scanObservations == 1);

  auto event = packet(40, 7);
  assert(pipeline.process(event, fallback) ==
         alfa::Mt7921MonitorPipelineError::none);
  assert(sink.events == 1);
  assert(pipeline.statistics().mcuEvents == 1);

  auto txDone = packet(124, 7);
  txDone[28] = std::byte{0x0f};
  write32(txDone, 76, 7U << 24U);
  assert(pipeline.process(txDone, fallback) ==
         alfa::Mt7921MonitorPipelineError::none);
  assert(sink.statuses == 1);
  assert(sink.events == 1);
  assert(pipeline.statistics().txStatuses == 1);
  assert(pipeline.statistics().mcuEvents == 1);

  auto withTail = beaconPacket();
  withTail.insert(withTail.end(), {std::byte{0xaa}, std::byte{0xbb},
                                   std::byte{0xcc}, std::byte{0xdd}});
  assert(pipeline.process(withTail, fallback) ==
         alfa::Mt7921MonitorPipelineError::none);
  assert(sink.frames == 2);
  assert(sink.receivedFrames == 2);
  assert(pipeline.statistics().incompleteTransfers == 0);

  sink.captureEnabled = false;
  const auto previousRadiotap = sink.radiotap;
  assert(pipeline.process(beaconPacket(), fallback) ==
         alfa::Mt7921MonitorPipelineError::none);
  assert(sink.frames == 2);
  assert(sink.receivedFrames == 3);
  assert(sink.radiotap == previousRadiotap);
  assert(pipeline.statistics().frames == 3);

  auto incomplete = packet(40, 7);
  incomplete.resize(30);
  assert(pipeline.process(incomplete, fallback) ==
         alfa::Mt7921MonitorPipelineError::incompleteTransfer);
  assert(pipeline.statistics().incompleteTransfers == 1);

  auto malformed = packet(24, 2);
  write32(malformed, 0, 20U | (2U << 27U));
  assert(pipeline.process(malformed, fallback) ==
         alfa::Mt7921MonitorPipelineError::malformedTransfer);
  assert(pipeline.statistics().malformedTransfers == 1);

  pipeline.clearScanResults();
  assert(pipeline.scanDatabase().size() == 0);
  return 0;
}
