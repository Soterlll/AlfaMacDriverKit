#pragma once

#include "Mt7921HardwareAssessment.hpp"
#include "Mt7921HardwareDiagnostics.hpp"

#include <system_error>

namespace alfa {

struct Mt7921DiagnosticSnapshot {
  Mt7921HardwareReport report;
  Mt7921HardwareAssessment assessment;
};

class DiagnosticSnapshotProvider {
public:
  virtual ~DiagnosticSnapshotProvider() = default;
  virtual std::error_code collect(Mt7921DiagnosticSnapshot &snapshot) = 0;
};

class Mt7921DiagnosticService final : public DiagnosticSnapshotProvider {
public:
  explicit Mt7921DiagnosticService(RegisterTransport &transport) noexcept;

  std::error_code collect(Mt7921DiagnosticSnapshot &snapshot) override;

private:
  Mt7921HardwareDiagnostics diagnostics_;
};

} // namespace alfa
