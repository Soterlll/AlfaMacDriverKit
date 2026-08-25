#include "Mt7921DmaInitializer.hpp"

#include <cassert>
#include <cstdint>
#include <map>
#include <system_error>
#include <utility>
#include <vector>

namespace {

constexpr std::uint32_t kGlobalConfiguration = 0x7c024208;
constexpr std::uint32_t kHostConfiguration = 0x7c027030;
constexpr std::uint32_t kBusyBit = 1U << 3;

class FakeRegisterTransport final : public alfa::RegisterTransport {
public:
  std::error_code readRegister(std::uint32_t address,
                               std::uint32_t &value) override {
    if (failureAddress == address) {
      return std::make_error_code(std::errc::io_error);
    }

    value = registers[address];
    if (address == kGlobalConfiguration && globalWriteCount >= 2 &&
        busyReadsRemaining > 0) {
      value |= kBusyBit;
      --busyReadsRemaining;
    }
    return {};
  }

  std::error_code writeRegister(std::uint32_t address,
                                std::uint32_t value) override {
    if (failureAddress == address) {
      return std::make_error_code(std::errc::io_error);
    }

    writes.emplace_back(address, value);
    if (address == ignoredWriteAddress) {
      return {};
    }
    registers[address] = value;
    if (address == kGlobalConfiguration) {
      ++globalWriteCount;
    }
    return {};
  }

  void waitForRegisterPoll() noexcept override { ++pollWaitCount; }

  bool wroteAddress(std::uint32_t address) const {
    for (const auto &[writtenAddress, value] : writes) {
      (void)value;
      if (writtenAddress == address) {
        return true;
      }
    }
    return false;
  }

  std::map<std::uint32_t, std::uint32_t> registers;
  std::vector<std::pair<std::uint32_t, std::uint32_t>> writes;
  std::uint32_t failureAddress = 0;
  std::uint32_t ignoredWriteAddress = 0;
  std::size_t globalWriteCount = 0;
  std::size_t busyReadsRemaining = 0;
  std::size_t pollWaitCount = 0;
};

void testSuccessfulInitialization() {
  FakeRegisterTransport transport;
  transport.busyReadsRemaining = 2;
  alfa::Mt7921DmaInitializer initializer(transport, 3);

  assert(!initializer.initializeCoreAndRouteEvents());
  assert(transport.pollWaitCount == 2);
  assert(transport.registers[0x7c024600] == 0x00800004);
  assert(transport.registers[0x7c024644] == 0x02c00004);
  assert(transport.registers[0x7c026020] == 0x0fff0003);
  assert(transport.registers[0x7c026030] == 0x0fff0003);
  assert(transport.registers[0x7c026034] == 0);
  assert(transport.registers[0x7c02605c] == 0);
  assert(transport.registers[0x7c026060] == 0x32013201);
  assert(transport.registers[0x7c02606c] == 0x55555444);
  assert(transport.registers[0x7c026070] == 0x76540132);
  assert(transport.registers[0x7c026074] == 0xfedcba98);
  assert((transport.registers[kHostConfiguration] & (1U << 6)) != 0);
  assert((transport.registers[kGlobalConfiguration] & (1U << 2)) != 0);
}

void testBusyTimeoutStopsBeforeEventRouting() {
  FakeRegisterTransport transport;
  transport.busyReadsRemaining = 4;
  alfa::Mt7921DmaInitializer initializer(transport, 3);

  const auto error = initializer.initializeCoreAndRouteEvents();
  assert(error == std::make_error_code(std::errc::timed_out));
  assert(transport.pollWaitCount == 3);
  assert(!transport.wroteAddress(kHostConfiguration));
}

void testTransportFailureStopsSequence() {
  FakeRegisterTransport transport;
  transport.failureAddress = 0x7c026020;
  alfa::Mt7921DmaInitializer initializer(transport);

  const auto error = initializer.initializeCoreAndRouteEvents();
  assert(error == std::make_error_code(std::errc::io_error));
  assert(!transport.wroteAddress(kHostConfiguration));
}

void testZeroPollLimitIsRejected() {
  FakeRegisterTransport transport;
  alfa::Mt7921DmaInitializer initializer(transport, 0);

  const auto error = initializer.initializeCoreAndRouteEvents();
  assert(error == std::make_error_code(std::errc::invalid_argument));
  assert(!transport.wroteAddress(kHostConfiguration));
}

void testReadbackFailureIsRejected() {
  FakeRegisterTransport transport;
  transport.ignoredWriteAddress = kHostConfiguration;
  alfa::Mt7921DmaInitializer initializer(transport);

  const auto error = initializer.initializeCoreAndRouteEvents();
  assert(error == std::make_error_code(std::errc::io_error));
}

} // namespace

int main() {
  testSuccessfulInitialization();
  testBusyTimeoutStopsBeforeEventRouting();
  testTransportFailureStopsSequence();
  testZeroPollLimitIsRejected();
  testReadbackFailureIsRejected();
  return 0;
}
