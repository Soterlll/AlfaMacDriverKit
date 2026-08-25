#include "Mt7921BluetoothHci.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <vector>

namespace {

std::vector<std::byte> bytes(std::initializer_list<unsigned int> values) {
  std::vector<std::byte> result;
  result.reserve(values.size());
  for (const unsigned int value : values) {
    result.push_back(static_cast<std::byte>(value));
  }
  return result;
}

} // namespace

int main() {
  assert(alfa::Mt7921BluetoothHci::makeResetCommand() ==
         bytes({0x03, 0x0c, 0x00}));
  assert(alfa::Mt7921BluetoothHci::makeSetEventMaskCommand() ==
         bytes({0x01, 0x0c, 0x08, 0xff, 0xe0, 0xe4, 0x0c, 0x06, 0x58, 0x3f,
                0x3c}));
  assert(alfa::Mt7921BluetoothHci::makeLeSetEventMaskCommand() ==
         bytes({0x01, 0x20, 0x08, 0xdf, 0x1b, 0x00, 0x00, 0x00, 0x00, 0x00,
                0x00}));
  assert(alfa::Mt7921BluetoothHci::makeReadLocalVersionCommand() ==
         bytes({0x01, 0x10, 0x00}));
  assert(alfa::Mt7921BluetoothHci::makeReadBdAddressCommand() ==
         bytes({0x09, 0x10, 0x00}));

  const auto vendorCommand = alfa::Mt7921BluetoothHci::makeCommand(
      0xfc6f, std::array{std::byte{1}, std::byte{2}});
  assert(vendorCommand.has_value());
  assert(*vendorCommand == bytes({0x6f, 0xfc, 0x02, 0x01, 0x02}));
  assert(alfa::Mt7921BluetoothHci::commandOpcode(*vendorCommand) == 0xfc6f);
  assert(!alfa::Mt7921BluetoothHci::commandOpcode(
      bytes({0x6f, 0xfc, 0x03, 0x01, 0x02})));
  assert(!alfa::Mt7921BluetoothHci::commandOpcode(bytes({0x6f, 0xfc})));

  assert(alfa::Mt7921BluetoothHci::isAclPacket(
      bytes({0x01, 0x20, 0x03, 0x00, 0xaa, 0xbb, 0xcc})));
  assert(!alfa::Mt7921BluetoothHci::isAclPacket(
      bytes({0x01, 0x20, 0x04, 0x00, 0xaa, 0xbb, 0xcc})));
  assert(!alfa::Mt7921BluetoothHci::isAclPacket(
      bytes({0x01, 0x20, 0x00})));

  const std::vector<std::byte> excessiveParameters(256);
  assert(!alfa::Mt7921BluetoothHci::makeCommand(0xfc6f, excessiveParameters));

  const auto resetComplete = alfa::Mt7921BluetoothHci::parseEvent(
      bytes({0x0e, 0x04, 0x01, 0x03, 0x0c, 0x00}));
  assert(resetComplete.has_value());
  assert(resetComplete->kind ==
         alfa::Mt7921BluetoothHciEventKind::commandComplete);
  assert(resetComplete->availableCommandPackets == 1);
  assert(resetComplete->opcode == alfa::Mt7921BluetoothHci::resetOpcode);
  assert(resetComplete->status == 0);
  assert(resetComplete->parameters.empty());

  const auto commandStatus = alfa::Mt7921BluetoothHci::parseEvent(
      bytes({0x0f, 0x04, 0x0c, 0x01, 0x03, 0x0c}));
  assert(commandStatus.has_value());
  assert(commandStatus->kind ==
         alfa::Mt7921BluetoothHciEventKind::commandStatus);
  assert(commandStatus->availableCommandPackets == 1);
  assert(commandStatus->opcode == alfa::Mt7921BluetoothHci::resetOpcode);
  assert(commandStatus->status == 0x0c);

  const auto localVersionEvent = alfa::Mt7921BluetoothHci::parseEvent(
      bytes({0x0e, 0x0c, 0x01, 0x01, 0x10, 0x00, 0x0d, 0x34, 0x12, 0x0d, 0x46,
             0x00, 0x78, 0x56}));
  assert(localVersionEvent.has_value());
  const auto localVersion =
      alfa::Mt7921BluetoothHci::parseLocalVersion(*localVersionEvent);
  assert(localVersion.has_value());
  assert(localVersion->hciVersion == 0x0d);
  assert(localVersion->hciRevision == 0x1234);
  assert(localVersion->lmpVersion == 0x0d);
  assert(localVersion->manufacturer == 0x0046);
  assert(localVersion->lmpSubversion == 0x5678);

  const auto addressEvent = alfa::Mt7921BluetoothHci::parseEvent(
      bytes({0x0e, 0x0a, 0x01, 0x09, 0x10, 0x00, 0x66, 0x55, 0x44, 0x33, 0x22,
             0x11}));
  assert(addressEvent.has_value());
  const auto address = alfa::Mt7921BluetoothHci::parseBdAddress(*addressEvent);
  assert(address.has_value());
  assert(address->littleEndian ==
         (std::array{std::byte{0x66}, std::byte{0x55}, std::byte{0x44},
                     std::byte{0x33}, std::byte{0x22}, std::byte{0x11}}));

  const auto otherEvent =
      alfa::Mt7921BluetoothHci::parseEvent(bytes({0xff, 0x02, 0xaa, 0xbb}));
  assert(otherEvent.has_value());
  assert(otherEvent->kind == alfa::Mt7921BluetoothHciEventKind::other);
  assert(otherEvent->parameters == bytes({0xaa, 0xbb}));

  assert(!alfa::Mt7921BluetoothHci::parseEvent(bytes({0x0e})));
  assert(!alfa::Mt7921BluetoothHci::parseEvent(
      bytes({0x0e, 0x04, 0x01, 0x03, 0x0c})));
  assert(!alfa::Mt7921BluetoothHci::parseEvent(
      bytes({0x0e, 0x03, 0x01, 0x03, 0x0c})));
  assert(!alfa::Mt7921BluetoothHci::parseEvent(
      bytes({0x0f, 0x03, 0x00, 0x01, 0x03})));

  auto failedVersionEvent = *localVersionEvent;
  failedVersionEvent.status = 1;
  assert(!alfa::Mt7921BluetoothHci::parseLocalVersion(failedVersionEvent));
  assert(!alfa::Mt7921BluetoothHci::parseBdAddress(*localVersionEvent));
  return 0;
}
