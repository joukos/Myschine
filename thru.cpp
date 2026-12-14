#include "thru.h"
#include "config.h"

bool pad_in_takes(uint8_t status, uint8_t note) {
  if (!g_pad_in) return false;
  uint8_t t = status & 0xF0, ch = status & 0x0F;
  return (t == 0x80 || t == 0x90 || t == 0xA0) && ch >= g_pad_in_lo && ch <= g_pad_in_hi &&
         note >= PAD_INPUT_BASE && note < PAD_INPUT_BASE + 16;
}

void thru_feed(uint8_t c, void (*raw)(uint8_t), void (*msg)(const MidiMsg &)) {
  static uint8_t st = 0, nd = 0, d[2];
  if (c >= 0xF8) { raw(c); return; }  // real-time: anywhere, even mid-message
  if (c & 0x80) {
    nd = 0;
    if (c < 0xF0) { st = c; return; }  // channel message: wait for its data
    st = 0;                            // SysEx / system common
    raw(c);
    return;
  }
  if (!st) { raw(c); return; }  // SysEx / system common data
  d[nd++] = c;
  uint8_t need = ((st & 0xE0) == 0xC0) ? 1 : 2;  // program change, channel pressure: 1 byte
  if (nd < need) return;
  nd = 0;  // running status: st stays for the next message
  if (pad_in_takes(st, d[0])) return;
  MidiMsg m = {(uint8_t)(need + 1), {st, d[0], need == 2 ? d[1] : (uint8_t)0}};
  msg(m);
}
