#include "StationConnectionOrchestrator.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <system_error>
#include <vector>

namespace {

class FakeTransmitter final : public alfa::StationManagementFrameTransmitter {
public:
  std::error_code transmitManagementFrame(alfa::Channel,
                                          alfa::StationManagementFrameKind kind,
                                          std::span<const std::byte>) override {
    kinds.push_back(kind);
    ++sequence;
    receipt = {
        .packetIdentifier = static_cast<std::uint8_t>(sequence),
        .baselineSequence = sequence * 10,
        .acknowledgementRequired = true,
        .tracked = true,
    };
    return transmitError;
  }

  std::optional<alfa::StationManagementTransmitReceipt>
  latestTransmitReceipt() const noexcept override {
    return receipt;
  }

  std::vector<alfa::StationManagementFrameKind> kinds;
  std::optional<alfa::StationManagementTransmitReceipt> receipt;
  std::error_code transmitError;
  std::uint64_t sequence{};
};

class FakeTxStatusSource final : public alfa::Mt7921TxStatusSource {
public:
  bool copyTxStatus(std::uint8_t packetIdentifier,
                    alfa::Mt7921TxStatusSnapshot &snapshot) noexcept override {
    if (!available || packetIdentifier != expectedPacketIdentifier) {
      return false;
    }
    snapshot = value;
    return true;
  }

  bool available{};
  std::uint8_t expectedPacketIdentifier{};
  alfa::Mt7921TxStatusSnapshot value{};
};

class FakeFirmwareBackend final : public alfa::StationFirmwareBackend {
public:
  std::error_code prepareBss(const alfa::StationFirmwareTarget &) override {
    operations.push_back(1);
    return {};
  }

  std::error_code preparePeers(const alfa::StationFirmwareTarget &) override {
    operations.push_back(2);
    return {};
  }

  std::error_code
  activateAssociation(const alfa::StationFirmwareTarget &,
                      std::uint16_t associationIdentifier) override {
    operations.push_back(3);
    activatedAid = associationIdentifier;
    return activationError;
  }

  std::error_code
  deactivateAssociation(const alfa::StationFirmwareTarget &) override {
    operations.push_back(4);
    return {};
  }

  std::error_code removePeers(const alfa::StationFirmwareTarget &) override {
    operations.push_back(5);
    return {};
  }

  std::error_code removeBss(const alfa::StationFirmwareTarget &) override {
    operations.push_back(6);
    return removeBssError;
  }

  std::vector<int> operations;
  std::uint16_t activatedAid{};
  std::error_code activationError;
  std::error_code removeBssError;
};

class FakeScheduler final : public alfa::StationDeadlineScheduler {
public:
  std::uint64_t nowMilliseconds() const noexcept override { return now; }

  std::error_code schedule(std::uint64_t deadlineMilliseconds,
                           std::uint64_t generation) override {
    deadline = deadlineMilliseconds;
    scheduledGeneration = generation;
    ++scheduleCount;
    return scheduleError;
  }

  void cancelScheduledDeadline() noexcept override {
    deadline = 0;
    scheduledGeneration = 0;
    ++cancelCount;
  }

  std::uint64_t now{1'000};
  std::uint64_t deadline{};
  std::uint64_t scheduledGeneration{};
  std::uint64_t scheduleCount{};
  std::uint64_t cancelCount{};
  std::error_code scheduleError;
};

alfa::MacAddress mac(std::initializer_list<std::uint8_t> bytes) {
  alfa::MacAddress output;
  std::copy(bytes.begin(), bytes.end(), output.bytes.begin());
  return output;
}

alfa::StationConnectionTarget target(bool activeProbe = false) {
  const auto station = mac({0x02, 0x11, 0x22, 0x33, 0x44, 0x55});
  const auto bssid = mac({0x10, 0x20, 0x30, 0x40, 0x50, 0x60});
  const alfa::Channel channel{6, alfa::RadioBand::band2GHz};
  return {
      .session =
          {
              .channel = channel,
              .management =
                  {
                      .stationAddress = station,
                      .bssid = bssid,
                      .ssid = {std::byte{'T'}, std::byte{'e'}, std::byte{'s'},
                               std::byte{'t'}},
                      .supportedRates = {0x82, 0x84, 0x8b, 0x96},
                      .rsnInformation =
                          {
                              std::byte{0x01}, std::byte{0x00}, std::byte{0x00},
                              std::byte{0x0f}, std::byte{0xac}, std::byte{0x04},
                              std::byte{0x01}, std::byte{0x00}, std::byte{0x00},
                              std::byte{0x0f}, std::byte{0xac}, std::byte{0x04},
                              std::byte{0x01}, std::byte{0x00}, std::byte{0x00},
                              std::byte{0x0f}, std::byte{0xac}, std::byte{0x02},
                              std::byte{0x00}, std::byte{0x00},
                          },
                      .capabilityInformation = 0x0431,
                      .listenInterval = 10,
                      .activeProbeRequired = activeProbe,
                  },
              .retryLimits = {},
          },
      .firmware =
          {
              .channel = channel,
              .stationAddress = station,
              .bssid = bssid,
              .beaconInterval = 100,
              .dtimPeriod = 2,
              .qosEnabled = true,
              .rcpi = 120,
          },
  };
}

std::vector<std::byte>
authenticationResponse(const alfa::StationConnectionTarget &connection) {
  std::vector<std::byte> frame(30, std::byte{0});
  frame[0] = std::byte{0xb0};
  for (std::size_t index = 0; index < 6; ++index) {
    frame[4 + index] =
        std::byte{connection.session.management.stationAddress.bytes[index]};
    frame[10 + index] =
        std::byte{connection.session.management.bssid.bytes[index]};
    frame[16 + index] =
        std::byte{connection.session.management.bssid.bytes[index]};
  }
  frame[26] = std::byte{0x02};
  return frame;
}

std::vector<std::byte>
associationResponse(const alfa::StationConnectionTarget &connection,
                    std::uint16_t aid) {
  std::vector<std::byte> frame(30, std::byte{0});
  frame[0] = std::byte{0x10};
  for (std::size_t index = 0; index < 6; ++index) {
    frame[4 + index] =
        std::byte{connection.session.management.stationAddress.bytes[index]};
    frame[10 + index] =
        std::byte{connection.session.management.bssid.bytes[index]};
    frame[16 + index] =
        std::byte{connection.session.management.bssid.bytes[index]};
  }
  frame[28] = std::byte{static_cast<std::uint8_t>(aid & 0xffU)};
  frame[29] = std::byte{static_cast<std::uint8_t>((aid >> 8U) | 0xc0U)};
  return frame;
}

std::vector<std::byte>
deauthenticationFrame(const alfa::StationConnectionTarget &connection,
                      std::uint16_t reasonCode) {
  std::vector<std::byte> frame(26, std::byte{0});
  frame[0] = std::byte{0xc0};
  for (std::size_t index = 0; index < 6; ++index) {
    frame[4 + index] =
        std::byte{connection.session.management.stationAddress.bytes[index]};
    frame[10 + index] =
        std::byte{connection.session.management.bssid.bytes[index]};
    frame[16 + index] =
        std::byte{connection.session.management.bssid.bytes[index]};
  }
  frame[24] = std::byte{static_cast<std::uint8_t>(reasonCode & 0xffU)};
  frame[25] = std::byte{static_cast<std::uint8_t>(reasonCode >> 8U)};
  return frame;
}

void publishSuccessfulTxStatus(FakeTransmitter &transmitter,
                               FakeTxStatusSource &source) {
  assert(transmitter.receipt.has_value());
  source.available = true;
  source.expectedPacketIdentifier = transmitter.receipt->packetIdentifier;
  source.value = {
      .status =
          {
              .packetIdentifier = transmitter.receipt->packetIdentifier,
              .acknowledged = true,
          },
      .sequence = transmitter.receipt->baselineSequence + 1,
  };
}

void testAssociationActivatesFirmwareAndCancelsTimer() {
  FakeTransmitter transmitter;
  FakeTxStatusSource txStatus;
  FakeFirmwareBackend backend;
  FakeScheduler scheduler;
  alfa::StationManagementRuntime runtime{transmitter, &txStatus};
  alfa::StationFirmwareCoordinator firmware{backend};
  alfa::StationConnectionOrchestrator orchestrator{runtime, firmware,
                                                   scheduler};
  const auto connection = target();

  assert(!orchestrator.begin(connection));
  assert((backend.operations == std::vector<int>{1, 2}));
  assert(transmitter.kinds.back() ==
         alfa::StationManagementFrameKind::authenticationRequest);
  assert(scheduler.deadline == 1'250);

  publishSuccessfulTxStatus(transmitter, txStatus);
  orchestrator.receivedStationTransmitStatus();
  assert(scheduler.deadline == 1'500);

  const auto auth = authenticationResponse(connection);
  orchestrator.receivedStationManagementFrame(connection.session.channel, auth);
  assert(transmitter.kinds.back() ==
         alfa::StationManagementFrameKind::associationRequest);
  assert(scheduler.deadline == 1'250);

  publishSuccessfulTxStatus(transmitter, txStatus);
  orchestrator.receivedStationTransmitStatus();
  assert(scheduler.deadline == 1'700);

  const auto association = associationResponse(connection, 37);
  orchestrator.receivedStationManagementFrame(connection.session.channel,
                                              association);
  const auto status = orchestrator.status();
  assert(status.management.phase == alfa::StationManagementPhase::associated);
  assert(status.firmware.state == alfa::StationFirmwareState::active);
  assert(status.firmware.associationIdentifier == 37);
  assert(!status.timer.armed);
  assert(backend.activatedAid == 37);
  assert((backend.operations == std::vector<int>{1, 2, 3}));
}

void testIrrelevantFramesDoNotExtendDeadline() {
  FakeTransmitter transmitter;
  FakeTxStatusSource txStatus;
  FakeFirmwareBackend backend;
  FakeScheduler scheduler;
  alfa::StationManagementRuntime runtime{transmitter, &txStatus};
  alfa::StationFirmwareCoordinator firmware{backend};
  alfa::StationConnectionOrchestrator orchestrator{runtime, firmware,
                                                   scheduler};

  assert(!orchestrator.begin(target()));
  const auto originalDeadline = scheduler.deadline;
  const auto originalSchedules = scheduler.scheduleCount;
  const std::array<std::byte, 24> unrelated{};
  orchestrator.receivedStationManagementFrame(
      alfa::Channel{6, alfa::RadioBand::band2GHz}, unrelated);
  assert(scheduler.deadline == originalDeadline);
  assert(scheduler.scheduleCount == originalSchedules);
}

void testExpiredTxStatusRetriesAndRejectsStaleTimer() {
  FakeTransmitter transmitter;
  FakeTxStatusSource txStatus;
  FakeFirmwareBackend backend;
  FakeScheduler scheduler;
  alfa::StationManagementRuntime runtime{transmitter, &txStatus};
  alfa::StationFirmwareCoordinator firmware{backend};
  alfa::StationConnectionOrchestrator orchestrator{runtime, firmware,
                                                   scheduler};

  assert(!orchestrator.begin(target()));
  const auto oldGeneration = scheduler.scheduledGeneration;
  scheduler.now = scheduler.deadline;
  orchestrator.receivedStationTimer(oldGeneration, scheduler.now);
  assert(transmitter.kinds.size() == 2);
  assert(scheduler.scheduledGeneration != oldGeneration);

  orchestrator.receivedStationTimer(oldGeneration, scheduler.now + 1);
  const auto status = orchestrator.status();
  assert(status.statistics.staleTimerEvents == 1);
  assert(transmitter.kinds.size() == 2);
}

void testCancellationCleansFirmwareInReverseOrder() {
  FakeTransmitter transmitter;
  FakeTxStatusSource txStatus;
  FakeFirmwareBackend backend;
  FakeScheduler scheduler;
  alfa::StationManagementRuntime runtime{transmitter, &txStatus};
  alfa::StationFirmwareCoordinator firmware{backend};
  alfa::StationConnectionOrchestrator orchestrator{runtime, firmware,
                                                   scheduler};

  assert(!orchestrator.begin(target()));
  orchestrator.cancel();
  const auto status = orchestrator.status();
  assert(status.management.phase == alfa::StationManagementPhase::idle);
  assert(status.firmware.state == alfa::StationFirmwareState::idle);
  assert((backend.operations == std::vector<int>{1, 2, 5, 6}));
}

void testBeginRetriesIncompleteFirmwareCleanup() {
  FakeTransmitter transmitter;
  FakeTxStatusSource txStatus;
  FakeFirmwareBackend backend;
  FakeScheduler scheduler;
  alfa::StationManagementRuntime runtime{transmitter, &txStatus};
  alfa::StationFirmwareCoordinator firmware{backend};
  alfa::StationConnectionOrchestrator orchestrator{runtime, firmware,
                                                   scheduler};

  assert(!orchestrator.begin(target()));
  backend.removeBssError =
      std::make_error_code(std::errc::device_or_resource_busy);
  assert(orchestrator.cancel() == backend.removeBssError);
  assert(orchestrator.status().management.phase ==
         alfa::StationManagementPhase::idle);
  assert(orchestrator.status().firmware.state ==
         alfa::StationFirmwareState::recoveryRequired);

  assert(orchestrator.begin(target()) == backend.removeBssError);
  assert(orchestrator.status().firmware.state ==
         alfa::StationFirmwareState::recoveryRequired);

  backend.removeBssError = {};
  assert(!orchestrator.begin(target()));
  assert(orchestrator.status().firmware.state ==
         alfa::StationFirmwareState::peersPrepared);
  assert((backend.operations ==
          std::vector<int>{1, 2, 5, 6, 6, 6, 1, 2}));
}

void testRemoteDisconnectDefersFirmwareCleanupToConnectionOwner() {
  FakeTransmitter transmitter;
  FakeTxStatusSource txStatus;
  FakeFirmwareBackend backend;
  FakeScheduler scheduler;
  alfa::StationManagementRuntime runtime{transmitter, &txStatus};
  alfa::StationFirmwareCoordinator firmware{backend};
  alfa::StationConnectionOrchestrator orchestrator{runtime, firmware,
                                                   scheduler};
  const auto connection = target();

  assert(!orchestrator.begin(connection));
  const auto auth = authenticationResponse(connection);
  orchestrator.receivedStationManagementFrame(connection.session.channel, auth);
  const auto association = associationResponse(connection, 37);
  orchestrator.receivedStationManagementFrame(connection.session.channel,
                                              association);
  assert(orchestrator.status().firmware.state ==
         alfa::StationFirmwareState::active);

  const auto deauthentication = deauthenticationFrame(connection, 3);
  orchestrator.receivedStationManagementFrame(connection.session.channel,
                                              deauthentication);
  const auto disconnected = orchestrator.status();
  assert(disconnected.management.phase ==
         alfa::StationManagementPhase::recoveryRequired);
  assert(disconnected.firmware.state == alfa::StationFirmwareState::active);
  assert((backend.operations == std::vector<int>{1, 2, 3}));

  orchestrator.cancel();
  assert(orchestrator.status().firmware.state ==
         alfa::StationFirmwareState::idle);
  assert((backend.operations == std::vector<int>{1, 2, 3, 4, 5, 6}));
}

void testTimerSchedulingFailureRollsBackFirmware() {
  FakeTransmitter transmitter;
  FakeTxStatusSource txStatus;
  FakeFirmwareBackend backend;
  FakeScheduler scheduler;
  scheduler.scheduleError = std::make_error_code(std::errc::io_error);
  alfa::StationManagementRuntime runtime{transmitter, &txStatus};
  alfa::StationFirmwareCoordinator firmware{backend};
  alfa::StationConnectionOrchestrator orchestrator{runtime, firmware,
                                                   scheduler};

  assert(orchestrator.begin(target()) == std::errc::io_error);
  const auto status = orchestrator.status();
  assert(status.management.phase == alfa::StationManagementPhase::idle);
  assert(status.firmware.state == alfa::StationFirmwareState::idle);
  assert((backend.operations == std::vector<int>{1, 2, 5, 6}));
}

} // namespace

int main() {
  testAssociationActivatesFirmwareAndCancelsTimer();
  testIrrelevantFramesDoNotExtendDeadline();
  testExpiredTxStatusRetriesAndRejectsStaleTimer();
  testCancellationCleansFirmwareInReverseOrder();
  testBeginRetriesIncompleteFirmwareCleanup();
  testRemoteDisconnectDefersFirmwareCleanupToConnectionOwner();
  testTimerSchedulingFailureRollsBackFirmware();
  return 0;
}
