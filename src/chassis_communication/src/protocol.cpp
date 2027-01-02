#include "chassis_communication/protocol.hpp"

#include <cstddef>
#include <cstdint>

namespace chassis_communication::protocol
{
namespace
{
void writeInt16Le(Payload & payload, const std::size_t offset, const std::int16_t value) noexcept
{
  const auto bits = static_cast<std::uint16_t>(value);
  payload[offset] = static_cast<std::uint8_t>(bits & 0xFFU);
  payload[offset + 1U] = static_cast<std::uint8_t>((bits >> 8U) & 0xFFU);
}

std::uint16_t readUint16Le(const Payload & payload, const std::size_t offset) noexcept
{
  return static_cast<std::uint16_t>(
    static_cast<std::uint16_t>(payload[offset]) |
    static_cast<std::uint16_t>(static_cast<std::uint16_t>(payload[offset + 1U]) << 8U));
}

std::int16_t readInt16Le(const Payload & payload, const std::size_t offset) noexcept
{
  const std::uint16_t bits = readUint16Le(payload, offset);
  if (bits <= 0x7FFFU) {
    return static_cast<std::int16_t>(bits);
  }
  return static_cast<std::int16_t>(
    static_cast<std::int32_t>(bits) - static_cast<std::int32_t>(0x10000));
}
}  // namespace

Payload encodeCommand(const Command & command) noexcept
{
  Payload payload{};
  payload[0] = command.mode;
  payload[1] = command.seq;
  writeInt16Le(payload, 2U, command.a);
  writeInt16Le(payload, 4U, command.b);
  writeInt16Le(payload, 6U, command.c);
  return payload;
}

Command decodeCommand(const Payload & payload) noexcept
{
  Command command;
  command.mode = payload[0];
  command.seq = payload[1];
  command.a = readInt16Le(payload, 2U);
  command.b = readInt16Le(payload, 4U);
  command.c = readInt16Le(payload, 6U);
  return command;
}

Feedback decodeFeedback(const Payload & payload) noexcept
{
  Feedback feedback;
  feedback.x_mm = readInt16Le(payload, 0U);
  feedback.y_mm = readInt16Le(payload, 2U);
  feedback.yaw_centi_deg = readInt16Le(payload, 4U);
  feedback.reserved = readUint16Le(payload, 6U);
  return feedback;
}

}  // namespace chassis_communication::protocol
