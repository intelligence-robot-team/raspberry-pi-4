#include "chassis_communication/protocol.hpp"

#include <cstdint>
#include <iostream>
#include <string>

namespace
{
namespace protocol = chassis_communication::protocol;

static_assert(protocol::kCommandFrameId == 0x100U, "command frame ID changed");
static_assert(protocol::kFeedbackFrameId == 0x101U, "feedback frame ID changed");
static_assert(protocol::kUseExtendedFrame, "frames must be extended-format CAN");
static_assert(protocol::kClassicCanDlc == 8U, "frames must have an eight-byte payload");

int g_failures = 0;

std::string hex(const protocol::Payload & payload)
{
  static constexpr char kDigits[] = "0123456789ABCDEF";
  std::string text;
  for (const std::uint8_t byte : payload) {
    if (!text.empty()) {
      text.push_back(' ');
    }
    text.push_back(kDigits[(byte >> 4U) & 0x0FU]);
    text.push_back(kDigits[byte & 0x0FU]);
  }
  return text;
}

void expectCommandBytes(
  const char * name,
  const protocol::Command & command,
  const protocol::Payload & expected)
{
  const protocol::Payload actual = protocol::encodeCommand(command);
  if (actual == expected) {
    std::cout << "[PASS] " << name << '\n';
    return;
  }

  ++g_failures;
  std::cerr << "[FAIL] " << name << "\n  expected: " << hex(expected)
            << "\n  actual:   " << hex(actual) << '\n';
}

void expectFeedback(
  const char * name,
  const protocol::Payload & payload,
  const protocol::Feedback & expected)
{
  const protocol::Feedback actual = protocol::decodeFeedback(payload);
  const bool matches =
    actual.x_mm == expected.x_mm &&
    actual.y_mm == expected.y_mm &&
    actual.yaw_centi_deg == expected.yaw_centi_deg &&
    actual.reserved == expected.reserved;
  if (matches) {
    std::cout << "[PASS] " << name << '\n';
    return;
  }

  ++g_failures;
  std::cerr << "[FAIL] " << name << "\n  payload: " << hex(payload)
            << "\n  expected: x=" << expected.x_mm
            << " y=" << expected.y_mm
            << " yaw=" << expected.yaw_centi_deg
            << " reserved=" << expected.reserved
            << "\n  actual:   x=" << actual.x_mm
            << " y=" << actual.y_mm
            << " yaw=" << actual.yaw_centi_deg
            << " reserved=" << actual.reserved << '\n';
}

void expectDecodedCommand(
  const char * name,
  const protocol::Payload & payload,
  const protocol::Command & expected)
{
  const protocol::Command actual = protocol::decodeCommand(payload);
  const bool matches =
    actual.mode == expected.mode &&
    actual.seq == expected.seq &&
    actual.a == expected.a &&
    actual.b == expected.b &&
    actual.c == expected.c;
  if (matches) {
    std::cout << "[PASS] " << name << '\n';
    return;
  }

  ++g_failures;
  std::cerr << "[FAIL] " << name << "\n  payload: " << hex(payload)
            << "\n  expected: mode=" << static_cast<unsigned>(expected.mode)
            << " seq=" << static_cast<unsigned>(expected.seq)
            << " a=" << expected.a
            << " b=" << expected.b
            << " c=" << expected.c
            << "\n  actual:   mode=" << static_cast<unsigned>(actual.mode)
            << " seq=" << static_cast<unsigned>(actual.seq)
            << " a=" << actual.a
            << " b=" << actual.b
            << " c=" << actual.c << '\n';
}

void testCommandEncoding()
{
  using protocol::Command;
  using protocol::Payload;

  expectCommandBytes(
    "STOP (mode=0)",
    Command{0U, 0x12U, 0, 0, 0},
    Payload{0x00U, 0x12U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U});

  expectCommandBytes(
    "MOVE_TO_POSE (mode=1, A=500, B=0, C=0)",
    Command{1U, 0x12U, 500, 0, 0},
    Payload{0x01U, 0x12U, 0xF4U, 0x01U, 0x00U, 0x00U, 0x00U, 0x00U});

  expectCommandBytes(
    "HEADING_SPEED (mode=2, A=200, B=0, C=300)",
    Command{2U, 0x12U, 200, 0, 300},
    Payload{0x02U, 0x12U, 0xC8U, 0x00U, 0x00U, 0x00U, 0x2CU, 0x01U});

  expectCommandBytes(
    "WORLD_VELOCITY (mode=3, A=250, B=-100, C=1571)",
    Command{3U, 0x12U, 250, -100, 1571},
    Payload{0x03U, 0x12U, 0xFAU, 0x00U, 0x9CU, 0xFFU, 0x23U, 0x06U});

  expectCommandBytes(
    "BODY_VELOCITY (mode=4, A=250, B=-100, C=1571)",
    Command{4U, 0x12U, 250, -100, 1571},
    Payload{0x04U, 0x12U, 0xFAU, 0x00U, 0x9CU, 0xFFU, 0x23U, 0x06U});

  expectCommandBytes(
    "unknown mode and A/B/C are passed through without interpretation",
    Command{0x7FU, 0xA5U, 32767, -32768, -2},
    Payload{0x7FU, 0xA5U, 0xFFU, 0x7FU, 0x00U, 0x80U, 0xFEU, 0xFFU});

  std::uint8_t seq = 255U;
  expectCommandBytes(
    "seq=255 is encoded as one byte",
    Command{0U, seq, 0, 0, 0},
    Payload{0x00U, 0xFFU, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U});
  ++seq;
  expectCommandBytes(
    "uint8 seq wraps to zero",
    Command{0U, seq, 0, 0, 0},
    Payload{0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U});
}

void testCommandDecoding()
{
  using protocol::Command;
  using protocol::Payload;

  expectDecodedCommand(
    "command payload decodes mode, seq, and signed little-endian fields",
    Payload{0x04U, 0x12U, 0xFAU, 0x00U, 0x9CU, 0xFFU, 0x23U, 0x06U},
    Command{4U, 0x12U, 250, -100, 1571});

  expectDecodedCommand(
    "command decode preserves unknown mode and int16 boundaries",
    Payload{0x7FU, 0xA5U, 0xFFU, 0x7FU, 0x00U, 0x80U, 0xFEU, 0xFFU},
    Command{0x7FU, 0xA5U, 32767, -32768, -2});
}

void testFeedbackDecoding()
{
  using protocol::Feedback;
  using protocol::Payload;

  expectFeedback(
    "zero feedback",
    Payload{0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U},
    Feedback{0, 0, 0, 0U});

  expectFeedback(
    "positive and negative little-endian feedback fields",
    Payload{0xD2U, 0x04U, 0xC9U, 0xFDU, 0xC7U, 0xCFU, 0x00U, 0x00U},
    Feedback{1234, -567, -12345, 0U});

  expectFeedback(
    "signed int16 minimum and maximum feedback fields",
    Payload{0x00U, 0x80U, 0xFFU, 0x7FU, 0x00U, 0x80U, 0x00U, 0x00U},
    Feedback{-32768, 32767, -32768, 0U});

  expectFeedback(
    "reserved bits are preserved without changing the pose fields",
    Payload{0x01U, 0x00U, 0x02U, 0x00U, 0x03U, 0x00U, 0x34U, 0x12U},
    Feedback{1, 2, 3, 0x1234U});
}
}  // namespace

int main()
{
  testCommandEncoding();
  testCommandDecoding();
  testFeedbackDecoding();

  if (g_failures != 0) {
    std::cerr << g_failures << " test(s) failed\n";
    return 1;
  }
  std::cout << "All chassis_protocol tests passed\n";
  return 0;
}
