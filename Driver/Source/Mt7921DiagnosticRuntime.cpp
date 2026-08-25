#include "Mt7921DiagnosticRuntime.hpp"

namespace alfa {

Mt7921DiagnosticRuntime::Mt7921DiagnosticRuntime(
    RegisterTransport &transport) noexcept
    : service_(transport), requestHandler_(service_) {}

std::error_code
Mt7921DiagnosticRuntime::handle(const DiagnosticRequestShape &request,
                                std::span<std::byte> structureOutput) {
  activeRequests_.fetch_add(1, std::memory_order_acq_rel);
  if (!acceptingRequests_.load(std::memory_order_acquire)) {
    activeRequests_.fetch_sub(1, std::memory_order_acq_rel);
    return std::make_error_code(std::errc::operation_canceled);
  }

  const auto error = requestHandler_.handle(request, structureOutput);
  activeRequests_.fetch_sub(1, std::memory_order_release);
  return error;
}

void Mt7921DiagnosticRuntime::beginShutdown() noexcept {
  acceptingRequests_.store(false, std::memory_order_release);
}

bool Mt7921DiagnosticRuntime::hasActiveRequests() const noexcept {
  return activeRequests_.load(std::memory_order_acquire) != 0;
}

} // namespace alfa
