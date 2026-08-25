#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <vector>

namespace alfa::networking_probe {

inline constexpr std::size_t kMinimumEthernetFrameSize = 14;
inline constexpr std::size_t kMaximumEthernetFrameSize = 1518;
inline constexpr std::size_t kSyntheticQueueCapacity = 128;

enum class InterfaceLifecycleState : std::uint8_t {
  stopped,
  starting,
  registeredInactive,
  enabled,
  suspended,
  stopping,
  failed,
};

enum class LifecycleResult : std::uint8_t {
  success,
  invalidTransition,
};

class InterfaceLifecycle final {
public:
  LifecycleResult beginStart() noexcept;
  LifecycleResult completeRegistration() noexcept;
  LifecycleResult setEnabled(bool enabled) noexcept;
  LifecycleResult suspend() noexcept;
  LifecycleResult resume() noexcept;
  LifecycleResult beginStop() noexcept;
  LifecycleResult completeStop() noexcept;
  void fail() noexcept;

  InterfaceLifecycleState state() const noexcept;
  bool acceptsPackets() const noexcept;

private:
  InterfaceLifecycleState state_{InterfaceLifecycleState::stopped};
  bool resumeEnabled_{};
};

enum class SyntheticFrameResult : std::uint8_t {
  accepted,
  interfaceUnavailable,
  malformedFrame,
  queueFull,
};

enum class SyntheticCopyResult : std::uint8_t {
  copied,
  malformedFrame,
  destinationTooSmall,
};

struct SyntheticFrameCopy {
  SyntheticCopyResult result;
  std::size_t length;
};

SyntheticFrameCopy copyEthernetFrame(std::span<const std::byte> source,
                                     std::span<std::byte> destination) noexcept;

struct SyntheticEthernetCounters {
  std::uint64_t accepted{};
  std::uint64_t delivered{};
  std::uint64_t interfaceUnavailable{};
  std::uint64_t malformed{};
  std::uint64_t queueFull{};
};

class SyntheticEthernetLoopback final {
public:
  explicit SyntheticEthernetLoopback(InterfaceLifecycle &lifecycle) noexcept;

  SyntheticFrameResult submit(std::span<const std::byte> frame);
  std::optional<std::vector<std::byte>> receive();
  void reset() noexcept;

  std::size_t queuedFrameCount() const noexcept;
  const SyntheticEthernetCounters &counters() const noexcept;

private:
  InterfaceLifecycle &lifecycle_;
  std::deque<std::vector<std::byte>> frames_;
  SyntheticEthernetCounters counters_{};
};

} // namespace alfa::networking_probe
