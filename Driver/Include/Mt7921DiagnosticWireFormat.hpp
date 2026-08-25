#pragma once

#include "Mt7921DiagnosticService.hpp"

#include <array>
#include <cstdint>
#include <type_traits>

namespace alfa {

inline constexpr std::uint32_t kDiagnosticWireVersion = 1;
inline constexpr std::uint32_t kDiagnosticWireSize = 64;

enum class DiagnosticWireReadiness : std::uint32_t {
  invalid = 0,
  quiescent = 1,
  active = 2,
  partiallyConfigured = 3,
  configured = 4,
};

enum DiagnosticWireFlag : std::uint32_t {
  diagnosticChipIdentifierValid = 1U << 0,
  diagnosticHardwareRevisionValid = 1U << 1,
  diagnosticRegisterValuesValid = 1U << 2,
  diagnosticTxDmaEnabled = 1U << 3,
  diagnosticRxDmaEnabled = 1U << 4,
  diagnosticTxDmaBusy = 1U << 5,
  diagnosticRxDmaBusy = 1U << 6,
  diagnosticEventRouteEnabled = 1U << 7,
  diagnosticUdmaTxEnabled = 1U << 8,
  diagnosticUdmaRxEnabled = 1U << 9,
  diagnosticReinitializationRequested = 1U << 10,
  diagnosticSafeForDmaConfiguration = 1U << 11,
};

struct Mt7921DiagnosticWireSnapshot {
  std::uint32_t version = kDiagnosticWireVersion;
  std::uint32_t size = kDiagnosticWireSize;
  std::uint32_t chipIdentifier = 0;
  std::uint32_t hardwareRevision = 0;
  std::uint32_t dmaGlobalConfiguration = 0;
  std::uint32_t dmaHostConfiguration = 0;
  std::uint32_t udmaWirelessConfiguration = 0;
  std::uint32_t dmaDummyControl = 0;
  DiagnosticWireReadiness readiness = DiagnosticWireReadiness::invalid;
  std::uint32_t flags = 0;
  std::array<std::uint32_t, 6> reserved{};
};

static_assert(sizeof(Mt7921DiagnosticWireSnapshot) == kDiagnosticWireSize);
static_assert(std::is_standard_layout_v<Mt7921DiagnosticWireSnapshot>);
static_assert(std::is_trivially_copyable_v<Mt7921DiagnosticWireSnapshot>);

class Mt7921DiagnosticWireEncoder final {
public:
  static Mt7921DiagnosticWireSnapshot
  encode(const Mt7921DiagnosticSnapshot &snapshot) noexcept;
};

} // namespace alfa
