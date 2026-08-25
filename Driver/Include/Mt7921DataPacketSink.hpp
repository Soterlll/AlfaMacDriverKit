#pragma once

#include "Mt7921TxwiEncoder.hpp"

#include <cstddef>
#include <span>
#include <system_error>

namespace alfa {

class Mt7921DataPacketSink {
public:
  virtual ~Mt7921DataPacketSink() = default;

  virtual std::error_code send(Mt7921TxQueue queue,
                               std::span<const std::byte> packet) = 0;

  virtual std::error_code sendControl(Mt7921TxQueue queue,
                                      std::span<const std::byte> packet) {
    return send(queue, packet);
  }

  virtual void resetConnection() noexcept {}
};

} // namespace alfa
