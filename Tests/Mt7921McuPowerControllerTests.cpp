#include "Mt7921McuPowerController.hpp"
#include "Mt7921UsbProtocol.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <system_error>

namespace {

class FakeControl final : public alfa::UsbControlTransfer {
public:
  std::error_code writeError{};
  alfa::UsbControlSetup lastSetup{};
  std::size_t transferred{0};
  std::size_t writeCount{0};
  std::uint32_t waitedMilliseconds{0};

  std::error_code read(const alfa::UsbControlSetup &,
                       std::span<std::byte>, std::size_t &) override {
    return std::make_error_code(std::errc::operation_not_supported);
  }

  std::error_code write(const alfa::UsbControlSetup &setup,
                        std::span<const std::byte> buffer,
                        std::size_t &actual) override {
    ++writeCount;
    lastSetup = setup;
    assert(buffer.empty());
    actual = transferred;
    return writeError;
  }

  void waitMilliseconds(std::uint32_t milliseconds) noexcept override {
    waitedMilliseconds += milliseconds;
  }
};

class FakeRegisters final : public alfa::RegisterTransport {
public:
  std::deque<std::uint32_t> statuses;
  std::error_code readError{};
  std::size_t reads{0};

  std::error_code readRegister(std::uint32_t address,
                               std::uint32_t &value) override {
    ++reads;
    assert(address == 0x7c0600f0);
    if (readError) {
      return readError;
    }
    value = statuses.empty() ? 0 : statuses.front();
    if (!statuses.empty()) {
      statuses.pop_front();
    }
    return {};
  }

  std::error_code writeRegister(std::uint32_t, std::uint32_t) override {
    return std::make_error_code(std::errc::operation_not_supported);
  }
};

} // namespace

int main() {
  FakeControl control;
  FakeRegisters registers;
  registers.statuses = {0, 0, 1};
  alfa::Mt7921McuPowerController controller{control, registers, 3};
  assert(!controller.powerOn());
  assert(control.writeCount == 1);
  assert(control.lastSetup.requestType ==
         alfa::Mt7921UsbProtocol::kVendorWriteType);
  assert(control.lastSetup.request == alfa::Mt7921UsbProtocol::kPowerOn);
  assert(control.lastSetup.index == 1);
  assert(control.lastSetup.length == 0);
  assert(registers.reads == 3);
  assert(control.waitedMilliseconds == 40);

  FakeControl failedControl;
  failedControl.writeError = std::make_error_code(std::errc::not_connected);
  FakeRegisters unusedRegisters;
  alfa::Mt7921McuPowerController failedController{failedControl,
                                                  unusedRegisters};
  assert(failedController.powerOn() == failedControl.writeError);
  assert(unusedRegisters.reads == 0);

  FakeControl unexpectedTransfer;
  unexpectedTransfer.transferred = 1;
  FakeRegisters unexpectedRegisters;
  alfa::Mt7921McuPowerController unexpectedController{unexpectedTransfer,
                                                      unexpectedRegisters};
  assert(unexpectedController.powerOn() ==
         std::make_error_code(std::errc::message_size));
  assert(unexpectedRegisters.reads == 0);

  FakeControl registerFailureControl;
  FakeRegisters registerFailure;
  registerFailure.readError = std::make_error_code(std::errc::io_error);
  alfa::Mt7921McuPowerController registerFailureController{
      registerFailureControl, registerFailure};
  assert(registerFailureController.powerOn() == registerFailure.readError);

  FakeControl timeoutControl;
  FakeRegisters timeoutRegisters;
  timeoutRegisters.statuses = {0, 0};
  alfa::Mt7921McuPowerController timeoutController{timeoutControl,
                                                   timeoutRegisters, 2};
  assert(timeoutController.powerOn() ==
         std::make_error_code(std::errc::timed_out));
  assert(timeoutControl.waitedMilliseconds == 30);

  FakeControl invalidControl;
  FakeRegisters invalidRegisters;
  alfa::Mt7921McuPowerController invalidController{invalidControl,
                                                   invalidRegisters, 0};
  assert(invalidController.powerOn() ==
         std::make_error_code(std::errc::invalid_argument));
  assert(invalidControl.writeCount == 0);

  return 0;
}
