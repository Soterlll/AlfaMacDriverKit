#pragma once

#include "Mt7921EndpointResetController.hpp"
#include "UhwRegisterTransport.hpp"

#include <cstddef>
#include <system_error>

namespace alfa {

class WfsysRecovery {
public:
  virtual ~WfsysRecovery() = default;
  virtual std::error_code reset() = 0;
};

class Mt7921WfsysResetController final : public WfsysRecovery {
public:
  Mt7921WfsysResetController(
      UhwRegisterTransport &transport,
      EndpointResetConfiguration &endpointResetConfiguration,
      std::size_t maximumStatusPolls = 20) noexcept;

  std::error_code reset() override;

private:
  UhwRegisterTransport &transport_;
  EndpointResetConfiguration &endpointResetConfiguration_;
  std::size_t maximumStatusPolls_;
};

} // namespace alfa
