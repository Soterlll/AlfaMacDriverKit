#include "Mt7921DeviceInitializer.hpp"
#include "Mt7921FirmwareTransport.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <span>
#include <system_error>
#include <utility>
#include <vector>

namespace {

void writeBigEndian32(std::vector<std::byte> &data, std::size_t offset,
                      std::uint32_t value) {
  data[offset] = static_cast<std::byte>(value >> 24U);
  data[offset + 1] = static_cast<std::byte>(value >> 16U);
  data[offset + 2] = static_cast<std::byte>(value >> 8U);
  data[offset + 3] = static_cast<std::byte>(value);
}

void writeLittleEndian32(std::vector<std::byte> &data, std::size_t offset,
                         std::uint32_t value) {
  data[offset] = static_cast<std::byte>(value);
  data[offset + 1] = static_cast<std::byte>(value >> 8U);
  data[offset + 2] = static_cast<std::byte>(value >> 16U);
  data[offset + 3] = static_cast<std::byte>(value >> 24U);
}

std::vector<std::byte> makeRomPatch() {
  std::vector<std::byte> data(164);
  writeBigEndian32(data, 36, 4);
  writeBigEndian32(data, 44, 1);
  writeBigEndian32(data, 96, 2);
  writeBigEndian32(data, 100, 160);
  writeBigEndian32(data, 108, 0x900000);
  writeBigEndian32(data, 112, 4);
  return data;
}

std::vector<std::byte> makeWmRam() {
  std::vector<std::byte> data(80);
  constexpr std::size_t regionOffset = 4;
  constexpr std::size_t trailerOffset = 44;
  writeLittleEndian32(data, regionOffset + 16, 0x100000);
  writeLittleEndian32(data, regionOffset + 20, 4);
  data[trailerOffset + 2] = std::byte{1};
  return data;
}

class FakeRegisters final : public alfa::RegisterTransport {
public:
  std::deque<std::uint32_t> firmwareStates{0, 1, 3};
  std::map<std::uint32_t, std::uint32_t> values{
      {0x70010200, 0x7961}, {0x70010204, 0x10},       {0x7c024208, 0},
      {0x7c027030, 0},      {0x74000018, 0x00e40000}, {0x54000120, 0},
      {0x74000008, 0}};
  std::vector<std::pair<std::uint32_t, std::uint32_t>> writes;
  std::error_code injectedReadError{};
  std::error_code injectedWriteError{};
  std::uint32_t ignoredWriteAddress{0};
  std::size_t waits{0};

  std::error_code readRegister(std::uint32_t address,
                               std::uint32_t &value) override {
    if (injectedReadError) {
      return injectedReadError;
    }
    if (address == 0x7c0600f0) {
      value = firmwareStates.empty() ? 0 : firmwareStates.front();
      if (!firmwareStates.empty()) {
        firmwareStates.pop_front();
      }
      return {};
    }
    const auto found = values.find(address);
    if (found == values.end()) {
      return std::make_error_code(std::errc::invalid_argument);
    }
    value = found->second;
    return {};
  }

  std::error_code writeRegister(std::uint32_t address,
                                std::uint32_t value) override {
    if (injectedWriteError) {
      return injectedWriteError;
    }
    if (address == ignoredWriteAddress) {
      writes.emplace_back(address, value);
      return {};
    }
    values[address] = value;
    writes.emplace_back(address, value);
    return {};
  }

  void waitForRegisterPoll() noexcept override { ++waits; }
};

class FakeRecovery final : public alfa::WfsysRecovery {
public:
  std::error_code error{};
  std::size_t calls{0};

  std::error_code reset() override {
    ++calls;
    return error;
  }
};

class FakePower final : public alfa::McuPowerControl {
public:
  std::error_code error{};
  std::size_t calls{0};

  std::error_code powerOn() override {
    ++calls;
    return error;
  }
};

class FakeDma final : public alfa::UsbDmaConfiguration {
public:
  std::error_code error{};
  std::size_t configureCalls{0};
  std::size_t recoverCalls{0};

  std::error_code configure() override {
    ++configureCalls;
    return error;
  }

  std::error_code recover() override {
    ++recoverCalls;
    return {};
  }
};

class FakeMcu final : public alfa::McuCommandTransport,
                      public alfa::RuntimeMcuCommandTransport {
public:
  std::size_t noResponseCalls{0};
  std::size_t responseCalls{0};
  std::size_t scatterCalls{0};
  std::error_code noResponseError{};
  std::error_code runtimeError{};
  std::size_t runtimeCalls{0};
  alfa::Mt7921RuntimeCommand lastRuntimeCommand{};
  std::vector<std::byte> runtimePayload{std::byte{1}, std::byte{0},
                                        std::byte{0}, std::byte{0}};
  std::uint8_t lastNoResponseCommand{0};
  std::vector<std::byte> lastNoResponsePayload;

  std::error_code execute(std::uint8_t command,
                          std::span<const std::byte> payload,
                          alfa::OwnedMcuResponse &response) override {
    ++responseCalls;
    response = {};
    if (command == 0x10) {
      response.extendedEventId =
          !payload.empty() && payload[0] == std::byte{1} ? 2 : 3;
    }
    return {};
  }

  std::error_code
  executeWithoutResponse(std::uint8_t command,
                         std::span<const std::byte> payload) override {
    ++noResponseCalls;
    lastNoResponseCommand = command;
    lastNoResponsePayload.assign(payload.begin(), payload.end());
    return noResponseError;
  }

  std::error_code sendScatter(std::span<const std::byte>) override {
    ++scatterCalls;
    return {};
  }

  std::error_code
  executeRuntime(alfa::Mt7921RuntimeCommand command,
                 std::span<const std::byte>,
                 alfa::OwnedMcuResponse *response) override {
    ++runtimeCalls;
    lastRuntimeCommand = command;
    if (runtimeError) {
      return runtimeError;
    }
    if (response != nullptr) {
      response->payload = runtimePayload;
    }
    return {};
  }

  void cancel() noexcept override {}
};

struct InitializerFixture {
  FakeRegisters registers;
  FakeRecovery recovery;
  FakePower power;
  FakeDma dma;
  FakeMcu mcu;
  alfa::Mt7921FirmwareTransport firmwareTransport{mcu};
  alfa::FirmwareLoader loader{firmwareTransport};
  alfa::Mt7921DeviceInitializer initializer{registers, recovery, power, dma,
                                            mcu,       mcu,      loader, 4};
};

} // namespace

int main() {
  const auto patch = makeRomPatch();
  const auto ram = makeWmRam();

  InitializerFixture success;
  assert(!success.initializer.initialize(patch, ram));
  assert(success.initializer.state() ==
         alfa::Mt7921InitializationState::firmwareReady);
  assert(success.initializer.chipIdentifier() == 0x7961);
  assert(success.initializer.hardwareRevision() == 0x10);
  assert(success.power.calls == 1);
  assert(success.dma.configureCalls == 1);
  assert(success.recovery.calls == 0);
  assert(success.mcu.noResponseCalls == 1);
  assert(success.mcu.lastNoResponseCommand == 0x04);
  assert(success.mcu.lastNoResponsePayload.size() == 4);
  assert(success.mcu.lastNoResponsePayload[0] == std::byte{1});
  assert(success.mcu.scatterCalls == 2);
  assert(success.registers.values[0x74000008] == 0);
  assert(success.registers.values[0x0041f23c] == 0);
  assert(success.initializer.initialize(patch, ram) ==
         std::make_error_code(std::errc::operation_in_progress));

  InitializerFixture adopted;
  adopted.registers.firmwareStates = {3};
  adopted.registers.values[0x7c024208] = 0x1030ba75;
  adopted.registers.values[0x7c027030] = 0x00007d40;
  adopted.registers.values[0x74000018] = 0x00f40000;
  adopted.registers.values[0x54000120] = 0xffff0003;
  assert(!adopted.initializer.adoptRunningFirmware());
  assert(adopted.initializer.state() ==
         alfa::Mt7921InitializationState::firmwareReady);
  assert(adopted.initializer.phase() ==
         alfa::Mt7921InitializationPhase::complete);
  assert(adopted.mcu.runtimeCalls == 1);
  assert(adopted.mcu.lastRuntimeCommand.kind ==
         alfa::Mt7921RuntimeCommandKind::ce);
  assert(adopted.mcu.lastRuntimeCommand.identifier == 0x8a);
  assert(adopted.mcu.lastRuntimeCommand.query);

  InitializerFixture cleanBootAdoption;
  cleanBootAdoption.registers.firmwareStates = {0};
  assert(cleanBootAdoption.initializer.adoptRunningFirmware() ==
         std::make_error_code(std::errc::operation_not_permitted));
  assert(cleanBootAdoption.initializer.state() ==
         alfa::Mt7921InitializationState::idle);
  assert(cleanBootAdoption.mcu.runtimeCalls == 0);

  InitializerFixture unresponsiveAdoption;
  unresponsiveAdoption.registers.firmwareStates = {3};
  unresponsiveAdoption.registers.values[0x7c024208] = 0x1030ba75;
  unresponsiveAdoption.registers.values[0x7c027030] = 0x00007d40;
  unresponsiveAdoption.registers.values[0x74000018] = 0x00f40000;
  unresponsiveAdoption.registers.values[0x54000120] = 0xffff0003;
  unresponsiveAdoption.mcu.runtimeError =
      std::make_error_code(std::errc::timed_out);
  assert(unresponsiveAdoption.initializer.adoptRunningFirmware() ==
         unresponsiveAdoption.mcu.runtimeError);
  assert(unresponsiveAdoption.initializer.state() ==
         alfa::Mt7921InitializationState::idle);

  InitializerFixture malformedCapability;
  malformedCapability.registers.firmwareStates = {3};
  malformedCapability.registers.values[0x7c024208] = 0x1030ba75;
  malformedCapability.registers.values[0x7c027030] = 0x00007d40;
  malformedCapability.registers.values[0x74000018] = 0x00f40000;
  malformedCapability.registers.values[0x54000120] = 0xffff0003;
  malformedCapability.mcu.runtimePayload = {std::byte{0}, std::byte{0},
                                            std::byte{0}, std::byte{0}};
  assert(malformedCapability.initializer.adoptRunningFirmware() ==
         std::make_error_code(std::errc::bad_message));
  assert(malformedCapability.initializer.state() ==
         alfa::Mt7921InitializationState::idle);

  InitializerFixture invalidFirmware;
  const std::vector<std::byte> invalid(32);
  assert(invalidFirmware.initializer.initialize(invalid, ram) ==
         std::make_error_code(std::errc::invalid_argument));
  assert(invalidFirmware.initializer.state() ==
         alfa::Mt7921InitializationState::idle);
  assert(invalidFirmware.power.calls == 0);

  InitializerFixture alreadyRunning;
  alreadyRunning.registers.firmwareStates = {3, 1, 3};
  assert(!alreadyRunning.initializer.initialize(patch, ram));
  assert(alreadyRunning.recovery.calls == 1);

  InitializerFixture partiallyPowered;
  partiallyPowered.registers.firmwareStates = {1, 1, 3};
  assert(!partiallyPowered.initializer.initialize(patch, ram));
  assert(partiallyPowered.recovery.calls == 1);

  InitializerFixture downloadModeWriteIgnored;
  downloadModeWriteIgnored.registers.ignoredWriteAddress = 0x74000008;
  assert(downloadModeWriteIgnored.initializer.initialize(patch, ram) ==
         std::make_error_code(std::errc::io_error));
  assert(downloadModeWriteIgnored.initializer.phase() ==
         alfa::Mt7921InitializationPhase::firmwareDownloadEnable);
  assert(downloadModeWriteIgnored.mcu.noResponseCalls == 0);

  InitializerFixture powerFailure;
  powerFailure.power.error = std::make_error_code(std::errc::timed_out);
  assert(powerFailure.initializer.initialize(patch, ram) ==
         powerFailure.power.error);
  assert(powerFailure.initializer.state() ==
         alfa::Mt7921InitializationState::failed);
  assert(powerFailure.dma.configureCalls == 0);

  InitializerFixture unsafeDmaState;
  unsafeDmaState.registers.values[0x7c024208] = 1U << 0;
  assert(unsafeDmaState.initializer.initialize(patch, ram) ==
         std::make_error_code(std::errc::operation_not_permitted));
  assert(unsafeDmaState.power.calls == 0);
  assert(unsafeDmaState.dma.configureCalls == 0);
  assert(unsafeDmaState.mcu.noResponseCalls == 0);

  InitializerFixture restartFailure;
  restartFailure.mcu.noResponseError =
      std::make_error_code(std::errc::not_connected);
  assert(restartFailure.initializer.initialize(patch, ram) ==
         restartFailure.mcu.noResponseError);
  assert(restartFailure.registers.values[0x74000008] == 0);
  assert(restartFailure.loader.state() == alfa::FirmwareLoadState::idle);

  InitializerFixture wrongChip;
  wrongChip.registers.values[0x70010200] = 0xffffffff;
  assert(wrongChip.initializer.initialize(patch, ram) ==
         std::make_error_code(std::errc::no_such_device));
  assert(wrongChip.power.calls == 0);

  return 0;
}
