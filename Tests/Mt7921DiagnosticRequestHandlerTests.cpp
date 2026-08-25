#include "Mt7921DiagnosticRequestHandler.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstring>
#include <system_error>

namespace {

class FakeSnapshotProvider final : public alfa::DiagnosticSnapshotProvider {
public:
  std::error_code collect(alfa::Mt7921DiagnosticSnapshot &snapshot) override {
    ++calls;
    if (error) {
      return error;
    }
    snapshot = value;
    return {};
  }

  alfa::Mt7921DiagnosticSnapshot value;
  std::error_code error;
  std::size_t calls = 0;
};

using Output = std::array<std::byte, alfa::kDiagnosticWireSize>;

Output filledOutput() {
  Output output;
  output.fill(std::byte{0xa5});
  return output;
}

bool remainsFilled(const Output &output) {
  for (const auto value : output) {
    if (value != std::byte{0xa5}) {
      return false;
    }
  }
  return true;
}

alfa::Mt7921DiagnosticWireSnapshot decode(const Output &output) {
  alfa::Mt7921DiagnosticWireSnapshot wire;
  std::memcpy(&wire, output.data(), sizeof(wire));
  return wire;
}

void testValidRequestPublishesSnapshot() {
  FakeSnapshotProvider provider;
  provider.value.report.chipIdentifier = 0x7921;
  provider.value.assessment.readiness = alfa::HardwareReadiness::quiescent;
  provider.value.assessment.safeForDmaConfiguration = true;
  alfa::Mt7921DiagnosticRequestHandler handler(provider);
  Output output{};

  assert(!handler.handle({}, output));
  const auto wire = decode(output);
  assert(wire.version == alfa::kDiagnosticWireVersion);
  assert(wire.size == alfa::kDiagnosticWireSize);
  assert(wire.chipIdentifier == 0x7921);
  assert(wire.readiness == alfa::DiagnosticWireReadiness::quiescent);
  assert(provider.calls == 1);
}

void testRejectsUnknownSelectorBeforeCollection() {
  FakeSnapshotProvider provider;
  alfa::Mt7921DiagnosticRequestHandler handler(provider);
  Output output = filledOutput();
  alfa::DiagnosticRequestShape request;
  request.selector = 1;

  assert(handler.handle(request, output) ==
         std::make_error_code(std::errc::function_not_supported));
  assert(provider.calls == 0);
  assert(remainsFilled(output));
}

void testRejectsEveryInputAndScalarOutput() {
  const alfa::DiagnosticRequestShape invalidRequests[]{
      {.scalarInputCount = 1},
      {.structureInputSize = 1},
      {.scalarOutputCount = 1},
  };

  for (const auto &request : invalidRequests) {
    FakeSnapshotProvider provider;
    alfa::Mt7921DiagnosticRequestHandler handler(provider);
    Output output = filledOutput();
    assert(handler.handle(request, output) ==
           std::make_error_code(std::errc::invalid_argument));
    assert(provider.calls == 0);
    assert(remainsFilled(output));
  }
}

void testRequiresExactOutputSize() {
  FakeSnapshotProvider provider;
  alfa::Mt7921DiagnosticRequestHandler handler(provider);
  std::array<std::byte, alfa::kDiagnosticWireSize - 1> shortOutput{};
  std::array<std::byte, alfa::kDiagnosticWireSize + 1> longOutput{};

  assert(handler.handle({}, shortOutput) ==
         std::make_error_code(std::errc::message_size));
  assert(handler.handle({}, longOutput) ==
         std::make_error_code(std::errc::message_size));
  assert(provider.calls == 0);
}

void testProviderFailureLeavesOutputUntouched() {
  FakeSnapshotProvider provider;
  provider.error = std::make_error_code(std::errc::timed_out);
  alfa::Mt7921DiagnosticRequestHandler handler(provider);
  Output output = filledOutput();

  assert(handler.handle({}, output) == provider.error);
  assert(provider.calls == 1);
  assert(remainsFilled(output));
}

} // namespace

int main() {
  testValidRequestPublishesSnapshot();
  testRejectsUnknownSelectorBeforeCollection();
  testRejectsEveryInputAndScalarOutput();
  testRequiresExactOutputSize();
  testProviderFailureLeavesOutputUntouched();
  return 0;
}
