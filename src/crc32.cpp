#include "crc32.h"

uint32_t gCrcTab[256];

void crcInit() {
  for (uint32_t i = 0; i < 256; i++) {
    uint32_t c = i;
    for (int j = 0; j < 8; j++)
      c = (c & 1) ? ((c >> 1) ^ 0xEDB88320U) : (c >> 1);
    gCrcTab[i] = c;
  }
}

uint32_t crcCalc(const uint8_t* d, size_t n) {
  uint32_t c = 0xFFFFFFFF;
  for (size_t i = 0; i < n; i++)
    c = (c >> 8) ^ gCrcTab[(c ^ d[i]) & 0xFF];
  return c ^ 0xFFFFFFFF;
}

void CrcAcc::add(const uint8_t* d, size_t n) {
  for (size_t i = 0; i < n; i++)
    c = (c >> 8) ^ gCrcTab[(c ^ d[i]) & 0xFF];
}

uint32_t CrcAcc::get() {
  return c ^ 0xFFFFFFFF;
}
