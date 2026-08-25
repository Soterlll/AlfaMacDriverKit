#include "Mt7921UsbDmaConfigurator.hpp"

#include <cassert>
#include <string>
#include <system_error>
#include <vector>

namespace {

class FakeDmaInitialization final : public alfa::DmaInitialization {
public:
  explicit FakeDmaInitialization(std::vector<std::string> &events)
      : events_(events) {}

  std::error_code initializeCoreAndRouteEvents() override {
    ++calls;
    events_.emplace_back("dma");
    return error;
  }

  std::error_code error{};
  std::size_t calls = 0;

private:
  std::vector<std::string> &events_;
};

class FakeEndpointResetConfiguration final
    : public alfa::EndpointResetConfiguration {
public:
  explicit FakeEndpointResetConfiguration(std::vector<std::string> &events)
      : events_(events) {}

  std::error_code clearResetOptions() override {
    ++calls;
    events_.emplace_back("endpoint");
    if (failuresRemaining > 0) {
      --failuresRemaining;
      return error;
    }
    return {};
  }

  std::error_code error{};
  std::size_t calls = 0;
  std::size_t failuresRemaining = 0;

private:
  std::vector<std::string> &events_;
};

class FakeRecovery final : public alfa::WfsysRecovery {
public:
  explicit FakeRecovery(std::vector<std::string> &events) : events_(events) {}

  std::error_code reset() override {
    ++calls;
    events_.emplace_back("recovery");
    return error;
  }

  std::error_code error{};
  std::size_t calls = 0;

private:
  std::vector<std::string> &events_;
};

void testSuccessfulOrderAndSingleUse() {
  std::vector<std::string> events;
  FakeDmaInitialization dma(events);
  FakeEndpointResetConfiguration endpoint(events);
  FakeRecovery recovery(events);
  alfa::Mt7921UsbDmaConfigurator configurator(dma, endpoint, recovery);

  assert(configurator.state() == alfa::UsbDmaConfigurationState::idle);
  assert(!configurator.configure());
  assert((events == std::vector<std::string>{"dma", "endpoint"}));
  assert(configurator.state() == alfa::UsbDmaConfigurationState::complete);
  assert(configurator.configure() ==
         std::make_error_code(std::errc::operation_in_progress));
  assert(dma.calls == 1);
  assert(endpoint.calls == 1);
}

void testDmaFailureRequiresExplicitRecovery() {
  std::vector<std::string> events;
  FakeDmaInitialization dma(events);
  dma.error = std::make_error_code(std::errc::io_error);
  FakeEndpointResetConfiguration endpoint(events);
  FakeRecovery recovery(events);
  alfa::Mt7921UsbDmaConfigurator configurator(dma, endpoint, recovery);

  assert(configurator.configure() == dma.error);
  assert((events == std::vector<std::string>{"dma"}));
  assert(configurator.state() ==
         alfa::UsbDmaConfigurationState::recoveryRequired);
  assert(configurator.configure() ==
         std::make_error_code(std::errc::state_not_recoverable));
  assert(!configurator.recover());
  assert(configurator.state() == alfa::UsbDmaConfigurationState::idle);
  assert(dma.calls == 1);
  assert(endpoint.calls == 0);
  assert(recovery.calls == 1);
}

void testEndpointFailureCanRetryWithoutRepeatingDma() {
  std::vector<std::string> events;
  FakeDmaInitialization dma(events);
  FakeEndpointResetConfiguration endpoint(events);
  endpoint.error = std::make_error_code(std::errc::timed_out);
  endpoint.failuresRemaining = 1;
  FakeRecovery recovery(events);
  alfa::Mt7921UsbDmaConfigurator configurator(dma, endpoint, recovery);

  assert(configurator.configure() == endpoint.error);
  assert(configurator.state() == alfa::UsbDmaConfigurationState::dmaConfigured);
  assert(!configurator.configure());
  assert((events == std::vector<std::string>{"dma", "endpoint", "endpoint"}));
  assert(dma.calls == 1);
  assert(endpoint.calls == 2);
  assert(configurator.state() == alfa::UsbDmaConfigurationState::complete);
}

void testEndpointAttemptLimitRequiresRecovery() {
  std::vector<std::string> events;
  FakeDmaInitialization dma(events);
  FakeEndpointResetConfiguration endpoint(events);
  endpoint.error = std::make_error_code(std::errc::timed_out);
  endpoint.failuresRemaining = 2;
  FakeRecovery recovery(events);
  alfa::Mt7921UsbDmaConfigurator configurator(dma, endpoint, recovery, 2);

  assert(configurator.configure() == endpoint.error);
  assert(configurator.state() == alfa::UsbDmaConfigurationState::dmaConfigured);
  assert(configurator.configure() == endpoint.error);
  assert(configurator.state() ==
         alfa::UsbDmaConfigurationState::recoveryRequired);
  assert(!configurator.recover());
  assert(configurator.state() == alfa::UsbDmaConfigurationState::idle);
  assert(recovery.calls == 1);
}

void testRecoveryFailureIsTerminal() {
  std::vector<std::string> events;
  FakeDmaInitialization dma(events);
  dma.error = std::make_error_code(std::errc::io_error);
  FakeEndpointResetConfiguration endpoint(events);
  FakeRecovery recovery(events);
  recovery.error = std::make_error_code(std::errc::timed_out);
  alfa::Mt7921UsbDmaConfigurator configurator(dma, endpoint, recovery);

  assert(configurator.configure() == dma.error);
  assert(configurator.recover() == recovery.error);
  assert(configurator.state() == alfa::UsbDmaConfigurationState::failed);
  assert(configurator.recover() ==
         std::make_error_code(std::errc::state_not_recoverable));
}

void testRecoveryRejectedWhenNotRequired() {
  std::vector<std::string> events;
  FakeDmaInitialization dma(events);
  FakeEndpointResetConfiguration endpoint(events);
  FakeRecovery recovery(events);
  alfa::Mt7921UsbDmaConfigurator configurator(dma, endpoint, recovery);

  assert(configurator.recover() ==
         std::make_error_code(std::errc::operation_not_permitted));
  assert(recovery.calls == 0);
}

} // namespace

int main() {
  testSuccessfulOrderAndSingleUse();
  testDmaFailureRequiresExplicitRecovery();
  testEndpointFailureCanRetryWithoutRepeatingDma();
  testEndpointAttemptLimitRequiresRecovery();
  testRecoveryFailureIsTerminal();
  testRecoveryRejectedWhenNotRequired();
  return 0;
}
