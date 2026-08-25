#include "Mt7921DiagnosticService.hpp"

namespace alfa {

Mt7921DiagnosticService::Mt7921DiagnosticService(
    RegisterTransport &transport) noexcept
    : diagnostics_(transport) {}

std::error_code
Mt7921DiagnosticService::collect(Mt7921DiagnosticSnapshot &snapshot) {
  Mt7921DiagnosticSnapshot candidate;
  if (const auto error = diagnostics_.readReport(candidate.report)) {
    return error;
  }

  candidate.assessment = Mt7921HardwareReportAssessor::assess(candidate.report);
  snapshot = candidate;
  return {};
}

} // namespace alfa
