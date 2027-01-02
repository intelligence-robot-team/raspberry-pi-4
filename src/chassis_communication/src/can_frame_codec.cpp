#include "chassis_communication/can_frame_codec.hpp"

#include <cstdint>

namespace chassis_communication::can
{
Frame encodeCommandFrame(const protocol::Command & command) noexcept
{
  Frame frame;
  frame.id = protocol::kCommandFrameId;
  frame.extended = protocol::kUseExtendedFrame;
  frame.remote = false;
  frame.error = false;
  frame.dlc = static_cast<std::uint8_t>(protocol::kClassicCanDlc);
  frame.data = protocol::encodeCommand(command);
  return frame;
}

bool decodeFeedbackFrame(
  const Frame & frame,
  protocol::Feedback & feedback) noexcept
{
  if ((frame.id & ~kMaxExtendedFrameId) != 0U ||
    !frame.extended ||
    frame.remote ||
    frame.error ||
    frame.id != protocol::kFeedbackFrameId ||
    frame.dlc != protocol::kClassicCanDlc)
  {
    return false;
  }

  feedback = protocol::decodeFeedback(frame.data);
  return true;
}
}  // namespace chassis_communication::can

