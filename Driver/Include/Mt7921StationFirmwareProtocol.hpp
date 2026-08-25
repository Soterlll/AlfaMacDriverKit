#pragma once

#include "Mt7921McuCommandClient.hpp"
#include "Mt7921RadioProtocol.hpp"
#include "StationFirmwareCoordinator.hpp"
#include "StationSecurityCoordinator.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <system_error>

namespace alfa {

enum class Mt7921StationBssState : std::uint8_t {
  preAssociation,
  removed,
  associated,
};

enum class Mt7921StationPeerState : std::uint8_t {
  removed,
  connected,
  portSecure,
};

struct Mt7921StationResourceLayout {
  static constexpr std::uint16_t kWtblSize = 20;
  static constexpr std::uint16_t kGlobalManagementWcid = 0;
  static constexpr std::uint16_t kReservedWcid = kWtblSize - 1;
  static constexpr std::uint16_t kMaximumPeerWcid = 14;

  std::uint8_t bssIndex{};
  std::uint8_t omacIndex{};
  std::uint8_t hardwareBssIndex{};
  std::uint8_t bandIndex{};
  std::uint8_t wmmIndex{};
  std::uint16_t broadcastWcid{kReservedWcid};
  std::uint16_t peerWcid{1};
  bool receiveHeaderTranslation{};

  static constexpr Mt7921StationResourceLayout compact() noexcept { return {}; }
};

class Mt7921StationFirmwareProtocol final {
public:
  static bool
  validResourceLayout(const Mt7921StationResourceLayout &resources) noexcept;

  static std::error_code bssUpdate(const StationFirmwareTarget &target,
                                   const Mt7921StationResourceLayout &resources,
                                   Mt7921StationBssState state,
                                   Mt7921RadioCommand &output);

  static std::error_code
  heBssUpdate(const StationFirmwareTarget &target,
              const Mt7921StationResourceLayout &resources, bool associated,
              Mt7921RadioCommand &output);

  static std::error_code
  channelContextUpdate(const StationFirmwareTarget &target,
                       const Mt7921StationResourceLayout &resources,
                       Mt7921RadioCommand &output);

  static std::error_code
  peerUpdate(const StationFirmwareTarget &target,
             const Mt7921StationResourceLayout &resources,
             Mt7921StationPeerState state, std::uint16_t associationIdentifier,
             bool newly, Mt7921RadioCommand &output);

  static std::error_code keyUpdate(const Mt7921StationResourceLayout &resources,
                                   StationTemporalKeyKind kind, bool install,
                                   std::uint8_t keyIndex,
                                   std::span<const std::byte> key,
                                   Mt7921RadioCommand &output);

  static std::error_code
  blockAckUpdate(const StationFirmwareTarget &target,
                 const Mt7921StationResourceLayout &resources,
                 StationBlockAckConfiguration configuration,
                 std::array<Mt7921RadioCommand, 2> &output);
};

class Mt7921StationFirmwareBackend final : public StationFirmwareBackend,
                                           public StationKeyBackend {
public:
  explicit Mt7921StationFirmwareBackend(
      RuntimeMcuCommandTransport &mcu,
      Mt7921StationResourceLayout resources = {},
      StationBssRlmDiagnosticsObserver *diagnosticsObserver = nullptr) noexcept;

  std::error_code prepareBss(const StationFirmwareTarget &target) override;
  std::error_code preparePeers(const StationFirmwareTarget &target) override;
  std::error_code
  activateAssociation(const StationFirmwareTarget &target,
                      std::uint16_t associationIdentifier) override;
  std::error_code
  deactivateAssociation(const StationFirmwareTarget &target) override;
  std::error_code removePeers(const StationFirmwareTarget &target) override;
  std::error_code removeBss(const StationFirmwareTarget &target) override;
  std::error_code
  configureBlockAck(const StationFirmwareTarget &target,
                    std::uint16_t associationIdentifier,
                    StationBlockAckConfiguration configuration) override;

  std::error_code setPortSecured(const StationFirmwareTarget &target,
                                 std::uint16_t associationIdentifier,
                                 bool secured) override;
  std::error_code installKey(const StationFirmwareTarget &target,
                             std::uint16_t associationIdentifier,
                             StationTemporalKeyKind kind, std::uint8_t keyIndex,
                             std::span<const std::byte> key) override;
  std::error_code replaceGroupKey(const StationFirmwareTarget &target,
                                  std::uint16_t associationIdentifier,
                                  std::uint8_t keyIndex,
                                  std::span<const std::byte> key) override;
  std::error_code removeKeys(const StationFirmwareTarget &target,
                             std::uint16_t associationIdentifier) override;

private:
  std::error_code execute(const Mt7921RadioCommand &command);
  std::error_code updateBss(const StationFirmwareTarget &target,
                            Mt7921StationBssState state);
  std::error_code updatePeer(const StationFirmwareTarget &target,
                             Mt7921StationPeerState state,
                             std::uint16_t associationIdentifier, bool newly);
  void recordChannelContext(const StationFirmwareTarget &target,
                            const Mt7921RadioCommand &command,
                            const std::error_code &firmwareError) noexcept;

  RuntimeMcuCommandTransport &mcu_;
  Mt7921StationResourceLayout resources_;
  StationBssRlmDiagnosticsObserver *diagnosticsObserver_{nullptr};
  std::uint64_t diagnosticsSequence_{};
  bool peerPresent_{};
  bool bssPresent_{};
  bool bssAssociated_{};
  bool pairwiseKeyInstalled_{};
  bool groupKeyInstalled_{};
  std::uint8_t groupKeyIndex_{};
  bool portSecured_{};
  std::uint16_t associationIdentifier_{};
};

} // namespace alfa
