#include "Mt7921BluetoothInitializer.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <vector>

namespace {

void writeLittleEndian32(std::vector<std::byte> &data, std::size_t offset,
                         std::uint32_t value) {
  data[offset] = static_cast<std::byte>(value);
  data[offset + 1] = static_cast<std::byte>(value >> 8);
  data[offset + 2] = static_cast<std::byte>(value >> 16);
  data[offset + 3] = static_cast<std::byte>(value >> 24);
}

std::vector<std::byte> littleEndian32(std::uint32_t value) {
  return {static_cast<std::byte>(value), static_cast<std::byte>(value >> 8),
          static_cast<std::byte>(value >> 16),
          static_cast<std::byte>(value >> 24)};
}

std::vector<std::byte> makeFirmware() {
  std::vector<std::byte> firmware(411);
  writeLittleEndian32(firmware, 44, 1);
  writeLittleEndian32(firmware, 96, 0x00010002);
  writeLittleEndian32(firmware, 100, 160);
  writeLittleEndian32(firmware, 104, 251);
  writeLittleEndian32(firmware, 108, 0x00900000);
  writeLittleEndian32(firmware, 112, 251);
  return firmware;
}

std::vector<std::byte> wmtEvent(std::uint8_t operation, std::uint8_t flag) {
  return {std::byte{0xe4},
          std::byte{0x05},
          std::byte{0x02},
          static_cast<std::byte>(operation),
          std::byte{0x01},
          std::byte{0x00},
          static_cast<std::byte>(flag)};
}

class FakeUsbIo final : public alfa::Mt7921BluetoothUsbIo {
public:
  bool outputResult{true};
  std::deque<std::optional<std::vector<std::byte>>> inputs;
  std::vector<alfa::Mt7921BluetoothUsbControlRequest> outputRequests;
  std::vector<std::vector<std::byte>> outputs;

  bool controlOut(const alfa::Mt7921BluetoothUsbControlRequest &request,
                  std::span<const std::byte> data) override {
    outputRequests.push_back(request);
    outputs.emplace_back(data.begin(), data.end());
    return outputResult;
  }

  std::optional<std::vector<std::byte>>
  controlIn(const alfa::Mt7921BluetoothUsbControlRequest &) override {
    if (inputs.empty()) {
      return std::nullopt;
    }
    auto input = std::move(inputs.front());
    inputs.pop_front();
    return input;
  }
};

class FakeTiming final : public alfa::Mt7921BluetoothFirmwareTiming {
public:
  std::size_t eventPolls{0};
  std::size_t progressRetries{0};
  std::size_t activationWaits{0};

  void waitForEventPoll() noexcept override { ++eventPolls; }
  void waitBeforeProgressRetry() noexcept override { ++progressRetries; }
  void waitForActivation() noexcept override { ++activationWaits; }
};

void appendIdentity(FakeUsbIo &io, std::uint32_t deviceIdentifier) {
  io.inputs.push_back(littleEndian32(deviceIdentifier));
  io.inputs.push_back(littleEndian32(0x0000008a));
  io.inputs.push_back(littleEndian32(0));
}

} // namespace

int main() {
  const auto firmware = makeFirmware();
  FakeUsbIo io;
  appendIdentity(io, 0x00007961);
  io.inputs.push_back(wmtEvent(0x01, 0));
  io.inputs.push_back(wmtEvent(0x01, 0));
  io.inputs.push_back(wmtEvent(0x01, 2));
  io.inputs.push_back(wmtEvent(0x06, 0));
  FakeTiming timing;
  alfa::Mt7921BluetoothUsbTransport transport(io);
  alfa::Mt7921BluetoothInitializer initializer(transport, timing);
  const auto result = initializer.initialize(firmware);
  assert(result.error == alfa::Mt7921BluetoothInitializationError::none);
  assert(result.identity.deviceIdentifier == 0x00007961);
  assert(result.identity.firmwareVersion == 0x0000008a);
  assert(io.outputRequests.size() == 5);
  assert(io.outputRequests[3].requestType == 0x5e);
  assert(io.outputRequests[3].request == 0x02);
  assert(io.outputRequests[3].value == 0x7401);
  assert(io.outputRequests[3].index == 0x1890);
  assert(io.outputs[3] == littleEndian32(0x00010001));
  assert(std::to_integer<std::uint8_t>(io.outputs[4][4]) == 0x06);
  assert(timing.activationWaits == 1);

  FakeUsbIo unsupportedIo;
  appendIdentity(unsupportedIo, 0x00007922);
  FakeTiming unsupportedTiming;
  alfa::Mt7921BluetoothUsbTransport unsupportedTransport(unsupportedIo);
  alfa::Mt7921BluetoothInitializer unsupportedInitializer(unsupportedTransport,
                                                          unsupportedTiming);
  const auto unsupported = unsupportedInitializer.initialize(firmware);
  assert(unsupported.error ==
         alfa::Mt7921BluetoothInitializationError::unsupportedDevice);
  assert(unsupportedIo.outputs.empty());

  FakeUsbIo identityFailureIo;
  FakeTiming identityFailureTiming;
  alfa::Mt7921BluetoothUsbTransport identityFailureTransport(identityFailureIo);
  alfa::Mt7921BluetoothInitializer identityFailureInitializer(
      identityFailureTransport, identityFailureTiming);
  assert(identityFailureInitializer.initialize(firmware).error ==
         alfa::Mt7921BluetoothInitializationError::identityReadFailed);

  FakeUsbIo wrongEnableResponseIo;
  appendIdentity(wrongEnableResponseIo, 0x00007961);
  wrongEnableResponseIo.inputs.push_back(wmtEvent(0x01, 2));
  wrongEnableResponseIo.inputs.push_back(wmtEvent(0x01, 0));
  FakeTiming wrongEnableResponseTiming;
  alfa::Mt7921BluetoothUsbTransport wrongEnableResponseTransport(
      wrongEnableResponseIo);
  alfa::Mt7921BluetoothInitializer wrongEnableResponseInitializer(
      wrongEnableResponseTransport, wrongEnableResponseTiming);
  assert(wrongEnableResponseInitializer.initialize(firmware).error ==
         alfa::Mt7921BluetoothInitializationError::unexpectedResponse);
  return 0;
}
