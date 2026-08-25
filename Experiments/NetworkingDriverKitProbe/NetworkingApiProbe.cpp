#include <NetworkingDriverKit/NetworkingDriverKit.h>

#include <array>
#include <cstdint>
#include <type_traits>

static_assert(std::is_base_of_v<IOService, IOUserNetworkEthernet>);
static_assert(std::is_base_of_v<IOUserNetworkPacketQueue,
                                IOUserNetworkTxSubmissionQueue>);
static_assert(std::is_base_of_v<IOUserNetworkPacketQueue,
                                IOUserNetworkRxSubmissionQueue>);

namespace alfa::networking_probe {

struct QueueSet {
  IOUserNetworkTxSubmissionQueue *txSubmission{};
  IOUserNetworkTxCompletionQueue *txCompletion{};
  IOUserNetworkRxSubmissionQueue *rxSubmission{};
  IOUserNetworkRxCompletionQueue *rxCompletion{};
};

IOReturn compileSdkBoundary(IOUserNetworkEthernet &interface,
                            IOUserNetworkPacketBufferPool &txPool,
                            IOUserNetworkPacketBufferPool &rxPool,
                            IODispatchQueue *txDispatchQueue,
                            IODispatchQueue *rxDispatchQueue) {
  QueueSet queues;
  IOReturn result = IOUserNetworkTxSubmissionQueue::Create(
      &txPool, &interface, kIOUserNetworkPacketServiceClassBE, 128, 0,
      txDispatchQueue, &queues.txSubmission);
  if (result != kIOReturnSuccess) {
    return result;
  }

  result = IOUserNetworkTxCompletionQueue::Create(
      &txPool, &interface, 128, 0, txDispatchQueue, &queues.txCompletion);
  if (result != kIOReturnSuccess) {
    return result;
  }

  result = IOUserNetworkRxSubmissionQueue::Create(
      &rxPool, &interface, 128, 1, rxDispatchQueue, &queues.rxSubmission);
  if (result != kIOReturnSuccess) {
    return result;
  }

  result = IOUserNetworkRxCompletionQueue::Create(
      &rxPool, &interface, 128, 1, rxDispatchQueue, &queues.rxCompletion);
  if (result != kIOReturnSuccess) {
    return result;
  }

  std::array<IOUserNetworkPacketQueue *, 4> packetQueues{
      queues.txSubmission,
      queues.txCompletion,
      queues.rxSubmission,
      queues.rxCompletion,
  };
  const ether_addr_t macAddress{{0x02, 0x41, 0x4c, 0x46, 0x41, 0x01}};
  result = interface.registerEthernetInterface(
      macAddress, packetQueues.data(),
      static_cast<std::uint32_t>(packetQueues.size()), &txPool, &rxPool);
  if (result != kIOReturnSuccess) {
    return result;
  }

  result = interface.reportLinkStatus(kIOUserNetworkLinkStatusInactive,
                                      kIOUserNetworkMediaEthernetAuto);
  if (result != kIOReturnSuccess) {
    return result;
  }
  return interface.setInterfaceEnable(false);
}

} // namespace alfa::networking_probe
