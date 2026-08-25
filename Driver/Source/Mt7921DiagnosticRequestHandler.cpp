#include "Mt7921DiagnosticRequestHandler.hpp"

#include <cstring>

namespace alfa {

Mt7921DiagnosticRequestHandler::Mt7921DiagnosticRequestHandler(
    DiagnosticSnapshotProvider &provider) noexcept
    : provider_(provider) {}

std::error_code
Mt7921DiagnosticRequestHandler::handle(const DiagnosticRequestShape &request,
                                       std::span<std::byte> structureOutput) {
  if (request.selector != kCollectDiagnosticSnapshotSelector) {
    return std::make_error_code(std::errc::function_not_supported);
  }
  if (request.scalarInputCount != 0 || request.structureInputSize != 0 ||
      request.scalarOutputCount != 0) {
    return std::make_error_code(std::errc::invalid_argument);
  }
  if (structureOutput.size() != kDiagnosticWireSize) {
    return std::make_error_code(std::errc::message_size);
  }

  Mt7921DiagnosticSnapshot snapshot;
  if (const auto error = provider_.collect(snapshot)) {
    return error;
  }

  const auto wire = Mt7921DiagnosticWireEncoder::encode(snapshot);
  std::memcpy(structureOutput.data(), &wire, sizeof(wire));
  return {};
}

} // namespace alfa
