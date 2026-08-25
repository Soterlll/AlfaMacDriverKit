#include "Mt7921WfsysResetController.hpp"

#include <cassert>
#include <cstdint>
#include <map>
#include <string>
#include <system_error>
#include <vector>

namespace {

constexpr std::uint32_t kResetControl = 0x70002600;
constexpr std::uint32_t kStatus = 0x74000a20;
constexpr std::uint32_t kStatusSelect = 0x74000a24;
constexpr std::uint32_t kInitializationDone = 1U << 22;

class FakeEndpointReset final : public alfa::EndpointResetConfiguration {
public:
  explicit FakeEndpointReset(std::vector<std::string> &events)
      : events_(events) {}

  std::error_code clearResetOptions() override {
    events_.emplace_back("endpoint");
    ++calls;
    return error;
  }

  std::error_code error{};
  std::size_t calls = 0;

private:
  std::vector<std::string> &events_;
};

class FakeUhwTransport final : public alfa::UhwRegisterTransport {
public:
  explicit FakeUhwTransport(std::vector<std::string> &events)
      : events_(events) {}

  std::error_code readUhwRegister(std::uint32_t address,
                                  std::uint32_t &value) override {
    events_.emplace_back("read");
    ++readCalls;
    if (failureAddress == address || failureReadCall == readCalls) {
      return std::make_error_code(std::errc::io_error);
    }
    if (address == kStatus && statusIndex < statusValues.size()) {
      value = statusValues[statusIndex++];
    } else {
      value = registers[address];
    }
    return {};
  }

  std::error_code writeUhwRegister(std::uint32_t address,
                                   std::uint32_t value) override {
    events_.emplace_back("write");
    ++writeCalls;
    if (failureAddress == address || failureWriteCall == writeCalls) {
      return std::make_error_code(std::errc::io_error);
    }
    registers[address] = value;
    writes.emplace_back(address, value);
    return {};
  }

  void waitUhwMicroseconds(std::uint32_t duration) noexcept override {
    events_.emplace_back("wait-us");
    microsecondWaits.push_back(duration);
  }

  void waitUhwMilliseconds(std::uint32_t duration) noexcept override {
    events_.emplace_back("wait-ms");
    millisecondWaits.push_back(duration);
  }

  std::vector<std::string> &events_;
  std::map<std::uint32_t, std::uint32_t> registers;
  std::vector<std::pair<std::uint32_t, std::uint32_t>> writes;
  std::vector<std::uint32_t> statusValues;
  std::vector<std::uint32_t> microsecondWaits;
  std::vector<std::uint32_t> millisecondWaits;
  std::size_t statusIndex = 0;
  std::uint32_t failureAddress = 0;
  std::size_t readCalls = 0;
  std::size_t writeCalls = 0;
  std::size_t failureReadCall = 0;
  std::size_t failureWriteCall = 0;
};

void testSuccessfulResetSequence() {
  std::vector<std::string> events;
  FakeUhwTransport transport(events);
  transport.registers[kResetControl] = 0x10;
  transport.statusValues = {0, kInitializationDone};
  FakeEndpointReset endpoint(events);
  alfa::Mt7921WfsysResetController controller(transport, endpoint);

  assert(!controller.reset());
  assert(endpoint.calls == 1);
  assert(transport.writes.size() == 3);
  assert(transport.writes[0] ==
         std::make_pair(kResetControl, std::uint32_t{0x11}));
  assert(transport.writes[1] ==
         std::make_pair(kResetControl, std::uint32_t{0x10}));
  assert(transport.writes[2] ==
         std::make_pair(kStatusSelect, std::uint32_t{0}));
  assert(transport.microsecondWaits == std::vector<std::uint32_t>{10});
  assert(transport.millisecondWaits == std::vector<std::uint32_t>{100});
  assert(events.front() == "endpoint");
}

void testTimeoutIsBounded() {
  std::vector<std::string> events;
  FakeUhwTransport transport(events);
  transport.statusValues = {0, 0};
  FakeEndpointReset endpoint(events);
  alfa::Mt7921WfsysResetController controller(transport, endpoint, 2);

  assert(controller.reset() == std::make_error_code(std::errc::timed_out));
  assert(transport.statusIndex == 2);
  assert(transport.millisecondWaits.size() == 1);
}

void testEndpointFailureStopsBeforeUhwIo() {
  std::vector<std::string> events;
  FakeUhwTransport transport(events);
  FakeEndpointReset endpoint(events);
  endpoint.error = std::make_error_code(std::errc::io_error);
  alfa::Mt7921WfsysResetController controller(transport, endpoint);

  assert(controller.reset() == endpoint.error);
  assert(events == std::vector<std::string>{"endpoint"});
  assert(transport.writes.empty());
}

void testZeroPollLimitIsRejectedBeforeIo() {
  std::vector<std::string> events;
  FakeUhwTransport transport(events);
  FakeEndpointReset endpoint(events);
  alfa::Mt7921WfsysResetController controller(transport, endpoint, 0);

  assert(controller.reset() ==
         std::make_error_code(std::errc::invalid_argument));
  assert(events.empty());
}

void testExcessivePollLimitIsRejectedBeforeIo() {
  std::vector<std::string> events;
  FakeUhwTransport transport(events);
  FakeEndpointReset endpoint(events);
  alfa::Mt7921WfsysResetController controller(transport, endpoint, 101);

  assert(controller.reset() ==
         std::make_error_code(std::errc::invalid_argument));
  assert(events.empty());
}

void testReadFailureAfterAssertForcesDeassert() {
  std::vector<std::string> events;
  FakeUhwTransport transport(events);
  transport.registers[kResetControl] = 0x10;
  transport.failureReadCall = 2;
  FakeEndpointReset endpoint(events);
  alfa::Mt7921WfsysResetController controller(transport, endpoint);

  assert(controller.reset() == std::make_error_code(std::errc::io_error));
  assert(transport.writes.size() == 2);
  assert(transport.writes.back() ==
         std::make_pair(kResetControl, std::uint32_t{0x10}));
}

void testFailedEmergencyDeassertIsUnrecoverable() {
  std::vector<std::string> events;
  FakeUhwTransport transport(events);
  transport.registers[kResetControl] = 0x10;
  transport.failureReadCall = 2;
  transport.failureWriteCall = 2;
  FakeEndpointReset endpoint(events);
  alfa::Mt7921WfsysResetController controller(transport, endpoint);

  assert(controller.reset() ==
         std::make_error_code(std::errc::state_not_recoverable));
}

void testFailedPrimaryDeassertUsesOriginalValue() {
  std::vector<std::string> events;
  FakeUhwTransport transport(events);
  transport.registers[kResetControl] = 0x10;
  transport.failureWriteCall = 2;
  FakeEndpointReset endpoint(events);
  alfa::Mt7921WfsysResetController controller(transport, endpoint);

  assert(controller.reset() == std::make_error_code(std::errc::io_error));
  assert(transport.writes.size() == 2);
  assert(transport.writes.back() ==
         std::make_pair(kResetControl, std::uint32_t{0x10}));
}

} // namespace

int main() {
  testSuccessfulResetSequence();
  testTimeoutIsBounded();
  testEndpointFailureStopsBeforeUhwIo();
  testZeroPollLimitIsRejectedBeforeIo();
  testExcessivePollLimitIsRejectedBeforeIo();
  testReadFailureAfterAssertForcesDeassert();
  testFailedEmergencyDeassertIsUnrecoverable();
  testFailedPrimaryDeassertUsesOriginalValue();
  return 0;
}
