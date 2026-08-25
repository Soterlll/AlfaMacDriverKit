#pragma once

#include "UhwRegisterTransport.hpp"

#include <system_error>

namespace alfa {

class EndpointResetConfiguration {
public:
  virtual ~EndpointResetConfiguration() = default;
  virtual std::error_code clearResetOptions() = 0;
};

class Mt7921EndpointResetController final : public EndpointResetConfiguration {
public:
  explicit Mt7921EndpointResetController(
      UhwRegisterTransport &transport) noexcept;

  std::error_code clearResetOptions() override;

private:
  UhwRegisterTransport &transport_;
};

} // namespace alfa
