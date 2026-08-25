#include "RadiotapEncoder.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

std::uint16_t read16(const std::vector<std::byte> &bytes,
                     std::size_t offset) {
  return std::to_integer<std::uint16_t>(bytes[offset]) |
         (std::to_integer<std::uint16_t>(bytes[offset + 1]) << 8U);
}

std::uint32_t read32(const std::vector<std::byte> &bytes,
                     std::size_t offset) {
  return read16(bytes, offset) |
         (static_cast<std::uint32_t>(read16(bytes, offset + 2)) << 16U);
}

} // namespace

int main() {
  assert(alfa::RadiotapEncoder::channelFrequencyMHz(
             {1, alfa::RadioBand::band2GHz}) == 2412);
  assert(alfa::RadiotapEncoder::channelFrequencyMHz(
             {14, alfa::RadioBand::band2GHz}) == 2484);
  assert(alfa::RadiotapEncoder::channelFrequencyMHz(
             {36, alfa::RadioBand::band5GHz}) == 5180);
  assert(alfa::RadiotapEncoder::channelFrequencyMHz(
             {5, alfa::RadioBand::band6GHz}) == 5975);
  assert(alfa::RadiotapEncoder::channelFrequencyMHz(
             {2, alfa::RadioBand::band6GHz}) == 5935);
  assert(!alfa::RadiotapEncoder::channelFrequencyMHz(
              {0, alfa::RadioBand::band2GHz})
              .has_value());

  const std::array<std::byte, 10> frameBytes{
      std::byte{0x80}, std::byte{0x00}, std::byte{0x00}, std::byte{0x00},
      std::byte{0xff}, std::byte{0xff}, std::byte{0xff}, std::byte{0xff},
      std::byte{0xff}, std::byte{0xff}};

  alfa::Mt7921RxFrameView frame;
  frame.bytes = frameBytes;
  frame.channel = {36, alfa::RadioBand::band5GHz};
  frame.signalDbm = -42;
  frame.encodedRate = 11;
  frame.timestampMicroseconds = 0x11223344U;
  frame.phyMode = alfa::RxPhyMode::ofdm;
  frame.fcsError = true;

  const auto encoded = alfa::RadiotapEncoder::encode(frame);
  assert(encoded);
  assert(encoded.packet[0] == std::byte{0});
  assert(read16(encoded.packet, 2) == 24);
  assert(read32(encoded.packet, 4) ==
         ((1U << 0U) | (1U << 1U) | (1U << 2U) | (1U << 3U) |
          (1U << 5U) | (1U << 11U)));
  assert(encoded.packet[16] == std::byte{0x40});
  assert(encoded.packet[17] == std::byte{12});
  assert(read16(encoded.packet, 18) == 5180);
  assert(read16(encoded.packet, 20) == 0x0140);
  assert(static_cast<std::int8_t>(encoded.packet[22]) == -42);
  assert(encoded.packet.size() == 24 + frameBytes.size());
  assert(encoded.packet[24] == frameBytes[0]);

  frame.phyMode = alfa::RxPhyMode::ht;
  frame.encodedRate = 0x87;
  frame.bandwidth = alfa::RxBandwidth::mhz40;
  frame.guardInterval = alfa::RxGuardInterval::ns400;
  frame.ldpc = true;
  frame.stbc = true;
  const auto ht = alfa::RadiotapEncoder::encode(frame);
  assert(ht);
  assert((read32(ht.packet, 4) & (1U << 19U)) != 0);
  assert(read16(ht.packet, 2) == 27);
  assert(ht.packet[24] == std::byte{0x37});
  assert(ht.packet[25] == std::byte{0x35});
  assert(ht.packet[26] == std::byte{7});

  frame.phyMode = alfa::RxPhyMode::vht;
  frame.encodedRate = 0x19;
  frame.spatialStreams = 2;
  frame.bandwidth = alfa::RxBandwidth::mhz80;
  frame.beamformed = true;
  const auto vht = alfa::RadiotapEncoder::encode(frame);
  assert(vht);
  assert((read32(vht.packet, 4) & (1U << 21U)) != 0);
  assert(read16(vht.packet, 2) == 36);
  assert(vht.packet[27] == std::byte{4});
  assert(vht.packet[28] == std::byte{0x92});

  frame.channel = {0, alfa::RadioBand::band5GHz};
  assert(alfa::RadiotapEncoder::encode(frame).error ==
         alfa::RadiotapEncodeError::invalidChannel);
  return 0;
}
