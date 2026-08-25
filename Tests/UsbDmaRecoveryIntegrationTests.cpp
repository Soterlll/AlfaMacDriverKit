#include "Mt7921DmaInitializer.hpp"
#include "Mt7921EndpointResetController.hpp"
#include "Mt7921UsbDmaConfigurator.hpp"
#include "Mt7921WfsysResetController.hpp"

#include <cassert>
#include <cstdint>
#include <map>
#include <system_error>

namespace {

constexpr std::uint32_t kFirstDmaRegister = 0x7c024600;
constexpr std::uint32_t kEndpointResetOptions = 0x74011890;
constexpr std::uint32_t kWfsysResetControl = 0x70002600;
constexpr std::uint32_t kWfsysStatus = 0x74000a20;

class FakeRegisterTransport final : public alfa::RegisterTransport {
public:
  std::error_code readRegister(std::uint32_t address,
                               std::uint32_t &value) override {
    if (address == failureAddress) {
      return std::make_error_code(std::errc::io_error);
    }
    value = registers[address];
    return {};
  }

  std::error_code writeRegister(std::uint32_t address,
                                std::uint32_t value) override {
    if (address == failureAddress) {
      return std::make_error_code(std::errc::io_error);
    }
    registers[address] = value;
    return {};
  }

  std::map<std::uint32_t, std::uint32_t> registers;
  std::uint32_t failureAddress = 0;
};

class FakeUhwTransport final : public alfa::UhwRegisterTransport {
public:
  std::error_code readUhwRegister(std::uint32_t address,
                                  std::uint32_t &value) override {
    value = registers[address];
    return {};
  }

  std::error_code writeUhwRegister(std::uint32_t address,
                                   std::uint32_t value) override {
    registers[address] = value;
    return {};
  }

  std::map<std::uint32_t, std::uint32_t> registers;
};

struct Fixture {
  Fixture()
      : dma(normal, 1), endpoint(uhw), recovery(uhw, endpoint),
        configurator(dma, endpoint, recovery) {
    uhw.registers[kEndpointResetOptions] = 0xffffffff;
    uhw.registers[kWfsysResetControl] = 0;
    uhw.registers[kWfsysStatus] = 1U << 22;
  }

  FakeRegisterTransport normal;
  FakeUhwTransport uhw;
  alfa::Mt7921DmaInitializer dma;
  alfa::Mt7921EndpointResetController endpoint;
  alfa::Mt7921WfsysResetController recovery;
  alfa::Mt7921UsbDmaConfigurator configurator;
};

void testCompleteConcreteStack() {
  Fixture fixture;

  assert(!fixture.configurator.configure());
  assert(fixture.configurator.state() ==
         alfa::UsbDmaConfigurationState::complete);
  assert(fixture.normal.registers[kFirstDmaRegister] == 0x00800004);
  assert(fixture.uhw.registers[kEndpointResetOptions] == 0xff8ffc0f);
}

void testConcreteRecoveryThenRetry() {
  Fixture fixture;
  fixture.normal.failureAddress = kFirstDmaRegister;

  assert(fixture.configurator.configure() ==
         std::make_error_code(std::errc::io_error));
  assert(fixture.configurator.state() ==
         alfa::UsbDmaConfigurationState::recoveryRequired);
  assert(!fixture.configurator.recover());
  assert(fixture.configurator.state() == alfa::UsbDmaConfigurationState::idle);
  assert((fixture.uhw.registers[kWfsysResetControl] & 1U) == 0);

  fixture.normal.failureAddress = 0;
  assert(!fixture.configurator.configure());
  assert(fixture.configurator.state() ==
         alfa::UsbDmaConfigurationState::complete);
}

} // namespace

int main() {
  testCompleteConcreteStack();
  testConcreteRecoveryThenRetry();
  return 0;
}
