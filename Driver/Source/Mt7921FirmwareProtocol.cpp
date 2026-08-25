#include "Mt7921FirmwareProtocol.hpp"

#include <algorithm>
#include <limits>

namespace alfa {
namespace {

constexpr std::size_t kSdioHeaderSize = 4;
constexpr std::size_t kHardwareDescriptorSize = 32;
constexpr std::size_t kMcuDescriptorSize = 32;
constexpr std::size_t kDescriptorSize =
    kHardwareDescriptorSize + kMcuDescriptorSize;
constexpr std::size_t kUsbTailSize = 4;
constexpr std::uint8_t kMcuPacketId = 0xa0;
constexpr std::uint32_t kTxPacketFormatCommand = 2;
constexpr std::uint32_t kTxMcuQueueZero = 0x20;
constexpr std::uint8_t kExtendedCommandIdentifier = 0xed;
constexpr std::size_t kUnifiedHeaderSize = 16;
constexpr std::uint8_t kUnifiedOptionAck = 1U << 0U;
constexpr std::uint8_t kUnifiedOptionCommand = 1U << 1U;
constexpr std::uint8_t kUnifiedOptionSetQuery = 1U << 2U;

void writeLittleEndian16(std::span<std::byte> output, std::size_t offset,
                         std::uint16_t value) {
  output[offset] = static_cast<std::byte>(value);
  output[offset + 1] = static_cast<std::byte>(value >> 8);
}

void writeLittleEndian32(std::span<std::byte> output, std::size_t offset,
                         std::uint32_t value) {
  output[offset] = static_cast<std::byte>(value);
  output[offset + 1] = static_cast<std::byte>(value >> 8);
  output[offset + 2] = static_cast<std::byte>(value >> 16);
  output[offset + 3] = static_cast<std::byte>(value >> 24);
}

template <std::size_t Size>
void writeLittleEndian32(std::array<std::byte, Size> &output,
                         std::size_t offset, std::uint32_t value) {
  writeLittleEndian32(std::span<std::byte>{output}, offset, value);
}

std::optional<std::size_t> packetSize(std::size_t bodySize) {
  if (bodySize >
      std::numeric_limits<std::size_t>::max() - kSdioHeaderSize - 3) {
    return std::nullopt;
  }
  const std::size_t padded = (kSdioHeaderSize + bodySize + 3) & ~std::size_t{3};
  if (padded > std::numeric_limits<std::size_t>::max() - kUsbTailSize) {
    return std::nullopt;
  }
  return padded + kUsbTailSize;
}

} // namespace

std::optional<EncodedFirmwarePacket>
Mt7921FirmwareProtocol::encodeCommand(std::uint8_t command,
                                      std::uint8_t sequence,
                                      std::span<const std::byte> payload) {
  if (sequence == 0 || sequence > 15 ||
      payload.size() > UINT16_MAX - kDescriptorSize) {
    return std::nullopt;
  }

  const std::size_t messageLength = kDescriptorSize + payload.size();
  const auto finalSize = packetSize(messageLength);
  if (!finalSize) {
    return std::nullopt;
  }

  EncodedFirmwarePacket packet{FirmwarePacketRoute::mcuCommand,
                               std::vector<std::byte>(*finalSize)};
  std::span<std::byte> bytes{packet.bytes};
  writeLittleEndian32(bytes, 0, static_cast<std::uint32_t>(messageLength));

  const std::uint32_t descriptorWord0 =
      static_cast<std::uint32_t>(messageLength) |
      (kTxPacketFormatCommand << 23) | (kTxMcuQueueZero << 25);
  writeLittleEndian32(bytes, 4, descriptorWord0);
  writeLittleEndian32(bytes, 8, (1U << 16) | (1U << 31));

  const std::size_t mcu = kSdioHeaderSize + kHardwareDescriptorSize;
  writeLittleEndian16(
      bytes, mcu,
      static_cast<std::uint16_t>(messageLength - kHardwareDescriptorSize));
  writeLittleEndian16(bytes, mcu + 2,
                      static_cast<std::uint16_t>((1U << 15) | (0x20U << 10)));
  bytes[mcu + 4] = static_cast<std::byte>(command);
  bytes[mcu + 5] = static_cast<std::byte>(kMcuPacketId);
  bytes[mcu + 6] = static_cast<std::byte>(3);
  bytes[mcu + 7] = static_cast<std::byte>(sequence);

  const std::size_t payloadOffset = kSdioHeaderSize + kDescriptorSize;
  for (std::size_t index = 0; index < payload.size(); ++index) {
    bytes[payloadOffset + index] = payload[index];
  }
  return packet;
}

std::optional<EncodedFirmwarePacket>
Mt7921FirmwareProtocol::encodeRuntimeCommand(
    Mt7921RuntimeCommand command, std::uint8_t sequence,
    std::span<const std::byte> payload, bool requestResponse) {
  if (sequence == 0 || sequence > 15 || command.identifier == 0) {
    return std::nullopt;
  }

  if (command.kind != Mt7921RuntimeCommandKind::unified) {
    if (command.identifier > UINT8_MAX ||
        payload.size() > UINT16_MAX - kDescriptorSize) {
      return std::nullopt;
    }
    const std::size_t messageLength = kDescriptorSize + payload.size();
    const auto finalSize = packetSize(messageLength);
    if (!finalSize) {
      return std::nullopt;
    }

    EncodedFirmwarePacket packet{
        FirmwarePacketRoute::mcuCommand,
        std::vector<std::byte>(*finalSize)};
    std::span<std::byte> bytes{packet.bytes};
    writeLittleEndian32(bytes, 0,
                        static_cast<std::uint32_t>(messageLength));
    writeLittleEndian32(
        bytes, 4,
        static_cast<std::uint32_t>(messageLength) |
            (kTxPacketFormatCommand << 23U) |
            (kTxMcuQueueZero << 25U));
    writeLittleEndian32(bytes, 8, (1U << 16U) | (1U << 31U));

    const std::size_t mcu = kSdioHeaderSize + kHardwareDescriptorSize;
    writeLittleEndian16(
        bytes, mcu,
        static_cast<std::uint16_t>(messageLength -
                                   kHardwareDescriptorSize));
    writeLittleEndian16(
        bytes, mcu + 2,
        static_cast<std::uint16_t>((1U << 15U) | (0x20U << 10U)));
    bytes[mcu + 4] =
        static_cast<std::byte>(
            command.kind == Mt7921RuntimeCommandKind::extended
                ? kExtendedCommandIdentifier
                : command.identifier);
    bytes[mcu + 5] = static_cast<std::byte>(kMcuPacketId);
    bytes[mcu + 6] =
        static_cast<std::byte>(command.query ? 0U : 1U);
    bytes[mcu + 7] = static_cast<std::byte>(sequence);
    if (command.kind == Mt7921RuntimeCommandKind::extended) {
      bytes[mcu + 9] =
          static_cast<std::byte>(command.identifier);
      bytes[mcu + 11] =
          static_cast<std::byte>(requestResponse ? 1U : 0U);
    }

    const std::size_t payloadOffset =
        kSdioHeaderSize + kDescriptorSize;
    std::copy(payload.begin(), payload.end(),
              bytes.begin() + payloadOffset);
    return packet;
  }

  if (payload.size() >
      UINT16_MAX - kHardwareDescriptorSize - kUnifiedHeaderSize) {
    return std::nullopt;
  }
  const std::size_t descriptorSize =
      kHardwareDescriptorSize + kUnifiedHeaderSize;
  const std::size_t messageLength = descriptorSize + payload.size();
  const auto finalSize = packetSize(messageLength);
  if (!finalSize) {
    return std::nullopt;
  }

  EncodedFirmwarePacket packet{
      FirmwarePacketRoute::mcuCommand,
      std::vector<std::byte>(*finalSize)};
  std::span<std::byte> bytes{packet.bytes};
  writeLittleEndian32(bytes, 0,
                      static_cast<std::uint32_t>(messageLength));
  writeLittleEndian32(
      bytes, 4,
      static_cast<std::uint32_t>(messageLength) |
          (kTxPacketFormatCommand << 23U) |
          (kTxMcuQueueZero << 25U));
  writeLittleEndian32(bytes, 8, (1U << 16U) | (1U << 31U));

  const std::size_t unified =
      kSdioHeaderSize + kHardwareDescriptorSize;
  writeLittleEndian16(
      bytes, unified,
      static_cast<std::uint16_t>(kUnifiedHeaderSize + payload.size()));
  writeLittleEndian16(bytes, unified + 2, command.identifier);
  bytes[unified + 5] = static_cast<std::byte>(kMcuPacketId);
  bytes[unified + 7] = static_cast<std::byte>(sequence);
  std::uint8_t option =
      kUnifiedOptionCommand |
      (command.query ? 0U : kUnifiedOptionSetQuery);
  if (requestResponse) {
    option |= kUnifiedOptionAck;
  }
  bytes[unified + 11] = static_cast<std::byte>(option);

  const std::size_t payloadOffset =
      kSdioHeaderSize + descriptorSize;
  std::copy(payload.begin(), payload.end(),
            bytes.begin() + payloadOffset);
  return packet;
}

std::optional<EncodedFirmwarePacket>
Mt7921FirmwareProtocol::encodeScatter(std::span<const std::byte> firmware) {
  if (firmware.empty() || firmware.size() > kMaximumScatterLength) {
    return std::nullopt;
  }
  const auto finalSize = packetSize(firmware.size());
  if (!finalSize) {
    return std::nullopt;
  }

  EncodedFirmwarePacket packet{FirmwarePacketRoute::firmwareScatter,
                               std::vector<std::byte>(*finalSize)};
  std::span<std::byte> bytes{packet.bytes};
  writeLittleEndian32(bytes, 0, static_cast<std::uint32_t>(firmware.size()));
  for (std::size_t index = 0; index < firmware.size(); ++index) {
    bytes[kSdioHeaderSize + index] = firmware[index];
  }
  return packet;
}

std::array<std::byte, 4>
Mt7921FirmwareProtocol::patchSemaphorePayload(bool acquire) {
  std::array<std::byte, 4> payload{};
  writeLittleEndian32(payload, 0, acquire ? 1U : 0U);
  return payload;
}

std::array<std::byte, 12> Mt7921FirmwareProtocol::regionPayload(
    std::uint32_t address, std::uint32_t length, std::uint32_t mode) {
  std::array<std::byte, 12> payload{};
  writeLittleEndian32(payload, 0, address);
  writeLittleEndian32(payload, 4, length);
  writeLittleEndian32(payload, 8, mode);
  return payload;
}

std::array<std::byte, 4> Mt7921FirmwareProtocol::patchFinishPayload() {
  return {};
}

std::array<std::byte, 8>
Mt7921FirmwareProtocol::firmwareStartPayload(std::uint32_t address,
                                             bool overrideAddress) {
  std::array<std::byte, 8> payload{};
  writeLittleEndian32(payload, 0,
                      overrideAddress ? kFirmwareStartOverride : 0U);
  writeLittleEndian32(payload, 4, address);
  return payload;
}

} // namespace alfa
