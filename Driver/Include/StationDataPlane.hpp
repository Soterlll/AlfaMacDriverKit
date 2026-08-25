#pragma once

#include "RadioTypes.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace alfa {

enum class StationDataPlaneError : std::uint8_t {
  none,
  frameTooShort,
  frameTooLarge,
  invalidEtherType,
  invalidSource,
  invalidDestination,
  unsupportedFrame,
  wrongDistributionDirection,
  wrongBssid,
  protectedFrameNotDecrypted,
  fragmentedFrame,
  aggregatedFrame,
  invalidLlcSnap,
};

struct StationDataPlaneResult {
  StationDataPlaneError error{StationDataPlaneError::none};
  std::vector<std::byte> frame;
  std::uint8_t trafficIdentifier{};
  bool multicast{};

  explicit operator bool() const noexcept {
    return error == StationDataPlaneError::none;
  }
};

struct StationDataPlaneBatchResult {
  StationDataPlaneError error{StationDataPlaneError::none};
  std::vector<std::vector<std::byte>> frames;
  std::uint8_t trafficIdentifier{};

  explicit operator bool() const noexcept {
    return error == StationDataPlaneError::none;
  }
};

struct StationDataPlaneTarget {
  MacAddress stationAddress;
  MacAddress bssid;
};

class StationDataPlane final {
public:
  static constexpr std::size_t kEthernetHeaderSize = 14;
  static constexpr std::size_t kMaximumEthernetFrameSize = 1'518;
  static constexpr std::size_t kLlcSnapSize = 8;

  static StationDataPlaneResult
  ethernetToWireless(std::span<const std::byte> ethernetFrame,
                     const StationDataPlaneTarget &target,
                     std::uint16_t sequenceNumber, bool protectedFrame,
                     bool qosEnabled);

  static StationDataPlaneResult
  wirelessToEthernet(std::span<const std::byte> wirelessFrame,
                     const StationDataPlaneTarget &target,
                     bool hardwareDecrypted);

  static StationDataPlaneBatchResult
  wirelessToEthernetFrames(std::span<const std::byte> wirelessFrame,
                           const StationDataPlaneTarget &target,
                           bool hardwareDecrypted,
                           bool mt7921AmsduPadding = false);
};

class StationSequenceCounter final {
public:
  std::uint16_t next() noexcept;
  void reset() noexcept;

private:
  std::uint16_t sequenceNumber_{};
};

} // namespace alfa
