#include "file_index.h"
#include "storage.h"
#include "config.h"

FileEntry gIdx[MAX_INDEX];
int gIdxCnt = 0;
bool gIdxDirty = true;
uint32_t gIdxTs = 0;

static bool parseMf(const char* j, FileEntry* e) {
  char st[16];
  jStr(j, "status", st, sizeof(st));
  if (strcmp(st, "READY") != 0) return false;
  memset(e, 0, sizeof(FileEntry));
  jStr(j, "file_id", e->fid, sizeof(e->fid));
  jStr(j, "filename", e->fname, sizeof(e->fname));
  jStr(j, "sha256", e->sha, sizeof(e->sha));
  e->size = jNum(j, "size");
  e->created = jNum(j, "created_ms");
  e->active = true;
  return e->fid[0] != 0;
}

void idxRefresh() {
  gIdxCnt = 0;
  if (!gSDok) return;

  File root = SD.open(STORE_DIR);
  if (!root || !root.isDirectory()) {
    if (root) root.close();
    return;
  }

  while (gIdxCnt < MAX_INDEX) {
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
    if (!loadFile(mp, buf, sizeof(buf))) continue;

    if (parseMf(buf, &gIdx[gIdxCnt])) gIdxCnt++;
  }
  root.close();
  gIdxDirty = false;
  gIdxTs = millis();
}

void idxEnsure() {
  if (gIdxDirty || (millis() - gIdxTs > IDX_TTL_MS)) idxRefresh();
}

FileEntry* idxFind(const char* fid) {
  idxEnsure();
  for (int i = 0; i < gIdxCnt; i++)
    if (gIdx[i].active && strcmp(gIdx[i].fid, fid) == 0) return &gIdx[i];
  return nullptr;
}

void idxRemove(const char* fid) {
  for (int i = 0; i < gIdxCnt; i++) {
    if (gIdx[i].active && strcmp(gIdx[i].fid, fid) == 0) {
      gIdx[i].active = false;
      if (i < gIdxCnt - 1) gIdx[i] = gIdx[gIdxCnt - 1];
      gIdxCnt--;
      return;
    }
  }
}
