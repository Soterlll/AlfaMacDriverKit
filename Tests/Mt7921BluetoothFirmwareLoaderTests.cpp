#include "Mt7921BluetoothFirmwareLoader.hpp"
#include "Mt7921BluetoothFirmwareSession.hpp"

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
  std::vector<std::vector<std::byte>> outputs;

  bool controlOut(const alfa::Mt7921BluetoothUsbControlRequest &,
                  std::span<const std::byte> data) override {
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

} // namespace

int main() {
  const auto firmware = makeFirmware();
  FakeUsbIo io;
  io.inputs.push_back(std::nullopt);
  io.inputs.push_back(wmtEvent(0x01, 0));
  io.inputs.push_back(wmtEvent(0x01, 0));
  io.inputs.push_back(wmtEvent(0x01, 2));
  FakeTiming timing;
  alfa::Mt7921BluetoothUsbTransport transport(io);
  alfa::Mt7921BluetoothFirmwareLoader loader(transport, timing);
  assert(loader.load(firmware) == alfa::Mt7921BluetoothFirmwareLoadError::none);
  assert(io.outputs.size() == 3);
  assert(std::to_integer<std::uint8_t>(io.outputs[0][7]) == 0);
  assert(std::to_integer<std::uint8_t>(io.outputs[1][7]) == 1);
  assert(std::to_integer<std::uint8_t>(io.outputs[2][7]) == 3);
  assert(io.outputs[1].size() == 258);
  assert(io.outputs[2].size() == 9);
  assert(timing.eventPolls == 1);
  assert(timing.progressRetries == 0);
  assert(timing.activationWaits == 1);

  FakeUsbIo invalidIo;
  FakeTiming invalidTiming;
  alfa::Mt7921BluetoothUsbTransport invalidTransport(invalidIo);
  alfa::Mt7921BluetoothFirmwareLoader invalidLoader(invalidTransport,
                                                    invalidTiming);
  assert(invalidLoader.load(std::span<const std::byte>{firmware.data(), 95}) ==
         alfa::Mt7921BluetoothFirmwareLoadError::invalidFirmware);

  FakeUsbIo transferFailureIo;
  transferFailureIo.outputResult = false;
  FakeTiming transferFailureTiming;
  alfa::Mt7921BluetoothUsbTransport transferFailureTransport(transferFailureIo);
  alfa::Mt7921BluetoothFirmwareLoader transferFailureLoader(
      transferFailureTransport, transferFailureTiming);
  assert(transferFailureLoader.load(firmware) ==
         alfa::Mt7921BluetoothFirmwareLoadError::transferFailed);

  FakeUsbIo wrongResponseIo;
  wrongResponseIo.inputs.push_back(wmtEvent(0x06, 0));
  FakeTiming wrongResponseTiming;
  alfa::Mt7921BluetoothUsbTransport wrongResponseTransport(wrongResponseIo);
  alfa::Mt7921BluetoothFirmwareLoader wrongResponseLoader(
      wrongResponseTransport, wrongResponseTiming);
  assert(wrongResponseLoader.load(firmware) ==
         alfa::Mt7921BluetoothFirmwareLoadError::sessionFailed);

  FakeUsbIo progressIo;
  for (std::size_t index = 0;
       index < alfa::Mt7921BluetoothFirmwareSession::maximumProgressResponses;
       ++index) {
    progressIo.inputs.push_back(wmtEvent(0x01, 1));
  }
  FakeTiming progressTiming;
  alfa::Mt7921BluetoothUsbTransport progressTransport(progressIo);
  alfa::Mt7921BluetoothFirmwareLoader progressLoader(progressTransport,
                                                     progressTiming);
  assert(progressLoader.load(firmware) ==
         alfa::Mt7921BluetoothFirmwareLoadError::sessionFailed);
  assert(progressTiming.progressRetries == 19);
  return 0;
}
