#include "Mt7921BluetoothFirmwareStagingService.hpp"

#include <array>
#include <cassert>
#include <system_error>

namespace {

class StubInitialization final : public alfa::Mt7921BluetoothInitialization {
public:
  alfa::Mt7921BluetoothInitializationResult
  initialize(std::span<const std::byte> firmware) override {
    ++calls;
    received.assign(firmware.begin(), firmware.end());
    return result;
  }

  std::size_t calls{0};
  std::vector<std::byte> received;
  alfa::Mt7921BluetoothInitializationResult result{
      alfa::Mt7921BluetoothInitializationError::none,
      alfa::Mt7921BluetoothIdentity{0x7961, 0x8a01, 0x20}};
};

void stagesInStrictOrderAndInitializes() {
  StubInitialization initializer;
  alfa::Mt7921BluetoothFirmwareStagingService service(initializer);
  assert(!service.begin(5));

  constexpr std::array first{std::byte{1}, std::byte{2}};
  constexpr std::array second{std::byte{3}, std::byte{4}, std::byte{5}};
  assert(!service.append(0, first));
  assert(service.status().state ==
         alfa::Mt7921BluetoothFirmwareStagingState::receiving);
  assert(!service.append(2, second));
  assert(service.status().state ==
         alfa::Mt7921BluetoothFirmwareStagingState::ready);
  assert(!service.initialize());

  const auto status = service.status();
  assert(status.state ==
         alfa::Mt7921BluetoothFirmwareStagingState::initialized);
  assert(status.expectedBytes == 5);
  assert(status.receivedBytes == 5);
  assert(status.identity.deviceIdentifier == 0x7961);
  assert(initializer.calls == 1);
  assert(initializer.received.size() == 5);
  assert(service.begin(5) == std::errc::operation_in_progress);
}

void rejectsGapsAndIncompleteInitialization() {
  StubInitialization initializer;
  alfa::Mt7921BluetoothFirmwareStagingService service(initializer);
  assert(!service.begin(4));

  constexpr std::array bytes{std::byte{1}, std::byte{2}};
  assert(service.append(1, bytes) == std::errc::invalid_argument);
  assert(!service.append(0, bytes));
  assert(service.initialize() == std::errc::operation_not_permitted);
  assert(initializer.calls == 0);
}

void exposesInitializationFailureAndAllowsRestart() {
  StubInitialization initializer;
  initializer.result.error =
      alfa::Mt7921BluetoothInitializationError::firmwareLoadFailed;
  alfa::Mt7921BluetoothFirmwareStagingService service(initializer);
  constexpr std::array bytes{std::byte{1}};
  assert(!service.begin(bytes.size()));
  assert(!service.append(0, bytes));
  assert(service.initialize() == std::errc::io_error);
  assert(service.status().state ==
         alfa::Mt7921BluetoothFirmwareStagingState::failed);
  assert(service.status().initializationError ==
         alfa::Mt7921BluetoothInitializationError::firmwareLoadFailed);

  initializer.result.error = alfa::Mt7921BluetoothInitializationError::none;
  assert(!service.begin(bytes.size()));
  assert(!service.append(0, bytes));
  assert(!service.initialize());
  assert(initializer.calls == 2);
}

} // namespace

int main() {
  stagesInStrictOrderAndInitializes();
  rejectsGapsAndIncompleteInitialization();
  exposesInitializationFailureAndAllowsRestart();
}
