#ifndef CHASSIS_COMMUNICATION_CAN_FRAME_CODEC_HPP_
#define CHASSIS_COMMUNICATION_CAN_FRAME_CODEC_HPP_

#include <cstdint>

#include "chassis_communication/protocol.hpp"

namespace chassis_communication::can
{

inline constexpr std::uint32_t kMaxExtendedFrameId = 0x1FFFFFFFU;

// Transport-neutral classic CAN frame. id never contains SocketCAN flag bits;
// the bridge maps these explicit fields to and from struct can_frame.
struct Frame
{
  std::uint32_t id{0U};
  bool extended{false};
  bool remote{false};
  bool error{false};
  std::uint8_t dlc{0U};
  protocol::Payload data{};
};

// Builds the fixed downlink frame: ID 0x100, 29-bit extended data frame, DLC 8.
// Mode, seq, A, B, and C are copied through the protocol encoder unchanged.
[[nodiscard]] Frame encodeCommandFrame(const protocol::Command & command) noexcept;

// Accepts only ID 0x101, 29-bit extended data frames with DLC 8. The reserved
// bytes remain available in Feedback::reserved but do not reject the frame.
// On any envelope or length mismatch, feedback is left unchanged and false is
// returned.
[[nodiscard]] bool decodeFeedbackFrame(
  const Frame & frame,
  protocol::Feedback & feedback) noexcept;

}  // namespace chassis_communication::can

#endif  // CHASSIS_COMMUNICATION_CAN_FRAME_CODEC_HPP_

