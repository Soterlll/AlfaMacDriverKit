#include "Mt7921DiagnosticRuntime.hpp"

#include <array>
#include <atomic>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <system_error>
#include <thread>

namespace {

class FakeRegisterTransport final : public alfa::RegisterTransport {
public:
  std::error_code readRegister(std::uint32_t address,
                               std::uint32_t &value) override {
    ++readCalls;
    if (failureAddress == address) {
      return std::make_error_code(std::errc::io_error);
    }
    value = registers[address];
    return {};
  }

  std::error_code writeRegister(std::uint32_t, std::uint32_t) override {
    ++writeCalls;
    return {};
  }

  std::map<std::uint32_t, std::uint32_t> registers{
      {0x70010200, 0x7921}, {0x70010204, 0x10}, {0x7c024208, 0},
      {0x7c027030, 0},      {0x74000018, 0},    {0x54000120, 0},
  };
  std::uint32_t failureAddress = 0;
  std::size_t readCalls = 0;
  std::size_t writeCalls = 0;
};

using Output = std::array<std::byte, alfa::kDiagnosticWireSize>;

alfa::Mt7921DiagnosticWireSnapshot decode(const Output &output) {
  alfa::Mt7921DiagnosticWireSnapshot wire;
  std::memcpy(&wire, output.data(), sizeof(wire));
  return wire;
}

void testRuntimeRemainsPassiveUntilRequested() {
  FakeRegisterTransport transport;
  alfa::Mt7921DiagnosticRuntime runtime(transport);

  assert(transport.readCalls == 0);
  assert(transport.writeCalls == 0);

  Output output{};
  assert(!runtime.handle({}, output));
  const auto wire = decode(output);
  assert(wire.chipIdentifier == 0x7921);
  assert(wire.readiness == alfa::DiagnosticWireReadiness::quiescent);
  assert(transport.readCalls == 6);
  assert(transport.writeCalls == 0);
}

void testRuntimePropagatesReadFailureWithoutWriting() {
  FakeRegisterTransport transport;
  transport.failureAddress = 0x7c027030;
  alfa::Mt7921DiagnosticRuntime runtime(transport);
  Output output;
  output.fill(std::byte{0xa5});

  assert(runtime.handle({}, output) ==
         std::make_error_code(std::errc::io_error));
  assert(transport.readCalls == 4);
  assert(transport.writeCalls == 0);
  for (const auto value : output) {
    assert(value == std::byte{0xa5});
  }
}

void testShutdownRejectsRequestsWithoutIo() {
  FakeRegisterTransport transport;
  alfa::Mt7921DiagnosticRuntime runtime(transport);
  runtime.beginShutdown();
  Output output;
  output.fill(std::byte{0xa5});

  assert(runtime.handle({}, output) ==
         std::make_error_code(std::errc::operation_canceled));
  assert(!runtime.hasActiveRequests());
  assert(transport.readCalls == 0);
  assert(transport.writeCalls == 0);
  for (const auto value : output) {
    assert(value == std::byte{0xa5});
  }
}

class BlockingRegisterTransport final : public alfa::RegisterTransport {
public:
  std::error_code readRegister(std::uint32_t address,
                               std::uint32_t &value) override {
    if (!entered.exchange(true, std::memory_order_acq_rel)) {
      while (!release.load(std::memory_order_acquire)) {
        std::this_thread::yield();
      }
    }
    value = address == 0x70010200 ? 0x7921 : 0x10;
    return {};
  }

  std::error_code writeRegister(std::uint32_t, std::uint32_t) override {
    return {};
  }

  std::atomic<bool> entered{false};
  std::atomic<bool> release{false};
};

void testShutdownWaitStateTracksInFlightRequest() {
  BlockingRegisterTransport transport;
  alfa::Mt7921DiagnosticRuntime runtime(transport);
  Output output{};
  std::error_code result;

  std::thread requestThread([&] { result = runtime.handle({}, output); });
  while (!transport.entered.load(std::memory_order_acquire)) {
    std::this_thread::yield();
  }

  runtime.beginShutdown();
  assert(runtime.hasActiveRequests());
  transport.release.store(true, std::memory_order_release);
  requestThread.join();

  assert(!result);
  assert(!runtime.hasActiveRequests());
  Output rejectedOutput{};
  assert(runtime.handle({}, rejectedOutput) ==
         std::make_error_code(std::errc::operation_canceled));
}

} // namespace

int main() {
  testRuntimeRemainsPassiveUntilRequested();
  testRuntimePropagatesReadFailureWithoutWriting();
  testShutdownRejectsRequestsWithoutIo();
  testShutdownWaitStateTracksInFlightRequest();
  return 0;
}
