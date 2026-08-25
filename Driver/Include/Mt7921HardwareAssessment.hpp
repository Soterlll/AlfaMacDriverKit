#pragma once

#include "Mt7921HardwareDiagnostics.hpp"

namespace alfa {

enum class HardwareReadiness {
  invalid,
  quiescent,
  active,
  partiallyConfigured,
  configured,
};

struct Mt7921HardwareAssessment {
  HardwareReadiness readiness = HardwareReadiness::invalid;
  bool chipIdentifierValid = false;
  bool hardwareRevisionValid = false;
  bool registerValuesValid = false;
  bool txDmaEnabled = false;
  bool rxDmaEnabled = false;
  bool txDmaBusy = false;
  bool rxDmaBusy = false;
  bool eventRouteEnabled = false;
  bool udmaTxEnabled = false;
  bool udmaRxEnabled = false;
  bool reinitializationRequested = false;
  bool safeForDmaConfiguration = false;
};

class Mt7921HardwareReportAssessor final {
public:
  static Mt7921HardwareAssessment
  assess(const Mt7921HardwareReport &report) noexcept;
};

} // namespace alfa
