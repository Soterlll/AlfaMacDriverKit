#include "SyntheticEthernetCore.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <vector>

int main() {
  using alfa::networking_probe::InterfaceLifecycle;
  using alfa::networking_probe::InterfaceLifecycleState;
  using alfa::networking_probe::LifecycleResult;
  using alfa::networking_probe::SyntheticCopyResult;
  using alfa::networking_probe::SyntheticEthernetLoopback;
  using alfa::networking_probe::SyntheticFrameResult;

  InterfaceLifecycle lifecycle;
  SyntheticEthernetLoopback loopback(lifecycle);
  const std::array<std::byte, 64> frame{};

  assert(lifecycle.state() == InterfaceLifecycleState::stopped);
  assert(!lifecycle.acceptsPackets());
  assert(loopback.submit(frame) == SyntheticFrameResult::interfaceUnavailable);

  assert(lifecycle.beginStart() == LifecycleResult::success);
  assert(lifecycle.beginStart() == LifecycleResult::invalidTransition);
  assert(lifecycle.completeRegistration() == LifecycleResult::success);
  assert(lifecycle.state() == InterfaceLifecycleState::registeredInactive);
  assert(loopback.submit(frame) == SyntheticFrameResult::interfaceUnavailable);

  assert(lifecycle.setEnabled(true) == LifecycleResult::success);
  assert(lifecycle.acceptsPackets());

  std::array<std::byte, 64> copiedFrame{};
  const auto copyResult =
      alfa::networking_probe::copyEthernetFrame(frame, copiedFrame);
  assert(copyResult.result == SyntheticCopyResult::copied);
  assert(copyResult.length == frame.size());
  assert(copiedFrame == frame);

  std::array<std::byte, 32> smallDestination{};
  const auto smallDestinationResult =
      alfa::networking_probe::copyEthernetFrame(frame, smallDestination);
  assert(smallDestinationResult.result ==
         SyntheticCopyResult::destinationTooSmall);
  assert(smallDestinationResult.length == 0);

  const std::array<std::byte, 13> shortFrame{};
  const auto malformedCopy =
      alfa::networking_probe::copyEthernetFrame(shortFrame, copiedFrame);
  assert(malformedCopy.result == SyntheticCopyResult::malformedFrame);
  assert(malformedCopy.length == 0);

  assert(loopback.submit(frame) == SyntheticFrameResult::accepted);
  const auto received = loopback.receive();
  assert(received);
  assert(*received == std::vector<std::byte>(frame.begin(), frame.end()));

  assert(loopback.submit(shortFrame) == SyntheticFrameResult::malformedFrame);
  const std::vector<std::byte> oversizedFrame(
      alfa::networking_probe::kMaximumEthernetFrameSize + 1);
  assert(loopback.submit(oversizedFrame) ==
         SyntheticFrameResult::malformedFrame);

  for (std::size_t index = 0;
       index < alfa::networking_probe::kSyntheticQueueCapacity; ++index) {
    assert(loopback.submit(frame) == SyntheticFrameResult::accepted);
  }
  assert(loopback.submit(frame) == SyntheticFrameResult::queueFull);
  assert(loopback.queuedFrameCount() ==
         alfa::networking_probe::kSyntheticQueueCapacity);

  assert(lifecycle.beginStop() == LifecycleResult::success);
  assert(!lifecycle.acceptsPackets());
  loopback.reset();
  assert(loopback.queuedFrameCount() == 0);
  assert(lifecycle.completeStop() == LifecycleResult::success);
  assert(lifecycle.state() == InterfaceLifecycleState::stopped);

  assert(loopback.counters().accepted ==
         alfa::networking_probe::kSyntheticQueueCapacity + 1);
  assert(loopback.counters().delivered == 1);
  assert(loopback.counters().interfaceUnavailable == 2);
  assert(loopback.counters().malformed == 2);
  assert(loopback.counters().queueFull == 1);

  assert(lifecycle.beginStart() == LifecycleResult::success);
  lifecycle.fail();
  assert(lifecycle.state() == InterfaceLifecycleState::failed);
  assert(lifecycle.beginStop() == LifecycleResult::success);
  assert(lifecycle.completeStop() == LifecycleResult::success);

  assert(lifecycle.beginStart() == LifecycleResult::success);
  assert(lifecycle.completeRegistration() == LifecycleResult::success);
  assert(lifecycle.suspend() == LifecycleResult::success);
  assert(lifecycle.state() == InterfaceLifecycleState::suspended);
  assert(!lifecycle.acceptsPackets());
  assert(lifecycle.resume() == LifecycleResult::success);
  assert(lifecycle.state() == InterfaceLifecycleState::registeredInactive);

  assert(lifecycle.setEnabled(true) == LifecycleResult::success);
  assert(lifecycle.suspend() == LifecycleResult::success);
  assert(lifecycle.resume() == LifecycleResult::success);
  assert(lifecycle.state() == InterfaceLifecycleState::enabled);
  assert(lifecycle.acceptsPackets());
  assert(lifecycle.beginStop() == LifecycleResult::success);
  assert(lifecycle.completeStop() == LifecycleResult::success);
}
