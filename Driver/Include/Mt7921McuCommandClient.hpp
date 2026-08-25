#pragma once

#include "Mt7921FirmwareProtocol.hpp"
#include "Mt7921McuResponseWaiter.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>
#include <system_error>

namespace alfa {

class FirmwarePacketSink {
public:
  virtual ~FirmwarePacketSink() = default;

  virtual std::error_code send(FirmwarePacketRoute route,
                               std::span<const std::byte> packet) = 0;
  virtual void cancel() noexcept = 0;
};

class McuCommandTransport {
public:
  virtual ~McuCommandTransport() = default;

  virtual std::error_code execute(std::uint8_t command,
                                  std::span<const std::byte> payload,
                                  OwnedMcuResponse &response) = 0;
  virtual std::error_code
  executeWithoutResponse(std::uint8_t command,
                         std::span<const std::byte> payload) = 0;
  virtual std::error_code sendScatter(std::span<const std::byte> firmware) = 0;
  virtual void cancel() noexcept = 0;
};

class RuntimeMcuCommandTransport {
public:
  virtual ~RuntimeMcuCommandTransport() = default;

  virtual std::error_code executeRuntime(Mt7921RuntimeCommand command,
                                         std::span<const std::byte> payload,
                                         OwnedMcuResponse *response) = 0;
};

class RuntimeMcuEventTransport {
public:
  virtual ~RuntimeMcuEventTransport() = default;

  virtual std::error_code executeRuntimeAndWaitForUnsolicited(
      Mt7921RuntimeCommand command, std::span<const std::byte> payload,
      std::uint8_t expectedEventId, OwnedMcuResponse &event) = 0;
};

class Mt7921McuCommandClient final : public McuCommandTransport,
                                     public RuntimeMcuCommandTransport,
                                     public RuntimeMcuEventTransport {
public:
  Mt7921McuCommandClient(FirmwarePacketSink &sink,
                         McuResponseSource &responseSource) noexcept;

  std::error_code execute(std::uint8_t command,
                          std::span<const std::byte> payload,
                          OwnedMcuResponse &response) override;
  std::error_code
  executeWithoutResponse(std::uint8_t command,
                         std::span<const std::byte> payload) override;
  std::error_code sendScatter(std::span<const std::byte> firmware) override;
  std::error_code executeRuntime(Mt7921RuntimeCommand command,
                                 std::span<const std::byte> payload,
                                 OwnedMcuResponse *response) override;
  std::error_code executeRuntimeAndWaitForUnsolicited(
      Mt7921RuntimeCommand command, std::span<const std::byte> payload,
      std::uint8_t expectedEventId, OwnedMcuResponse &event) override;
  void cancel() noexcept override;

private:
  std::uint8_t nextSequence() noexcept;

  FirmwarePacketSink &sink_;
  McuResponseSource &responseSource_;
  Mt7921McuResponseWaiter responseWaiter_;
  std::atomic_flag operationInProgress_ = ATOMIC_FLAG_INIT;
  std::atomic<bool> canceled_{false};
  std::uint8_t sequence_{0};
};

} // namespace alfa
