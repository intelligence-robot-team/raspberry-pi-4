#include "chassis_communication/udp_command.hpp"

#include <array>
#include <cstdint>
#include <iostream>

namespace
{
namespace protocol = chassis_communication::protocol;

int g_failures = 0;

bool sameFields(const protocol::Command & lhs, const protocol::Command & rhs)
{
  return
    lhs.mode == rhs.mode &&
    lhs.seq == rhs.seq &&
    lhs.a == rhs.a &&
    lhs.b == rhs.b &&
    lhs.c == rhs.c;
}

void expectRejected(const char * name, const std::uint8_t * data, const std::size_t size)
{
  const protocol::Command sentinel{9U, 8U, 7, 6, 5};
  protocol::Command actual = sentinel;
  const bool accepted = chassis_communication::udp::decodeCommandDatagram(data, size, actual);
  if (!accepted && sameFields(actual, sentinel)) {
    std::cout << "[PASS] " << name << '\n';
    return;
  }

  ++g_failures;
  std::cerr << "[FAIL] " << name << " (accepted=" << accepted << ")\n";
}

void testValidDatagram()
{
  const std::array<std::uint8_t, 8> datagram{
    0x04U, 0x12U, 0xFAU, 0x00U, 0x9CU, 0xFFU, 0x23U, 0x06U};
  const protocol::Command expected{4U, 0x12U, 250, -100, 1571};
  protocol::Command actual;
  const bool accepted = chassis_communication::udp::decodeCommandDatagram(
    datagram.data(), datagram.size(), actual);
  if (accepted && sameFields(actual, expected)) {
    std::cout << "[PASS] eight-byte datagram decodes to the command fields\n";
    return;
  }

  ++g_failures;
  std::cerr << "[FAIL] valid eight-byte datagram (accepted=" << accepted << ")\n";
}

void testInvalidLengths()
{
  const std::array<std::uint8_t, 9> bytes{
    0x04U, 0x12U, 0xFAU, 0x00U, 0x9CU, 0xFFU, 0x23U, 0x06U, 0x00U};
  expectRejected("empty datagram is rejected", bytes.data(), 0U);
  expectRejected("seven-byte datagram is rejected", bytes.data(), 7U);
  expectRejected("nine-byte datagram is rejected", bytes.data(), 9U);
  expectRejected("null pointer with eight-byte size is rejected", nullptr, 8U);
}
}  // namespace

int main()
{
  testValidDatagram();
  testInvalidLengths();

  if (g_failures != 0) {
    std::cerr << g_failures << " test(s) failed\n";
    return 1;
  }
  std::cout << "All UDP command datagram tests passed\n";
  return 0;
}

