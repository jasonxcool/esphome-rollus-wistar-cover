#include "wistar.h"

namespace esphome {
namespace wistar {

uint8_t crc8(const uint8_t *data, size_t n) {
  uint8_t c = 0x00;
  for (size_t i = 0; i < n; i++) {
    c ^= data[i];
    for (int b = 0; b < 8; b++)
      c = (c & 0x80) ? static_cast<uint8_t>((c << 1) ^ 0x07) : static_cast<uint8_t>(c << 1);
  }
  return c;
}

void build_frame(uint8_t command, uint32_t address, uint8_t counter, uint8_t o[8]) {
  const uint8_t a0 = (address >> 16) & 0xFF;
  const uint8_t a1 = (address >> 8) & 0xFF;
  const uint8_t a2 = address & 0xFF;
  const uint8_t o6 = counter ^ command;
  const uint8_t msg[5] = {command, a0, a1, a2, o6};
  const uint8_t k = crc8(msg, 5);
  o[0] = k;
  o[1] = k;
  o[2] = k ^ command;
  o[3] = a0 ^ k;
  o[4] = a1 ^ k;
  o[5] = a2 ^ k;
  o[6] = o6;
  o[7] = k;
}

}  // namespace wistar
}  // namespace esphome
