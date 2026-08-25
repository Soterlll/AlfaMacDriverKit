#pragma once

#include "Mt7921BluetoothFirmwareDownloadPlan.hpp"
#include "Mt7921BluetoothWmt.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace alfa {

enum class Mt7921BluetoothFirmwareStepKind : std::uint8_t {
  sectionMetadata,
  sectionData,
};

struct Mt7921BluetoothFirmwareStep {
  Mt7921BluetoothFirmwareStepKind kind;
  std::size_t sectionIndex;
  std::size_t sourceOffset;
  std::size_t sourceLength;
  std::uint8_t flag;
};

enum class Mt7921BluetoothFirmwareSessionState : std::uint8_t {
  active,
  complete,
  failed,
};

enum class Mt7921BluetoothFirmwareSessionError : std::uint8_t {
  none,
  unexpectedEvent,
  progressRetryLimit,
};

class Mt7921BluetoothFirmwareSession {
public:
  static constexpr std::size_t maximumProgressResponses = 20;

  explicit Mt7921BluetoothFirmwareSession(
      Mt7921BluetoothFirmwareDownloadPlan plan) noexcept;

  Mt7921BluetoothFirmwareSessionState state() const noexcept;
  Mt7921BluetoothFirmwareSessionError error() const noexcept;
  std::optional<Mt7921BluetoothFirmwareStep> currentStep() const noexcept;
  bool accept(const Mt7921BluetoothWmtEvent &event) noexcept;

private:
  enum class Phase : std::uint8_t {
    sectionMetadata,
    sectionData,
  };

  void advanceSection() noexcept;
  void fail(Mt7921BluetoothFirmwareSessionError error) noexcept;

  Mt7921BluetoothFirmwareDownloadPlan plan_;
  Mt7921BluetoothFirmwareSessionState state_;
  Mt7921BluetoothFirmwareSessionError error_;
  Phase phase_;
  std::size_t sectionPlanIndex_;
  std::size_t chunkIndex_;
  std::size_t progressResponses_;
};

} // namespace alfa
