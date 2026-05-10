#include "storage.h"
#include "config.h"

SPIClass gSDspi(FSPI);
bool gSDok = false;

void pathMf(const char* id, char* b, size_t s) {
  snprintf(b, s, "%s/%s.json", STORE_DIR, id);
}

void pathDat(const char* id, char* b, size_t s) {
  snprintf(b, s, "%s/%s.bin", STORE_DIR, id);
}

bool loadFile(const char* path, char* buf, size_t cap) {
  File f = SD.open(path, FILE_READ);
  if (!f) return false;
  size_t n = f.read((uint8_t*)buf, cap - 1);
  f.close();
  buf[n] = 0;
  return n > 0;
}

bool saveFile(const char* path, const char* txt) {
  File f = SD.open(path, FILE_WRITE);
  if (!f) return false;
  f.print(txt);
  f.flush();
  f.close();
  return true;
}

uint64_t sdFree() {
  uint64_t t = SD.totalBytes(), u = SD.usedBytes();
  return (t > u) ? (t - u) : 0;
}

void jStr(const char* j, const char* key, char* out, size_t cap) {
  out[0] = 0;
  char pat[64];
  snprintf(pat, sizeof(pat), "\"%s\":\"", key);
  const char* s = strstr(j, pat);
  if (!s) return;
  s += strlen(pat);
  const char* e = strchr(s, '"');
  if (!e) return;
  size_t n = (size_t)(e - s);
  if (n >= cap) n = cap - 1;
  memcpy(out, s, n);
  out[n] = 0;
}

uint64_t jNum(const char* j, const char* key) {
  char pat[64];
  snprintf(pat, sizeof(pat), "\"%s\":", key);
  const char* s = strstr(j, pat);
  if (!s) return 0;
  return strtoull(s + strlen(pat), nullptr, 10);
}

bool validId(const char* id) {
  size_t n = strlen(id);
  if (n < 1 || n >= FID_MAX) return false;
  for (size_t i = 0; i < n; i++) {
    char c = id[i];
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
          (c >= '0' && c <= '9') || c == '_' || c == '-'))
      return false;
  }
  return true;
}

String urlDec(const String& in) {
  String r;
  r.reserve(in.length());
  for (int i = 0; i < in.length(); i++) {
    if (in[i] == '%' && i + 2 < in.length()) {
      char h[] = "0x00";
      h[2] = in[i + 1]; h[3] = in[i + 2];
      r += (char)strtol(h, NULL, 16);
      i += 2;
    } else if (in[i] == '+') {
      r += ' ';
    } else {
      r += in[i];
    }
  }
  return r;
}

String sanitizeName(String n) {
  n = urlDec(n);
  const char bad[] = "\\:*?\"<>|/";
  for (size_t i = 0; i < strlen(bad); i++)
    n.replace(String(bad[i]), "_");
  if (!n.length()) n = "unnamed.bin";
  if (n.length() > MAX_FNAME) n = n.substring(0, MAX_FNAME);
  return n;
}

bool initSD() {
  pinMode(PIN_SD_CS, OUTPUT);
  digitalWrite(PIN_SD_CS, HIGH);
  delay(200);

  gSDspi.begin(PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
  delay(200);

  if (!SD.begin(PIN_SD_CS, gSDspi, 400000)) {
    LOGD("SD mount failed\n");
    return false;
  }

  LOGD("SD OK, %llu MB\n", (unsigned long long)(SD.cardSize() / (1024 * 1024)));

  if (!SD.exists(STORE_DIR)) SD.mkdir(STORE_DIR);
  return true;
}
