#include "Mt7921McuResponseWaiter.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <system_error>
#include <utility>
#include <vector>

namespace {

void write32(std::vector<std::byte> &bytes, std::uint32_t value) {
  bytes[0] = static_cast<std::byte>(value);
  bytes[1] = static_cast<std::byte>(value >> 8);
  bytes[2] = static_cast<std::byte>(value >> 16);
  bytes[3] = static_cast<std::byte>(value >> 24);
}

std::vector<std::byte> makePacket(std::uint8_t sequence,
                                  std::uint8_t packetType = 7) {
  std::vector<std::byte> packet(40);
  write32(packet, 40U | (static_cast<std::uint32_t>(packetType) << 27));
  packet[28] = std::byte{1};
  packet[29] = static_cast<std::byte>(sequence);
  packet[32] = std::byte{0x10};
  packet[36] = std::byte{0xaa};
  return packet;
}

struct ReadResult {
  std::error_code error;
  std::vector<std::byte> bytes;
  std::size_t transferredOverride{0};
};

class FakeSource final : public alfa::McuResponseSource {
public:
  std::deque<ReadResult> results;
  std::size_t calls{0};
  std::uint32_t lastTimeout{0};

  std::error_code read(std::span<std::byte> destination,
                       std::size_t &transferred,
                       std::uint32_t timeoutMilliseconds) override {
    ++calls;
    lastTimeout = timeoutMilliseconds;
    if (results.empty()) {
      transferred = 0;
      return std::make_error_code(std::errc::timed_out);
    }
    ReadResult result = std::move(results.front());
    results.pop_front();
    const std::size_t copied = result.bytes.size() < destination.size()
                                   ? result.bytes.size()
                                   : destination.size();
    for (std::size_t index = 0; index < copied; ++index) {
      destination[index] = result.bytes[index];
    }
    transferred = result.transferredOverride != 0 ? result.transferredOverride
                                                  : result.bytes.size();
    return result.error;
  }

  void cancel() noexcept override {}
};

} // namespace

int main() {
  FakeSource source;
  source.results.push_back({std::make_error_code(std::errc::timed_out), {}});
  source.results.push_back({{}, makePacket(3, 2)});
  source.results.push_back({{}, makePacket(4)});
  source.results.push_back({{}, makePacket(3)});

  alfa::Mt7921McuResponseWaiter waiter{source};
  alfa::OwnedMcuResponse response;
  assert(!waiter.wait(3, response));
  assert(source.calls == 4);
  assert(source.lastTimeout ==
         alfa::Mt7921McuResponseWaiter::kReadTimeoutMilliseconds);
  assert(response.sequence == 3);
  assert(response.extendedEventId == 0x10);
  assert(response.payload.size() == 4);
  assert(response.payload[0] == std::byte{0xaa});

  FakeSource eventSource;
  auto unrelatedEvent = makePacket(0);
  unrelatedEvent[28] = std::byte{0x28};
  unrelatedEvent[30] = static_cast<std::byte>(
      alfa::Mt7921McuResponseParser::kUnsolicitedEventOption);
  auto rocEvent = makePacket(0);
  rocEvent[28] = std::byte{0x27};
  rocEvent[30] = static_cast<std::byte>(
      alfa::Mt7921McuResponseParser::kUnsolicitedEventOption);
  eventSource.results.push_back({{}, std::move(unrelatedEvent)});
  eventSource.results.push_back({{}, std::move(rocEvent)});
  alfa::Mt7921McuResponseWaiter eventWaiter{eventSource};
  assert(!eventWaiter.waitForUnsolicited(0x27, response));
  assert(eventSource.calls == 2);
  assert(response.eventId == 0x27);
  assert((response.option &
          alfa::Mt7921McuResponseParser::kUnsolicitedEventOption) != 0);

  const auto originalPayload = response.payload;
  assert(originalPayload == response.payload);

  FakeSource malformedSource;
  malformedSource.results.push_back({{}, std::vector<std::byte>(35)});
  alfa::Mt7921McuResponseWaiter malformedWaiter{malformedSource};
  assert(malformedWaiter.wait(2, response) ==
         std::make_error_code(std::errc::bad_message));
  assert(response.payload.empty());

  FakeSource legacyCoredumpSource;
  auto legacyCoredump = makePacket(9);
  legacyCoredump[28] = static_cast<std::byte>(
      alfa::Mt7921McuResponseParser::kLegacyCoredumpEvent);
  legacyCoredumpSource.results.push_back({{}, std::move(legacyCoredump)});
  alfa::Mt7921McuResponseWaiter legacyCoredumpWaiter{legacyCoredumpSource};
  assert(legacyCoredumpWaiter.wait(2, response) ==
         std::make_error_code(std::errc::state_not_recoverable));
  assert(legacyCoredumpSource.calls == 1);

  FakeSource unifiedCoredumpSource;
  auto unifiedCoredump = makePacket(9);
  unifiedCoredump[28] = static_cast<std::byte>(
      alfa::Mt7921McuResponseParser::kUnifiedCoredumpEvent);
  unifiedCoredumpSource.results.push_back({{}, std::move(unifiedCoredump)});
  alfa::Mt7921McuResponseWaiter unifiedCoredumpWaiter{unifiedCoredumpSource};
  assert(unifiedCoredumpWaiter.wait(2, response) ==
         std::make_error_code(std::errc::state_not_recoverable));
  assert(unifiedCoredumpSource.calls == 1);

  FakeSource oversizedSource;
  oversizedSource.results.push_back(
      {{}, {}, alfa::Mt7921McuResponseWaiter::kMaximumPacketSize + 1});
  alfa::Mt7921McuResponseWaiter oversizedWaiter{oversizedSource};
  assert(oversizedWaiter.wait(2, response) ==
         std::make_error_code(std::errc::message_size));

  FakeSource fatalSource;
  fatalSource.results.push_back(
      {std::make_error_code(std::errc::no_such_device), {}});
  alfa::Mt7921McuResponseWaiter fatalWaiter{fatalSource};
  assert(fatalWaiter.wait(2, response) ==
         std::make_error_code(std::errc::no_such_device));

  FakeSource timeoutSource;
  alfa::Mt7921McuResponseWaiter timeoutWaiter{timeoutSource};
  assert(timeoutWaiter.wait(2, response) ==
         std::make_error_code(std::errc::timed_out));
  assert(timeoutSource.calls ==
         alfa::Mt7921McuResponseWaiter::kMaximumReadAttempts);

  FakeSource eventTimeoutSource;
  alfa::Mt7921McuResponseWaiter eventTimeoutWaiter{eventTimeoutSource};
  assert(eventTimeoutWaiter.waitForUnsolicited(0x27, response) ==
         std::make_error_code(std::errc::timed_out));
  assert(eventTimeoutSource.calls ==
         alfa::Mt7921McuResponseWaiter::kMaximumUnsolicitedReadAttempts);

  assert(timeoutWaiter.wait(0, response) ==
         std::make_error_code(std::errc::invalid_argument));
  assert(timeoutWaiter.wait(16, response) ==
         std::make_error_code(std::errc::invalid_argument));
  return 0;
}
