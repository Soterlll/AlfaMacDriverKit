#include "SyntheticEthernetCore.hpp"

#include <algorithm>

namespace alfa::networking_probe {

LifecycleResult InterfaceLifecycle::beginStart() noexcept {
  if (state_ != InterfaceLifecycleState::stopped) {
    return LifecycleResult::invalidTransition;
  }
  state_ = InterfaceLifecycleState::starting;
  return LifecycleResult::success;
}

LifecycleResult InterfaceLifecycle::completeRegistration() noexcept {
  if (state_ != InterfaceLifecycleState::starting) {
    return LifecycleResult::invalidTransition;
  }
  state_ = InterfaceLifecycleState::registeredInactive;
  return LifecycleResult::success;
}

LifecycleResult InterfaceLifecycle::setEnabled(bool enabled) noexcept {
  if (enabled) {
    if (state_ != InterfaceLifecycleState::registeredInactive) {
      return LifecycleResult::invalidTransition;
    }
    state_ = InterfaceLifecycleState::enabled;
    return LifecycleResult::success;
  }

  if (state_ == InterfaceLifecycleState::enabled) {
    state_ = InterfaceLifecycleState::registeredInactive;
    return LifecycleResult::success;
  }
  if (state_ == InterfaceLifecycleState::registeredInactive) {
    return LifecycleResult::success;
  }
  return LifecycleResult::invalidTransition;
}

LifecycleResult InterfaceLifecycle::suspend() noexcept {
  if (state_ != InterfaceLifecycleState::registeredInactive &&
      state_ != InterfaceLifecycleState::enabled) {
    return LifecycleResult::invalidTransition;
  }
  resumeEnabled_ = state_ == InterfaceLifecycleState::enabled;
  state_ = InterfaceLifecycleState::suspended;
  return LifecycleResult::success;
}

LifecycleResult InterfaceLifecycle::resume() noexcept {
  if (state_ != InterfaceLifecycleState::suspended) {
    return LifecycleResult::invalidTransition;
  }
  state_ = resumeEnabled_ ? InterfaceLifecycleState::enabled
                          : InterfaceLifecycleState::registeredInactive;
  resumeEnabled_ = false;
  return LifecycleResult::success;
}

LifecycleResult InterfaceLifecycle::beginStop() noexcept {
  if (state_ == InterfaceLifecycleState::stopped ||
      state_ == InterfaceLifecycleState::stopping) {
    return LifecycleResult::invalidTransition;
  }
  state_ = InterfaceLifecycleState::stopping;
  return LifecycleResult::success;
}

LifecycleResult InterfaceLifecycle::completeStop() noexcept {
  if (state_ != InterfaceLifecycleState::stopping) {
    return LifecycleResult::invalidTransition;
  }
  state_ = InterfaceLifecycleState::stopped;
  resumeEnabled_ = false;
  return LifecycleResult::success;
}

void InterfaceLifecycle::fail() noexcept {
  if (state_ != InterfaceLifecycleState::stopped) {
    state_ = InterfaceLifecycleState::failed;
  }
  resumeEnabled_ = false;
}

InterfaceLifecycleState InterfaceLifecycle::state() const noexcept {
  return state_;
}

bool InterfaceLifecycle::acceptsPackets() const noexcept {
  return state_ == InterfaceLifecycleState::enabled;
}

SyntheticFrameCopy
copyEthernetFrame(std::span<const std::byte> source,
                  std::span<std::byte> destination) noexcept {
  if (source.size() < kMinimumEthernetFrameSize ||
      source.size() > kMaximumEthernetFrameSize) {
    return {SyntheticCopyResult::malformedFrame, 0};
  }
  if (destination.size() < source.size()) {
    return {SyntheticCopyResult::destinationTooSmall, 0};
  }
  std::copy(source.begin(), source.end(), destination.begin());
  return {SyntheticCopyResult::copied, source.size()};
}

SyntheticEthernetLoopback::SyntheticEthernetLoopback(
    InterfaceLifecycle &lifecycle) noexcept
    : lifecycle_(lifecycle) {}

SyntheticFrameResult
SyntheticEthernetLoopback::submit(std::span<const std::byte> frame) {
  if (!lifecycle_.acceptsPackets()) {
    ++counters_.interfaceUnavailable;
    return SyntheticFrameResult::interfaceUnavailable;
  }
  if (frame.size() < kMinimumEthernetFrameSize ||
      frame.size() > kMaximumEthernetFrameSize) {
    ++counters_.malformed;
    return SyntheticFrameResult::malformedFrame;
  }
  if (frames_.size() >= kSyntheticQueueCapacity) {
    ++counters_.queueFull;
    return SyntheticFrameResult::queueFull;
  }

  frames_.emplace_back(frame.begin(), frame.end());
  ++counters_.accepted;
  return SyntheticFrameResult::accepted;
}

std::optional<std::vector<std::byte>> SyntheticEthernetLoopback::receive() {
  if (!lifecycle_.acceptsPackets() || frames_.empty()) {
    return std::nullopt;
  }

  auto frame = std::move(frames_.front());
  frames_.pop_front();
  ++counters_.delivered;
  return frame;
}

void SyntheticEthernetLoopback::reset() noexcept { frames_.clear(); }

std::size_t SyntheticEthernetLoopback::queuedFrameCount() const noexcept {
  return frames_.size();
}

const SyntheticEthernetCounters &
SyntheticEthernetLoopback::counters() const noexcept {
  return counters_;
}

} // namespace alfa::networking_probe
