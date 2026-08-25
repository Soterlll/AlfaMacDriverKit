#pragma once

#include "Mt7921UsbRxParser.hpp"
#include "PassiveScanParser.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

namespace alfa {

class Mt7921MonitorSink {
public:
  virtual ~Mt7921MonitorSink() = default;

  virtual void receivedFrame(const Mt7921RxFrameView &) {}
  virtual bool wantsRadiotapPacket() const noexcept { return true; }
  virtual void receivedRadiotapPacket(std::span<const std::byte> packet,
                                      const Mt7921RxFrameView &metadata) = 0;
  virtual void receivedTxStatus(const Mt7921TxStatus &status) = 0;
  virtual void receivedMcuEvent(std::span<const std::byte> packet) = 0;
  virtual void receivedAuxiliaryPacket(Mt7921RxPacketKind kind,
                                       std::span<const std::byte> packet) = 0;
};

enum class Mt7921MonitorPipelineError : std::uint8_t {
  none,
  malformedTransfer,
  incompleteTransfer,
  radiotapEncodingFailed,
};

struct Mt7921MonitorPipelineStatistics {
  std::uint64_t transfers{0};
  std::uint64_t frames{0};
  std::uint64_t scanObservations{0};
  std::uint64_t txStatuses{0};
  std::uint64_t mcuEvents{0};
  std::uint64_t auxiliaryPackets{0};
  std::uint64_t malformedTransfers{0};
  std::uint64_t incompleteTransfers{0};
  std::uint64_t radiotapFailures{0};
};

class Mt7921MonitorPipeline {
public:
  explicit Mt7921MonitorPipeline(Mt7921MonitorSink &sink) noexcept;

  Mt7921MonitorPipelineError process(std::span<const std::byte> transfer,
                                     Channel fallbackChannel);

  void clearScanResults() noexcept;
  const PassiveScanDatabase &scanDatabase() const noexcept;
  const Mt7921MonitorPipelineStatistics &statistics() const noexcept;

private:
  Mt7921MonitorSink &sink_;
  PassiveScanDatabase scanDatabase_;
  Mt7921MonitorPipelineStatistics statistics_;
  std::uint64_t observationSequence_{0};
};

} // namespace alfa
