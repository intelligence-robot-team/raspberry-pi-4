#include "chassis_communication/can_frame_codec.hpp"

#include <cstdint>
#include <iostream>

namespace
{
namespace protocol = chassis_communication::protocol;
namespace can = chassis_communication::can;

int g_failures = 0;

bool sameFrame(const can::Frame & lhs, const can::Frame & rhs)
{
  return
    lhs.id == rhs.id &&
    lhs.extended == rhs.extended &&
    lhs.remote == rhs.remote &&
    lhs.error == rhs.error &&
    lhs.dlc == rhs.dlc &&
    lhs.data == rhs.data;
}

bool sameFeedback(const protocol::Feedback & lhs, const protocol::Feedback & rhs)
{
  return
    lhs.x_mm == rhs.x_mm &&
    lhs.y_mm == rhs.y_mm &&
    lhs.yaw_centi_deg == rhs.yaw_centi_deg &&
    lhs.reserved == rhs.reserved;
}

void expectTrue(const char * name, const bool actual)
{
  if (actual) {
    std::cout << "[PASS] " << name << '\n';
    return;
  }
  ++g_failures;
  std::cerr << "[FAIL] " << name << '\n';
}

can::Frame feedbackFrame()
{
  can::Frame frame;
  frame.id = protocol::kFeedbackFrameId;
  frame.extended = true;
  frame.dlc = static_cast<std::uint8_t>(protocol::kClassicCanDlc);
  frame.data = protocol::Payload{
    0xD2U, 0x04U, 0xC9U, 0xFDU, 0xC7U, 0xCFU, 0x00U, 0x00U};
  return frame;
}

void expectRejected(const char * name, const can::Frame & frame)
{
  const protocol::Feedback sentinel{9, 8, 7, 0x1234U};
  protocol::Feedback actual = sentinel;
  const bool accepted = can::decodeFeedbackFrame(frame, actual);
  expectTrue(name, !accepted && sameFeedback(actual, sentinel));
}

void testCommandFrame()
{
  const protocol::Command command{4U, 0x12U, 250, -100, 1571};
  can::Frame expected;
  expected.id = 0x100U;
  expected.extended = true;
  expected.remote = false;
  expected.error = false;
  expected.dlc = 8U;
  expected.data = protocol::Payload{
    0x04U, 0x12U, 0xFAU, 0x00U, 0x9CU, 0xFFU, 0x23U, 0x06U};

  expectTrue(
    "command builds 0x100 extended data frame with DLC 8 and expected bytes",
    sameFrame(can::encodeCommandFrame(command), expected));
}

void testFeedbackAcceptance()
{
  protocol::Feedback feedback;
  expectTrue(
    "0x101 extended DLC-8 feedback frame is accepted",
    can::decodeFeedbackFrame(feedbackFrame(), feedback));
  expectTrue(
    "accepted feedback decodes signed fields",
    sameFeedback(feedback, protocol::Feedback{1234, -567, -12345, 0U}));

  can::Frame reserved = feedbackFrame();
  reserved.data[6] = 0x34U;
  reserved.data[7] = 0x12U;
  feedback = protocol::Feedback{};
  const bool accepted = can::decodeFeedbackFrame(reserved, feedback);
  expectTrue(
    "non-zero reserved bytes are ignored without rejecting the feedback frame",
    accepted && feedback.x_mm == 1234 && feedback.y_mm == -567 &&
    feedback.yaw_centi_deg == -12345 && feedback.reserved == 0x1234U);
}

void testFeedbackRejection()
{
  can::Frame frame = feedbackFrame();
  frame.extended = false;
  expectRejected("standard 11-bit 0x101 frame is rejected", frame);

  frame = feedbackFrame();
  frame.id = 0x100U;
  expectRejected("extended frame with command ID 0x100 is rejected", frame);

  frame = feedbackFrame();
  frame.id = 0x102U;
  expectRejected("extended frame with unrelated ID 0x102 is rejected", frame);

  frame = feedbackFrame();
  frame.id = 0x20000101U;
  expectRejected("frame ID outside 29 bits is rejected", frame);

  frame = feedbackFrame();
  frame.dlc = 7U;
  expectRejected("feedback frame with DLC 7 is rejected", frame);

  frame = feedbackFrame();
  frame.dlc = 9U;
  expectRejected("feedback frame with DLC 9 is rejected", frame);

  frame = feedbackFrame();
  frame.remote = true;
  expectRejected("remote feedback frame is rejected", frame);

  frame = feedbackFrame();
  frame.error = true;
  expectRejected("error feedback frame is rejected", frame);
}
}  // namespace

int main()
{
  testCommandFrame();
  testFeedbackAcceptance();
  testFeedbackRejection();

  if (g_failures != 0) {
    std::cerr << g_failures << " test(s) failed\n";
    return 1;
  }
  std::cout << "All CAN frame codec tests passed\n";
  return 0;
}

