#include "Mt7921StationTxStatusGate.hpp"

#include <cassert>

namespace {

class FakeSource final : public alfa::Mt7921TxStatusSource {
public:
  bool copyTxStatus(std::uint8_t packetIdentifier,
                    alfa::Mt7921TxStatusSnapshot &output) noexcept override {
    requested = packetIdentifier;
    if (!available) {
      return false;
    }
    output = snapshot;
    return true;
  }

  bool available{};
  std::uint8_t requested{};
  alfa::Mt7921TxStatusSnapshot snapshot{};
};

} // namespace

int main() {
  FakeSource source;
  const alfa::StationManagementTransmitReceipt receipt{
      .packetIdentifier = 17,
      .baselineSequence = 41,
      .acknowledgementRequired = true,
      .tracked = true,
  };

  auto result = alfa::Mt7921StationTxStatusGate::evaluate(receipt, source);
  assert(result.disposition == alfa::StationTxStatusDisposition::pending);
  assert(source.requested == 17);

  source.available = true;
  source.snapshot = {
      .status =
          {
              .packetIdentifier = 17,
              .state = 0,
              .acknowledged = true,
          },
      .sequence = 41,
  };
  result = alfa::Mt7921StationTxStatusGate::evaluate(receipt, source);
  assert(result.disposition == alfa::StationTxStatusDisposition::pending);

  source.snapshot.sequence = 42;
  result = alfa::Mt7921StationTxStatusGate::evaluate(receipt, source);
  assert(result.disposition == alfa::StationTxStatusDisposition::succeeded);

  source.snapshot.status.state = 2;
  source.snapshot.status.acknowledged = false;
  result = alfa::Mt7921StationTxStatusGate::evaluate(receipt, source);
  assert(result.disposition == alfa::StationTxStatusDisposition::failed);

  source.snapshot.status.packetIdentifier = 18;
  result = alfa::Mt7921StationTxStatusGate::evaluate(receipt, source);
  assert(result.disposition == alfa::StationTxStatusDisposition::pending);

  const alfa::StationManagementTransmitReceipt untracked{};
  result = alfa::Mt7921StationTxStatusGate::evaluate(untracked, source);
  assert(result.disposition == alfa::StationTxStatusDisposition::untracked);
}
