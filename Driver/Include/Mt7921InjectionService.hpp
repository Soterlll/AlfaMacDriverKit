#pragma once

#include "Mt7921DataPacketSink.hpp"
#include "Mt7921RadioController.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>
#include <system_error>

namespace alfa {

struct Mt7921InjectionReceipt {
  Mt7921TxQueue queue{Mt7921TxQueue::bestEffort};
  std::uint8_t packetIdentifier{0};
  std::uint32_t usbPacketLength{0};
  std::uint64_t submissionSequence{0};
};

struct Mt7921InjectionStatistics {
  std::uint64_t submissions{0};
  std::uint64_t failures{0};
  std::uint32_t lastUsbPacketLength{0};
  std::int32_t lastError{0};
  std::uint8_t lastPacketIdentifier{0};
  Mt7921TxQueue lastQueue{Mt7921TxQueue::bestEffort};
};

class Mt7921InjectionService final {
public:
  Mt7921InjectionService(Mt7921RadioController &radio,
                         Mt7921DataPacketSink &sink) noexcept;

  std::error_code
  inject(std::span<const std::byte> ieee80211Frame,
         const Mt7921InjectionOptions &options,
         Mt7921InjectionReceipt &receipt);
  Mt7921InjectionStatistics statistics() const noexcept;

private:
  void recordFailure(std::error_code error) noexcept;

  Mt7921RadioController &radio_;
  Mt7921DataPacketSink &sink_;
  std::atomic<std::uint64_t> submissions_{0};
  std::atomic<std::uint64_t> failures_{0};
  std::atomic<std::uint32_t> lastUsbPacketLength_{0};
  std::atomic<std::int32_t> lastError_{0};
  std::atomic<std::uint8_t> lastPacketIdentifier_{0};
  std::atomic<Mt7921TxQueue> lastQueue_{Mt7921TxQueue::bestEffort};
};

} // namespace alfa
