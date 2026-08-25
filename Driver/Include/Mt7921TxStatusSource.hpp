#pragma once

#include "Mt7921UsbRxParser.hpp"

#include <cstdint>

namespace alfa {

struct Mt7921TxStatusSnapshot {
  Mt7921TxStatus status;
  std::uint64_t sequence{0};
};

enum class Mt7921BlockAckActionType : std::uint8_t {
  request,
  response,
};

struct Mt7921BlockAckActionTransmission {
  Mt7921BlockAckActionType action{Mt7921BlockAckActionType::request};
  std::uint64_t baselineSequence{};
  std::uint16_t frameSequenceNumber{};
  std::uint16_t statusCode{};
  std::uint16_t startingSequenceNumber{};
  std::uint16_t windowSize{};
  std::uint8_t packetIdentifier{};
  std::uint8_t dialogToken{};
  std::uint8_t trafficIdentifier{};
  std::uint8_t extensionData{};
  bool amsduSupported{};
  bool extensionPresent{};
};

struct Mt7921BlockAckActionTxRecord {
  Mt7921BlockAckActionTransmission transmission;
  Mt7921TxStatusSnapshot txStatus;
  std::uint64_t recordSequence{};
  bool valid{};
  bool txStatusReceived{};
};

struct Mt7921BlockAckDiagnosticsSnapshot {
  std::uint64_t snapshotSequence{};
  Mt7921BlockAckActionTxRecord request;
  Mt7921BlockAckActionTxRecord response;
};

class Mt7921TxStatusSource {
public:
  virtual ~Mt7921TxStatusSource() = default;

  virtual bool copyTxStatus(std::uint8_t packetIdentifier,
                            Mt7921TxStatusSnapshot &snapshot) noexcept = 0;

  virtual void observedBlockAckActionTransmission(
      const Mt7921BlockAckActionTransmission &) noexcept {}
};

} // namespace alfa
