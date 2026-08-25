#include "AlfaEthernetProbe.h"

#include "SyntheticEthernetCore.hpp"

#include <DriverKit/IOLib.h>
#include <NetworkingDriverKit/NetworkingDriverKit.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <new>
#include <span>

namespace {

constexpr std::uint32_t kPacketCount = 256;
constexpr std::uint32_t kBufferSize = 2048;
constexpr std::uint32_t kQueueCapacity = 128;
constexpr std::uint32_t kPacketBatchSize = 16;
constexpr std::uint32_t kMaximumTransferUnit = 1500;
constexpr std::uint8_t kEthernetHeaderLength = 14;
constexpr ether_addr_t kProbeMacAddress{{0x02, 0x41, 0x4c, 0x46, 0x41, 0x35}};

using Lifecycle = alfa::networking_probe::InterfaceLifecycle;
using LifecycleResult = alfa::networking_probe::LifecycleResult;

IOReturn setQueuesEnabled(AlfaEthernetProbe_IVars *ivars,
                          bool enabled) noexcept {
  if (ivars == nullptr) {
    return kIOReturnBadArgument;
  }
  std::array<IOUserNetworkPacketQueue *, 4> queues{
      ivars->txSubmissionQueue,
      ivars->txCompletionQueue,
      ivars->rxSubmissionQueue,
      ivars->rxCompletionQueue,
  };
  for (auto *queue : queues) {
    if (queue == nullptr) {
      return kIOReturnNotReady;
    }
  }

  for (auto *queue : queues) {
    const IOReturn result = queue->setEnable(enabled);
    if (result == kIOReturnSuccess) {
      continue;
    }
    for (auto *rollbackQueue : queues) {
      rollbackQueue->setEnable(false);
    }
    return result;
  }
  return kIOReturnSuccess;
}

void completeOrDeallocate(IOUserNetworkPacketQueue *completionQueue,
                          IOUserNetworkPacketBufferPool *packetPool,
                          IOUserNetworkPacket *packet) noexcept {
  if (completionQueue == nullptr || packetPool == nullptr ||
      packet == nullptr) {
    return;
  }
  if (completionQueue->EnqueuePacket(packet) != kIOReturnSuccess) {
    packetPool->deallocatePacket(packet);
  }
}

bool prepareLoopedBackPacket(IOUserNetworkPacket *txPacket,
                             IOUserNetworkPacket *rxPacket) noexcept {
  if (txPacket == nullptr || rxPacket == nullptr) {
    return false;
  }

  const std::size_t txOffset = txPacket->getDataOff();
  const std::size_t txLength = txPacket->getDataLength();
  const std::size_t rxOffset = rxPacket->getDataOff();
  if (txOffset > kBufferSize || txLength > kBufferSize - txOffset ||
      rxOffset > kBufferSize) {
    return false;
  }

  const auto *txAddress =
      reinterpret_cast<const std::byte *>(txPacket->getDataVirtualAddress());
  auto *rxAddress =
      reinterpret_cast<std::byte *>(rxPacket->getDataVirtualAddress());
  if (txAddress == nullptr || rxAddress == nullptr) {
    return false;
  }

  const auto copy = alfa::networking_probe::copyEthernetFrame(
      std::span<const std::byte>(txAddress + txOffset, txLength),
      std::span<std::byte>(rxAddress + rxOffset, kBufferSize - rxOffset));
  if (copy.result != alfa::networking_probe::SyntheticCopyResult::copied) {
    return false;
  }
  return rxPacket->setDataOffAndLen(rxOffset, copy.length) ==
             kIOReturnSuccess &&
         rxPacket->setLinkHeaderLength(kEthernetHeaderLength) ==
             kIOReturnSuccess;
}

bool installTxHandler(AlfaEthernetProbe_IVars *ivars) noexcept {
  if (ivars == nullptr || ivars->txSubmissionQueue == nullptr ||
      ivars->txPacketAction == nullptr) {
    return false;
  }

  IODataQueueDispatchSource *dataQueue = nullptr;
  const IOReturn copyResult =
      ivars->txSubmissionQueue->CopyDataQueue(&dataQueue);
  if (copyResult != kIOReturnSuccess || dataQueue == nullptr) {
    OSSafeReleaseNULL(dataQueue);
    return false;
  }
  const IOReturn handlerResult =
      dataQueue->SetDataAvailableHandler(ivars->txPacketAction);
  OSSafeReleaseNULL(dataQueue);
  return handlerResult == kIOReturnSuccess;
}

void disableQueues(AlfaEthernetProbe_IVars *ivars) noexcept {
  if (ivars == nullptr) {
    return;
  }
  if (ivars->txSubmissionQueue != nullptr &&
      ivars->txCompletionQueue != nullptr &&
      ivars->rxSubmissionQueue != nullptr &&
      ivars->rxCompletionQueue != nullptr) {
    setQueuesEnabled(ivars, false);
  }
}

void releaseResources(AlfaEthernetProbe_IVars *ivars) noexcept {
  if (ivars == nullptr) {
    return;
  }
  disableQueues(ivars);
  OSSafeReleaseNULL(ivars->rxCompletionQueue);
  OSSafeReleaseNULL(ivars->rxSubmissionQueue);
  OSSafeReleaseNULL(ivars->txCompletionQueue);
  OSSafeReleaseNULL(ivars->txSubmissionQueue);
  OSSafeReleaseNULL(ivars->txPacketAction);
  OSSafeReleaseNULL(ivars->dispatchQueue);
  OSSafeReleaseNULL(ivars->packetPool);
}

bool createResources(AlfaEthernetProbe *owner,
                     AlfaEthernetProbe_IVars *ivars) noexcept {
  IOUserNetworkPacketBufferPoolOptions options{};
  options.packetCount = kPacketCount;
  options.bufferCount = kPacketCount;
  options.bufferSize = kBufferSize;
  options.maxBuffersPerPacket = 1;
  options.poolFlags = PoolFlagVirtualDevice | PoolFlagMapToDext |
                      PoolFlagIODirectionIn | PoolFlagIODirectionOut;

  if (owner->CopyDispatchQueue("Default", &ivars->dispatchQueue) !=
      kIOReturnSuccess) {
    return false;
  }
  if (IOUserNetworkPacketBufferPool::CreateWithOptions(
          owner, "AlfaEthernetProbePool", &options, &ivars->packetPool) !=
      kIOReturnSuccess) {
    return false;
  }
  if (owner->CreateActionTxPacketAvailable(0, &ivars->txPacketAction) !=
      kIOReturnSuccess) {
    return false;
  }
  if (IOUserNetworkTxSubmissionQueue::Create(
          ivars->packetPool, owner, kIOUserNetworkPacketServiceClassBE,
          kQueueCapacity, 0, ivars->dispatchQueue,
          &ivars->txSubmissionQueue) != kIOReturnSuccess) {
    return false;
  }
  if (!installTxHandler(ivars)) {
    return false;
  }
  if (IOUserNetworkTxCompletionQueue::Create(
          ivars->packetPool, owner, kQueueCapacity, 0, ivars->dispatchQueue,
          &ivars->txCompletionQueue) != kIOReturnSuccess) {
    return false;
  }
  if (IOUserNetworkRxSubmissionQueue::Create(
          ivars->packetPool, owner, kQueueCapacity, 1, ivars->dispatchQueue,
          &ivars->rxSubmissionQueue) != kIOReturnSuccess) {
    return false;
  }
  if (IOUserNetworkRxCompletionQueue::Create(
          ivars->packetPool, owner, kQueueCapacity, 1, ivars->dispatchQueue,
          &ivars->rxCompletionQueue) != kIOReturnSuccess) {
    return false;
  }
  return true;
}

} // namespace

bool AlfaEthernetProbe::start(IOService *provider) {
  if (!super::start(provider)) {
    return false;
  }

  ivars = IONewZero(AlfaEthernetProbe_IVars, 1);
  if (ivars == nullptr) {
    super::stop(provider);
    return false;
  }
  auto *lifecycle = new (std::nothrow) Lifecycle;
  ivars->lifecycle = lifecycle;
  if (lifecycle == nullptr ||
      lifecycle->beginStart() != LifecycleResult::success ||
      !createResources(this, ivars)) {
    if (lifecycle != nullptr) {
      lifecycle->fail();
    }
    releaseResources(ivars);
    delete lifecycle;
    ivars->lifecycle = nullptr;
    IOSafeDeleteNULL(ivars, AlfaEthernetProbe_IVars, 1);
    super::stop(provider);
    return false;
  }

  std::array<IOUserNetworkPacketQueue *, 4> queues{
      ivars->txSubmissionQueue,
      ivars->txCompletionQueue,
      ivars->rxSubmissionQueue,
      ivars->rxCompletionQueue,
  };
  const IOReturn registration =
      registerEthernetInterface(kProbeMacAddress, queues.data(),
                                static_cast<std::uint32_t>(queues.size()),
                                ivars->packetPool, ivars->packetPool);
  if (registration != kIOReturnSuccess ||
      lifecycle->completeRegistration() != LifecycleResult::success) {
    lifecycle->fail();
    releaseResources(ivars);
    delete lifecycle;
    ivars->lifecycle = nullptr;
    IOSafeDeleteNULL(ivars, AlfaEthernetProbe_IVars, 1);
    super::stop(provider);
    return false;
  }

  if (setQueuesEnabled(ivars, false) != kIOReturnSuccess ||
      reportLinkStatus(kIOUserNetworkLinkStatusInactive,
                       kIOUserNetworkMediaEthernetAuto) != kIOReturnSuccess ||
      RegisterService() != kIOReturnSuccess) {
    lifecycle->fail();
    releaseResources(ivars);
    delete lifecycle;
    ivars->lifecycle = nullptr;
    IOSafeDeleteNULL(ivars, AlfaEthernetProbe_IVars, 1);
    super::stop(provider);
    return false;
  }
  return true;
}

void AlfaEthernetProbe::stop(IOService *provider) {
  if (ivars != nullptr) {
    auto *lifecycle = static_cast<Lifecycle *>(ivars->lifecycle);
    if (lifecycle != nullptr) {
      lifecycle->beginStop();
    }
    reportLinkStatus(kIOUserNetworkLinkStatusInactive,
                     kIOUserNetworkMediaEthernetAuto);
    releaseResources(ivars);
    if (lifecycle != nullptr) {
      lifecycle->completeStop();
    }
    delete lifecycle;
    ivars->lifecycle = nullptr;
    IOSafeDeleteNULL(ivars, AlfaEthernetProbe_IVars, 1);
  }
  super::stop(provider);
}

IOReturn AlfaEthernetProbe::setPowerState(unsigned long powerState,
                                          IOService *device) {
  const IOReturn superResult = super::setPowerState(powerState, device);
  if (superResult != kIOReturnSuccess || ivars == nullptr ||
      ivars->lifecycle == nullptr) {
    return superResult;
  }

  auto *lifecycle = static_cast<Lifecycle *>(ivars->lifecycle);
  if (powerState == 0) {
    if (lifecycle->suspend() != LifecycleResult::success) {
      return kIOReturnSuccess;
    }
    disableQueues(ivars);
    return reportLinkStatus(kIOUserNetworkLinkStatusInactive,
                            kIOUserNetworkMediaEthernetAuto);
  }

  if (lifecycle->state() !=
      alfa::networking_probe::InterfaceLifecycleState::suspended) {
    return kIOReturnSuccess;
  }
  if (lifecycle->resume() != LifecycleResult::success) {
    return kIOReturnNotPermitted;
  }

  const bool shouldEnable = lifecycle->acceptsPackets();
  const IOReturn queueResult = setQueuesEnabled(ivars, shouldEnable);
  if (queueResult != kIOReturnSuccess) {
    lifecycle->fail();
    disableQueues(ivars);
    return queueResult;
  }
  const auto linkStatus = shouldEnable ? kIOUserNetworkLinkStatusActive
                                       : kIOUserNetworkLinkStatusInactive;
  const IOReturn linkResult =
      reportLinkStatus(linkStatus, kIOUserNetworkMediaEthernetAuto);
  if (linkResult != kIOReturnSuccess) {
    lifecycle->fail();
    disableQueues(ivars);
  }
  return linkResult;
}

IOReturn AlfaEthernetProbe::setInterfaceEnable(bool enable) {
  if (ivars == nullptr || ivars->lifecycle == nullptr) {
    return kIOReturnNotReady;
  }

  auto *lifecycle = static_cast<Lifecycle *>(ivars->lifecycle);
  if (enable) {
    if (lifecycle->setEnabled(true) != LifecycleResult::success) {
      return kIOReturnNotPermitted;
    }
    const IOReturn queueResult = setQueuesEnabled(ivars, true);
    if (queueResult != kIOReturnSuccess) {
      lifecycle->setEnabled(false);
      return queueResult;
    }
    const IOReturn linkResult = reportLinkStatus(
        kIOUserNetworkLinkStatusActive, kIOUserNetworkMediaEthernetAuto);
    if (linkResult != kIOReturnSuccess) {
      disableQueues(ivars);
      lifecycle->setEnabled(false);
    }
    return linkResult;
  }

  disableQueues(ivars);
  if (lifecycle->setEnabled(false) != LifecycleResult::success) {
    return kIOReturnNotPermitted;
  }
  return reportLinkStatus(kIOUserNetworkLinkStatusInactive,
                          kIOUserNetworkMediaEthernetAuto);
}

void AlfaEthernetProbe::TxPacketAvailable_Impl(OSAction *action) {
  (void)action;
  if (ivars == nullptr || ivars->lifecycle == nullptr ||
      ivars->packetPool == nullptr) {
    return;
  }
  const auto *lifecycle = static_cast<const Lifecycle *>(ivars->lifecycle);
  if (!lifecycle->acceptsPackets()) {
    return;
  }

  std::array<IOUserNetworkPacket *, kPacketBatchSize> txPackets{};
  const std::uint32_t txCount = ivars->txSubmissionQueue->DequeuePackets(
      txPackets.data(), static_cast<std::uint32_t>(txPackets.size()));
  if (txCount == 0) {
    return;
  }

  std::array<IOUserNetworkPacket *, kPacketBatchSize> rxPackets{};
  const std::uint32_t rxCount =
      ivars->rxSubmissionQueue->DequeuePackets(rxPackets.data(), txCount);

  for (std::uint32_t index = 0; index < txCount; ++index) {
    auto *txPacket = txPackets[index];
    if (index < rxCount) {
      auto *rxPacket = rxPackets[index];
      if (prepareLoopedBackPacket(txPacket, rxPacket)) {
        completeOrDeallocate(ivars->rxCompletionQueue, ivars->packetPool,
                             rxPacket);
      } else {
        ivars->packetPool->deallocatePacket(rxPacket);
      }
    }

    if (txPacket != nullptr) {
      txPacket->setCompletionStatus(kIOReturnSuccess);
    }
    completeOrDeallocate(ivars->txCompletionQueue, ivars->packetPool, txPacket);
  }
}

IOReturn AlfaEthernetProbe::getHardwareAddress(ether_addr_t *address) {
  if (address == nullptr) {
    return kIOReturnBadArgument;
  }
  std::memcpy(address, &kProbeMacAddress, sizeof(kProbeMacAddress));
  return kIOReturnSuccess;
}

IOReturn AlfaEthernetProbe::setHardwareAddress(ether_addr_t *address) {
  return address == nullptr ? kIOReturnBadArgument : kIOReturnUnsupported;
}

std::uint32_t AlfaEthernetProbe::getMaxTransferUnit() {
  return kMaximumTransferUnit;
}

const char *AlfaEthernetProbe::getBSDNamePrefix() { return "en"; }

std::int32_t AlfaEthernetProbe::getBSDUnitNumber() { return -1; }

MediaWord AlfaEthernetProbe::getInitialMedia() {
  return kIOUserNetworkMediaEthernetAuto;
}

std::uint16_t AlfaEthernetProbe::getTxDataOffset() { return 0; }
