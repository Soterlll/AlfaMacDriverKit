#pragma once

#include "Mt7921DiagnosticService.hpp"
#include "Mt7921DiagnosticWireFormat.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <system_error>

namespace alfa {

inline constexpr std::uint64_t kCollectDiagnosticSnapshotSelector = 0;

struct DiagnosticRequestShape {
  std::uint64_t selector = kCollectDiagnosticSnapshotSelector;
  std::size_t scalarInputCount = 0;
  std::size_t structureInputSize = 0;
  std::size_t scalarOutputCount = 0;
};

class Mt7921DiagnosticRequestHandler final {
public:
  explicit Mt7921DiagnosticRequestHandler(
      DiagnosticSnapshotProvider &provider) noexcept;

  std::error_code handle(const DiagnosticRequestShape &request,
                         std::span<std::byte> structureOutput);

private:
  DiagnosticSnapshotProvider &provider_;
};

} // namespace alfa
