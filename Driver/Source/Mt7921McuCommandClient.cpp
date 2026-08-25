#include "Mt7921McuCommandClient.hpp"

#include <limits>
#include <os/log.h>
#include <string>

namespace alfa {
namespace {

class OperationGuard {
public:
  explicit OperationGuard(std::atomic_flag &flag) noexcept : flag_(flag) {}
  ~OperationGuard() {
    flag_.clear(std::memory_order_release);
    flag_.notify_all();
  }

  OperationGuard(const OperationGuard &) = delete;
  OperationGuard &operator=(const OperationGuard &) = delete;

private:
  std::atomic_flag &flag_;
};

class FirmwareStatusCategory final : public std::error_category {
public:
  const char *name() const noexcept override { return "mt7921-firmware"; }

  std::string message(int status) const override {
    return "firmware command status " + std::to_string(status);
  }
};

const std::error_category &firmwareStatusCategory() noexcept {
  static const FirmwareStatusCategory category;
  return category;
}

std::uint32_t readLittleEndian32(std::span<const std::byte> bytes,
                                 std::size_t offset) noexcept {
  return std::to_integer<std::uint32_t>(bytes[offset]) |
         (std::to_integer<std::uint32_t>(bytes[offset + 1]) << 8U) |
         (std::to_integer<std::uint32_t>(bytes[offset + 2]) << 16U) |
         (std::to_integer<std::uint32_t>(bytes[offset + 3]) << 24U);
}

bool carriesUnifiedCommandStatus(Mt7921RuntimeCommand command) noexcept {
  if (command.kind != Mt7921RuntimeCommandKind::unified) {
    return false;
  }
  switch (command.identifier) {
  case 0x01: // DEV_INFO_UPDATE
  case 0x02: // BSS_INFO_UPDATE
  case 0x03: // STA_REC_UPDATE
  case 0x24: // SNIFFER
    return true;
  default:
    return false;
  }
}

std::error_code
validateRuntimeResponse(Mt7921RuntimeCommand command,
                        const OwnedMcuResponse &response) noexcept {
  if (!carriesUnifiedCommandStatus(command)) {
    return {};
  }

  constexpr std::uint8_t kUnifiedCommandResultEvent = 0x01;
  constexpr std::size_t kUnifiedCommandResultSize = 8;
  constexpr std::size_t kStatusOffset = 4;
  if (response.eventId != kUnifiedCommandResultEvent ||
      response.payload.size() < kUnifiedCommandResultSize) {
    os_log(OS_LOG_DEFAULT,
           "AlfaUsbDriver: MCU unified result malformed cid=0x%02x "
           "event=0x%02x bytes=%u",
           static_cast<unsigned>(command.identifier),
           static_cast<unsigned>(response.eventId),
           static_cast<unsigned>(response.payload.size()));
    return std::make_error_code(std::errc::bad_message);
  }

  const std::uint8_t responseIdentifier =
      std::to_integer<std::uint8_t>(response.payload[0]);
  if (responseIdentifier != command.identifier) {
    os_log(OS_LOG_DEFAULT,
           "AlfaUsbDriver: MCU unified result mismatch expected=0x%02x "
           "received=0x%02x",
           static_cast<unsigned>(command.identifier),
           static_cast<unsigned>(responseIdentifier));
    return std::make_error_code(std::errc::resource_unavailable_try_again);
  }

  const std::uint32_t status =
      readLittleEndian32(response.payload, kStatusOffset);
  if (status == 0) {
    return {};
  }
  os_log(OS_LOG_DEFAULT,
         "AlfaUsbDriver: MCU unified command rejected cid=0x%02x status=%u",
         static_cast<unsigned>(command.identifier),
         static_cast<unsigned>(status));
  if (status > static_cast<std::uint32_t>(std::numeric_limits<int>::max())) {
    return std::make_error_code(std::errc::value_too_large);
  }
  return {static_cast<int>(status), firmwareStatusCategory()};
}

} // namespace

Mt7921McuCommandClient::Mt7921McuCommandClient(
    FirmwarePacketSink &sink, McuResponseSource &responseSource) noexcept
    : sink_(sink), responseSource_(responseSource),
      responseWaiter_(responseSource) {}

std::error_code
Mt7921McuCommandClient::execute(std::uint8_t command,
                                std::span<const std::byte> payload,
                                OwnedMcuResponse &response) {
  response = {};
  if (canceled_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (operationInProgress_.test_and_set(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  OperationGuard guard{operationInProgress_};
  if (canceled_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_canceled);
  }

  const std::uint8_t sequence = nextSequence();
  const auto packet =
      Mt7921FirmwareProtocol::encodeCommand(command, sequence, payload);
  if (!packet) {
    return std::make_error_code(std::errc::message_size);
  }
  if (const std::error_code error = sink_.send(packet->route, packet->bytes)) {
    return error;
  }
  return responseWaiter_.wait(sequence, response);
}

std::error_code Mt7921McuCommandClient::executeWithoutResponse(
    std::uint8_t command, std::span<const std::byte> payload) {
  if (canceled_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (operationInProgress_.test_and_set(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  OperationGuard guard{operationInProgress_};
  if (canceled_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_canceled);
  }

  const auto packet =
      Mt7921FirmwareProtocol::encodeCommand(command, nextSequence(), payload);
  if (!packet) {
    return std::make_error_code(std::errc::message_size);
  }
  return sink_.send(packet->route, packet->bytes);
}

std::error_code
Mt7921McuCommandClient::sendScatter(std::span<const std::byte> firmware) {
  if (canceled_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (operationInProgress_.test_and_set(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  OperationGuard guard{operationInProgress_};
  if (canceled_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_canceled);
  }

  const auto packet = Mt7921FirmwareProtocol::encodeScatter(firmware);
  if (!packet) {
    return std::make_error_code(std::errc::message_size);
  }
  (void)nextSequence();
  return sink_.send(packet->route, packet->bytes);
}

std::error_code
Mt7921McuCommandClient::executeRuntime(Mt7921RuntimeCommand command,
                                       std::span<const std::byte> payload,
                                       OwnedMcuResponse *response) {
  if (response != nullptr) {
    *response = {};
  }
  if (canceled_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (operationInProgress_.test_and_set(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  OperationGuard guard{operationInProgress_};
  if (canceled_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_canceled);
  }

  const std::uint8_t sequence = nextSequence();
  const auto packet = Mt7921FirmwareProtocol::encodeRuntimeCommand(
      command, sequence, payload, response != nullptr);
  if (!packet) {
    return std::make_error_code(std::errc::message_size);
  }
  if (const std::error_code error = sink_.send(packet->route, packet->bytes)) {
    return error;
  }
  if (response == nullptr) {
    return {};
  }
  if (const auto error = responseWaiter_.wait(sequence, *response)) {
    return error;
  }
  return validateRuntimeResponse(command, *response);
}

std::error_code Mt7921McuCommandClient::executeRuntimeAndWaitForUnsolicited(
    Mt7921RuntimeCommand command, std::span<const std::byte> payload,
    std::uint8_t expectedEventId, OwnedMcuResponse &event) {
  event = {};
  if (canceled_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (operationInProgress_.test_and_set(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  OperationGuard guard{operationInProgress_};
  if (canceled_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_canceled);
  }

  const auto packet = Mt7921FirmwareProtocol::encodeRuntimeCommand(
      command, nextSequence(), payload, false);
  if (!packet) {
    return std::make_error_code(std::errc::message_size);
  }
  if (const std::error_code error = sink_.send(packet->route, packet->bytes)) {
    return error;
  }
  return responseWaiter_.waitForUnsolicited(expectedEventId, event);
}

void Mt7921McuCommandClient::cancel() noexcept {
  canceled_.store(true, std::memory_order_release);
  sink_.cancel();
  responseSource_.cancel();
  while (operationInProgress_.test(std::memory_order_acquire)) {
    operationInProgress_.wait(true, std::memory_order_acquire);
  }
}

std::uint8_t Mt7921McuCommandClient::nextSequence() noexcept {
  sequence_ = static_cast<std::uint8_t>((sequence_ + 1) & 0x0fU);
  if (sequence_ == 0) {
    sequence_ = 1;
  }
  return sequence_;
}

} // namespace alfa
