#include "Mt7921AuDriver.hpp"
#include "Mt7921RegisterTransport.hpp"
#include "Mt7921UsbProtocol.hpp"
#include "RadioTypes.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <system_error>

namespace {

class FakeRegisterTransport final : public alfa::RegisterTransport {
public:
  std::uint32_t chipIdentifier{0x7961};
  std::uint32_t hardwareRevision{0x10};
  std::error_code readError{};
  std::uint32_t readCount{0};

  std::error_code readRegister(std::uint32_t address,
                               std::uint32_t &value) override {
    ++readCount;
    if (readError) {
      return readError;
    }
    if (address == 0x70010200) {
      value = chipIdentifier;
      return {};
    }
    if (address == 0x70010204) {
      value = hardwareRevision;
      return {};
    }
    return std::make_error_code(std::errc::invalid_argument);
  }

  std::error_code writeRegister(std::uint32_t, std::uint32_t) override {
    return std::make_error_code(std::errc::operation_not_supported);
  }
};

class FakeControlTransfer final : public alfa::UsbControlTransfer {
public:
  std::array<std::byte, 4> readValue{std::byte{0x61}, std::byte{0x79},
                                     std::byte{0}, std::byte{0}};
  std::error_code error{};
  std::size_t transferred{4};
  std::size_t failuresBeforeSuccess{0};
  std::size_t readCalls{0};
  std::size_t writeCalls{0};
  std::size_t retryWaits{0};
  std::size_t pollWaits{0};
  alfa::UsbControlSetup lastSetup{};

  std::error_code read(const alfa::UsbControlSetup &setup,
                       std::span<std::byte> buffer,
                       std::size_t &actual) override {
    ++readCalls;
    lastSetup = setup;
    if (readCalls <= failuresBeforeSuccess) {
      return error;
    }
    std::ranges::copy(readValue, buffer.begin());
    actual = transferred;
    return {};
  }

  std::error_code write(const alfa::UsbControlSetup &setup,
                        std::span<const std::byte>,
                        std::size_t &actual) override {
    ++writeCalls;
    lastSetup = setup;
    if (writeCalls <= failuresBeforeSuccess) {
      return error;
    }
    actual = transferred;
    return {};
  }

  void waitBeforeRetry() noexcept override { ++retryWaits; }
  void waitBeforeRegisterPoll() noexcept override { ++pollWaits; }
};

} // namespace

int main() {
  constexpr alfa::UsbIdentifier expected{0x0E8D, 0x7961};
  static_assert(alfa::kMt7921AuIdentifier == expected);

  const alfa::Channel channel{6, alfa::RadioBand::band2GHz};
  assert(channel.number == 6);
  static_assert(alfa::isManagedStationChannel({1, alfa::RadioBand::band2GHz}));
  static_assert(alfa::isManagedStationChannel({14, alfa::RadioBand::band2GHz}));
  static_assert(
      !alfa::isManagedStationChannel({15, alfa::RadioBand::band2GHz}));
  static_assert(alfa::isManagedStationChannel({36, alfa::RadioBand::band5GHz}));
  static_assert(
      alfa::isManagedStationChannel({100, alfa::RadioBand::band5GHz}));
  static_assert(
      alfa::isManagedStationChannel({177, alfa::RadioBand::band5GHz}));
  static_assert(
      !alfa::isManagedStationChannel({35, alfa::RadioBand::band5GHz}));
  static_assert(!alfa::isManagedStationChannel({5, alfa::RadioBand::band6GHz}));

  constexpr auto readSetup = alfa::Mt7921UsbProtocol::readRegister(0x70010200);
  static_assert(readSetup.requestType == 0xdf);
  static_assert(readSetup.request == 0x63);
  static_assert(readSetup.value == 0x7001);
  static_assert(readSetup.index == 0x0200);
  static_assert(readSetup.length == 4);

  constexpr auto writeSetup =
      alfa::Mt7921UsbProtocol::writeRegister(0x7c0600f0);
  static_assert(writeSetup.requestType == 0x5f);
  static_assert(writeSetup.request == 0x66);
  static_assert(writeSetup.value == 0x7c06);
  static_assert(writeSetup.index == 0x00f0);

  constexpr auto powerSetup = alfa::Mt7921UsbProtocol::powerOnMcu();
  static_assert(powerSetup.requestType == 0x5f);
  static_assert(powerSetup.request == 0x04);
  static_assert(powerSetup.value == 0);
  static_assert(powerSetup.index == 1);
  static_assert(powerSetup.length == 0);

  constexpr auto encoded =
      alfa::Mt7921UsbProtocol::encodeRegisterValue(0x78563412);
  static_assert(encoded[0] == std::byte{0x12});
  static_assert(encoded[3] == std::byte{0x78});
  static_assert(alfa::Mt7921UsbProtocol::decodeRegisterValue(encoded) ==
                0x78563412);

  FakeRegisterTransport transport;
  alfa::Mt7921AuDriver driver{transport};
  assert(driver.state() == alfa::DriverState::stopped);
  assert(!driver.start());
  assert(driver.state() == alfa::DriverState::usbOpened);
  assert(driver.chipIdentifier() == 0x7961);
  assert(driver.hardwareRevision() == 0x10);
  assert(transport.readCount == 2);
  assert(driver.start() ==
         std::make_error_code(std::errc::operation_in_progress));
  driver.stop();
  assert(driver.state() == alfa::DriverState::stopped);
  assert(driver.chipIdentifier() == 0);

  FakeRegisterTransport wrongChip;
  wrongChip.chipIdentifier = 0xffffffff;
  alfa::Mt7921AuDriver wrongChipDriver{wrongChip};
  assert(wrongChipDriver.start() ==
         std::make_error_code(std::errc::no_such_device));
  assert(wrongChipDriver.state() == alfa::DriverState::stopped);
  assert(wrongChip.readCount == 1);

  FakeRegisterTransport failedTransport;
  failedTransport.readError = std::make_error_code(std::errc::timed_out);
  alfa::Mt7921AuDriver failedDriver{failedTransport};
  assert(failedDriver.start() == std::make_error_code(std::errc::timed_out));
  assert(failedDriver.state() == alfa::DriverState::stopped);

  alfa::Mt7921AuDriver disconnectedDriver;
  assert(disconnectedDriver.start() ==
         std::make_error_code(std::errc::not_connected));

  FakeControlTransfer control;
  alfa::Mt7921RegisterTransport registerTransport{control};
  std::uint32_t registerValue = 0;
  assert(!registerTransport.readRegister(0x70010200, registerValue));
  assert(registerValue == 0x7961);
  assert(control.lastSetup.request == 0x63);
  assert(control.lastSetup.value == 0x7001);
  assert(control.lastSetup.index == 0x0200);

  FakeControlTransfer shortRead;
  shortRead.transferred = 3;
  alfa::Mt7921RegisterTransport shortReadTransport{shortRead};
  registerValue = 0xa5a5a5a5;
  assert(shortReadTransport.readRegister(0x70010200, registerValue) ==
         std::make_error_code(std::errc::message_size));
  assert(registerValue == 0xa5a5a5a5);

  FakeControlTransfer retryingControl;
  retryingControl.error = std::make_error_code(std::errc::timed_out);
  retryingControl.failuresBeforeSuccess = 2;
  alfa::Mt7921RegisterTransport retryingTransport{retryingControl, 3};
  assert(!retryingTransport.readRegister(0x70010200, registerValue));
  assert(retryingControl.readCalls == 3);
  assert(retryingControl.retryWaits == 2);

  retryingTransport.waitForRegisterPoll();
  assert(retryingControl.pollWaits == 1);

  FakeControlTransfer permanentFailure;
  permanentFailure.error = std::make_error_code(std::errc::permission_denied);
  permanentFailure.failuresBeforeSuccess = 3;
  alfa::Mt7921RegisterTransport permanentFailureTransport{permanentFailure};
  assert(permanentFailureTransport.readRegister(0x70010200, registerValue) ==
         std::make_error_code(std::errc::permission_denied));
  assert(permanentFailure.readCalls == 1);
  assert(permanentFailure.retryWaits == 0);

  FakeControlTransfer writeControl;
  alfa::Mt7921RegisterTransport writeTransport{writeControl};
  assert(!writeTransport.writeRegister(0x7c0600f0, 0x78563412));
  assert(writeControl.writeCalls == 1);
  assert(writeControl.lastSetup.request == 0x66);
  assert(writeControl.lastSetup.value == 0x7c06);
  assert(writeControl.lastSetup.index == 0x00f0);

  FakeControlTransfer shortWrite;
  shortWrite.transferred = 2;
  alfa::Mt7921RegisterTransport shortWriteTransport{shortWrite};
  assert(shortWriteTransport.writeRegister(0x7c0600f0, 0x1) ==
         std::make_error_code(std::errc::message_size));
  return 0;
}
