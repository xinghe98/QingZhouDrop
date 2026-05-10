#pragma once
#include <Arduino.h>

#define PIN_LED 48
#define LED_MAX_BRIGHTNESS 50

#define PIN_SD_CS 10
#define PIN_SD_MOSI 11
#define PIN_SD_SCK 12
#define PIN_SD_MISO 13

#define AP_SSID "QingDrop"
#define AP_PASS "12345678"
#define DEVICE_NAME "QingDrop"
#define FW_VERSION "0.1.0"

#define STORE_DIR "/qd"

#define MAX_INDEX 32
#define MAX_FNAME 80
#define SHA256_LEN 64
#define FID_MAX 24

#define SERIAL_BUF 512
#define CMD_MAX_LEN 256
#define CMD_TIMEOUT 2000

#define GET_MAX_LEN 8192
#define GET_BUF 1024
#define MFEST_BUF 512

#define UPLOAD_MAX 8192
#define SD_RESERVE (200ULL * 1024ULL * 1024ULL)

#define IDX_TTL_MS 5000

#define DEBUG_ENABLED 1
#if DEBUG_ENABLED
#define LOGD(...) Serial.printf(__VA_ARGS__)
#else
#define LOGD(...)
#endif

struct FileEntry
{
  char fid[FID_MAX];
  char fname[MAX_FNAME + 1];
  uint64_t size;
  char sha[SHA256_LEN + 1];
  uint64_t created;
  bool active;
};
