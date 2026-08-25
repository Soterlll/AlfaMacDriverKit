#pragma once

#include "RadioTypes.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>
#include <system_error>

namespace alfa {

inline constexpr std::uint64_t kStationCapabilitiesSelector = 28;
inline constexpr std::uint32_t kStationControlVersion = 1;
inline constexpr std::size_t kStationCapabilitiesWireSize = 40;
inline constexpr MacAddress kStationInterfaceAddress{{
    0x02,
    0x41,
    0x4c,
    0x46,
    0x41,
    0x35,
}};

enum class StationConnectionState : std::uint32_t {
  idle = 0,
  scanning = 1,
  selectingNetwork = 2,
  authenticating = 3,
  associating = 4,
  performingWPA2Handshake = 5,
  connected = 6,
  disconnecting = 7,
  failed = 8,
  recoveryRequired = 9,
};

enum class StationCapability : std::uint64_t {
  passiveScan = 1ULL << 0U,
  activeScan = 1ULL << 1U,
  monitorMode = 1ULL << 2U,
  rawInjection = 1ULL << 3U,
  stationManagement = 1ULL << 8U,
  wpa2Personal = 1ULL << 9U,
  ccmp = 1ULL << 10U,
  ethernetDataPlane = 1ULL << 11U,
  nativeNetworkInterface = 1ULL << 12U,
};

constexpr std::uint64_t capabilityMask(StationCapability capability) noexcept {
  return static_cast<std::uint64_t>(capability);
}

inline constexpr std::uint64_t kImplementedStationCapabilities =
    capabilityMask(StationCapability::passiveScan) |
    capabilityMask(StationCapability::monitorMode) |
    capabilityMask(StationCapability::rawInjection) |
    capabilityMask(StationCapability::stationManagement) |
    capabilityMask(StationCapability::wpa2Personal) |
    capabilityMask(StationCapability::ccmp) |
    capabilityMask(StationCapability::ethernetDataPlane) |
    capabilityMask(StationCapability::nativeNetworkInterface);

inline constexpr std::uint64_t kPlannedStationCapabilities =
    capabilityMask(StationCapability::activeScan);

class Mt7921StationControlWire {
public:
  static std::array<std::byte, kStationCapabilitiesWireSize>
  encodeCapabilities(StationConnectionState state) noexcept;
};

class Mt7921StationControl final {
public:
  std::error_code handle(std::uint64_t selector,
                         std::span<const std::byte> input,
                         std::span<std::byte> output) noexcept;

  void beginShutdown() noexcept;
  void setState(StationConnectionState state) noexcept;
  StationConnectionState state() const noexcept;

private:
  std::atomic<StationConnectionState> state_{StationConnectionState::idle};
  std::atomic<bool> shuttingDown_{false};
};

} // namespace alfa
