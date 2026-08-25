#include "Mt7921McuCommandClient.hpp"

#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <system_error>
#include <thread>
#include <vector>

namespace {

void write32(std::vector<std::byte> &bytes, std::size_t offset,
             std::uint32_t value) {
  bytes[offset] = static_cast<std::byte>(value);
  bytes[offset + 1] = static_cast<std::byte>(value >> 8);
  bytes[offset + 2] = static_cast<std::byte>(value >> 16);
  bytes[offset + 3] = static_cast<std::byte>(value >> 24);
}

std::vector<std::byte> responseFor(std::uint8_t sequence,
                                   std::uint8_t commandIdentifier = 0x02,
                                   std::uint32_t status = 0) {
  std::vector<std::byte> packet(44);
  write32(packet, 0, 44U | (7U << 27));
  packet[28] = std::byte{1};
  packet[29] = static_cast<std::byte>(sequence);
  packet[30] = std::byte{2};
  packet[36] = static_cast<std::byte>(commandIdentifier);
  write32(packet, 40, status);
  return packet;
}

std::vector<std::byte> unsolicitedEvent(std::uint8_t eventIdentifier) {
  std::vector<std::byte> packet(40);
  write32(packet, 0, 40U | (7U << 27));
  packet[28] = static_cast<std::byte>(eventIdentifier);
  packet[30] = static_cast<std::byte>(
      alfa::Mt7921McuResponseParser::kUnsolicitedEventOption);
  packet[36] = std::byte{0xaa};
  return packet;
}

class FakeResponseSource final : public alfa::McuResponseSource {
public:
  std::deque<std::vector<std::byte>> packets;
  std::size_t reads{0};
  bool canceled{false};

  std::error_code read(std::span<std::byte> destination,
                       std::size_t &transferred, std::uint32_t) override {
    ++reads;
    transferred = 0;
    if (packets.empty()) {
      return std::make_error_code(std::errc::timed_out);
    }
    const auto packet = std::move(packets.front());
    packets.pop_front();
    if (packet.size() > destination.size()) {
      return std::make_error_code(std::errc::message_size);
    }
    std::copy(packet.begin(), packet.end(), destination.begin());
    transferred = packet.size();
    return {};
  }

  void cancel() noexcept override { canceled = true; }
};

class FakeSink final : public alfa::FirmwarePacketSink {
public:
  explicit FakeSink(FakeResponseSource &source) : source_(source) {}

  std::error_code injectedError{};
  std::vector<std::uint8_t> sequences;
  std::size_t scatterPackets{0};
  bool canceled{false};
  bool queueResponses{true};
  std::uint8_t responseCommandIdentifier{0x02};
  std::uint32_t responseStatus{0};

  std::error_code send(alfa::FirmwarePacketRoute route,
                       std::span<const std::byte> packet) override {
    if (injectedError) {
      return injectedError;
    }
    if (route == alfa::FirmwarePacketRoute::firmwareScatter) {
      ++scatterPackets;
      return {};
    }
    assert(packet.size() > 43);
    const auto sequence = std::to_integer<std::uint8_t>(packet[43]);
    sequences.push_back(sequence);
    if (queueResponses) {
      source_.packets.push_back(
          responseFor(sequence, responseCommandIdentifier, responseStatus));
    }
    return {};
  }

  void cancel() noexcept override { canceled = true; }

private:
  FakeResponseSource &source_;
};

class CancelAwareSource final : public alfa::McuResponseSource {
public:
  std::error_code read(std::span<std::byte>, std::size_t &transferred,
                       std::uint32_t) override {
    transferred = 0;
    return canceled.load(std::memory_order_acquire)
               ? std::make_error_code(std::errc::operation_canceled)
               : std::make_error_code(std::errc::timed_out);
  }

  void cancel() noexcept override {
    canceled.store(true, std::memory_order_release);
  }

  std::atomic<bool> canceled{false};
};

class BlockingSink final : public alfa::FirmwarePacketSink {
public:
  std::error_code send(alfa::FirmwarePacketRoute,
                       std::span<const std::byte>) override {
    started.store(true, std::memory_order_release);
    started.notify_all();
    while (!released.load(std::memory_order_acquire)) {
      released.wait(false, std::memory_order_acquire);
    }
    return std::make_error_code(std::errc::operation_canceled);
  }

  void cancel() noexcept override {
    released.store(true, std::memory_order_release);
    released.notify_all();
  }

  std::atomic<bool> started{false};
  std::atomic<bool> released{false};
};

} // namespace

int main() {
  FakeResponseSource source;
  FakeSink sink{source};
  alfa::Mt7921McuCommandClient client{sink, source};
  alfa::OwnedMcuResponse response;

  for (std::size_t index = 0; index < 16; ++index) {
    assert(!client.execute(0x10, {}, response));
    assert(response.sequence == sink.sequences.back());
  }
  assert(sink.sequences.front() == 1);
  assert(sink.sequences[14] == 15);
  assert(sink.sequences[15] == 1);

  const std::vector<std::byte> scatter{std::byte{1}, std::byte{2}};
  assert(!client.sendScatter(scatter));
  assert(sink.scatterPackets == 1);
  assert(client.sendScatter({}) ==
         std::make_error_code(std::errc::message_size));

  const std::size_t readsBeforeNoResponse = source.reads;
  sink.queueResponses = false;
  assert(!client.executeWithoutResponse(0x04, {}));
  assert(source.reads == readsBeforeNoResponse);
  assert(sink.sequences.back() == 3);
  sink.queueResponses = true;

  const std::size_t readsBeforeRuntimeNoResponse = source.reads;
  assert(!client.executeRuntime(
      {alfa::Mt7921RuntimeCommandKind::ce, 0x0a, false}, {}, nullptr));
  assert(source.reads == readsBeforeRuntimeNoResponse);
  assert(sink.sequences.back() == 4);

  source.packets.push_back(unsolicitedEvent(0x27));
  alfa::OwnedMcuResponse event;
  assert(!client.executeRuntimeAndWaitForUnsolicited(
      {alfa::Mt7921RuntimeCommandKind::unified, 0x27, false}, {}, 0x27, event));
  assert(event.eventId == 0x27);
  const std::vector expectedEventPayload{std::byte{0xaa}, std::byte{0},
                                         std::byte{0}, std::byte{0}};
  assert(event.payload == expectedEventPayload);
  assert(sink.sequences.back() == 5);

  sink.responseCommandIdentifier = 0x24;
  assert(!client.executeRuntime(
      {alfa::Mt7921RuntimeCommandKind::unified, 0x24, false}, {}, &response));
  assert(response.sequence == sink.sequences.back());
  assert(sink.sequences.back() == 6);
  sink.responseStatus = 11;
  const auto rejectedSniffer = client.executeRuntime(
      {alfa::Mt7921RuntimeCommandKind::unified, 0x24, false}, {}, &response);
  assert(rejectedSniffer.value() == 11);
  assert(std::string(rejectedSniffer.category().name()) == "mt7921-firmware");
  sink.responseStatus = 0;
  sink.responseCommandIdentifier = 0x02;

  assert(!client.executeRuntime(
      {alfa::Mt7921RuntimeCommandKind::unified, 0x02, false}, {}, &response));
  sink.responseStatus = 7;
  const auto rejected = client.executeRuntime(
      {alfa::Mt7921RuntimeCommandKind::unified, 0x02, false}, {}, &response);
  assert(rejected.value() == 7);
  assert(std::string(rejected.category().name()) == "mt7921-firmware");
  sink.responseStatus = 0;
  sink.responseCommandIdentifier = 0x03;
  assert(client.executeRuntime(
             {alfa::Mt7921RuntimeCommandKind::unified, 0x02, false}, {},
             &response) ==
         std::make_error_code(std::errc::resource_unavailable_try_again));
  sink.responseCommandIdentifier = 0x02;

  const std::size_t readsBeforeFailure = source.reads;
  sink.injectedError = std::make_error_code(std::errc::not_connected);
  assert(client.execute(0x10, {}, response) == sink.injectedError);
  assert(source.reads == readsBeforeFailure);
  assert(response.payload.empty());

  client.cancel();
  assert(sink.canceled);
  assert(source.canceled);
  sink.injectedError = {};
  const std::size_t sendsBeforeCanceledExecute = sink.sequences.size();
  const std::size_t readsBeforeCanceledExecute = source.reads;
  assert(client.execute(0x10, {}, response) ==
         std::make_error_code(std::errc::operation_canceled));
  assert(client.executeRuntimeAndWaitForUnsolicited(
             {alfa::Mt7921RuntimeCommandKind::unified, 0x27, false}, {}, 0x27,
             event) == std::make_error_code(std::errc::operation_canceled));
  assert(client.sendScatter(scatter) ==
         std::make_error_code(std::errc::operation_canceled));
  assert(client.executeWithoutResponse(0x04, {}) ==
         std::make_error_code(std::errc::operation_canceled));
  assert(client.executeRuntime(
             {alfa::Mt7921RuntimeCommandKind::ce, 0x0a, false}, {}, nullptr) ==
         std::make_error_code(std::errc::operation_canceled));
  assert(sink.sequences.size() == sendsBeforeCanceledExecute);
  assert(source.reads == readsBeforeCanceledExecute);

  CancelAwareSource blockingSource;
  BlockingSink blockingSink;
  alfa::Mt7921McuCommandClient blockingClient{blockingSink, blockingSource};
  std::error_code workerResult;
  std::thread worker([&] {
    alfa::OwnedMcuResponse workerResponse;
    workerResult = blockingClient.execute(0x10, {}, workerResponse);
  });
  while (!blockingSink.started.load(std::memory_order_acquire)) {
    blockingSink.started.wait(false, std::memory_order_acquire);
  }
  blockingClient.cancel();
  worker.join();
  assert(workerResult == std::make_error_code(std::errc::operation_canceled));
  assert(blockingSource.canceled.load(std::memory_order_acquire));
  return 0;
}
