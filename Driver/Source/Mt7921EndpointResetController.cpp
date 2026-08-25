#include "Mt7921EndpointResetController.hpp"

#include <cstdint>

namespace alfa {
namespace {

constexpr std::uint32_t kEndpointResetOptions = 0x74011890;
constexpr std::uint32_t kOutEndpointResetMask = 0x000003f0;
constexpr std::uint32_t kInEndpointResetMask = 0x00700000;

} // namespace

Mt7921EndpointResetController::Mt7921EndpointResetController(
    UhwRegisterTransport &transport) noexcept
    : transport_(transport) {}

std::error_code Mt7921EndpointResetController::clearResetOptions() {
  std::uint32_t value = 0;
  if (const auto error =
          transport_.readUhwRegister(kEndpointResetOptions, value)) {
    return error;
  }

  value &= ~(kOutEndpointResetMask | kInEndpointResetMask);
  return transport_.writeUhwRegister(kEndpointResetOptions, value);
}

} // namespace alfa
