#include "Mt7921MonitorPipeline.hpp"

#include "RadiotapEncoder.hpp"

#include <limits>

namespace alfa {
namespace {

void increment(std::uint64_t &value) noexcept {
  if (value != std::numeric_limits<std::uint64_t>::max()) {
    ++value;
  }
}

} // namespace

Mt7921MonitorPipeline::Mt7921MonitorPipeline(Mt7921MonitorSink &sink) noexcept
    : sink_(sink) {}

Mt7921MonitorPipelineError
Mt7921MonitorPipeline::process(std::span<const std::byte> transfer,
                               Channel fallbackChannel) {
  increment(statistics_.transfers);
  if (transfer.empty() ||
      transfer.size() > Mt7921UsbRxParser::kMaximumTransferSize) {
    increment(statistics_.malformedTransfers);
    return Mt7921MonitorPipelineError::malformedTransfer;
  }

  const auto parsed = Mt7921UsbRxParser::parseOne(transfer, fallbackChannel);
  if (parsed.disposition == Mt7921RxParseDisposition::needMoreData) {
    increment(statistics_.incompleteTransfers);
    return Mt7921MonitorPipelineError::incompleteTransfer;
  }
  if (parsed.disposition == Mt7921RxParseDisposition::malformed ||
      parsed.packet.consumedBytes == 0 ||
      parsed.packet.consumedBytes > transfer.size()) {
    increment(statistics_.malformedTransfers);
    return Mt7921MonitorPipelineError::malformedTransfer;
  }

  if (parsed.packet.frame.has_value()) {
    const auto &frame = *parsed.packet.frame;
    sink_.receivedFrame(frame);
    if (sink_.wantsRadiotapPacket()) {
      const auto radiotap = RadiotapEncoder::encode(frame);
      if (!radiotap) {
        increment(statistics_.radiotapFailures);
        return Mt7921MonitorPipelineError::radiotapEncodingFailed;
      }
      sink_.receivedRadiotapPacket(radiotap.packet, frame);
    }
    increment(statistics_.frames);

    const auto scan = PassiveScanParser::parse(frame);
    if (scan.disposition == PassiveScanParseDisposition::complete) {
      increment(observationSequence_);
      scanDatabase_.observe(scan.network, observationSequence_);
      increment(statistics_.scanObservations);
    }
  } else if (parsed.packet.txStatus.has_value()) {
    sink_.receivedTxStatus(*parsed.packet.txStatus);
    increment(statistics_.txStatuses);
  } else if (parsed.packet.kind == Mt7921RxPacketKind::mcuEvent) {
    sink_.receivedMcuEvent(parsed.packet.rawPacket);
    increment(statistics_.mcuEvents);
  } else {
    sink_.receivedAuxiliaryPacket(parsed.packet.kind, parsed.packet.rawPacket);
    increment(statistics_.auxiliaryPackets);
  }

  return Mt7921MonitorPipelineError::none;
}

void Mt7921MonitorPipeline::clearScanResults() noexcept {
  scanDatabase_.clear();
  observationSequence_ = 0;
}

const PassiveScanDatabase &
Mt7921MonitorPipeline::scanDatabase() const noexcept {
  return scanDatabase_;
}

const Mt7921MonitorPipelineStatistics &
Mt7921MonitorPipeline::statistics() const noexcept {
  return statistics_;
}

} // namespace alfa
