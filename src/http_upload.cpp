#include "http_upload.h"
#include "config.h"
#include "crc32.h"
#include "storage.h"
#include "file_index.h"
#include "led_status.h"
#include <WiFi.h>
#include <WebServer.h>
#include <SD.h>

static WebServer gSrv(80);

static String mkFid() {
  char b[FID_MAX];
  snprintf(b, sizeof(b), "F%lu_%08lX",
    (unsigned long)millis(), (unsigned long)esp_random());
  return String(b);
}

static void hJson(int code, const char* body) {
  gSrv.sendHeader("Access-Control-Allow-Origin", "*");
  gSrv.send(code, "application/json; charset=utf-8", body);
}

static void hStatus() {
  if (!gSDok) { hJson(503, "{\"ok\":false,\"error\":\"sd_card_unavailable\"}"); return; }
  char b[256];
  snprintf(b, sizeof(b),
    "{\"device\":\"" DEVICE_NAME "\",\"version\":\"" FW_VERSION "\","
    "\"sd_mounted\":true,\"ssid\":\"%s\",\"ip\":\"%s\","
    "\"total\":%llu,\"used\":%llu,\"free\":%llu,\"chunk_size\":%d}",
    AP_SSID, WiFi.softAPIP().toString().c_str(),
    (unsigned long long)SD.totalBytes(),
    (unsigned long long)SD.usedBytes(),
    (unsigned long long)sdFree(), UPLOAD_MAX);
  hJson(200, b);
}

static void hFiles() {
  if (!gSDok) { hJson(503, "{\"ok\":false,\"error\":\"sd_card_unavailable\"}"); return; }
  idxEnsure();

  String j = "{\"ok\":true,\"files\":[";
  bool first = true;
  for (int i = 0; i < gIdxCnt; i++) {
    if (!gIdx[i].active) continue;
    if (!first) j += ',';
    first = false;
    char e[280];
    snprintf(e, sizeof(e),
      "{\"file_id\":\"%s\",\"filename\":\"%s\",\"size\":%llu,"
      "\"sha256\":\"%s\",\"status\":\"READY\"}",
      gIdx[i].fid, gIdx[i].fname,
      (unsigned long long)gIdx[i].size, gIdx[i].sha);
    j += e;
  }
  j += "]}";
  hJson(200, j.c_str());
}

static void hUploadStart() {
  if (!gSrv.hasArg("filename") || !gSrv.hasArg("size") || !gSrv.hasArg("sha256")) {
    hJson(400, "{\"ok\":false,\"error\":\"missing_params\"}");
    return;
  }

  String fn = sanitizeName(gSrv.arg("filename"));
  uint64_t sz = strtoull(gSrv.arg("size").c_str(), nullptr, 10);
  String sha = gSrv.arg("sha256");

  if (sdFree() < sz + SD_RESERVE) {
    hJson(400, "{\"ok\":false,\"error\":\"no_space\"}");
    return;
  }

  String fid = mkFid();
  if (!SD.exists(STORE_DIR)) SD.mkdir(STORE_DIR);

  char mp[80];
  pathMf(fid.c_str(), mp, sizeof(mp));
  char mf[MFEST_BUF];
  snprintf(mf, sizeof(mf),
    "{\"file_id\":\"%s\",\"filename\":\"%s\",\"size\":%llu,"
    "\"sha256\":\"%s\",\"status\":\"UPLOADING\",\"created_ms\":%llu}",
    fid.c_str(), fn.c_str(),
    (unsigned long long)sz, sha.c_str(),
    (unsigned long long)millis());

  if (!saveFile(mp, mf)) {
    hJson(500, "{\"ok\":false,\"error\":\"manifest_fail\"}");
    return;
  }

  char dp[80];
  pathDat(fid.c_str(), dp, sizeof(dp));
  File f = SD.open(dp, FILE_WRITE);
  if (!f) {
    SD.remove(mp);
    hJson(500, "{\"ok\":false,\"error\":\"data_create_fail\"}");
    return;
  }
  f.close();

  ledSetState(LED_UPLOADING);

  char r[128];
  snprintf(r, sizeof(r),
    "{\"ok\":true,\"file_id\":\"%s\",\"chunk_size\":%d}",
    fid.c_str(), UPLOAD_MAX);
  hJson(200, r);
}

static void hUploadChunk() {
  if (!gSrv.hasArg("file_id") || !gSrv.hasArg("offset")) {
    hJson(400, "{\"ok\":false,\"error\":\"missing_params\"}");
    return;
  }

  String fid = gSrv.arg("file_id");
  uint64_t off = strtoull(gSrv.arg("offset").c_str(), nullptr, 10);

  char mp[80];
  pathMf(fid.c_str(), mp, sizeof(mp));
  if (!SD.exists(mp)) {
    hJson(404, "{\"ok\":false,\"error\":\"not_found\"}");
    return;
  }

  String body = gSrv.arg("plain");
  const uint8_t* dat = (const uint8_t*)body.c_str();
  size_t len = body.length();

  if (!len) { hJson(400, "{\"ok\":false,\"error\":\"empty\"}"); return; }
  if (len > UPLOAD_MAX) { hJson(400, "{\"ok\":false,\"error\":\"too_large\"}"); return; }

  if (gSrv.hasArg("crc32")) {
    uint32_t exp = strtoul(gSrv.arg("crc32").c_str(), nullptr, 16);
    uint32_t got = crcCalc(dat, len);
    if (exp != got) {
      char e[80];
      snprintf(e, sizeof(e),
        "{\"ok\":false,\"error\":\"crc_mismatch\",\"actual\":\"%08X\"}",
        (unsigned)got);
      hJson(400, e);
      return;
    }
  }

  char dp[80];
  pathDat(fid.c_str(), dp, sizeof(dp));
  File f = SD.open(dp, FILE_WRITE);
  if (!f) { hJson(500, "{\"ok\":false,\"error\":\"open_fail\"}"); return; }

  if (!f.seek(off)) {
    f.close();
    hJson(500, "{\"ok\":false,\"error\":\"seek_fail\"}");
    return;
  }

  size_t w = f.write(dat, len);
  f.flush();
  f.close();

  if (w != len) {
    hJson(500, "{\"ok\":false,\"error\":\"write_fail\"}");
    return;
  }

  char r[128];
  snprintf(r, sizeof(r),
    "{\"ok\":true,\"offset\":%llu,\"length\":%u,\"written\":%u}",
    (unsigned long long)off, (unsigned)len, (unsigned)w);
  hJson(200, r);
}

static void hUploadFinish() {
  if (!gSrv.hasArg("file_id")) {
    hJson(400, "{\"ok\":false,\"error\":\"missing_id\"}");
    return;
  }

  String fid = gSrv.arg("file_id");
  char mp[80];
  pathMf(fid.c_str(), mp, sizeof(mp));

  if (!SD.exists(mp)) {
    hJson(404, "{\"ok\":false,\"error\":\"not_found\"}");
    return;
  }

  char buf[MFEST_BUF];
  if (!loadFile(mp, buf, sizeof(buf))) {
    hJson(500, "{\"ok\":false,\"error\":\"read_fail\"}");
    return;
  }

  char st[16];
  jStr(buf, "status", st, sizeof(st));
  if (strcmp(st, "READY") == 0) {
    hJson(200, "{\"ok\":true,\"status\":\"READY\"}");
    return;
  }

  char fi[FID_MAX], fn[MAX_FNAME + 1], sh[SHA256_LEN + 1];
  uint64_t sz = jNum(buf, "size");
  uint64_t cr = jNum(buf, "created_ms");
  jStr(buf, "file_id", fi, sizeof(fi));
  jStr(buf, "filename", fn, sizeof(fn));
  jStr(buf, "sha256", sh, sizeof(sh));

  char upd[MFEST_BUF];
  snprintf(upd, sizeof(upd),
    "{\"file_id\":\"%s\",\"filename\":\"%s\",\"size\":%llu,"
    "\"sha256\":\"%s\",\"status\":\"READY\",\"created_ms\":%llu}",
    fi, fn, (unsigned long long)sz, sh, (unsigned long long)cr);

  if (!saveFile(mp, upd)) {
    hJson(500, "{\"ok\":false,\"error\":\"update_fail\"}");
    return;
  }

  gIdxDirty = true;
  ledSetState(LED_READY);
  hJson(200, "{\"ok\":true,\"status\":\"READY\"}");
}

void initHTTP() {
  gSrv.on("/", HTTP_GET, []() {
    gSrv.send(200, "text/html",
      "<h2>QingDrop</h2>"
      "<p>/status /files /upload/start /upload/chunk /upload/finish</p>");
  });
  gSrv.on("/status", HTTP_GET, hStatus);
  gSrv.on("/files", HTTP_GET, hFiles);
  gSrv.on("/upload/start", HTTP_POST, hUploadStart);
  gSrv.on("/upload/chunk", HTTP_POST, hUploadChunk);
  gSrv.on("/upload/finish", HTTP_POST, hUploadFinish);
  gSrv.onNotFound([]() {
    hJson(404, "{\"ok\":false,\"error\":\"not_found\"}");
  });
  gSrv.begin();
}

void srvHandleClient() {
  gSrv.handleClient();
}
