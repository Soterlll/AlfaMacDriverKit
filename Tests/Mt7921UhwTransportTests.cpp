#include "Mt7921EndpointResetController.hpp"
#include "Mt7921UhwProtocol.hpp"
#include "Mt7921UhwRegisterTransport.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <span>
#include <system_error>

namespace {

constexpr std::uint32_t kEndpointResetOptions = 0x74011890;
constexpr std::uint32_t kWfsysStatus = 0x74000a20;
constexpr std::uint32_t kWfsysStatusSelect = 0x74000a24;

class FakeControlTransfer final : public alfa::UsbControlTransfer {
public:
  std::error_code read(const alfa::UsbControlSetup &setup,
                       std::span<std::byte> buffer,
                       std::size_t &transferred) override {
    ++readCalls;
    lastSetup = setup;
    if (readCalls <= failuresBeforeSuccess) {
      return error;
    }
    std::ranges::copy(readValue, buffer.begin());
    transferred = transferredLength;
    return {};
  }

  std::error_code write(const alfa::UsbControlSetup &setup,
                        std::span<const std::byte> buffer,
                        std::size_t &transferred) override {
    ++writeCalls;
    lastSetup = setup;
    std::ranges::copy(buffer, writtenValue.begin());
    if (writeCalls <= failuresBeforeSuccess) {
      return error;
    }
    transferred = transferredLength;
    return {};
  }

  void waitBeforeRetry() noexcept override { ++retryWaits; }

  std::array<std::byte, 4> readValue{std::byte{0x78}, std::byte{0x56},
                                     std::byte{0x34}, std::byte{0x12}};
  std::array<std::byte, 4> writtenValue{};
  alfa::UsbControlSetup lastSetup{};
  std::error_code error{};
  std::size_t transferredLength = 4;
  std::size_t failuresBeforeSuccess = 0;
  std::size_t readCalls = 0;
  std::size_t writeCalls = 0;
  std::size_t retryWaits = 0;
};

class FakeUhwTransport final : public alfa::UhwRegisterTransport {
public:
  std::error_code readUhwRegister(std::uint32_t address,
                                  std::uint32_t &value) override {
    ++readCalls;
    lastAddress = address;
    if (readError) {
      return readError;
    }
    value = registerValue;
    return {};
  }

  std::error_code writeUhwRegister(std::uint32_t address,
                                   std::uint32_t value) override {
    ++writeCalls;
    lastAddress = address;
    registerValue = value;
    return writeError;
  }

  std::uint32_t registerValue = 0;
  std::uint32_t lastAddress = 0;
  std::error_code readError{};
  std::error_code writeError{};
  std::size_t readCalls = 0;
  std::size_t writeCalls = 0;
};

void testProtocolConstants() {
  constexpr auto read =
      alfa::Mt7921UhwProtocol::readRegister(kEndpointResetOptions);
  static_assert(read.requestType == 0xde);
  static_assert(read.request == 0x01);
  static_assert(read.value == 0x7401);
  static_assert(read.index == 0x1890);
  static_assert(read.length == 4);

  constexpr auto write =
      alfa::Mt7921UhwProtocol::writeRegister(kEndpointResetOptions);
  static_assert(write.requestType == 0x5e);
  static_assert(write.request == 0x02);
}

void testTransportUsesUhwRequests() {
  FakeControlTransfer control;
  alfa::Mt7921UhwRegisterTransport transport(control);
  std::uint32_t value = 0;

  assert(!transport.readUhwRegister(kEndpointResetOptions, value));
  assert(value == 0x12345678);
  assert(control.lastSetup.requestType == 0xde);
  assert(control.lastSetup.request == 0x01);

  assert(!transport.writeUhwRegister(kEndpointResetOptions, 0x78563412));
  assert(control.lastSetup.requestType == 0x5e);
  assert(control.lastSetup.request == 0x02);
  assert(control.writtenValue[0] == std::byte{0x12});
  assert(control.writtenValue[3] == std::byte{0x78});
}

void testAddressAllowlistRejectsBeforeIo() {
  FakeControlTransfer control;
  alfa::Mt7921UhwRegisterTransport transport(control);
  std::uint32_t value = 0;

  assert(transport.readUhwRegister(0x74011894, value) ==
         std::make_error_code(std::errc::operation_not_permitted));
  assert(transport.writeUhwRegister(0x74011894, 0) ==
         std::make_error_code(std::errc::operation_not_permitted));
  assert(control.readCalls == 0);
  assert(control.writeCalls == 0);
}

void testOperationSpecificPermissions() {
  FakeControlTransfer control;
  alfa::Mt7921UhwRegisterTransport transport(control);
  std::uint32_t value = 0;

  assert(!transport.readUhwRegister(kWfsysStatus, value));
  assert(transport.writeUhwRegister(kWfsysStatus, 0) ==
         std::make_error_code(std::errc::operation_not_permitted));
  assert(!transport.writeUhwRegister(kWfsysStatusSelect, 0));
  assert(transport.readUhwRegister(kWfsysStatusSelect, value) ==
         std::make_error_code(std::errc::operation_not_permitted));
  assert(control.readCalls == 1);
  assert(control.writeCalls == 1);
}

void testRetryAndShortTransferHandling() {
  FakeControlTransfer retrying;
  retrying.error = std::make_error_code(std::errc::timed_out);
  retrying.failuresBeforeSuccess = 2;
  alfa::Mt7921UhwRegisterTransport retryingTransport(retrying, 3);
  std::uint32_t value = 0;
  assert(!retryingTransport.readUhwRegister(kEndpointResetOptions, value));
  assert(retrying.readCalls == 3);
  assert(retrying.retryWaits == 2);

  FakeControlTransfer shortTransfer;
  shortTransfer.transferredLength = 3;
  alfa::Mt7921UhwRegisterTransport shortTransport(shortTransfer);
  assert(shortTransport.readUhwRegister(kEndpointResetOptions, value) ==
         std::make_error_code(std::errc::message_size));
}

void testControllerClearsOnlyDocumentedBits() {
  FakeUhwTransport transport;
  transport.registerValue = 0xffffffff;
  alfa::Mt7921EndpointResetController controller(transport);

  assert(!controller.clearResetOptions());
  assert(transport.readCalls == 1);
  assert(transport.writeCalls == 1);
  assert(transport.lastAddress == kEndpointResetOptions);
  assert(transport.registerValue == 0xff8ffc0f);
}

void testControllerStopsAfterReadFailure() {
  FakeUhwTransport transport;
  transport.readError = std::make_error_code(std::errc::io_error);
  alfa::Mt7921EndpointResetController controller(transport);

  assert(controller.clearResetOptions() == transport.readError);
  assert(transport.writeCalls == 0);
}

} // namespace

int main() {
  testProtocolConstants();
  testTransportUsesUhwRequests();
  testAddressAllowlistRejectsBeforeIo();
  testOperationSpecificPermissions();
  testRetryAndShortTransferHandling();
  testControllerClearsOnlyDocumentedBits();
  testControllerStopsAfterReadFailure();
  return 0;
}
