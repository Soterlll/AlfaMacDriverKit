#include "Mt7921FirmwareStagingService.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <span>
#include <system_error>
#include <vector>

namespace {

class FakeInitializer final : public alfa::DeviceFirmwareInitialization {
public:
  std::error_code error{};
  std::error_code adoptError{};
  std::size_t calls{0};
  std::size_t adoptCalls{0};
  std::vector<std::byte> patch;
  std::vector<std::byte> ram;

  std::error_code initialize(std::span<const std::byte> romPatch,
                             std::span<const std::byte> wmRam) override {
    ++calls;
    patch.assign(romPatch.begin(), romPatch.end());
    ram.assign(wmRam.begin(), wmRam.end());
    return error;
  }

  std::error_code adoptRunningFirmware() override {
    ++adoptCalls;
    return adoptError;
  }
};

void stage(alfa::Mt7921FirmwareStagingService &service,
           alfa::FirmwareKind kind, std::span<const std::byte> bytes,
           std::size_t chunkSize) {
  assert(!service.begin(kind, bytes.size()));
  std::size_t offset = 0;
  while (offset < bytes.size()) {
    const std::size_t length = std::min(chunkSize, bytes.size() - offset);
    assert(!service.append(kind, offset, bytes.subspan(offset, length)));
    offset += length;
  }
}

} // namespace

int main() {
  std::vector<std::byte> patch(9000);
  std::vector<std::byte> ram(7000);
  for (std::size_t index = 0; index < patch.size(); ++index) {
    patch[index] = static_cast<std::byte>(index);
  }
  for (std::size_t index = 0; index < ram.size(); ++index) {
    ram[index] = static_cast<std::byte>(index * 3);
  }

  FakeInitializer adoptingInitializer;
  alfa::Mt7921FirmwareStagingService adoptingService{adoptingInitializer};
  assert(!adoptingService.adopt());
  assert(adoptingInitializer.adoptCalls == 1);
  assert(adoptingService.status().state ==
         alfa::FirmwareStagingState::initialized);
  assert(adoptingService.adopt() ==
         std::make_error_code(std::errc::operation_in_progress));

  FakeInitializer rejectedAdoptionInitializer;
  rejectedAdoptionInitializer.adoptError =
      std::make_error_code(std::errc::operation_not_permitted);
  alfa::Mt7921FirmwareStagingService rejectedAdoptionService{
      rejectedAdoptionInitializer};
  assert(rejectedAdoptionService.adopt() ==
         rejectedAdoptionInitializer.adoptError);
  assert(rejectedAdoptionService.status().state ==
         alfa::FirmwareStagingState::empty);
  assert(!rejectedAdoptionService.begin(alfa::FirmwareKind::romPatch,
                                        patch.size()));

  FakeInitializer initializer;
  alfa::Mt7921FirmwareStagingService service{initializer};
  assert(service.status().state == alfa::FirmwareStagingState::empty);
  assert(service.begin(alfa::FirmwareKind::wmRam, ram.size()) ==
         std::make_error_code(std::errc::operation_not_permitted));
  assert(service.begin(alfa::FirmwareKind::romPatch, 0) ==
         std::make_error_code(std::errc::invalid_argument));

  assert(!service.begin(alfa::FirmwareKind::romPatch, patch.size()));
  assert(service.status().state ==
         alfa::FirmwareStagingState::receivingPatch);
  assert(service.status().expectedPatchBytes == patch.size());
  assert(service.append(alfa::FirmwareKind::romPatch, 1,
                        std::span<const std::byte>{patch.data(), 10}) ==
         std::make_error_code(std::errc::invalid_argument));
  assert(service.append(alfa::FirmwareKind::romPatch, 0, {}) ==
         std::make_error_code(std::errc::message_size));
  assert(service.append(
             alfa::FirmwareKind::romPatch, 0,
             std::span<const std::byte>{
                 patch.data(),
                 alfa::Mt7921FirmwareStagingService::kMaximumChunkSize + 1}) ==
         std::make_error_code(std::errc::message_size));

  std::size_t patchOffset = 0;
  while (patchOffset < patch.size()) {
    const std::size_t length =
        std::min<std::size_t>(4096, patch.size() - patchOffset);
    assert(!service.append(
        alfa::FirmwareKind::romPatch, patchOffset,
        std::span<const std::byte>{patch.data() + patchOffset, length}));
    patchOffset += length;
  }
  assert(service.status().state == alfa::FirmwareStagingState::patchReady);
  assert(service.status().receivedPatchBytes == patch.size());

  stage(service, alfa::FirmwareKind::wmRam, ram, 2048);
  assert(service.status().state ==
         alfa::FirmwareStagingState::readyToInitialize);
  assert(service.status().receivedRamBytes == ram.size());
  assert(!service.commit());
  assert(service.status().state == alfa::FirmwareStagingState::initialized);
  assert(initializer.calls == 1);
  assert(initializer.patch == patch);
  assert(initializer.ram == ram);
  assert(service.commit() ==
         std::make_error_code(std::errc::operation_not_permitted));

  FakeInitializer failingInitializer;
  failingInitializer.error = std::make_error_code(std::errc::io_error);
  alfa::Mt7921FirmwareStagingService failingService{failingInitializer};
  stage(failingService, alfa::FirmwareKind::romPatch, patch, 4096);
  stage(failingService, alfa::FirmwareKind::wmRam, ram, 4096);
  assert(failingService.commit() == failingInitializer.error);
  assert(failingService.status().state == alfa::FirmwareStagingState::failed);

  FakeInitializer canceledInitializer;
  alfa::Mt7921FirmwareStagingService canceledService{canceledInitializer};
  assert(!canceledService.begin(alfa::FirmwareKind::romPatch, patch.size()));
  canceledService.cancel();
  assert(canceledService.status().state ==
         alfa::FirmwareStagingState::canceled);
  assert(canceledService.append(
             alfa::FirmwareKind::romPatch, 0,
             std::span<const std::byte>{patch.data(), 16}) ==
         std::make_error_code(std::errc::operation_canceled));
  assert(canceledService.commit() ==
         std::make_error_code(std::errc::operation_canceled));

  return 0;
}
