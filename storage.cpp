#include <Arduino.h>
#include <LittleFS.h>
#include <stdio.h>

#include "storage.h"

namespace {
bool fs_ok = false;

void path(int slot, char *buf, size_t n) {
  if (slot == STORAGE_LAYOUTS) snprintf(buf, n, "/layouts.bin");
  else snprintf(buf, n, "/pattern%02d.bin", slot + 1);
}
}  // namespace

bool storage_begin() {
  // Fails if the build has no file system (Tools > Flash Size "no FS").
  fs_ok = LittleFS.begin();
  return fs_ok;
}

bool storage_load(int slot, void *buf, size_t len) {
  if (!fs_ok) return false;
  char p[24];
  path(slot, p, sizeof p);
  File f = LittleFS.open(p, "r");
  if (!f) return false;
  bool ok = f.size() == len && (size_t)f.read((uint8_t *)buf, len) == len;
  f.close();
  return ok;
}

bool storage_save(int slot, const void *buf, size_t len) {
  if (!fs_ok) return false;
  char p[24];
  path(slot, p, sizeof p);
  File f = LittleFS.open(p, "w");
  if (!f) return false;
  bool ok = f.write((const uint8_t *)buf, len) == len;
  f.close();
  return ok;
}
