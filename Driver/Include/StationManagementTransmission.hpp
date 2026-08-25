#pragma once

#include <cstdint>

namespace alfa {

struct StationManagementTransmitReceipt {
  std::uint8_t packetIdentifier{};
  std::uint64_t baselineSequence{};
  bool acknowledgementRequired{};
  bool tracked{};
};

} // namespace alfa
