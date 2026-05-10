#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include "config.h"

extern SPIClass gSDspi;
extern bool gSDok;

void pathMf(const char* id, char* b, size_t s);
void pathDat(const char* id, char* b, size_t s);
bool loadFile(const char* path, char* buf, size_t cap);
bool saveFile(const char* path, const char* txt);
uint64_t sdFree();

void jStr(const char* j, const char* key, char* out, size_t cap);
uint64_t jNum(const char* j, const char* key);
bool validId(const char* id);
String urlDec(const String& in);
String sanitizeName(String n);

bool initSD();
