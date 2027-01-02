#ifndef CHASSIS_COMMUNICATION_UDP_COMMAND_HPP_
#define CHASSIS_COMMUNICATION_UDP_COMMAND_HPP_

#include <cstddef>
#include <cstdint>

#include "chassis_communication/protocol.hpp"

namespace chassis_communication::udp
{

// Remote UDP datagrams carry the same eight bytes as the MCU command payload:
// mode, seq, A, B, C. A datagram of any other length is rejected and command is
// left unchanged. Transport policy (source timing and duplicate seq handling)
// belongs to chassis_interface_node, not this decoder.
[[nodiscard]] inline bool decodeCommandDatagram(
  const std::uint8_t * data,
  const std::size_t size,
  protocol::Command & command) noexcept
{
  if (data == nullptr || size != protocol::kClassicCanDlc) {
    return false;
  }

  protocol::Payload payload{};
  for (std::size_t index = 0U; index < protocol::kClassicCanDlc; ++index) {
    payload[index] = data[index];
  }
  command = protocol::decodeCommand(payload);
  return true;
}

}  // namespace chassis_communication::udp

#endif  // CHASSIS_COMMUNICATION_UDP_COMMAND_HPP_

