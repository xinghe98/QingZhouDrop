#pragma once
#include "config.h"

extern FileEntry gIdx[MAX_INDEX];
extern int gIdxCnt;
extern bool gIdxDirty;
extern uint32_t gIdxTs;

void idxRefresh();
void idxEnsure();
FileEntry* idxFind(const char* fid);
void idxRemove(const char* fid);
