#include <map>
#include <vector>
#include <string.h>
#include "../../../storage.h"
std::map<int, std::vector<uint8_t>> g_files;
bool g_fs_ok = true;
int g_file_writes = 0;
bool storage_begin() { return g_fs_ok; }
bool storage_load(int slot, void *buf, size_t len) {
  auto it = g_files.find(slot);
  if (!g_fs_ok || it == g_files.end() || it->second.size() != len) return false;
  memcpy(buf, it->second.data(), len);
  return true;
}
bool storage_save(int slot, const void *buf, size_t len) {
  if (!g_fs_ok) return false;
  g_files[slot].assign((const uint8_t *)buf, (const uint8_t *)buf + len);
  g_file_writes++;
  return true;
}
