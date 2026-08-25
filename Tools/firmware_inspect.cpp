#include "FirmwareDownloadPlan.hpp"
#include "FirmwareParser.hpp"
#include "Mt7921BluetoothFirmwareDownloadPlan.hpp"
#include "Mt7921BluetoothFirmwareParser.hpp"

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string_view>
#include <vector>

namespace {

constexpr std::uintmax_t kMaximumFirmwareSize = 16 * 1024 * 1024;

std::vector<std::byte> readFile(const std::filesystem::path &path) {
  std::error_code error;
  const std::uintmax_t size = std::filesystem::file_size(path, error);
  if (error || size == 0 || size > kMaximumFirmwareSize) {
    return {};
  }

  std::vector<std::byte> data(static_cast<std::size_t>(size));
  std::ifstream input(path, std::ios::binary);
  if (!input.read(reinterpret_cast<char *>(data.data()),
                  static_cast<std::streamsize>(data.size()))) {
    return {};
  }
  return data;
}

int inspectBluetoothFirmware(std::span<const std::byte> data) {
  const auto image = alfa::Mt7921BluetoothFirmwareParser::parse(data);
  if (!image) {
    std::cerr << "firmware validation failed\n";
    return 1;
  }

  const auto plan =
      alfa::Mt7921BluetoothFirmwareDownloadPlan::create(*image, data.size());
  if (!plan) {
    std::cerr << "firmware download plan validation failed\n";
    return 1;
  }

  std::cout << "size=" << data.size() << " hardware_version=0x" << std::hex
            << image->hardwareVersion << " software_version=0x"
            << image->softwareVersion << std::dec
            << " sections=" << image->sections.size()
            << " downloadable_sections=" << plan->sections.size()
            << " download_bytes=" << plan->totalBytes
            << " chunks=" << plan->totalChunks << '\n';
  for (std::size_t index = 0; index < image->sections.size(); ++index) {
    const auto &section = image->sections[index];
    std::cout << "section=" << index << " offset=" << section.dataOffset
              << " address=0x" << std::hex << section.downloadAddress
              << std::dec << " size=" << section.sectionSize
              << " download_size=" << section.downloadSize
              << " downloadable=" << section.downloadable << '\n';
  }
  return 0;
}

} // namespace

int main(int argc, char **argv) {
  if (argc != 3) {
    std::cerr << "usage: firmware_inspect <patch|ram|bluetooth> <file>\n";
    return 2;
  }

  const std::vector<std::byte> data = readFile(argv[2]);
  if (data.empty()) {
    std::cerr << "unable to read firmware file safely\n";
    return 2;
  }

  const std::string_view kind = argv[1];
  if (kind == "bluetooth") {
    return inspectBluetoothFirmware(data);
  }

  std::optional<alfa::FirmwareImage> image;
  if (kind == "patch") {
    image = alfa::FirmwareParser::parseRomPatch(data);
  } else if (kind == "ram") {
    image = alfa::FirmwareParser::parseWmRam(data);
  } else {
    std::cerr << "unknown firmware kind\n";
    return 2;
  }

  if (!image) {
    std::cerr << "firmware validation failed\n";
    return 1;
  }

  const auto plan = alfa::FirmwareDownloadPlan::create(*image, data.size());
  if (!plan) {
    std::cerr << "firmware download plan validation failed\n";
    return 1;
  }

  std::cout << "size=" << data.size() << " regions=" << image->regions.size()
            << " download_bytes=" << plan->totalBytes
            << " chunks=" << plan->totalChunks << '\n';
  for (std::size_t index = 0; index < image->regions.size(); ++index) {
    const alfa::FirmwareRegion &region = image->regions[index];
    std::cout << "region=" << index << " offset=" << region.dataOffset
              << " address=0x" << std::hex << region.targetAddress << std::dec
              << " length=" << region.length
              << " downloadable=" << region.downloadable << '\n';
  }
  return 0;
}
