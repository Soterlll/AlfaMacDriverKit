#include "Mt7921StationTxStatusGate.hpp"

namespace alfa {

StationTxStatusResult Mt7921StationTxStatusGate::evaluate(
    const StationManagementTransmitReceipt &receipt,
    Mt7921TxStatusSource &source) noexcept {
  if (!receipt.tracked || receipt.packetIdentifier == 0 ||
      receipt.packetIdentifier > 127) {
    return {};
  }

  Mt7921TxStatusSnapshot snapshot;
  if (!source.copyTxStatus(receipt.packetIdentifier, snapshot) ||
      snapshot.sequence <= receipt.baselineSequence ||
      snapshot.status.packetIdentifier != receipt.packetIdentifier) {
    return {
        .disposition = StationTxStatusDisposition::pending,
    };
  }

  const bool completedSuccessfully =
      snapshot.status.state == 0 &&
      (!receipt.acknowledgementRequired || snapshot.status.acknowledged);
  return {
      .disposition = completedSuccessfully
                         ? StationTxStatusDisposition::succeeded
                         : StationTxStatusDisposition::failed,
      .snapshot = snapshot,
  };
}

} // namespace alfa
