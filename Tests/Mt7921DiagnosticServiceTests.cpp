#include "Mt7921DiagnosticService.hpp"

#include <cassert>
#include <cstdint>
#include <map>
#include <system_error>
#include <vector>

namespace {

class FakeRegisterTransport final : public alfa::RegisterTransport {
public:
  std::error_code readRegister(std::uint32_t address,
                               std::uint32_t &value) override {
    reads.push_back(address);
    if (address == failureAddress) {
      return std::make_error_code(std::errc::timed_out);
    }
    value = registers[address];
    return {};
  }

  std::error_code writeRegister(std::uint32_t, std::uint32_t) override {
    ++writeCalls;
    return {};
  }

  std::map<std::uint32_t, std::uint32_t> registers;
  std::vector<std::uint32_t> reads;
  std::uint32_t failureAddress = 0;
  std::size_t writeCalls = 0;
};

FakeRegisterTransport quiescentTransport() {
  FakeRegisterTransport transport;
  transport.registers = {
      {0x70010200, 0x00007921}, {0x70010204, 0x00000010},
      {0x7c024208, 0x00000000}, {0x7c027030, 0x00000000},
      {0x74000018, 0x00000000}, {0x54000120, 0x00000000},
  };
  return transport;
}

void testCollectsConsistentReadOnlySnapshot() {
  auto transport = quiescentTransport();
  alfa::Mt7921DiagnosticService service(transport);
  alfa::Mt7921DiagnosticSnapshot snapshot;

  assert(!service.collect(snapshot));
  assert(snapshot.report.chipIdentifier == 0x7921);
  assert(snapshot.assessment.readiness == alfa::HardwareReadiness::quiescent);
  assert(snapshot.assessment.reinitializationRequested);
  assert(snapshot.assessment.safeForDmaConfiguration);
  assert(transport.reads.size() == 6);
  assert(transport.writeCalls == 0);
}

void testFailureDoesNotPublishCandidateSnapshot() {
  auto transport = quiescentTransport();
  transport.failureAddress = 0x74000018;
  alfa::Mt7921DiagnosticService service(transport);
  alfa::Mt7921DiagnosticSnapshot snapshot;
  snapshot.report.chipIdentifier = 0x12345678;
  snapshot.assessment.readiness = alfa::HardwareReadiness::configured;

  assert(service.collect(snapshot) ==
         std::make_error_code(std::errc::timed_out));
  assert(snapshot.report.chipIdentifier == 0x12345678);
  assert(snapshot.assessment.readiness == alfa::HardwareReadiness::configured);
  assert(transport.writeCalls == 0);
}

void testPartialDmaStateRemainsUnsafe() {
  auto transport = quiescentTransport();
  transport.registers[0x7c024208] = 1U << 0;
  alfa::Mt7921DiagnosticService service(transport);
  alfa::Mt7921DiagnosticSnapshot snapshot;

  assert(!service.collect(snapshot));
  assert(snapshot.assessment.readiness ==
         alfa::HardwareReadiness::partiallyConfigured);
  assert(!snapshot.assessment.safeForDmaConfiguration);
  assert(transport.writeCalls == 0);
}

} // namespace

int main() {
  testCollectsConsistentReadOnlySnapshot();
  testFailureDoesNotPublishCandidateSnapshot();
  testPartialDmaStateRemainsUnsafe();
  return 0;
}
