#include "Mt7921InjectionService.hpp"

namespace alfa {

Mt7921InjectionService::Mt7921InjectionService(
    Mt7921RadioController &radio, Mt7921DataPacketSink &sink) noexcept
    : radio_(radio), sink_(sink) {}

std::error_code Mt7921InjectionService::inject(
    std::span<const std::byte> ieee80211Frame,
    const Mt7921InjectionOptions &options,
    Mt7921InjectionReceipt &receipt) {
  receipt = {};
  if (options.bandwidth != Mt7921TxBandwidth::mhz20) {
    const auto error =
        std::make_error_code(std::errc::function_not_supported);
    recordFailure(error);
    return error;
  }

  auto encoded = Mt7921TxwiEncoder::encode(ieee80211Frame, options);
  if (!encoded) {
    const auto error = std::make_error_code(std::errc::invalid_argument);
    recordFailure(error);
    return error;
  }

  const std::uint32_t packetLength =
      static_cast<std::uint32_t>(encoded.usbPacket.size());
  if (const auto error = radio_.transmitAuthorizedPacket(
          options.channel, encoded.queue, encoded.usbPacket, sink_)) {
    recordFailure(error);
    return error;
  }

  const std::uint64_t sequence =
      submissions_.fetch_add(1, std::memory_order_acq_rel) + 1;
  lastUsbPacketLength_.store(packetLength, std::memory_order_release);
  lastPacketIdentifier_.store(options.packetIdentifier,
                              std::memory_order_release);
  lastQueue_.store(encoded.queue, std::memory_order_release);
  lastError_.store(0, std::memory_order_release);
  receipt = {
      .queue = encoded.queue,
      .packetIdentifier = options.packetIdentifier,
      .usbPacketLength = packetLength,
      .submissionSequence = sequence,
  };
  return {};
}

Mt7921InjectionStatistics
Mt7921InjectionService::statistics() const noexcept {
  return {
      .submissions = submissions_.load(std::memory_order_acquire),
      .failures = failures_.load(std::memory_order_acquire),
      .lastUsbPacketLength =
          lastUsbPacketLength_.load(std::memory_order_acquire),
      .lastError = lastError_.load(std::memory_order_acquire),
      .lastPacketIdentifier =
          lastPacketIdentifier_.load(std::memory_order_acquire),
      .lastQueue = lastQueue_.load(std::memory_order_acquire),
  };
}

void Mt7921InjectionService::recordFailure(
    std::error_code error) noexcept {
  failures_.fetch_add(1, std::memory_order_relaxed);
  lastError_.store(error.value(), std::memory_order_release);
}

} // namespace alfa
