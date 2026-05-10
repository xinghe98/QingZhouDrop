#pragma once
#include <Arduino.h>

enum LedState : uint8_t {
  LED_BOOT         = 0,
  LED_IDLE         = 1,
  LED_READY        = 2,
  LED_UPLOADING    = 3,
  LED_TRANSFERRING = 4,
  LED_ERROR        = 5
};

void ledInit();
void ledSetState(LedState s);
LedState ledGetState();
void ledSetCdc(bool active);
void ledUpdate();
