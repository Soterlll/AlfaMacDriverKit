#include "Mt7921BluetoothUsbTransport.hpp"

#include <cassert>
#include <cstddef>
#include <optional>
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

class FakeUsbIo final : public alfa::Mt7921BluetoothUsbIo {
public:
  bool outputResult{true};
  std::optional<std::vector<std::byte>> inputPacket;
  std::optional<alfa::Mt7921BluetoothUsbControlRequest> outputRequest;
  std::optional<alfa::Mt7921BluetoothUsbControlRequest> inputRequest;
  std::vector<std::byte> outputData;

  bool controlOut(const alfa::Mt7921BluetoothUsbControlRequest &request,
                  std::span<const std::byte> data) override {
    outputRequest = request;
    outputData.assign(data.begin(), data.end());
    return outputResult;
  }

  std::optional<std::vector<std::byte>>
  controlIn(const alfa::Mt7921BluetoothUsbControlRequest &request) override {
    inputRequest = request;
    return inputPacket;
  }
};

} // namespace

int main() {
  const auto wmtCommand = alfa::Mt7921BluetoothWmt::makeCommand(
      alfa::Mt7921BluetoothWmtOperation::patchDownload, 1, bytes({0xaa, 0xbb}));
  assert(wmtCommand.has_value());
  assert(*wmtCommand ==
         bytes({0x6f, 0xfc, 0x07, 0x01, 0x01, 0x03, 0x00, 0x01, 0xaa, 0xbb}));

  const std::vector<std::byte> excessiveWmtData(251);
  assert(!alfa::Mt7921BluetoothWmt::makeCommand(
      alfa::Mt7921BluetoothWmtOperation::patchDownload, 1, excessiveWmtData));

  const auto wmtEvent = alfa::Mt7921BluetoothWmt::parseEvent(
      bytes({0xe4, 0x05, 0x02, 0x01, 0x01, 0x00, 0x02}));
  assert(wmtEvent.has_value());
  assert(wmtEvent->direction == 2);
  assert(wmtEvent->operation ==
         alfa::Mt7921BluetoothWmtOperation::patchDownload);
  assert(wmtEvent->flag == 2);
  assert(wmtEvent->data.empty());
  assert(!alfa::Mt7921BluetoothWmt::parseEvent(
      bytes({0xe4, 0x05, 0x02, 0x01, 0x02, 0x00, 0x02})));

  FakeUsbIo io;
  alfa::Mt7921BluetoothUsbTransport transport(io);
  assert(transport.sendWmtCommand(
      alfa::Mt7921BluetoothWmtOperation::functionControl, 0, bytes({0x01})));
  assert(io.outputRequest.has_value());
  assert(io.outputRequest->requestType == 0x20);
  assert(io.outputRequest->request == 0);
  assert(io.outputRequest->value == 0);
  assert(io.outputRequest->index == 0);
  assert(io.outputRequest->length == io.outputData.size());
  assert(io.outputData ==
         bytes({0x6f, 0xfc, 0x06, 0x01, 0x06, 0x02, 0x00, 0x00, 0x01}));

  assert(!transport.sendHciCommand(bytes({0x03, 0x0c, 0x01})));
  io.outputResult = false;
  assert(!transport.sendWmtCommand(
      alfa::Mt7921BluetoothWmtOperation::functionControl, 0, bytes({0x01})));

  io.inputPacket = bytes({0xe4, 0x05, 0x02, 0x01, 0x01, 0x00, 0x02});
  const auto receivedEvent = transport.receiveWmtEvent();
  assert(receivedEvent.has_value());
  assert(io.inputRequest.has_value());
  assert(io.inputRequest->requestType == 0xc0);
  assert(io.inputRequest->request == 1);
  assert(io.inputRequest->value == 48);
  assert(io.inputRequest->index == 0);
  assert(io.inputRequest->length == 64);

  io.inputPacket = std::vector<std::byte>(65);
  assert(!transport.receiveWmtEvent());
  io.inputPacket = std::nullopt;
  assert(!transport.receiveWmtEvent());

  io.inputPacket = bytes({0x61, 0x79, 0x00, 0x00});
  const auto deviceIdentifier = transport.readRegister(0x70010200);
  assert(deviceIdentifier == 0x00007961);
  assert(io.inputRequest->requestType == 0xc0);
  assert(io.inputRequest->request == 0x63);
  assert(io.inputRequest->value == 0x7001);
  assert(io.inputRequest->index == 0x0200);
  assert(io.inputRequest->length == 4);

  io.inputPacket = bytes({0x01, 0x00, 0x01, 0x00});
  const auto endpointReset = transport.readUhwRegister(0x74011890);
  assert(endpointReset == 0x00010001);
  assert(io.inputRequest->requestType == 0xde);
  assert(io.inputRequest->request == 0x01);
  assert(io.inputRequest->value == 0x7401);
  assert(io.inputRequest->index == 0x1890);

  io.outputResult = true;
  assert(transport.writeUhwRegister(0x74011890, 0x00010001));
  assert(io.outputRequest->requestType == 0x5e);
  assert(io.outputRequest->request == 0x02);
  assert(io.outputRequest->value == 0x7401);
  assert(io.outputRequest->index == 0x1890);
  assert(io.outputRequest->length == 4);
  assert(io.outputData == bytes({0x01, 0x00, 0x01, 0x00}));

  io.inputPacket = bytes({0x61, 0x79, 0x00});
  assert(!transport.readRegister(0x70010200));
  return 0;
}
