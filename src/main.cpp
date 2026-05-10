#include <Arduino.h>
#include <WiFi.h>
#include "config.h"
#include "crc32.h"
#include "storage.h"
#include "file_index.h"
#include "serial_protocol.h"
#include "http_upload.h"
#include "led_status.h"

void setup() {
  ledInit();
  ledSetState(LED_BOOT);

  Serial.begin(115200);

  uint32_t t0 = millis();
  while (!Serial && (millis() - t0 < 5000)) {
    ledUpdate();
    delay(10);
  }
  delay(500);

  LOGD("\n=== QingDrop v" FW_VERSION " ===\n");

  crcInit();
  ledUpdate();
  LOGD("[CRC] table ready\n");

  gSDok = initSD();
  ledUpdate();
  LOGD("[SD] %s\n", gSDok ? "mounted" : "FAILED");

  if (!gSDok) {
    ledSetState(LED_ERROR);
    LOGD("[LED] ERROR - no SD\n");
    return;
  }

  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);
  ledUpdate();
  LOGD("[WiFi] AP: %s  IP: %s\n", AP_SSID, WiFi.softAPIP().toString().c_str());

  initHTTP();
  ledUpdate();
  LOGD("[HTTP] server started\n");

  idxRefresh();
  LOGD("[INIT] ready, %d files indexed\n", gIdxCnt);

  ledSetState(gIdxCnt > 0 ? LED_READY : LED_IDLE);
  LOGD("[LED] %s\n", gIdxCnt > 0 ? "READY" : "IDLE");
}

void loop() {
  srvHandleClient();
  pollSerial();
  ledUpdate();
}
