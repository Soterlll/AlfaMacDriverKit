#include "StationSecurityCoordinator.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <system_error>
#include <vector>

namespace {

alfa::StationFirmwareTarget target() {
  return {
      .channel = {6, alfa::RadioBand::band2GHz},
      .stationAddress = {{0x02, 0x11, 0x22, 0x33, 0x44, 0x55}},
      .bssid = {{0x10, 0x20, 0x30, 0x40, 0x50, 0x60}},
      .beaconInterval = 100,
      .dtimPeriod = 2,
      .qosEnabled = true,
  };
}

class FakeBackend final : public alfa::StationKeyBackend {
public:
  std::error_code installKey(const alfa::StationFirmwareTarget &,
                             std::uint16_t associationIdentifier,
                             alfa::StationTemporalKeyKind kind,
                             std::uint8_t keyIndex,
                             std::span<const std::byte> key) override {
    operations.emplace_back(kind == alfa::StationTemporalKeyKind::pairwise
                                ? "installPairwise"
                                : "installGroup");
    lastAssociationIdentifier = associationIdentifier;
    lastKeyIndex = keyIndex;
    lastKey.assign(key.begin(), key.end());
    return installError;
  }

  std::error_code setPortSecured(const alfa::StationFirmwareTarget &,
                                 std::uint16_t associationIdentifier,
                                 bool secured) override {
    operations.emplace_back(secured ? "securePort" : "closePort");
    lastAssociationIdentifier = associationIdentifier;
    return portError;
  }

  std::error_code replaceGroupKey(const alfa::StationFirmwareTarget &,
                                  std::uint16_t associationIdentifier,
                                  std::uint8_t keyIndex,
                                  std::span<const std::byte> key) override {
    operations.emplace_back("replaceGroup");
    lastAssociationIdentifier = associationIdentifier;
    lastKeyIndex = keyIndex;
    lastKey.assign(key.begin(), key.end());
    return replaceError;
  }

  std::error_code removeKeys(const alfa::StationFirmwareTarget &,
                             std::uint16_t associationIdentifier) override {
    operations.emplace_back("removeKeys");
    lastAssociationIdentifier = associationIdentifier;
    return removeError;
  }

  std::vector<std::string_view> operations;
  std::vector<std::byte> lastKey;
  std::uint16_t lastAssociationIdentifier{};
  std::uint8_t lastKeyIndex{};
  std::error_code installError;
  std::error_code replaceError;
  std::error_code portError;
  std::error_code removeError;
};

} // namespace

int main() {
  const std::array<std::byte, 16> key{
      std::byte{0x00}, std::byte{0x01}, std::byte{0x02}, std::byte{0x03},
      std::byte{0x04}, std::byte{0x05}, std::byte{0x06}, std::byte{0x07},
      std::byte{0x08}, std::byte{0x09}, std::byte{0x0a}, std::byte{0x0b},
      std::byte{0x0c}, std::byte{0x0d}, std::byte{0x0e}, std::byte{0x0f},
  };

  {
    FakeBackend backend;
    alfa::StationSecurityCoordinator coordinator{backend};
    assert(!coordinator.begin(target(), 42));
    assert(coordinator.installGroupKey(1, key) ==
           std::errc::operation_not_permitted);
    assert(!coordinator.installPairwiseKey(key));
    assert(coordinator.status().state ==
           alfa::StationSecurityState::pairwiseInstalled);
    assert(!coordinator.installGroupKey(2, key));
    assert(coordinator.status().state ==
           alfa::StationSecurityState::keysInstalled);
    assert(!coordinator.securePort());
    const auto secure = coordinator.status();
    assert(secure.state == alfa::StationSecurityState::portSecured);
    assert(secure.groupKeyIndex == 2);
    assert(secure.associationIdentifier == 42);
    assert(secure.transactionSequence == 1);

    assert(!coordinator.replaceGroupKey(3, key));
    const auto rekeyed = coordinator.status();
    assert(rekeyed.state == alfa::StationSecurityState::portSecured);
    assert(rekeyed.groupKeyIndex == 3);
    assert(rekeyed.transactionSequence == 2);

    assert(!coordinator.cleanup());
    assert((backend.operations == std::vector<std::string_view>{
                                      "installPairwise",
                                      "installGroup",
                                      "securePort",
                                      "replaceGroup",
                                      "closePort",
                                      "removeKeys",
                                  }));
    assert(coordinator.status().state == alfa::StationSecurityState::idle);
  }

  {
    FakeBackend backend;
    alfa::StationSecurityCoordinator coordinator{backend};
    assert(coordinator.begin(target(), 0) == std::errc::invalid_argument);
    assert(!coordinator.begin(target(), 42));
    assert(coordinator.installPairwiseKey(std::span<const std::byte>{key}.first(
               15)) == std::errc::invalid_argument);
    assert(!coordinator.installPairwiseKey(key));
    assert(coordinator.installGroupKey(4, key) == std::errc::invalid_argument);
    assert(coordinator.replaceGroupKey(1, key) ==
           std::errc::operation_not_permitted);
  }

  {
    FakeBackend backend;
    alfa::StationSecurityCoordinator coordinator{backend};
    assert(!coordinator.begin(target(), 42));
    assert(!coordinator.installPairwiseKey(key));
    assert(!coordinator.installGroupKey(1, key));
    assert(!coordinator.securePort());
    backend.portError =
        std::make_error_code(std::errc::device_or_resource_busy);
    assert(coordinator.cleanup() == backend.portError);
    assert(coordinator.status().state ==
           alfa::StationSecurityState::recoveryRequired);
    backend.portError = {};
    assert(!coordinator.cleanup());
    assert(coordinator.status().state == alfa::StationSecurityState::idle);
  }

  {
    std::array<std::byte, 16> secret = key;
    alfa::secureZero(secret);
    for (const auto byte : secret) {
      assert(byte == std::byte{0});
    }
  }

  {
    FakeBackend backend;
    alfa::StationSecurityCoordinator coordinator{backend};
    assert(!coordinator.begin(target(), 42));
    assert(!coordinator.installPairwiseKey(key));
    assert(!coordinator.beginShutdown());
    assert(coordinator.status().shuttingDown);
    assert(coordinator.installPairwiseKey(key) ==
           std::errc::operation_canceled);
  }
}
