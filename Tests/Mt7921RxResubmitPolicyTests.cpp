#include "Mt7921RxResubmitPolicy.hpp"

#include <cassert>
#include <cstdint>
#include <system_error>
#include <vector>

namespace {

void testImmediateSuccess() {
  std::size_t submissions = 0;
  std::vector<std::uint32_t> delays;
  const auto result = alfa::Mt7921RxResubmitPolicy::run(
      [&]() {
        ++submissions;
        return std::error_code{};
      },
      [&](std::uint32_t delay) { delays.push_back(delay); });

  assert(!result.error);
  assert(result.attempts == 1);
  assert(submissions == 1);
  assert(delays.empty());
}

void testRetryableFailureRecovers() {
  std::size_t submissions = 0;
  std::vector<std::uint32_t> delays;
  const auto result = alfa::Mt7921RxResubmitPolicy::run(
      [&]() {
        ++submissions;
        return submissions < 3
                   ? std::make_error_code(std::errc::io_error)
                   : std::error_code{};
      },
      [&](std::uint32_t delay) { delays.push_back(delay); });

  assert(!result.error);
  assert(result.attempts == 3);
  assert(submissions == 3);
  assert(delays.size() == alfa::Mt7921RxResubmitPolicy::kRetryDelaysMicroseconds.size());
  for (std::size_t index = 0; index < delays.size(); ++index) {
    assert(delays[index] ==
           alfa::Mt7921RxResubmitPolicy::kRetryDelaysMicroseconds[index]);
  }
}

void testPermanentRetryableFailureStopsAtLimit() {
  std::size_t submissions = 0;
  std::vector<std::uint32_t> delays;
  const auto expected = std::make_error_code(std::errc::timed_out);
  const auto result = alfa::Mt7921RxResubmitPolicy::run(
      [&]() {
        ++submissions;
        return expected;
      },
      [&](std::uint32_t delay) { delays.push_back(delay); });

  assert(result.error == expected);
  assert(result.attempts == alfa::Mt7921RxResubmitPolicy::kMaximumAttempts);
  assert(submissions == alfa::Mt7921RxResubmitPolicy::kMaximumAttempts);
  assert(delays.size() == alfa::Mt7921RxResubmitPolicy::kRetryDelaysMicroseconds.size());
  for (std::size_t index = 0; index < delays.size(); ++index) {
    assert(delays[index] ==
           alfa::Mt7921RxResubmitPolicy::kRetryDelaysMicroseconds[index]);
  }
}

void testNonRetryableFailureReturnsImmediately() {
  std::size_t submissions = 0;
  std::vector<std::uint32_t> delays;
  const auto expected = std::make_error_code(std::errc::not_connected);
  const auto result = alfa::Mt7921RxResubmitPolicy::run(
      [&]() {
        ++submissions;
        return expected;
      },
      [&](std::uint32_t delay) { delays.push_back(delay); });

  assert(result.error == expected);
  assert(result.attempts == 1);
  assert(submissions == 1);
  assert(delays.empty());
}

} // namespace

int main() {
  testImmediateSuccess();
  testRetryableFailureRecovers();
  testPermanentRetryableFailureStopsAtLimit();
  testNonRetryableFailureReturnsImmediately();
  return 0;
}
