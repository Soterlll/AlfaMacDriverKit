#pragma once

#include "StationFirmwareCoordinator.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <system_error>

namespace alfa {

enum class StationTemporalKeyKind : std::uint8_t {
  pairwise,
  group,
};

enum class StationSecurityState : std::uint8_t {
  idle,
  pairwiseInstalled,
  keysInstalled,
  portSecured,
  recoveryRequired,
};

struct StationSecurityStatus {
  StationSecurityState state{StationSecurityState::idle};
  bool pairwiseInstalled{};
  bool groupInstalled{};
  bool portSecured{};
  bool shuttingDown{};
  std::uint8_t groupKeyIndex{};
  std::uint16_t associationIdentifier{};
  std::uint64_t transactionSequence{};
};

class StationKeyBackend {
public:
  virtual ~StationKeyBackend() = default;

  virtual std::error_code installKey(const StationFirmwareTarget &target,
                                     std::uint16_t associationIdentifier,
                                     StationTemporalKeyKind kind,
                                     std::uint8_t keyIndex,
                                     std::span<const std::byte> key) = 0;
  virtual std::error_code replaceGroupKey(const StationFirmwareTarget &target,
                                          std::uint16_t associationIdentifier,
                                          std::uint8_t keyIndex,
                                          std::span<const std::byte> key) = 0;
  virtual std::error_code setPortSecured(const StationFirmwareTarget &target,
                                         std::uint16_t associationIdentifier,
                                         bool secured) = 0;
  virtual std::error_code removeKeys(const StationFirmwareTarget &target,
                                     std::uint16_t associationIdentifier) = 0;
};

class StationSecurityCoordinator final {
public:
  explicit StationSecurityCoordinator(StationKeyBackend &backend) noexcept;

  std::error_code begin(StationFirmwareTarget target,
                        std::uint16_t associationIdentifier);
  std::error_code installPairwiseKey(std::span<const std::byte> key);
  std::error_code installGroupKey(std::uint8_t keyIndex,
                                  std::span<const std::byte> key);
  std::error_code replaceGroupKey(std::uint8_t keyIndex,
                                  std::span<const std::byte> key);
  std::error_code securePort();
  std::error_code cleanup() noexcept;
  std::error_code beginShutdown() noexcept;

  StationSecurityStatus status() const noexcept;

private:
  static bool validKey(std::span<const std::byte> key) noexcept;
  void refreshState() noexcept;

  StationKeyBackend &backend_;
  StationFirmwareTarget target_{};
  bool hasTarget_{};
  bool pairwiseInstalled_{};
  bool groupInstalled_{};
  bool portSecured_{};
  bool cleanupFailed_{};
  bool shuttingDown_{};
  std::uint8_t groupKeyIndex_{};
  std::uint16_t associationIdentifier_{};
  std::uint64_t transactionSequence_{};
  StationSecurityState state_{StationSecurityState::idle};
};

void secureZero(std::span<std::byte> bytes) noexcept;

} // namespace alfa
