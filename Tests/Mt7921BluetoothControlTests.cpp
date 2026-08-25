#include "Mt7921BluetoothControl.hpp"

#include <array>
#include <cassert>

namespace {

class StubInitialization final : public alfa::Mt7921BluetoothInitialization {
public:
  alfa::Mt7921BluetoothInitializationResult
  initialize(std::span<const std::byte>) override {
    return {alfa::Mt7921BluetoothInitializationError::none,
            {0x7961, 0x8a01, 0x20}};
  }
};

void write32(std::span<std::byte> output, std::size_t offset,
             std::uint32_t value) {
  for (std::size_t index = 0; index < 4; ++index) {
    output[offset + index] = static_cast<std::byte>(value >> (index * 8U));
  }
}

void write64(std::span<std::byte> output, std::size_t offset,
             std::uint64_t value) {
  for (std::size_t index = 0; index < 8; ++index) {
    output[offset + index] = static_cast<std::byte>(value >> (index * 8U));
  }
}

std::uint32_t read32(std::span<const std::byte> input, std::size_t offset) {
  std::uint32_t value = 0;
  for (std::size_t index = 0; index < 4; ++index) {
    value |= std::to_integer<std::uint32_t>(input[offset + index])
             << (index * 8U);
  }
  return value;
}

void handlesCompleteWireSequence() {
  StubInitialization initializer;
  alfa::Mt7921BluetoothFirmwareStagingService staging(initializer);
  alfa::Mt7921BluetoothControl control(staging);

  std::array<std::byte, alfa::kBluetoothFirmwareBeginWireSize> begin{};
  write32(begin, 0, alfa::kBluetoothControlVersion);
  write64(begin, 8, 3);
  assert(!control.handle(alfa::kBluetoothFirmwareBeginSelector, begin, {}));

  std::array<std::byte, alfa::kBluetoothFirmwareAppendHeaderWireSize + 3>
      append{};
  write32(append, 0, alfa::kBluetoothControlVersion);
  write64(append, 8, 0);
  append[16] = std::byte{1};
  append[17] = std::byte{2};
  append[18] = std::byte{3};
  assert(!control.handle(alfa::kBluetoothFirmwareAppendSelector, append, {}));
  assert(!control.handle(alfa::kBluetoothFirmwareInitializeSelector, {}, {}));

  std::array<std::byte, alfa::kBluetoothFirmwareStatusWireSize> status{};
  assert(!control.handle(alfa::kBluetoothFirmwareStatusSelector, {}, status));
  assert(read32(status, 0) == alfa::kBluetoothControlVersion);
  assert(read32(status, 4) == static_cast<std::uint32_t>(
                                  alfa::Mt7921BluetoothFirmwareStagingState::
                                      initialized));
  assert(read32(status, 24) == 0x7961);
  assert(read32(status, 28) == 0x8a01);
  assert(read32(status, 32) == 0x20);
}

void rejectsReservedBitsAndInvalidOutputShapes() {
  StubInitialization initializer;
  alfa::Mt7921BluetoothFirmwareStagingService staging(initializer);
  alfa::Mt7921BluetoothControl control(staging);
  std::array<std::byte, alfa::kBluetoothFirmwareBeginWireSize> begin{};
  write32(begin, 0, alfa::kBluetoothControlVersion);
  write32(begin, 4, 1);
  write64(begin, 8, 3);
  assert(control.handle(alfa::kBluetoothFirmwareBeginSelector, begin, {}) ==
         std::errc::invalid_argument);

  std::array<std::byte, 1> output{};
  assert(control.handle(alfa::kBluetoothFirmwareStatusSelector, {}, output) ==
         std::errc::message_size);
}

} // namespace

int main() {
  handlesCompleteWireSequence();
  rejectsReservedBitsAndInvalidOutputShapes();
}
