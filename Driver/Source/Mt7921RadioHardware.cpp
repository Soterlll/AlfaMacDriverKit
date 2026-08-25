#include "Mt7921RadioHardware.hpp"

#include <array>

namespace alfa {
namespace {

constexpr std::uint32_t bit(unsigned index) { return 1U << index; }

constexpr std::uint32_t kMdpBase = 0x820cd000;
constexpr std::uint32_t kMdpDcr0 = kMdpBase;
constexpr std::uint32_t kMdpDcr1 = kMdpBase + 0x004;
constexpr std::uint32_t kMdpBnrCfr0 = kMdpBase + 0x070;
constexpr std::uint32_t kMdpBnrCfr1 = kMdpBase + 0x074;

constexpr std::uint32_t kWtblUpdate = 0x820d4000 + 0x230;
constexpr std::uint32_t kWtblIndexMask = 0x3ff;
constexpr std::uint32_t kWtblAdmissionCountClear = bit(12);
constexpr std::uint32_t kWtblBusy = bit(31);
constexpr std::size_t kWtblSize = 20;

constexpr std::uint32_t kTmacBase = 0x820e4000;
constexpr std::uint32_t kAggBase = 0x820e2000;
constexpr std::uint32_t kArbBase = 0x820e3000;
constexpr std::uint32_t kWtblOffBase = 0x820e9000;
constexpr std::uint32_t kWtblOffRxStatsControl = 0x008;
constexpr std::uint32_t kWtblOffRcpiModeMask = 0x3U << 30U;
constexpr std::uint32_t kWtblOffRcpiParameterMask = 0x3U << 24U;
constexpr std::uint32_t kTmacCckDetectionTimeout = kTmacBase + 0x090;
constexpr std::uint32_t kTmacOfdmDetectionTimeout = kTmacBase + 0x094;
constexpr std::uint32_t kTmacIfsControl = kTmacBase + 0x0a4;
constexpr std::uint32_t kAggControl = kAggBase + 0x084;
constexpr std::uint32_t kArbScr = kArbBase + 0x080;
constexpr std::uint32_t kArbTxDisable = bit(8);
constexpr std::uint32_t kArbRxDisable = bit(9);

constexpr std::uint32_t kMibBase = 0x820ed000;
constexpr std::uint32_t kRmacBase = 0x820e5000;

constexpr std::uint32_t kUdmaWirelessConfiguration0 = 0x74000018;
constexpr std::uint32_t kUdmaWirelessConfiguration1 = 0x7400000c;
constexpr std::uint32_t kUwfdmaGlobalConfiguration = 0x7c024208;

} // namespace

Mt7921RadioHardware::Mt7921RadioHardware(
    RegisterTransport &registers,
    std::size_t maximumWtblPolls) noexcept
    : registers_(registers), maximumWtblPolls_(maximumWtblPolls) {}

std::error_code Mt7921RadioHardware::initializeMac() {
  if (const auto error = updateRegister(kMdpDcr1, 0xfff8, 4096U << 3U)) {
    return error;
  }
  if (const auto error =
          updateRegister(kMdpDcr0, bit(19), bit(15))) {
    return error;
  }
  if (const auto error = updateRegister(kMdpBnrCfr0, 0x3f0, 0)) {
    return error;
  }
  if (const auto error =
          updateRegister(kMdpBnrCfr1, 0x7fc00000, 0)) {
    return error;
  }

  for (std::uint32_t band = 0; band < 2; ++band) {
    const std::uint32_t offset = band * 0x10000;
    const std::uint32_t tmac = 0x820e4000 + offset;
    const std::uint32_t rmac = 0x820e5000 + offset;
    const std::uint32_t mib = 0x820ed000 + offset;
    const std::uint32_t dma = 0x820e7000 + offset;
    const std::uint32_t wtblOff = kWtblOffBase + offset;

    if (const auto error =
            updateRegister(tmac + 0x0f4, 0x3fU << 2U,
                           (0x3fU << 2U) | bit(17) | bit(18))) {
      return error;
    }
    if (const auto error = updateRegister(rmac + 0x03c4, 0, bit(0))) {
      return error;
    }
    if (const auto error = updateRegister(rmac + 0x0380, 0, bit(0))) {
      return error;
    }
    if (const auto error =
            updateRegister(mib + 0x004, 0, bit(0) | bit(1))) {
      return error;
    }
    if (const auto error =
            updateRegister(dma, 0xfff8 | bit(23), 4096U << 3U)) {
      return error;
    }
    if (const auto error = updateRegister(
            wtblOff + kWtblOffRxStatsControl,
            kWtblOffRcpiModeMask | kWtblOffRcpiParameterMask,
            kWtblOffRcpiParameterMask)) {
      return error;
    }
  }
  return {};
}

std::error_code Mt7921RadioHardware::clearWirelessTable() {
  if (maximumWtblPolls_ == 0) {
    return std::make_error_code(std::errc::invalid_argument);
  }
  for (std::uint32_t index = 0; index < kWtblSize; ++index) {
    if (const auto error = registers_.writeRegister(
            kWtblUpdate,
            (index & kWtblIndexMask) | kWtblAdmissionCountClear)) {
      return error;
    }
    bool completed = false;
    for (std::size_t poll = 0; poll < maximumWtblPolls_; ++poll) {
      std::uint32_t value = 0;
      if (const auto error = registers_.readRegister(kWtblUpdate, value)) {
        return error;
      }
      if ((value & kWtblBusy) == 0) {
        completed = true;
        break;
      }
      if (poll + 1 < maximumWtblPolls_) {
        registers_.waitForRegisterPoll();
      }
    }
    if (!completed) {
      return std::make_error_code(std::errc::timed_out);
    }
  }
  return {};
}

std::error_code
Mt7921RadioHardware::configureTiming(Channel channel) {
  if (!Mt7921RadioProtocol::isValid20MHzChannel(channel)) {
    return std::make_error_code(std::errc::invalid_argument);
  }
  constexpr std::uint32_t disableMask =
      kArbTxDisable | kArbRxDisable;
  if (const auto error = updateRegister(kArbScr, 0, disableMask)) {
    return error;
  }
  registers_.waitMicroseconds(1);

  constexpr std::uint32_t cck = 231U | (48U << 16U);
  constexpr std::uint32_t ofdm = 60U | (28U << 16U);
  if (const auto error = registers_.writeRegister(
          kTmacCckDetectionTimeout, cck)) {
    return error;
  }
  if (const auto error = registers_.writeRegister(
          kTmacOfdmDetectionTimeout, ofdm)) {
    return error;
  }

  const std::uint32_t sifs =
      channel.band == RadioBand::band2GHz ? 10U : 16U;
  constexpr std::uint32_t slotTime = 9;
  const std::uint32_t ifs = 360U | (2U << 10U) |
                            (sifs << 16U) | (slotTime << 24U);
  if (const auto error = registers_.writeRegister(kTmacIfsControl, ifs)) {
    return error;
  }

  const std::uint32_t cfEndRate =
      channel.band == RadioBand::band2GHz ? 0x03U : 0x49U;
  if (const auto error = updateRegister(kAggControl, 0x3fff, cfEndRate)) {
    return error;
  }
  return updateRegister(kArbScr, disableMask, 0);
}

std::error_code Mt7921RadioHardware::resetCounters() {
  for (std::uint32_t index = 0; index < 4; ++index) {
    if (const auto error =
            readAndDiscard(kAggBase + 0x0a8 + index * 4U)) {
      return error;
    }
    if (const auto error =
            readAndDiscard(kAggBase + 0x164 + index * 4U)) {
      return error;
    }
  }
  constexpr std::array mibCounters{
      kMibBase + 0x02c,
      kMibBase + 0x054,
      kMibBase + 0x058,
  };
  for (const auto address : mibCounters) {
    if (const auto error = readAndDiscard(address)) {
      return error;
    }
  }
  if (const auto error =
          updateRegister(kRmacBase + 0x03c4, 0, bit(31))) {
    return error;
  }
  return updateRegister(kRmacBase + 0x0380, 0, bit(31));
}

std::error_code Mt7921RadioHardware::reenableReceiveDma() {
  if (const auto error =
          updateRegister(kUdmaWirelessConfiguration0, bit(19), 0)) {
    return error;
  }
  if (const auto error =
          updateRegister(kUdmaWirelessConfiguration0, 0,
                         bit(22) | bit(23) | bit(18) | bit(20))) {
    return error;
  }
  if (const auto error =
          updateRegister(kUdmaWirelessConfiguration0, 0xffff, 0)) {
    return error;
  }
  if (const auto error =
          updateRegister(kUdmaWirelessConfiguration1, 0xff, 0)) {
    return error;
  }
  return updateRegister(kUwfdmaGlobalConfiguration, 0, bit(2));
}

std::error_code Mt7921RadioHardware::updateRegister(
    std::uint32_t address, std::uint32_t clearMask,
    std::uint32_t setMask) {
  std::uint32_t value = 0;
  if (const auto error = registers_.readRegister(address, value)) {
    return error;
  }
  value = (value & ~clearMask) | setMask;
  return registers_.writeRegister(address, value);
}

std::error_code
Mt7921RadioHardware::readAndDiscard(std::uint32_t address) {
  std::uint32_t value = 0;
  return registers_.readRegister(address, value);
}

} // namespace alfa
