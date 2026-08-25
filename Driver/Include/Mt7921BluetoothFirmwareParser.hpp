#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace alfa {

struct Mt7921BluetoothFirmwareSection {
  std::size_t descriptorOffset;
  std::size_t dataOffset;
  std::uint32_t sectionSize;
  std::uint32_t downloadAddress;
  std::uint32_t downloadSize;
  std::uint32_t keyIndex;
  std::uint32_t alignment;
  std::uint32_t sectionType;
  std::uint32_t downloadModeCrcType;
  std::uint32_t crc;
  bool downloadable;
};

struct Mt7921BluetoothFirmwareImage {
  std::array<std::byte, 16> buildTime;
  std::array<std::byte, 4> platform;
  std::uint16_t hardwareVersion;
  std::uint16_t softwareVersion;
  std::uint32_t magic;
  std::uint32_t patchVersion;
  std::uint32_t subsystem;
  std::uint32_t featureOptions;
  std::vector<Mt7921BluetoothFirmwareSection> sections;
};

class Mt7921BluetoothFirmwareParser {
public:
  static constexpr std::size_t downloadMetadataSize = 53;

  static std::optional<Mt7921BluetoothFirmwareImage>
  parse(std::span<const std::byte> firmware);

  static std::optional<std::array<std::byte, downloadMetadataSize>>
  makeDownloadMetadata(std::span<const std::byte> firmware,
                       const Mt7921BluetoothFirmwareSection &section) noexcept;
};

} // namespace alfa
