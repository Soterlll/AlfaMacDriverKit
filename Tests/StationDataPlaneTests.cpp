#include "StationDataPlane.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

constexpr alfa::MacAddress kStation{{0x02, 0x11, 0x22, 0x33, 0x44, 0x55}};
constexpr alfa::MacAddress kBssid{{0x10, 0x20, 0x30, 0x40, 0x50, 0x60}};
constexpr alfa::MacAddress kPeer{{0x20, 0x30, 0x40, 0x50, 0x60, 0x70}};

std::vector<std::byte> ethernetFrame(bool multicast = false) {
  std::vector<std::byte> output(14 + 28);
  const alfa::MacAddress destination =
      multicast ? alfa::MacAddress{{0xff, 0xff, 0xff, 0xff, 0xff, 0xff}}
                : kPeer;
  std::transform(
      destination.bytes.begin(), destination.bytes.end(), output.begin(),
      [](std::uint8_t byte) { return static_cast<std::byte>(byte); });
  std::transform(
      kStation.bytes.begin(), kStation.bytes.end(), output.begin() + 6,
      [](std::uint8_t byte) { return static_cast<std::byte>(byte); });
  output[12] = std::byte{0x08};
  output[13] = std::byte{0x00};
  output[14] = std::byte{0x45};
  output[15] = std::byte{0xa0};
  for (std::size_t index = 16; index < output.size(); ++index) {
    output[index] = static_cast<std::byte>(index);
  }
  return output;
}

void setAddress(std::vector<std::byte> &frame, std::size_t offset,
                const alfa::MacAddress &address) {
  std::transform(
      address.bytes.begin(), address.bytes.end(), frame.begin() + offset,
      [](std::uint8_t byte) { return static_cast<std::byte>(byte); });
}

std::vector<std::byte> accessPointFrame(const std::vector<std::byte> &ethernet,
                                        bool protectedFrame = true,
                                        bool qos = true) {
  const std::size_t header = qos ? 26 : 24;
  std::vector<std::byte> output(header + 8 + ethernet.size() - 14);
  std::uint16_t control =
      static_cast<std::uint16_t>((qos ? 0x0088U : 0x0008U) | 0x0200U);
  if (protectedFrame) {
    control |= 0x4000U;
  }
  output[0] = static_cast<std::byte>(control);
  output[1] = static_cast<std::byte>(control >> 8U);
  setAddress(output, 4, kStation);
  setAddress(output, 10, kBssid);
  setAddress(output, 16, kPeer);
  if (qos) {
    output[24] = std::byte{5};
  }
  const std::array<std::byte, 6> snap{
      std::byte{0xaa}, std::byte{0xaa}, std::byte{0x03},
      std::byte{0x00}, std::byte{0x00}, std::byte{0x00},
  };
  std::copy(snap.begin(), snap.end(), output.begin() + header);
  output[header + 6] = ethernet[12];
  output[header + 7] = ethernet[13];
  std::copy(ethernet.begin() + 14, ethernet.end(), output.begin() + header + 8);
  return output;
}

void appendAmsduSubframe(std::vector<std::byte> &output,
                         const std::vector<std::byte> &ethernet, bool last) {
  const std::size_t start = output.size();
  const std::size_t msduLength = ethernet.size() - 14 + 8;
  output.insert(output.end(), ethernet.begin(), ethernet.begin() + 12);
  output.push_back(static_cast<std::byte>(msduLength >> 8U));
  output.push_back(static_cast<std::byte>(msduLength));
  const std::array<std::byte, 6> snap{
      std::byte{0xaa}, std::byte{0xaa}, std::byte{0x03},
      std::byte{0x00}, std::byte{0x00}, std::byte{0x00},
  };
  output.insert(output.end(), snap.begin(), snap.end());
  output.push_back(ethernet[12]);
  output.push_back(ethernet[13]);
  output.insert(output.end(), ethernet.begin() + 14, ethernet.end());
  if (!last) {
    const std::size_t paddedLength = (output.size() - start + 3U) & ~3U;
    output.resize(start + paddedLength, std::byte{0});
  }
}

} // namespace

int main() {
  const alfa::StationDataPlaneTarget target{
      .stationAddress = kStation,
      .bssid = kBssid,
  };

  {
    const auto ethernet = ethernetFrame();
    const auto wireless = alfa::StationDataPlane::ethernetToWireless(
        ethernet, target, 42, true, true);
    assert(wireless);
    assert(wireless.frame.size() == ethernet.size() + 20);
    assert(wireless.frame[0] == std::byte{0x88});
    assert(wireless.frame[1] == std::byte{0x41});
    assert(wireless.frame[22] == std::byte{0xa0});
    assert(wireless.frame[23] == std::byte{0x02});
    assert(wireless.trafficIdentifier == 5);
    assert(!wireless.multicast);
    assert(wireless.frame[26] == std::byte{0xaa});
    assert(wireless.frame[32] == ethernet[12]);
    assert(wireless.frame[33] == ethernet[13]);
  }

  {
    const auto ethernet = ethernetFrame();
    const auto wireless = accessPointFrame(ethernet);
    const auto recovered =
        alfa::StationDataPlane::wirelessToEthernet(wireless, target, true);
    assert(recovered);
    auto expected = ethernet;
    setAddress(expected, 0, kStation);
    setAddress(expected, 6, kPeer);
    assert(recovered.frame == expected);
    assert(recovered.trafficIdentifier == 5);

    assert(alfa::StationDataPlane::wirelessToEthernet(wireless, target, false)
               .error ==
           alfa::StationDataPlaneError::protectedFrameNotDecrypted);
  }

  {
    auto first = ethernetFrame();
    auto second = ethernetFrame(true);
    setAddress(first, 0, kStation);
    setAddress(first, 6, kPeer);
    setAddress(second, 6, kPeer);
    auto aggregate = accessPointFrame(first);
    aggregate.resize(26);
    aggregate[24] = std::byte{0x85};
    appendAmsduSubframe(aggregate, first, false);
    appendAmsduSubframe(aggregate, second, true);

    const auto recovered = alfa::StationDataPlane::wirelessToEthernetFrames(
        aggregate, target, true);
    assert(recovered);
    assert(recovered.frames.size() == 2);
    assert(recovered.frames[0] == first);
    assert(recovered.frames[1] == second);
    assert(recovered.trafficIdentifier == 5);

    auto mt7921Aggregate = aggregate;
    mt7921Aggregate.insert(mt7921Aggregate.begin() + 26, 2, std::byte{0});
    const auto recoveredMt7921 =
        alfa::StationDataPlane::wirelessToEthernetFrames(mt7921Aggregate,
                                                         target, true, true);
    assert(recoveredMt7921);
    assert(recoveredMt7921.frames == recovered.frames);

    aggregate[38] = std::byte{0xff};
    aggregate[39] = std::byte{0xff};
    assert(!alfa::StationDataPlane::wirelessToEthernetFrames(aggregate, target,
                                                             true));
  }

  {
    auto ethernet = ethernetFrame();
    ethernet[6] = std::byte{0xff};
    assert(alfa::StationDataPlane::ethernetToWireless(ethernet, target, 0,
                                                      false, false)
               .error == alfa::StationDataPlaneError::invalidSource);

    auto wireless = accessPointFrame(ethernetFrame(), false, false);
    wireless[10] = std::byte{0xff};
    assert(alfa::StationDataPlane::wirelessToEthernet(wireless, target, false)
               .error == alfa::StationDataPlaneError::wrongBssid);
  }

  {
    alfa::StationSequenceCounter counter;
    assert(counter.next() == 0);
    for (std::size_t index = 1; index < 4'096; ++index) {
      assert(counter.next() == index);
    }
    assert(counter.next() == 0);
    counter.reset();
    assert(counter.next() == 0);
  }
}
