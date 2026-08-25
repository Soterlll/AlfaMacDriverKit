#include "DriverKitStationNetworkInterface.hpp"

#include "../Driver/Include/Mt7921StationDataPath.hpp"
#include "AlfaUsbDriver.h"

#include <DriverKit/IODataQueueDispatchSource.h>
#include <DriverKit/IOLib.h>
#include <NetworkingDriverKit/NetworkingDriverKit.h>

#include <array>
#include <cstring>

namespace {

constexpr ether_addr_t kStationMacAddress{{
    0x02,
    0x41,
    0x4c,
    0x46,
    0x41,
    0x35,
}};

std::error_code translateResult(IOReturn result) noexcept {
  if (result == kIOReturnSuccess) {
    return {};
  }
  if (result == kIOReturnNoMemory || result == kIOReturnNoResources) {
    return std::make_error_code(std::errc::not_enough_memory);
  }
  if (result == kIOReturnNotReady || result == kIOReturnNotOpen) {
    return std::make_error_code(std::errc::not_connected);
  }
  if (result == kIOReturnNoSpace) {
    return std::make_error_code(std::errc::no_buffer_space);
  }
  return std::make_error_code(std::errc::io_error);
}

IOReturn translateError(const std::error_code &error) noexcept {
  if (!error) {
    return kIOReturnSuccess;
  }
  if (error == std::errc::invalid_argument ||
      error == std::errc::message_size) {
    return kIOReturnBadArgument;
  }
  if (error == std::errc::permission_denied ||
      error == std::errc::operation_not_permitted) {
    return kIOReturnNotPermitted;
  }
  if (error == std::errc::operation_canceled) {
    return kIOReturnAborted;
  }
  if (error == std::errc::not_connected) {
    return kIOReturnNotAttached;
  }
  return kIOReturnIOError;
}

} // namespace

DriverKitStationNetworkInterface::DriverKitStationNetworkInterface(
    AlfaUsbDriver &owner) noexcept
    : owner_(owner) {}

DriverKitStationNetworkInterface::~DriverKitStationNetworkInterface() {
  beginShutdown();
}

std::error_code DriverKitStationNetworkInterface::initialize() noexcept {
  lock();
  if (shuttingDown_) {
    unlock();
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (initialized_) {
    unlock();
    return std::make_error_code(std::errc::operation_in_progress);
  }
  unlock();

  if (const auto error = createResources()) {
    releaseResources();
    return error;
  }

  std::array<IOUserNetworkPacketQueue *, 4> queues{
      txSubmissionQueue_,
      txCompletionQueue_,
      rxSubmissionQueue_,
      rxCompletionQueue_,
  };
  IOReturn result = owner_.registerEthernetInterface(
      kStationMacAddress, queues.data(),
      static_cast<std::uint32_t>(queues.size()), packetPool_, packetPool_);
  if (result != kIOReturnSuccess) {
    os_log(OS_LOG_DEFAULT,
           "AlfaUsbDriver: registerEthernetInterface failed: 0x%x", result);
  }
  if (result == kIOReturnSuccess) {
    const auto queueError = setQueuesEnabled(false);
    if (queueError) {
      os_log(OS_LOG_DEFAULT,
             "AlfaUsbDriver: initial queue disable deferred: %d",
             queueError.value());
    }
  }
  if (result == kIOReturnSuccess) {
    const IOReturn linkResult = owner_.reportLinkStatus(
        kIOUserNetworkLinkStatusInactive, kIOUserNetworkMediaEthernetAuto);
    if (linkResult != kIOReturnSuccess) {
      os_log(OS_LOG_DEFAULT,
             "AlfaUsbDriver: initial inactive link report deferred: 0x%x",
             linkResult);
    }
  }
  if (result != kIOReturnSuccess) {
    releaseResources();
    return translateResult(result);
  }

  lock();
  initialized_ = true;
  unlock();
  return {};
}

void DriverKitStationNetworkInterface::attachDataPath(
    alfa::Mt7921StationDataPath *dataPath) noexcept {
  lock();
  if (!shuttingDown_) {
    dataPath_ = dataPath;
  }
  unlock();
}

std::error_code
DriverKitStationNetworkInterface::setInterfaceEnabled(bool enabled) noexcept {
  lock();
  if (shuttingDown_ || !initialized_) {
    unlock();
    return std::make_error_code(std::errc::operation_canceled);
  }
  unlock();

  if (const auto error = setQueuesEnabled(enabled)) {
    return error;
  }

  lock();
  interfaceEnabled_ = enabled;
  const bool active = enabled && linkSecured_;
  unlock();
  const IOReturn result =
      owner_.reportLinkStatus(active ? kIOUserNetworkLinkStatusActive
                                     : kIOUserNetworkLinkStatusInactive,
                              kIOUserNetworkMediaEthernetAuto);
  if (result != kIOReturnSuccess) {
    (void)setQueuesEnabled(false);
    lock();
    interfaceEnabled_ = false;
    unlock();
  }
  return translateResult(result);
}

std::error_code
DriverKitStationNetworkInterface::setLinkSecured(bool secured) noexcept {
  lock();
  if (shuttingDown_ || !initialized_) {
    unlock();
    return std::make_error_code(std::errc::operation_canceled);
  }
  linkSecured_ = secured;
  const bool active = interfaceEnabled_ && secured;
  unlock();
  return translateResult(
      owner_.reportLinkStatus(active ? kIOUserNetworkLinkStatusActive
                                     : kIOUserNetworkLinkStatusInactive,
                              kIOUserNetworkMediaEthernetAuto));
}

void DriverKitStationNetworkInterface::txPacketsAvailable() noexcept {
  lock();
  auto *dataPath = dataPath_;
  const bool canTransmit = initialized_ && interfaceEnabled_ && linkSecured_ &&
                           !shuttingDown_ && dataPath != nullptr;
  unlock();

  std::array<IOUserNetworkPacket *, kPacketBatchSize> packets{};
  const std::uint32_t count =
      txSubmissionQueue_ == nullptr
          ? 0
          : txSubmissionQueue_->DequeuePackets(packets.data(), packets.size());
  for (std::uint32_t index = 0; index < count; ++index) {
    auto *packet = packets[index];
    IOReturn status = kIOReturnNotReady;
    if (canTransmit && packet != nullptr) {
      const std::size_t offset = packet->getDataOff();
      const std::size_t length = packet->getDataLength();
      const auto *address =
          reinterpret_cast<const std::byte *>(packet->getDataVirtualAddress());
      if (address != nullptr && offset <= kBufferSize &&
          length <= kBufferSize - offset) {
        status = translateError(dataPath->transmitEthernetFrame(
            std::span<const std::byte>(address + offset, length)));
      } else {
        status = kIOReturnBadArgument;
      }
    }
    completeTxPacket(packet, status);
  }
}

void DriverKitStationNetworkInterface::beginShutdown() noexcept {
  lock();
  if (shuttingDown_) {
    unlock();
    return;
  }
  shuttingDown_ = true;
  dataPath_ = nullptr;
  linkSecured_ = false;
  interfaceEnabled_ = false;
  initialized_ = false;
  unlock();
  owner_.reportLinkStatus(kIOUserNetworkLinkStatusInactive,
                          kIOUserNetworkMediaEthernetAuto);
  releaseResources();
}

std::error_code DriverKitStationNetworkInterface::receiveStationEthernetFrame(
    std::span<const std::byte> frame) {
  lock();
  const bool canReceive =
      initialized_ && interfaceEnabled_ && linkSecured_ && !shuttingDown_;
  unlock();
  if (!canReceive) {
    return std::make_error_code(std::errc::not_connected);
  }
  if (frame.size() < kEthernetHeaderLength || frame.size() > 1518) {
    return std::make_error_code(std::errc::message_size);
  }

  if (rxSubmissionQueue_ == nullptr) {
    return std::make_error_code(std::errc::no_buffer_space);
  }
  std::array<IOUserNetworkPacket *, 1> packets{};
  const std::uint32_t count =
      rxSubmissionQueue_->DequeuePackets(packets.data(), packets.size());
  if (count != packets.size()) {
    if (packets.front() != nullptr) {
      packetPool_->deallocatePacket(packets.front());
    }
    return std::make_error_code(std::errc::no_buffer_space);
  }
  auto *packet = packets.front();
  if (packet == nullptr) {
    return std::make_error_code(std::errc::no_buffer_space);
  }

  const std::size_t offset = packet->getDataOff();
  auto *address =
      reinterpret_cast<std::byte *>(packet->getDataVirtualAddress());
  if (address == nullptr || offset > kBufferSize ||
      frame.size() > kBufferSize - offset) {
    packetPool_->deallocatePacket(packet);
    return std::make_error_code(std::errc::message_size);
  }
  std::memcpy(address + offset, frame.data(), frame.size());
  if (packet->setDataOffAndLen(offset, frame.size()) != kIOReturnSuccess ||
      packet->setLinkHeaderLength(kEthernetHeaderLength) != kIOReturnSuccess ||
      rxCompletionQueue_->EnqueuePacket(packet) != kIOReturnSuccess) {
    packetPool_->deallocatePacket(packet);
    return std::make_error_code(std::errc::no_buffer_space);
  }
  return {};
}

bool DriverKitStationNetworkInterface::initialized() const noexcept {
  lock();
  const bool value = initialized_;
  unlock();
  return value;
}

bool DriverKitStationNetworkInterface::interfaceEnabled() const noexcept {
  lock();
  const bool value = interfaceEnabled_;
  unlock();
  return value;
}

bool DriverKitStationNetworkInterface::linkSecured() const noexcept {
  lock();
  const bool value = linkSecured_;
  unlock();
  return value;
}

std::error_code DriverKitStationNetworkInterface::createResources() noexcept {
  IOUserNetworkPacketBufferPoolOptions options{};
  options.packetCount = kPacketCount;
  options.bufferCount = kPacketCount;
  options.bufferSize = kBufferSize;
  options.maxBuffersPerPacket = 1;
  options.poolFlags = PoolFlagVirtualDevice | PoolFlagMapToDext |
                      PoolFlagIODirectionIn | PoolFlagIODirectionOut;

  IOReturn result = owner_.CopyDispatchQueue("Default", &dispatchQueue_);
  if (result != kIOReturnSuccess) {
    os_log(OS_LOG_DEFAULT, "AlfaUsbDriver: CopyDispatchQueue failed: 0x%x",
           result);
  }
  if (result == kIOReturnSuccess) {
    result = IOUserNetworkPacketBufferPool::CreateWithOptions(
        &owner_, "AlfaStationPacketPool", &options, &packetPool_);
    if (result != kIOReturnSuccess) {
      os_log(OS_LOG_DEFAULT,
             "AlfaUsbDriver: packet buffer pool creation failed: 0x%x", result);
    }
  }
  if (result == kIOReturnSuccess) {
    result = owner_.CreateActionNetworkTxAvailable(0, &txPacketAction_);
    if (result != kIOReturnSuccess) {
      os_log(OS_LOG_DEFAULT, "AlfaUsbDriver: TX action creation failed: 0x%x",
             result);
    }
  }
  if (result == kIOReturnSuccess) {
    result = IOUserNetworkTxSubmissionQueue::Create(
        packetPool_, &owner_, kIOUserNetworkPacketServiceClassBE,
        kQueueCapacity, 0, dispatchQueue_, &txSubmissionQueue_);
    if (result != kIOReturnSuccess) {
      os_log(OS_LOG_DEFAULT,
             "AlfaUsbDriver: TX submission queue creation failed: 0x%x",
             result);
    }
  }
  if (result == kIOReturnSuccess) {
    const auto error = installTxHandler();
    result = error ? kIOReturnIOError : kIOReturnSuccess;
  }
  if (result == kIOReturnSuccess) {
    result = IOUserNetworkTxCompletionQueue::Create(
        packetPool_, &owner_, kQueueCapacity, 0, dispatchQueue_,
        &txCompletionQueue_);
    if (result != kIOReturnSuccess) {
      os_log(OS_LOG_DEFAULT,
             "AlfaUsbDriver: TX completion queue creation failed: 0x%x",
             result);
    }
  }
  if (result == kIOReturnSuccess) {
    result = IOUserNetworkRxSubmissionQueue::Create(
        packetPool_, &owner_, kQueueCapacity, 1, dispatchQueue_,
        &rxSubmissionQueue_);
    if (result != kIOReturnSuccess) {
      os_log(OS_LOG_DEFAULT,
             "AlfaUsbDriver: RX submission queue creation failed: 0x%x",
             result);
    }
  }
  if (result == kIOReturnSuccess) {
    result = IOUserNetworkRxCompletionQueue::Create(
        packetPool_, &owner_, kQueueCapacity, 1, dispatchQueue_,
        &rxCompletionQueue_);
    if (result != kIOReturnSuccess) {
      os_log(OS_LOG_DEFAULT,
             "AlfaUsbDriver: RX completion queue creation failed: 0x%x",
             result);
    }
  }
  return translateResult(result);
}

std::error_code DriverKitStationNetworkInterface::installTxHandler() noexcept {
  IODataQueueDispatchSource *dataQueue = nullptr;
  IOReturn result = txSubmissionQueue_->CopyDataQueue(&dataQueue);
  if (result == kIOReturnSuccess && dataQueue != nullptr) {
    result = dataQueue->SetDataAvailableHandler(txPacketAction_);
  }
  OSSafeReleaseNULL(dataQueue);
  return translateResult(result);
}

std::error_code
DriverKitStationNetworkInterface::setQueuesEnabled(bool enabled) noexcept {
  std::array<IOUserNetworkPacketQueue *, 4> queues{
      txSubmissionQueue_,
      txCompletionQueue_,
      rxSubmissionQueue_,
      rxCompletionQueue_,
  };
  for (auto *queue : queues) {
    if (queue == nullptr) {
      return std::make_error_code(std::errc::not_connected);
    }
  }
  for (auto *queue : queues) {
    if (const IOReturn result = queue->setEnable(enabled);
        result != kIOReturnSuccess) {
      for (auto *rollback : queues) {
        rollback->setEnable(false);
      }
      return translateResult(result);
    }
  }
  return {};
}

void DriverKitStationNetworkInterface::completeTxPacket(
    IOUserNetworkPacket *packet, std::int32_t status) noexcept {
  if (packet == nullptr || packetPool_ == nullptr ||
      txCompletionQueue_ == nullptr) {
    return;
  }
  packet->setCompletionStatus(status);
  if (txCompletionQueue_->EnqueuePacket(packet) != kIOReturnSuccess) {
    packetPool_->deallocatePacket(packet);
  }
}

void DriverKitStationNetworkInterface::releaseResources() noexcept {
  if (txSubmissionQueue_ != nullptr && txCompletionQueue_ != nullptr &&
      rxSubmissionQueue_ != nullptr && rxCompletionQueue_ != nullptr) {
    (void)setQueuesEnabled(false);
  }
  OSSafeReleaseNULL(rxCompletionQueue_);
  OSSafeReleaseNULL(rxSubmissionQueue_);
  OSSafeReleaseNULL(txCompletionQueue_);
  OSSafeReleaseNULL(txSubmissionQueue_);
  if (txPacketAction_ != nullptr) {
    txPacketAction_->Cancel(^{
    });
  }
  OSSafeReleaseNULL(txPacketAction_);
  OSSafeReleaseNULL(dispatchQueue_);
  OSSafeReleaseNULL(packetPool_);
}

void DriverKitStationNetworkInterface::lock() const noexcept {
  while (operationInProgress_.test_and_set(std::memory_order_acquire)) {
    operationInProgress_.wait(true, std::memory_order_acquire);
  }
}

void DriverKitStationNetworkInterface::unlock() const noexcept {
  operationInProgress_.clear(std::memory_order_release);
  operationInProgress_.notify_all();
}
