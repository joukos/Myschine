// Pattern files in the flash file system (LittleFS). Core 1 only.
// Each call that writes pauses both cores while flash is erased/programmed, so
// only save while the sequencer is stopped.
#pragma once
#include <stddef.h>

// Slot numbers: 0..15 = patterns, STORAGE_LAYOUTS = the Custom layouts file
constexpr int STORAGE_LAYOUTS = 100;

bool storage_begin();                                   // false: no file system (patterns not kept)
bool storage_load(int slot, void *buf, size_t len);     // true if a file of exactly `len` bytes was read
bool storage_save(int slot, const void *buf, size_t len);
