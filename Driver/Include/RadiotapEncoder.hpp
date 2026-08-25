#pragma once

#include "Mt7921UsbRxParser.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace alfa {

enum class RadiotapEncodeError : std::uint8_t {
  none,
  invalidChannel,
  frameTooLarge,
};

struct RadiotapEncodeResult {
  RadiotapEncodeError error{RadiotapEncodeError::none};
  std::vector<std::byte> packet;

  explicit operator bool() const noexcept {
    return error == RadiotapEncodeError::none;
  }
};

class RadiotapEncoder {
public:
  static constexpr std::size_t kMaximumFrameSize = 65'535;

  static std::optional<std::uint16_t>
  channelFrequencyMHz(Channel channel) noexcept;

  static RadiotapEncodeResult
  encode(const Mt7921RxFrameView &frame);
};

} // namespace alfa
