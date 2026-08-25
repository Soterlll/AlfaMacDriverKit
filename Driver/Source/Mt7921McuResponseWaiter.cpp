#include "Mt7921McuResponseWaiter.hpp"

namespace alfa {

Mt7921McuResponseWaiter::Mt7921McuResponseWaiter(
    McuResponseSource &source) noexcept
    : source_(source) {}

std::error_code Mt7921McuResponseWaiter::wait(std::uint8_t expectedSequence,
                                              OwnedMcuResponse &response) {
  response = {};
  if (expectedSequence == 0 || expectedSequence > 15) {
    return std::make_error_code(std::errc::invalid_argument);
  }

  std::vector<std::byte> buffer(kMaximumPacketSize);
  for (std::size_t attempt = 0; attempt < kMaximumReadAttempts; ++attempt) {
    std::size_t transferred = 0;
    const std::error_code error =
        source_.read(buffer, transferred, kReadTimeoutMilliseconds);
    if (error == std::make_error_code(std::errc::timed_out)) {
      continue;
    }
    if (error) {
      return error;
    }
    if (transferred > buffer.size()) {
      return std::make_error_code(std::errc::message_size);
    }

    const McuResponse parsed = Mt7921McuResponseParser::parse(
        std::span<const std::byte>{buffer.data(), transferred},
        expectedSequence);
    switch (parsed.disposition) {
    case McuResponseDisposition::unrelatedPacket:
    case McuResponseDisposition::sequenceMismatch:
      continue;
    case McuResponseDisposition::malformed:
      return std::make_error_code(std::errc::bad_message);
    case McuResponseDisposition::firmwareCoredump:
      return std::make_error_code(std::errc::state_not_recoverable);
    case McuResponseDisposition::matched:
      response.eventId = parsed.eventId;
      response.sequence = parsed.sequence;
      response.option = parsed.option;
      response.extendedEventId = parsed.extendedEventId;
      response.payload.assign(parsed.payload.begin(), parsed.payload.end());
      return {};
    }
  }
  return std::make_error_code(std::errc::timed_out);
}

std::error_code
Mt7921McuResponseWaiter::waitForUnsolicited(std::uint8_t expectedEventId,
                                            OwnedMcuResponse &response) {
  response = {};
  std::vector<std::byte> buffer(kMaximumPacketSize);
  for (std::size_t attempt = 0; attempt < kMaximumUnsolicitedReadAttempts;
       ++attempt) {
    std::size_t transferred = 0;
    const std::error_code error =
        source_.read(buffer, transferred, kReadTimeoutMilliseconds);
    if (error == std::make_error_code(std::errc::timed_out)) {
      continue;
    }
    if (error) {
      return error;
    }
    if (transferred > buffer.size()) {
      return std::make_error_code(std::errc::message_size);
    }

    const McuResponse parsed = Mt7921McuResponseParser::parseUnsolicited(
        std::span<const std::byte>{buffer.data(), transferred},
        expectedEventId);
    switch (parsed.disposition) {
    case McuResponseDisposition::unrelatedPacket:
    case McuResponseDisposition::sequenceMismatch:
      continue;
    case McuResponseDisposition::malformed:
      return std::make_error_code(std::errc::bad_message);
    case McuResponseDisposition::firmwareCoredump:
      return std::make_error_code(std::errc::state_not_recoverable);
    case McuResponseDisposition::matched:
      response.eventId = parsed.eventId;
      response.sequence = parsed.sequence;
      response.option = parsed.option;
      response.extendedEventId = parsed.extendedEventId;
      response.payload.assign(parsed.payload.begin(), parsed.payload.end());
      return {};
    }
  }
  return std::make_error_code(std::errc::timed_out);
}

} // namespace alfa
