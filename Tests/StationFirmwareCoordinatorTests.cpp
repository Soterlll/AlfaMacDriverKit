#include "StationFirmwareCoordinator.hpp"

#include <cassert>
#include <string_view>
#include <system_error>
#include <vector>

namespace {

constexpr alfa::MacAddress kStation{{0x02, 0x11, 0x22, 0x33, 0x44, 0x55}};
constexpr alfa::MacAddress kBssid{{0x10, 0x20, 0x30, 0x40, 0x50, 0x60}};

alfa::StationFirmwareTarget target() {
  return {
      .channel = {6, alfa::RadioBand::band2GHz},
      .stationAddress = kStation,
      .bssid = kBssid,
      .beaconInterval = 100,
      .dtimPeriod = 2,
      .qosEnabled = true,
  };
}

class MockBackend final : public alfa::StationFirmwareBackend {
public:
  std::error_code prepareBss(const alfa::StationFirmwareTarget &) override {
    calls.emplace_back("prepareBss");
    return prepareBssError;
  }

  std::error_code preparePeers(const alfa::StationFirmwareTarget &) override {
    calls.emplace_back("preparePeers");
    return preparePeersError;
  }

  std::error_code
  activateAssociation(const alfa::StationFirmwareTarget &,
                      std::uint16_t associationIdentifier) override {
    calls.emplace_back("activateAssociation");
    lastAssociationIdentifier = associationIdentifier;
    return activateError;
  }

  std::error_code
  deactivateAssociation(const alfa::StationFirmwareTarget &) override {
    calls.emplace_back("deactivateAssociation");
    return deactivateError;
  }

  std::error_code removePeers(const alfa::StationFirmwareTarget &) override {
    calls.emplace_back("removePeers");
    return removePeersError;
  }

  std::error_code removeBss(const alfa::StationFirmwareTarget &) override {
    calls.emplace_back("removeBss");
    return removeBssError;
  }

  std::error_code
  configureBlockAck(const alfa::StationFirmwareTarget &,
                    std::uint16_t associationIdentifier,
                    alfa::StationBlockAckConfiguration configuration) override {
    calls.emplace_back("configureBlockAck");
    lastAssociationIdentifier = associationIdentifier;
    lastBlockAckConfiguration = configuration;
    return blockAckError;
  }

  std::vector<std::string_view> calls;
  std::uint16_t lastAssociationIdentifier{};
  alfa::StationBlockAckConfiguration lastBlockAckConfiguration{};
  std::error_code prepareBssError;
  std::error_code preparePeersError;
  std::error_code activateError;
  std::error_code deactivateError;
  std::error_code removePeersError;
  std::error_code removeBssError;
  std::error_code blockAckError;
};

} // namespace

int main() {
  {
    MockBackend backend;
    alfa::StationFirmwareCoordinator coordinator{backend};
    assert(!coordinator.prepare(target()));
    assert(coordinator.status().state ==
           alfa::StationFirmwareState::peersPrepared);
    assert(coordinator.prepare(target()) == std::errc::operation_in_progress);
    assert(coordinator.activate(0) == std::errc::invalid_argument);
    assert(coordinator.activate(2008) == std::errc::invalid_argument);
    assert(!coordinator.activate(42));
    const auto active = coordinator.status();
    assert(active.state == alfa::StationFirmwareState::active);
    assert(active.associationIdentifier == 42);
    assert(active.transactionSequence == 1);

    const alfa::StationBlockAckConfiguration blockAck{
        .direction = alfa::StationBlockAckDirection::receive,
        .trafficIdentifier = 3,
        .startingSequenceNumber = 17,
        .windowSize = 256,
        .amsdu = true,
        .enabled = true,
    };
    assert(!coordinator.configureBlockAck(blockAck));
    assert(backend.lastAssociationIdentifier == 42);
    assert(backend.lastBlockAckConfiguration.windowSize == 256);
    assert(backend.lastBlockAckConfiguration.amsdu);
    auto oversizedBlockAck = blockAck;
    oversizedBlockAck.windowSize = 257;
    assert(coordinator.configureBlockAck(oversizedBlockAck) ==
           std::errc::operation_not_permitted);

    assert(!coordinator.cleanup());
    assert((backend.calls == std::vector<std::string_view>{
                                 "prepareBss",
                                 "preparePeers",
                                 "activateAssociation",
                                 "configureBlockAck",
                                 "deactivateAssociation",
                                 "removePeers",
                                 "removeBss",
                             }));
    assert(coordinator.status().state == alfa::StationFirmwareState::idle);
  }

  {
    MockBackend backend;
    backend.prepareBssError = std::make_error_code(std::errc::io_error);
    alfa::StationFirmwareCoordinator coordinator{backend};
    assert(coordinator.prepare(target()) == backend.prepareBssError);
    assert((backend.calls == std::vector<std::string_view>{
                                 "prepareBss",
                                 "removeBss",
                             }));
    assert(coordinator.status().state == alfa::StationFirmwareState::idle);
  }

  {
    MockBackend backend;
    backend.prepareBssError = std::make_error_code(std::errc::io_error);
    backend.removeBssError =
        std::make_error_code(std::errc::device_or_resource_busy);
    alfa::StationFirmwareCoordinator coordinator{backend};
    assert(coordinator.prepare(target()) == backend.removeBssError);
    assert(coordinator.status().state ==
           alfa::StationFirmwareState::recoveryRequired);
    backend.prepareBssError = {};
    backend.removeBssError = {};
    assert(!coordinator.cleanup());
    assert(coordinator.status().state == alfa::StationFirmwareState::idle);
  }

  {
    MockBackend backend;
    backend.preparePeersError = std::make_error_code(std::errc::io_error);
    alfa::StationFirmwareCoordinator coordinator{backend};
    assert(coordinator.prepare(target()) == backend.preparePeersError);
    assert((backend.calls == std::vector<std::string_view>{
                                 "prepareBss",
                                 "preparePeers",
                                 "removeBss",
                             }));
    assert(coordinator.status().state == alfa::StationFirmwareState::idle);
  }

  {
    MockBackend backend;
    backend.preparePeersError = std::make_error_code(std::errc::io_error);
    backend.removeBssError =
        std::make_error_code(std::errc::device_or_resource_busy);
    alfa::StationFirmwareCoordinator coordinator{backend};
    assert(coordinator.prepare(target()) == backend.removeBssError);
    assert(coordinator.status().state ==
           alfa::StationFirmwareState::recoveryRequired);
    backend.removeBssError = {};
    assert(!coordinator.cleanup());
    assert(coordinator.status().state == alfa::StationFirmwareState::idle);
  }

  {
    MockBackend backend;
    alfa::StationFirmwareCoordinator coordinator{backend};
    auto fiveGHz = target();
    fiveGHz.channel = {36, alfa::RadioBand::band5GHz};
    assert(!coordinator.prepare(fiveGHz));
    assert(!coordinator.cleanup());
    backend.calls.clear();

    auto invalid = target();
    invalid.channel = {35, alfa::RadioBand::band5GHz};
    assert(coordinator.prepare(invalid) == std::errc::invalid_argument);
    invalid = target();
    invalid.bssid = invalid.stationAddress;
    assert(coordinator.prepare(invalid) == std::errc::invalid_argument);
    assert(backend.calls.empty());

    assert(!coordinator.prepare(target()));
    assert(!coordinator.beginShutdown());
    assert(coordinator.status().shuttingDown);
    assert(coordinator.prepare(target()) == std::errc::operation_canceled);
  }

  {
    MockBackend backend;
    alfa::StationFirmwareCoordinator coordinator{backend};
    assert(!coordinator.prepare(target()));
    assert(!coordinator.activate(42));
    backend.deactivateError =
        std::make_error_code(std::errc::device_or_resource_busy);
    assert(coordinator.cleanup() == backend.deactivateError);
    assert(backend.calls.back() == "deactivateAssociation");
    assert(coordinator.status().state ==
           alfa::StationFirmwareState::recoveryRequired);

    backend.deactivateError = {};
    backend.removePeersError = std::make_error_code(std::errc::io_error);
    assert(coordinator.cleanup() == backend.removePeersError);
    assert(backend.calls.back() == "removePeers");
    assert(coordinator.status().state ==
           alfa::StationFirmwareState::recoveryRequired);

    backend.removePeersError = {};
    assert(!coordinator.cleanup());
    assert(coordinator.status().state == alfa::StationFirmwareState::idle);
  }
}
