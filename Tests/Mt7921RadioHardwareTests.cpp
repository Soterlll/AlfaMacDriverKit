#include "Mt7921RadioHardware.hpp"

#include <cassert>
#include <cstdint>
#include <map>
#include <system_error>
#include <utility>
#include <vector>

namespace {

class FakeRegisters final : public alfa::RegisterTransport {
public:
  std::map<std::uint32_t, std::uint32_t> values;
  std::vector<std::pair<std::uint32_t, std::uint32_t>> writes;
  std::error_code error{};
  std::uint32_t failingAddress{0};
  bool forceWtblBusy{false};
  std::size_t pollWaits{0};
  std::size_t microsecondWaits{0};

  std::error_code readRegister(std::uint32_t address,
                               std::uint32_t &value) override {
    if (error && address == failingAddress) {
      return error;
    }
    if (forceWtblBusy && address == 0x820d4230) {
      value = 1U << 31U;
      return {};
    }
    value = values[address];
    return {};
  }

  std::error_code writeRegister(std::uint32_t address,
                                std::uint32_t value) override {
    if (error && address == failingAddress) {
      return error;
    }
    values[address] = value;
    writes.emplace_back(address, value);
    return {};
  }

  void waitForRegisterPoll() noexcept override { ++pollWaits; }
  void waitMicroseconds(std::uint32_t delay) noexcept override {
    microsecondWaits += delay;
  }
};

} // namespace

int main() {
  FakeRegisters registers;
  alfa::Mt7921RadioHardware hardware{registers};
  assert(!hardware.initializeMac());
  assert(registers.values[0x820cd004] == 0x8000);
  assert(registers.values[0x820cd000] == (1U << 15U));
  assert(registers.values[0x820e40f4] ==
         ((0x3fU << 2U) | (1U << 17U) | (1U << 18U)));
  assert(registers.values[0x820f40f4] ==
         ((0x3fU << 2U) | (1U << 17U) | (1U << 18U)));
  assert(registers.values[0x820e7000] == 0x8000);
  assert(registers.values[0x820f7000] == 0x8000);
  assert(registers.values[0x820e9008] == (0x3U << 24U));
  assert(registers.values[0x820f9008] == (0x3U << 24U));
  assert(registers.values.count(0x820d4038) == 0);
  assert(registers.values.count(0x820e4038) == 0);

  assert(!hardware.clearWirelessTable());
  std::size_t wtblWrites = 0;
  for (const auto &[address, value] : registers.writes) {
    if (address == 0x820d4230) {
      assert((value & (1U << 12U)) != 0);
      ++wtblWrites;
    }
  }
  assert(wtblWrites == 20);

  assert(!hardware.configureTiming(
      {6, alfa::RadioBand::band2GHz}));
  assert(registers.microsecondWaits == 1);
  assert(registers.values[0x820e4090] == (231U | (48U << 16U)));
  assert(registers.values[0x820e4094] == (60U | (28U << 16U)));
  assert(registers.values[0x820e40a4] ==
         (360U | (2U << 10U) | (10U << 16U) | (9U << 24U)));
  assert((registers.values[0x820e2084] & 0x3fffU) == 0x03);
  assert((registers.values[0x820e3080] &
          ((1U << 8U) | (1U << 9U))) == 0);

  assert(!hardware.configureTiming(
      {36, alfa::RadioBand::band5GHz}));
  assert(registers.values[0x820e40a4] ==
         (360U | (2U << 10U) | (16U << 16U) | (9U << 24U)));
  assert((registers.values[0x820e2084] & 0x3fffU) == 0x49);
  assert(hardware.configureTiming(
             {35, alfa::RadioBand::band5GHz}) ==
         std::make_error_code(std::errc::invalid_argument));

  assert(!hardware.resetCounters());
  assert((registers.values[0x820e53c4] & (1U << 31U)) != 0);
  assert((registers.values[0x820e5380] & (1U << 31U)) != 0);
  assert(registers.values.count(0x820e73c4) == 0);
  assert(registers.values.count(0x820e7380) == 0);

  registers.values[0x74000018] = 0xffffffff;
  registers.values[0x7400000c] = 0xffffffff;
  assert(!hardware.reenableReceiveDma());
  const std::uint32_t udma = registers.values[0x74000018];
  assert((udma & (1U << 19U)) == 0);
  assert((udma & ((1U << 22U) | (1U << 23U) |
                  (1U << 18U) | (1U << 20U))) != 0);
  assert((udma & 0xffffU) == 0);
  assert((registers.values[0x7400000c] & 0xffU) == 0);
  assert((registers.values[0x7c024208] & (1U << 2U)) != 0);

  FakeRegisters busyRegisters;
  busyRegisters.forceWtblBusy = true;
  alfa::Mt7921RadioHardware busyHardware{busyRegisters, 2};
  assert(busyHardware.clearWirelessTable() ==
         std::make_error_code(std::errc::timed_out));
  assert(busyRegisters.pollWaits == 1);

  FakeRegisters invalidPollRegisters;
  alfa::Mt7921RadioHardware invalidPollHardware{invalidPollRegisters, 0};
  assert(invalidPollHardware.clearWirelessTable() ==
         std::make_error_code(std::errc::invalid_argument));

  FakeRegisters failedRegisters;
  failedRegisters.error = std::make_error_code(std::errc::io_error);
  failedRegisters.failingAddress = 0x820cd004;
  alfa::Mt7921RadioHardware failedHardware{failedRegisters};
  assert(failedHardware.initializeMac() == failedRegisters.error);
  return 0;
}
