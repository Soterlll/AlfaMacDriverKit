#include "Mt7921DmaInitializer.hpp"

#include <array>
#include <utility>

namespace alfa {
namespace {

constexpr std::uint32_t kUwfdmaBase = 0x7c024000;
constexpr std::uint32_t kUwfdmaGlobalConfiguration = kUwfdmaBase + 0x208;
constexpr std::uint32_t kUwfdmaRingExtensionBase = kUwfdmaBase + 0x600;
constexpr std::uint32_t kDmaSchedulerBase = 0x7c026000;
constexpr std::uint32_t kSchedulerPageSetting = kDmaSchedulerBase + 0x00c;
constexpr std::uint32_t kSchedulerRefillControl = kDmaSchedulerBase + 0x010;
constexpr std::uint32_t kSchedulerPacketMaximumSize = kDmaSchedulerBase + 0x01c;
constexpr std::uint32_t kSchedulerGroupQuotaBase = kDmaSchedulerBase + 0x020;
constexpr std::uint32_t kSchedulerQueueMapBase = kDmaSchedulerBase + 0x060;
constexpr std::uint32_t kSchedulerSetBase = kDmaSchedulerBase + 0x070;
constexpr std::uint32_t kWfdmaHostConfiguration = 0x7c027030;
constexpr std::uint32_t kUdmaWirelessConfiguration1 = 0x7400000c;
constexpr std::uint32_t kUdmaWirelessConfiguration0 = 0x74000018;
constexpr std::uint32_t kWfdmaDummyControl = 0x54000120;

constexpr std::uint32_t bit(unsigned index) { return 1U << index; }

constexpr std::uint32_t kRingMaximumCountMask = 0xffU;
constexpr std::uint32_t kRingBasePointerMask = 0xffff0000U;
constexpr std::uint32_t kRxDmaBusy = bit(3);
constexpr std::uint32_t kRxDmaEnable = bit(2);
constexpr std::uint32_t kRequiredDmaBits =
    bit(28) | bit(21) | bit(9) | bit(0) | kRxDmaEnable;
constexpr std::uint32_t kRequiredUdmaBits =
    bit(22) | bit(23) | bit(18) | bit(20);

constexpr std::array<std::pair<std::uint32_t, std::uint32_t>, 7>
    kRingPrefetchSettings{{{0, 0x080},
                           {1, 0x0c0},
                           {2, 0x100},
                           {3, 0x140},
                           {4, 0x180},
                           {16, 0x280},
                           {17, 0x2c0}}};

constexpr std::array<std::uint32_t, 4> kQueueMappings{0x32013201, 0x32013201,
                                                      0x55555444, 0x55555444};
constexpr std::array<std::uint32_t, 2> kSchedulerSets{0x76540132, 0xfedcba98};

} // namespace

Mt7921DmaInitializer::Mt7921DmaInitializer(
    RegisterTransport &transport, std::size_t maximumBusyPolls) noexcept
    : transport_(transport), maximumBusyPolls_(maximumBusyPolls) {}

std::error_code Mt7921DmaInitializer::updateRegister(std::uint32_t address,
                                                     std::uint32_t clearMask,
                                                     std::uint32_t setMask) {
  std::uint32_t value = 0;
  if (const auto error = transport_.readRegister(address, value)) {
    return error;
  }

  value = (value & ~clearMask) | setMask;
  return transport_.writeRegister(address, value);
}

std::error_code Mt7921DmaInitializer::waitForBitsClear(std::uint32_t address,
                                                       std::uint32_t mask) {
  if (maximumBusyPolls_ == 0) {
    return std::make_error_code(std::errc::invalid_argument);
  }

  for (std::size_t attempt = 0; attempt < maximumBusyPolls_; ++attempt) {
    std::uint32_t value = 0;
    if (const auto error = transport_.readRegister(address, value)) {
      return error;
    }
    if ((value & mask) == 0) {
      return {};
    }
    transport_.waitForRegisterPoll();
  }

  return std::make_error_code(std::errc::timed_out);
}

std::error_code Mt7921DmaInitializer::verifyRegister(std::uint32_t address,
                                                     std::uint32_t setMask,
                                                     std::uint32_t clearMask) {
  std::uint32_t value = 0;
  if (const auto error = transport_.readRegister(address, value)) {
    return error;
  }
  if ((value & setMask) != setMask || (value & clearMask) != 0) {
    return std::make_error_code(std::errc::io_error);
  }
  return {};
}

std::error_code Mt7921DmaInitializer::initializeCoreAndRouteEvents() {
  for (const auto &[ring, basePointer] : kRingPrefetchSettings) {
    const auto address = kUwfdmaRingExtensionBase + (ring * 4U);
    const auto value = 4U | (basePointer << 16U);
    if (const auto error = updateRegister(
            address, kRingMaximumCountMask | kRingBasePointerMask, value)) {
      return error;
    }
  }

  if (const auto error =
          updateRegister(kUwfdmaGlobalConfiguration, bit(27), 0)) {
    return error;
  }
  if (const auto error =
          updateRegister(kUwfdmaGlobalConfiguration, 0, kRequiredDmaBits)) {
    return error;
  }
  if (const auto error =
          updateRegister(kSchedulerRefillControl, 0xffff0000U, 0xffe00000U)) {
    return error;
  }
  if (const auto error = updateRegister(kSchedulerPageSetting, bit(16), 0)) {
    return error;
  }
  if (const auto error = updateRegister(kSchedulerPacketMaximumSize,
                                        0x0fffU | 0x0fff0000U, 1U)) {
    return error;
  }

  for (std::uint32_t group = 0; group < 16; ++group) {
    const auto quota = group < 5 ? 0x0fff0003U : 0U;
    if (const auto error = transport_.writeRegister(
            kSchedulerGroupQuotaBase + (group * 4U), quota)) {
      return error;
    }
  }
  for (std::size_t index = 0; index < kQueueMappings.size(); ++index) {
    if (const auto error = transport_.writeRegister(
            kSchedulerQueueMapBase + (static_cast<std::uint32_t>(index) * 4U),
            kQueueMappings[index])) {
      return error;
    }
  }
  for (std::size_t index = 0; index < kSchedulerSets.size(); ++index) {
    if (const auto error = transport_.writeRegister(
            kSchedulerSetBase + (static_cast<std::uint32_t>(index) * 4U),
            kSchedulerSets[index])) {
      return error;
    }
  }

  if (const auto error = updateRegister(kWfdmaDummyControl, 0, bit(1))) {
    return error;
  }
  if (const auto error =
          updateRegister(kUdmaWirelessConfiguration0, bit(19), 0)) {
    return error;
  }
  if (const auto error =
          updateRegister(kUdmaWirelessConfiguration0, 0, kRequiredUdmaBits)) {
    return error;
  }
  if (const auto error =
          updateRegister(kUdmaWirelessConfiguration0, 0x0000ffffU, 0)) {
    return error;
  }
  if (const auto error =
          updateRegister(kUdmaWirelessConfiguration1, 0x000000ffU, 0)) {
    return error;
  }

  if (const auto error =
          waitForBitsClear(kUwfdmaGlobalConfiguration, kRxDmaBusy)) {
    return error;
  }
  if (const auto error =
          updateRegister(kUwfdmaGlobalConfiguration, kRxDmaEnable, 0)) {
    return error;
  }
  if (const auto error = updateRegister(kWfdmaHostConfiguration, 0, bit(6))) {
    return error;
  }
  if (const auto error =
          updateRegister(kUwfdmaGlobalConfiguration, 0, kRxDmaEnable)) {
    return error;
  }

  if (const auto error = verifyRegister(kUwfdmaGlobalConfiguration,
                                        kRequiredDmaBits, bit(27))) {
    return error;
  }
  if (const auto error = verifyRegister(kWfdmaHostConfiguration, bit(6), 0)) {
    return error;
  }
  if (const auto error =
          verifyRegister(kUdmaWirelessConfiguration0, kRequiredUdmaBits,
                         bit(19) | 0x0000ffffU)) {
    return error;
  }
  if (const auto error =
          verifyRegister(kUdmaWirelessConfiguration1, 0, 0x000000ffU)) {
    return error;
  }
  return verifyRegister(kWfdmaDummyControl, bit(1), 0);
}

} // namespace alfa
