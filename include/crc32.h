#pragma once
#include <Arduino.h>

extern uint32_t gCrcTab[256];

struct CrcAcc {
  uint32_t c;
  CrcAcc() : c(0xFFFFFFFF) {}
  void add(const uint8_t* d, size_t n);
  uint32_t get();
};

void crcInit();
uint32_t crcCalc(const uint8_t* d, size_t n);
