#pragma once

#include "Mt7921DiagnosticRequestHandler.hpp"
#include "Mt7921DiagnosticService.hpp"
#include "RegisterTransport.hpp"

#include <atomic>
#include <cstddef>
#include <span>
#include <system_error>

namespace alfa {

class Mt7921DiagnosticRuntime final {
public:
  explicit Mt7921DiagnosticRuntime(RegisterTransport &transport) noexcept;

  std::error_code handle(const DiagnosticRequestShape &request,
                         std::span<std::byte> structureOutput);
  void beginShutdown() noexcept;
  bool hasActiveRequests() const noexcept;

private:
  Mt7921DiagnosticService service_;
  Mt7921DiagnosticRequestHandler requestHandler_;
  std::atomic<bool> acceptingRequests_{true};
  std::atomic<std::size_t> activeRequests_{0};
};

} // namespace alfa
