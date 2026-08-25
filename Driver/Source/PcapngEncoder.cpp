#include "PcapngEncoder.hpp"

#include <limits>

namespace alfa {
namespace {

void appendByte(std::vector<std::byte> &bytes, std::uint8_t value) {
  bytes.push_back(static_cast<std::byte>(value));
}

void appendLittleEndian16(std::vector<std::byte> &bytes,
                          std::uint16_t value) {
  appendByte(bytes, static_cast<std::uint8_t>(value));
  appendByte(bytes, static_cast<std::uint8_t>(value >> 8U));
}

void appendLittleEndian32(std::vector<std::byte> &bytes,
                          std::uint32_t value) {
  appendLittleEndian16(bytes, static_cast<std::uint16_t>(value));
  appendLittleEndian16(bytes, static_cast<std::uint16_t>(value >> 16U));
}

void appendLittleEndian64(std::vector<std::byte> &bytes,
                          std::uint64_t value) {
  appendLittleEndian32(bytes, static_cast<std::uint32_t>(value));
  appendLittleEndian32(bytes, static_cast<std::uint32_t>(value >> 32U));
}

void padTo32Bits(std::vector<std::byte> &bytes) {
  while ((bytes.size() % 4U) != 0) {
    bytes.push_back(std::byte{0});
  }
}

void appendOption(std::vector<std::byte> &body, std::uint16_t code,
                  std::span<const std::byte> value) {
  appendLittleEndian16(body, code);
  appendLittleEndian16(body, static_cast<std::uint16_t>(value.size()));
  body.insert(body.end(), value.begin(), value.end());
  padTo32Bits(body);
}

std::vector<std::byte> block(std::uint32_t type,
                             std::span<const std::byte> body) {
  std::vector<std::byte> result;
  result.reserve(12U + body.size());
  appendLittleEndian32(result, type);
  appendLittleEndian32(result, 0);
  result.insert(result.end(), body.begin(), body.end());
  padTo32Bits(result);
  result.resize(result.size() + 4U);

  const auto totalLength = static_cast<std::uint32_t>(result.size());
  for (std::size_t index = 0; index < 4; ++index) {
    const auto value =
        static_cast<std::byte>(totalLength >> (index * 8U));
    result[4U + index] = value;
    result[result.size() - 4U + index] = value;
  }
  return result;
}

} // namespace

PcapngEncodeResult
PcapngEncoder::sectionHeader(std::string_view interfaceName,
                             std::uint32_t snapLength) {
  if (snapLength == 0) {
    return {PcapngEncodeError::invalidSnapLength, {}};
  }
  if (interfaceName.size() > std::numeric_limits<std::uint16_t>::max()) {
    return {PcapngEncodeError::packetTooLarge, {}};
  }

  std::vector<std::byte> sectionBody;
  appendLittleEndian32(sectionBody, 0x1a2b3c4dU);
  appendLittleEndian16(sectionBody, 1);
  appendLittleEndian16(sectionBody, 0);
  appendLittleEndian64(sectionBody, std::numeric_limits<std::uint64_t>::max());
  auto result = block(0x0a0d0d0aU, sectionBody);

  std::vector<std::byte> interfaceBody;
  appendLittleEndian16(interfaceBody, kRadiotapLinkType);
  appendLittleEndian16(interfaceBody, 0);
  appendLittleEndian32(interfaceBody, snapLength);

  const auto *nameBytes =
      reinterpret_cast<const std::byte *>(interfaceName.data());
  appendOption(interfaceBody, 2,
               std::span<const std::byte>(nameBytes, interfaceName.size()));
  const std::byte timestampResolution{6};
  appendOption(interfaceBody, 9,
               std::span<const std::byte>(&timestampResolution, 1));
  appendLittleEndian16(interfaceBody, 0);
  appendLittleEndian16(interfaceBody, 0);

  auto interfaceBlock = block(1, interfaceBody);
  result.insert(result.end(), interfaceBlock.begin(), interfaceBlock.end());
  return {PcapngEncodeError::none, std::move(result)};
}

PcapngEncodeResult
PcapngEncoder::enhancedPacket(std::span<const std::byte> packet,
                              std::uint64_t timestampMicroseconds,
                              std::uint32_t originalLength,
                              std::uint32_t interfaceIdentifier) {
  if (packet.size() > std::numeric_limits<std::uint32_t>::max()) {
    return {PcapngEncodeError::packetTooLarge, {}};
  }
  const auto capturedLength = static_cast<std::uint32_t>(packet.size());
  if (originalLength == 0) {
    originalLength = capturedLength;
  }
  if (originalLength < capturedLength) {
    return {PcapngEncodeError::invalidOriginalLength, {}};
  }

  std::vector<std::byte> body;
  body.reserve(20U + packet.size() + 3U);
  appendLittleEndian32(body, interfaceIdentifier);
  appendLittleEndian32(
      body, static_cast<std::uint32_t>(timestampMicroseconds >> 32U));
  appendLittleEndian32(body,
                       static_cast<std::uint32_t>(timestampMicroseconds));
  appendLittleEndian32(body, capturedLength);
  appendLittleEndian32(body, originalLength);
  body.insert(body.end(), packet.begin(), packet.end());
  padTo32Bits(body);

  return {PcapngEncodeError::none, block(6, body)};
}

} // namespace alfa
