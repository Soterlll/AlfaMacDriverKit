#pragma once

#include "Mt7921McuResponse.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <system_error>
#include <vector>

namespace alfa {

class McuResponseSource {
public:
  virtual ~McuResponseSource() = default;

  virtual std::error_code read(std::span<std::byte> destination,
                               std::size_t &transferred,
                               std::uint32_t timeoutMilliseconds) = 0;
  virtual void cancel() noexcept = 0;
};

struct OwnedMcuResponse {
  std::uint8_t eventId{0};
  std::uint8_t sequence{0};
  std::uint8_t option{0};
  std::uint8_t extendedEventId{0};
  std::vector<std::byte> payload;
};

class Mt7921McuResponseWaiter {
public:
  static constexpr std::size_t kMaximumPacketSize = 4096;
  static constexpr std::size_t kMaximumReadAttempts = 1000;
  static constexpr std::size_t kMaximumUnsolicitedReadAttempts = 100;
  static constexpr std::uint32_t kReadTimeoutMilliseconds = 10;

  explicit Mt7921McuResponseWaiter(McuResponseSource &source) noexcept;

  std::error_code wait(std::uint8_t expectedSequence,
                       OwnedMcuResponse &response);
  std::error_code waitForUnsolicited(std::uint8_t expectedEventId,
                                     OwnedMcuResponse &response);

private:
  McuResponseSource &source_;
};

} // namespace alfa
