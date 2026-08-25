#pragma once

#include "Mt7921TxStatusSource.hpp"
#include "StationManagementTransmission.hpp"

#include <cstdint>

namespace alfa {

enum class StationTxStatusDisposition : std::uint8_t {
  untracked,
  pending,
  succeeded,
  failed,
};

struct StationTxStatusResult {
  StationTxStatusDisposition disposition{StationTxStatusDisposition::untracked};
  Mt7921TxStatusSnapshot snapshot{};
};

class Mt7921StationTxStatusGate final {
public:
  static StationTxStatusResult
  evaluate(const StationManagementTransmitReceipt &receipt,
           Mt7921TxStatusSource &source) noexcept;
};

} // namespace alfa
