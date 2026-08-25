#include "Mt7921HardwareDiagnostics.hpp"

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
      return std::make_error_code(std::errc::io_error);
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

void testCompleteReadOnlyReport() {
  FakeRegisterTransport transport;
  transport.registers = {
      {0x70010200, 0x7961}, {0x70010204, 0x10}, {0x7c024208, 0x01},
      {0x7c027030, 0x02},   {0x74000018, 0x03}, {0x54000120, 0x04},
  };
  alfa::Mt7921HardwareDiagnostics diagnostics(transport);
  alfa::Mt7921HardwareReport report;

  assert(!diagnostics.readReport(report));
  assert(report.chipIdentifier == 0x7961);
  assert(report.hardwareRevision == 0x10);
  assert(report.dmaGlobalConfiguration == 0x01);
  assert(report.dmaHostConfiguration == 0x02);
  assert(report.udmaWirelessConfiguration == 0x03);
  assert(report.dmaDummyControl == 0x04);
  assert(transport.reads.size() == 6);
  assert(transport.writeCalls == 0);
}

void testFailureDoesNotPublishPartialReport() {
  FakeRegisterTransport transport;
  transport.registers[0x70010200] = 0x7961;
  transport.failureAddress = 0x7c024208;
  alfa::Mt7921HardwareDiagnostics diagnostics(transport);
  alfa::Mt7921HardwareReport report{1, 2, 3, 4, 5, 6};

  assert(diagnostics.readReport(report) ==
         std::make_error_code(std::errc::io_error));
  assert(report.chipIdentifier == 1);
  assert(report.hardwareRevision == 2);
  assert(report.dmaGlobalConfiguration == 3);
  assert(transport.reads.size() == 3);
  assert(transport.writeCalls == 0);
}

} // namespace

int main() {
  testCompleteReadOnlyReport();
  testFailureDoesNotPublishPartialReport();
  return 0;
}
