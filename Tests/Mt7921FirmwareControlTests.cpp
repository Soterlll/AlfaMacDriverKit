#include "Mt7921FirmwareControl.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <span>
#include <system_error>
#include <vector>

namespace {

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

std::uint64_t read64(std::span<const std::byte> input, std::size_t offset) {
  std::uint64_t value = 0;
  for (std::size_t index = 0; index < 8; ++index) {
    value |= std::to_integer<std::uint64_t>(input[offset + index])
             << (index * 8U);
  }
  return value;
}

std::array<std::byte, alfa::kFirmwareBeginWireSize>
beginRequest(alfa::FirmwareKind kind, std::size_t size) {
  std::array<std::byte, alfa::kFirmwareBeginWireSize> request{};
  write32(request, 0, alfa::kFirmwareControlVersion);
  write32(request, 4,
          kind == alfa::FirmwareKind::romPatch ? 0U : 1U);
  write64(request, 8, size);
  return request;
}

std::vector<std::byte> appendRequest(alfa::FirmwareKind kind,
                                     std::size_t offset,
                                     std::span<const std::byte> payload) {
  std::vector<std::byte> request(alfa::kFirmwareAppendHeaderWireSize +
                                 payload.size());
  write32(request, 0, alfa::kFirmwareControlVersion);
  write32(request, 4,
          kind == alfa::FirmwareKind::romPatch ? 0U : 1U);
  write64(request, 8, offset);
  std::copy(payload.begin(), payload.end(),
            request.begin() + alfa::kFirmwareAppendHeaderWireSize);
  return request;
}

class FakeInitializer final : public alfa::DeviceFirmwareInitialization {
public:
  std::size_t calls{0};
  std::size_t adoptCalls{0};

  std::error_code initialize(std::span<const std::byte>,
                             std::span<const std::byte>) override {
    ++calls;
    return {};
  }

  std::error_code adoptRunningFirmware() override {
    ++adoptCalls;
    return {};
  }
};

} // namespace

int main() {
  FakeInitializer adoptingInitializer;
  alfa::Mt7921FirmwareStagingService adoptingStaging{adoptingInitializer};
  alfa::Mt7921FirmwareControl adoptingControl{adoptingStaging};
  assert(!adoptingControl.handle(alfa::kFirmwareAdoptSelector, {}, {}));
  assert(adoptingInitializer.adoptCalls == 1);
  std::array<std::byte, alfa::kFirmwareStatusWireSize> adoptedStatus{};
  assert(!adoptingControl.handle(alfa::kFirmwareStatusSelector, {},
                                 adoptedStatus));
  assert(std::to_integer<std::uint8_t>(adoptedStatus[4]) ==
         static_cast<std::uint8_t>(alfa::FirmwareStagingState::initialized));
  std::array<std::byte, 1> invalidAdoptInput{std::byte{0}};
  assert(adoptingControl.handle(alfa::kFirmwareAdoptSelector,
                                invalidAdoptInput, {}) ==
         std::make_error_code(std::errc::invalid_argument));

  FakeInitializer initializer;
  alfa::Mt7921FirmwareStagingService staging{initializer};
  alfa::Mt7921FirmwareControl control{staging};

  std::array<std::byte, alfa::kFirmwareStatusWireSize> status{};
  assert(!control.handle(alfa::kFirmwareStatusSelector, {}, status));
  assert(read64(status, 8) == 0);

  const auto patchBegin =
      beginRequest(alfa::FirmwareKind::romPatch, 4);
  assert(!control.handle(alfa::kFirmwareBeginSelector, patchBegin, {}));

  const std::array patch{std::byte{1}, std::byte{2}, std::byte{3},
                         std::byte{4}};
  const auto patchAppend =
      appendRequest(alfa::FirmwareKind::romPatch, 0, patch);
  assert(!control.handle(alfa::kFirmwareAppendSelector, patchAppend, {}));

  const auto ramBegin = beginRequest(alfa::FirmwareKind::wmRam, 2);
  assert(!control.handle(alfa::kFirmwareBeginSelector, ramBegin, {}));
  const std::array ram{std::byte{5}, std::byte{6}};
  const auto ramAppend = appendRequest(alfa::FirmwareKind::wmRam, 0, ram);
  assert(!control.handle(alfa::kFirmwareAppendSelector, ramAppend, {}));

  assert(!control.handle(alfa::kFirmwareStatusSelector, {}, status));
  assert(read64(status, 8) == 4);
  assert(read64(status, 16) == 4);
  assert(read64(status, 24) == 2);
  assert(read64(status, 32) == 2);

  assert(!control.handle(alfa::kFirmwareCommitSelector, {}, {}));
  assert(initializer.calls == 1);

  auto invalidVersion = patchBegin;
  write32(invalidVersion, 0, 2);
  assert(control.handle(alfa::kFirmwareBeginSelector, invalidVersion, {}) ==
         std::make_error_code(std::errc::invalid_argument));
  assert(control.handle(99, {}, {}) ==
         std::make_error_code(std::errc::function_not_supported));

  const std::vector<std::byte> emptyAppend(
      alfa::kFirmwareAppendHeaderWireSize);
  assert(control.handle(alfa::kFirmwareAppendSelector, emptyAppend, {}) ==
         std::make_error_code(std::errc::invalid_argument));
  std::array<std::byte, 1> wrongOutput{};
  assert(control.handle(alfa::kFirmwareStatusSelector, {}, wrongOutput) ==
         std::make_error_code(std::errc::message_size));

  return 0;
}
