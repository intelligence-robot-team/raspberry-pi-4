#ifndef CHASSIS_COMMUNICATION_PROTOCOL_HPP_
#define CHASSIS_COMMUNICATION_PROTOCOL_HPP_

#include <array>
#include <cstddef>
#include <cstdint>

namespace chassis_communication::protocol
{

// Values of the 29-bit extended CAN identifiers. SocketCAN's CAN_EFF_FLAG is
// a Linux detail and is added only by the CAN bridge.
inline constexpr std::uint32_t kCommandFrameId = 0x100U;
inline constexpr std::uint32_t kFeedbackFrameId = 0x101U;
inline constexpr bool kUseExtendedFrame = true;
inline constexpr std::size_t kClassicCanDlc = 8U;

using Payload = std::array<std::uint8_t, kClassicCanDlc>;

// MCU-native command fields. A/B/C are passed through unchanged: their meaning,
// scaling, and limits belong to the chassis interface's mode configuration.
struct Command
{
  std::uint8_t mode{0U};
  std::uint8_t seq{0U};
  std::int16_t a{0};
  std::int16_t b{0};
  std::int16_t c{0};
};

// Decoded feedback fields in their protocol units and the raw reserved bits.
// The current firmware sends zero in reserved. The codec preserves whatever it
// receives; deciding whether to enforce that policy belongs to the CAN bridge.
struct Feedback
{
  std::int16_t x_mm{0};
  std::int16_t y_mm{0};
  std::int16_t yaw_centi_deg{0};
  std::uint16_t reserved{0U};
};

// Encodes mode, seq, A, B, and C as the fixed eight-byte little-endian payload.
// No mode interpretation, range checking, or clamping is performed here.
[[nodiscard]] Payload encodeCommand(const Command & command) noexcept;

// Decodes the same fixed eight-byte command payload back into its fields.
// This direction is used for remote command datagrams, which reuse the payload.
[[nodiscard]] Command decodeCommand(const Payload & payload) noexcept;

// Decodes x_mm, y_mm, yaw_centi_deg, and the raw reserved bits from the fixed
// eight-byte little-endian payload. Frame validity is checked by the CAN bridge.
[[nodiscard]] Feedback decodeFeedback(const Payload & payload) noexcept;

}  // namespace chassis_communication::protocol

#endif  // CHASSIS_COMMUNICATION_PROTOCOL_HPP_
