#include "led_status.h"
#include "config.h"
#include "esp32-hal-rgb-led.h"

struct Color { uint8_t r, g, b; };

static const Color COL_BLACK   = {  0,   0,   0};
static const Color COL_RED     = {200,   0,   0};
static const Color COL_BLUE    = {  0,  80, 220};
static const Color COL_WHITE   = {120, 120, 120};
static const Color COL_YELLOW  = {200, 180,   0};
static const Color COL_CYAN    = {  0, 200, 200};
static const Color COL_PURPLE  = {160,   0, 200};
static const Color COL_GREEN   = {  0, 200,  80};

static LedState gLedState = LED_BOOT;
static uint32_t gLedTs = 0;
static bool gCdcActive = false;

static uint8_t scale8(uint8_t v, uint8_t s) {
  return (uint16_t(v) * s) >> 8;
}

static void wsSend(const Color& c, uint8_t brightness = 255) {
  uint8_t capped = (uint16_t)brightness * LED_MAX_BRIGHTNESS / 255;
  neopixelWrite(PIN_LED,
    scale8(c.r, capped),
    scale8(c.g, capped),
    scale8(c.b, capped));
}

static uint8_t calcBreath(uint32_t periodMs) {
  uint32_t t = millis() % periodMs;
  uint32_t half = periodMs / 2;
  if (t < half) return (uint32_t)(t * LED_MAX_BRIGHTNESS) / half;
  return (uint32_t)((periodMs - t) * LED_MAX_BRIGHTNESS) / half;
}

void ledInit() {
  pinMode(PIN_LED, OUTPUT);
  neopixelWrite(PIN_LED, 0, 0, 0);
  gLedTs = millis();
}

void ledSetState(LedState s) {
  if (gLedState != s) {
    gLedState = s;
    gLedTs = millis();
  }
}

LedState ledGetState() {
  return gLedState;
}

void ledSetCdc(bool active) {
  gCdcActive = active;
}

void ledUpdate() {
  uint32_t now = millis();
  uint32_t dt = now - gLedTs;

  switch (gLedState) {

    case LED_BOOT:
      if (dt % 400 < 200) {
        wsSend(COL_YELLOW);
      } else {
        wsSend(COL_BLACK);
      }
      break;

    case LED_IDLE:
      wsSend(gCdcActive ? COL_GREEN : COL_WHITE, calcBreath(3000));
      break;

    case LED_READY:
      if (gCdcActive) {
        wsSend(COL_BLUE, 200);
      } else {
        wsSend(COL_BLUE, calcBreath(3000));
      }
      break;

    case LED_UPLOADING:
      if (dt % 600 < 300) {
        wsSend(COL_PURPLE, 220);
      } else {
        wsSend(COL_PURPLE, 40);
      }
      break;

    case LED_TRANSFERRING:
      if (dt % 300 < 150) {
        wsSend(COL_CYAN);
      } else {
        wsSend(COL_BLACK);
      }
      break;

    case LED_ERROR:
      wsSend(COL_RED);
      break;
  }
}
