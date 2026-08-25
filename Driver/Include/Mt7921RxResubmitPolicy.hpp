#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <system_error>

namespace alfa {

struct Mt7921RxResubmitResult {
  std::error_code error{};
  std::size_t attempts{0};
};

class Mt7921RxResubmitPolicy final {
public:
  static constexpr std::size_t kMaximumAttempts = 3;
  static constexpr std::array<std::uint32_t, kMaximumAttempts - 1>
      kRetryDelaysMicroseconds{250, 1000};

  static bool isRetryable(const std::error_code &error) noexcept {
    return error == std::errc::timed_out ||
           error == std::errc::io_error ||
           error == std::errc::resource_unavailable_try_again ||
           error == std::errc::device_or_resource_busy ||
           error == std::errc::no_buffer_space;
  }

  template <typename Submit, typename Wait>
  static Mt7921RxResubmitResult run(Submit &&submit, Wait &&wait) noexcept {
    for (std::size_t attempt = 0; attempt < kMaximumAttempts; ++attempt) {
      const std::error_code error = submit();
      if (!error) {
        return {{}, attempt + 1};
      }
      if (!isRetryable(error) || attempt + 1 == kMaximumAttempts) {
        return {error, attempt + 1};
      }
      wait(kRetryDelaysMicroseconds[attempt]);
    }
    return {std::make_error_code(std::errc::io_error), kMaximumAttempts};
  }
};

} // namespace alfa
