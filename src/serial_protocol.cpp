#include "serial_protocol.h"
#include "config.h"
#include "crc32.h"
#include "storage.h"
#include "file_index.h"
#include "led_status.h"
#include <WiFi.h>
#include <SD.h>

static char gCmdBuf[SERIAL_BUF];
static size_t gCmdLen = 0;
static uint32_t gCmdTs = 0;
static uint32_t gCdcActivityTs = 0;
#define CDC_ACTIVITY_TIMEOUT 5000

static void sSend(const char* s) {
  Serial.print(s);
  Serial.write('\n');
  Serial.flush();
  gCdcActivityTs = millis();
  ledSetCdc(true);
}

static void cHello() {
  sSend("{\"ok\":true,\"device\":\"" DEVICE_NAME "\",\"version\":\"" FW_VERSION "\"}");
}

static void cStatus() {
  if (!gSDok) { sSend("{\"ok\":false,\"error\":\"sd_card_unavailable\"}"); return; }
  char b[200];
  snprintf(b, sizeof(b),
    "{\"ok\":true,\"ip\":\"%s\",\"total\":%llu,\"used\":%llu,\"free\":%llu}",
    WiFi.softAPIP().toString().c_str(),
    (unsigned long long)SD.totalBytes(),
    (unsigned long long)SD.usedBytes(),
    (unsigned long long)sdFree());
  sSend(b);
}

static void cList() {
  if (!gSDok) { sSend("{\"ok\":false,\"error\":\"sd_card_unavailable\"}"); return; }
  idxEnsure();

  Serial.print("{\"ok\":true,\"files\":[");
  bool first = true;
  for (int i = 0; i < gIdxCnt; i++) {
    if (!gIdx[i].active) continue;
    if (!first) Serial.print(',');
    first = false;
    char e[300];
    snprintf(e, sizeof(e),
      "{\"file_id\":\"%s\",\"filename\":\"%s\",\"size\":%llu,"
      "\"sha256\":\"%s\",\"status\":\"READY\",\"created_ms\":%llu}",
      gIdx[i].fid, gIdx[i].fname,
      (unsigned long long)gIdx[i].size,
      gIdx[i].sha,
      (unsigned long long)gIdx[i].created);
    Serial.print(e);
  }
  Serial.print("]}");
  Serial.write('\n');
  Serial.flush();
}

static void cManifest(const char* fid) {
  if (!validId(fid)) { sSend("{\"ok\":false,\"error\":\"invalid_id\"}"); return; }
  char mp[80];
  pathMf(fid, mp, sizeof(mp));
  char buf[MFEST_BUF];
  if (!loadFile(mp, buf, sizeof(buf))) {
    sSend("{\"ok\":false,\"error\":\"not_found\"}");
    return;
  }
  sSend(buf);
}

static void cGet(const char* fid, uint64_t off, size_t len) {
  if (!gSDok) { sSend("{\"ok\":false,\"error\":\"sd_card_unavailable\"}"); return; }
  if (!validId(fid)) { sSend("{\"ok\":false,\"error\":\"invalid_id\"}"); return; }
  if (len == 0 || len > GET_MAX_LEN) {
    sSend("{\"ok\":false,\"error\":\"bad_length\"}");
    return;
  }

  char dp[80];
  pathDat(fid, dp, sizeof(dp));
  if (!SD.exists(dp)) { sSend("{\"ok\":false,\"error\":\"not_found\"}"); return; }

  ledSetState(LED_TRANSFERRING);

  File f = SD.open(dp, FILE_READ);
  if (!f) { sSend("{\"ok\":false,\"error\":\"open_fail\"}"); return; }

  uint64_t fsz = f.size();
  if (off >= fsz) {
    f.close();
    sSend("{\"ok\":false,\"error\":\"bad_offset\"}");
    return;
  }
  if (off + len > fsz) len = (size_t)(fsz - off);

  uint8_t rb[GET_BUF];
  f.seek(off);
  CrcAcc crc;
  size_t rem = len, actual = 0;
  while (rem > 0) {
    size_t want = (rem > GET_BUF) ? GET_BUF : rem;
    size_t got = f.read(rb, want);
    if (!got) break;
    crc.add(rb, got);
    actual += got;
    rem -= got;
  }
  uint32_t cv = crc.get();
  len = actual;

  if (!len) { f.close(); sSend("{\"ok\":false,\"error\":\"read_fail\"}"); return; }

  char hdr[120];
  snprintf(hdr, sizeof(hdr), "DATA %s %llu %u %08X",
    fid, (unsigned long long)off, (unsigned)len, (unsigned)cv);
  Serial.print(hdr);
  Serial.write('\n');
  gCdcActivityTs = millis();

  f.seek(off);
  rem = len;
  while (rem > 0) {
    size_t want = (rem > GET_BUF) ? GET_BUF : rem;
    size_t got = f.read(rb, want);
    if (!got) break;
    Serial.write(rb, got);
    rem -= got;
  }
  f.close();

  Serial.write('\n');
  Serial.print("END\n");
  Serial.flush();
  gCdcActivityTs = millis();

  ledSetState(gIdxCnt > 0 ? LED_READY : LED_IDLE);
}

static void cAck(const char* fid, const char* sha) {
  if (!validId(fid)) { sSend("{\"ok\":false,\"error\":\"invalid_id\"}"); return; }
  char mp[80];
  pathMf(fid, mp, sizeof(mp));

  if (!SD.exists(mp)) { sSend("{\"ok\":true,\"note\":\"already_removed\"}"); return; }

  char buf[MFEST_BUF];
  if (!loadFile(mp, buf, sizeof(buf))) {
    sSend("{\"ok\":true,\"note\":\"already_removed\"}");
    return;
  }

  char exp[SHA256_LEN + 1];
  jStr(buf, "sha256", exp, sizeof(exp));
  if (exp[0] && strcmp(exp, sha) != 0) {
    sSend("{\"ok\":false,\"error\":\"sha256_mismatch\"}");
    return;
  }

  char dp[80];
  pathDat(fid, dp, sizeof(dp));
  if (SD.exists(dp)) SD.remove(dp);
  SD.remove(mp);

  idxRemove(fid);
  sSend("{\"ok\":true}");
  ledSetState(gIdxCnt > 0 ? LED_READY : LED_IDLE);
}

static void cDelete(const char* fid) {
  if (!validId(fid)) { sSend("{\"ok\":false,\"error\":\"invalid_id\"}"); return; }
  char dp[80], mp[80];
  pathDat(fid, dp, sizeof(dp));
  pathMf(fid, mp, sizeof(mp));
  bool had = SD.exists(mp);
  if (SD.exists(dp)) SD.remove(dp);
  SD.remove(mp);
  idxRemove(fid);
  sSend(had ? "{\"ok\":true}" : "{\"ok\":true,\"note\":\"already_removed\"}");
  ledSetState(gIdxCnt > 0 ? LED_READY : LED_IDLE);
}

static void cCleanup() {
  if (!gSDok) { sSend("{\"ok\":false,\"error\":\"sd_card_unavailable\"}"); return; }
  int cnt = 0;

  File root = SD.open(STORE_DIR);
  if (!root || !root.isDirectory()) {
    if (root) root.close();
    sSend("{\"ok\":true,\"cleaned\":0}");
    return;
  }

  while (true) {
    File ent = root.openNextFile();
    if (!ent) break;
    if (ent.isDirectory()) { ent.close(); continue; }

    const char* nm = ent.name();
    ent.close();

    const char* base = strrchr(nm, '/');
    base = base ? base + 1 : nm;
    size_t len = strlen(base);
    if (len < 6 || strcmp(base + len - 5, ".json") != 0) continue;

    char fid[FID_MAX];
    size_t il = len - 5;
    if (il >= FID_MAX) continue;
    memcpy(fid, base, il);
    fid[il] = 0;

    char mp[80];
    pathMf(fid, mp, sizeof(mp));
    char buf[MFEST_BUF];
    if (loadFile(mp, buf, sizeof(buf))) {
      char st[16];
      jStr(buf, "status", st, sizeof(st));
      if (strcmp(st, "UPLOADING") == 0) {
        char dp[80];
        pathDat(fid, dp, sizeof(dp));
        if (SD.exists(dp)) SD.remove(dp);
        SD.remove(mp);
        cnt++;
      }
    }
  }
  root.close();
  gIdxDirty = true;

  char r[48];
  snprintf(r, sizeof(r), "{\"ok\":true,\"cleaned\":%d}", cnt);
  sSend(r);
}

static void cmdDispatch(char* line) {
  size_t n = strlen(line);
  while (n > 0 && (line[n - 1] == ' ' || line[n - 1] == '\t'))
    line[--n] = 0;
  if (!n) return;

  if (strcmp(line, "HELLO") == 0) { cHello(); return; }
  if (strcmp(line, "STATUS") == 0) { cStatus(); return; }
  if (strcmp(line, "LIST") == 0) { cList(); return; }
  if (strcmp(line, "CLEANUP") == 0) { cCleanup(); return; }
  if (strncmp(line, "MANIFEST ", 9) == 0) { cManifest(line + 9); return; }
  if (strncmp(line, "DELETE ", 7) == 0) { cDelete(line + 7); return; }

  if (strncmp(line, "GET ", 4) == 0) {
    char* sv;
    char* a = strtok_r(line + 4, " ", &sv);
    char* b = strtok_r(nullptr, " ", &sv);
    char* c = strtok_r(nullptr, " ", &sv);
    if (!a || !b || !c) { sSend("{\"ok\":false,\"error\":\"bad_get\"}"); return; }
    cGet(a, strtoull(b, nullptr, 10), (size_t)strtoul(c, nullptr, 10));
    return;
  }

  if (strncmp(line, "ACK ", 4) == 0) {
    char* sv;
    char* a = strtok_r(line + 4, " ", &sv);
    char* b = strtok_r(nullptr, " ", &sv);
    if (!a || !b) { sSend("{\"ok\":false,\"error\":\"bad_ack\"}"); return; }
    cAck(a, b);
    return;
  }

  sSend("{\"ok\":false,\"error\":\"unknown_command\"}");
}

void pollSerial() {
  while (Serial.available()) {
    char c = Serial.read();
    gCmdTs = millis();
    gCdcActivityTs = millis();
    ledSetCdc(true);

    if (c == '\n') {
      gCmdBuf[gCmdLen] = 0;
      cmdDispatch(gCmdBuf);
      gCmdLen = 0;
      return;
    } else if (c == '\r') {
      // skip
    } else {
      if (gCmdLen < CMD_MAX_LEN) {
        gCmdBuf[gCmdLen++] = c;
      } else {
        gCmdLen = 0;
        sSend("{\"ok\":false,\"error\":\"line_too_long\"}");
      }
    }
  }

  if (gCmdLen > 0 && (millis() - gCmdTs) > CMD_TIMEOUT) {
    gCmdLen = 0;
  }

  if (gCdcActivityTs > 0 && (millis() - gCdcActivityTs) > CDC_ACTIVITY_TIMEOUT) {
    ledSetCdc(false);
  }
}
