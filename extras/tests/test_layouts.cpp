// 16 Custom layouts: upgrade from v7, hold Pad Mode + pad to pick, empty slots copy
// what was playing, Shift copies, quick tap still cycles, saving, restart, factory reset.
#include <stdio.h>
#include <assert.h>
#include <string.h>
#include <map>
#include <vector>
#include <deque>
#include "EEPROM.h"
#include "../../app.h"
#include "../../link.h"
#include "../../mikro_hw.h"
#include "../../storage.h"
extern uint32_t g_millis; extern bool connected;
extern std::vector<std::vector<uint8_t>> midi_out;
extern std::deque<std::vector<uint8_t>> in_reports;
extern std::map<int, std::vector<uint8_t>> g_files;
static uint8_t btns[6]; static uint8_t enc = 5;
void send_buttons() { std::vector<uint8_t> r(16, 0); r[0] = RID_BUTTONS; memcpy(&r[1], btns, 6); r[7] = enc; in_reports.push_back(r); }
void press(int b, bool d) { if (d) btns[b / 8] |= 1 << (b % 8); else btns[b / 8] &= ~(1 << (b % 8)); send_buttons(); }
void run(int ms) { for (int i = 0; i < ms; i++) { g_millis++; app_poll(); } }
void tap(int b) { press(b, true); run(5); press(b, false); run(5); }
void pad(int idx, int evt, int val) { std::vector<uint8_t> r(64, 0); r[0] = RID_PADS; r[1] = idx; r[2] = evt | (val >> 8); r[3] = val & 0xff; in_reports.push_back(r); }
void turn(int d) { for (int i = 0; i < (d > 0 ? d : -d); i++) { enc = (uint8_t)((enc + (d > 0 ? 1 : 15)) % 16); send_buttons(); run(3); } }
void shift_turn(int d) { press(BTN_SHIFT, true); run(3); turn(d); press(BTN_SHIFT, false); run(3); }
// Pads as printed on the Mikro: 1 = bottom-left, 16 = top-right
int idx_of(int printed) { int pos = printed - 1; return (3 - pos / 4) * 4 + pos % 4; }
void hit_printed(int n) { int i = idx_of(n); pad(i, PAD_NOTE_ON, 3000); run(3); pad(i, PAD_NOTE_OFF, 0); run(3); }
// Status and note of the note-on a printed pad plays (0 if none)
int play(int n, int *status = nullptr) {
  size_t a = midi_out.size();
  hit_printed(n);
  for (size_t i = a; i < midi_out.size(); i++)
    if ((midi_out[i][0] & 0xF0) == 0x90) { if (status) *status = midi_out[i][0]; return midi_out[i][1]; }
  return 0;
}
void pick(int n) { press(BTN_PAD_MODE, true); run(20); hit_printed(n); run(500); press(BTN_PAD_MODE, false); run(10); }
void learn_toggle() { press(BTN_SHIFT, true); run(3); tap(BTN_PAD_MODE); press(BTN_SHIFT, false); run(3); }

int main() {
  EEPROM.begin(512);
  // v7 settings: Custom layout, pad 1 on channel 3
  uint8_t s7[56] = {0x4d, 7, 0, 5, 48, 0, 0, 100, 0, 0, 1, 1, 0, 11, 1, 4, 120, 1, 0, 0, 50, 0, 0};
  const uint8_t cust[16] = {60, 67, 77, 74, 61, 64, 71, 73, 62, 63, 70, 72, 65, 66, 68, 69};
  memcpy(&s7[23], cust, 16);
  s7[39] = 7;
  s7[40] = 3;  // pad 1: channel 3
  EEPROM.put(0, s7);
  app_init(); connected = true; run(10); send_buttons(); run(10);

  int st = 0;
  assert(play(1, &st) == 60 && st == 0x92);
  printf("upgraded: Custom 1 pad 1 = %d on %02x\n", 60, st);

  // Empty slot 2: starts as a copy of Custom 1, channels included
  pick(2);
  assert(play(1, &st) == 60 && st == 0x92);
  assert(play(16) == 69);
  // Change it in learn mode: pad 1 up 2, back to the MIDI channel setting
  learn_toggle();
  hit_printed(1); turn(2); shift_turn(-5);
  learn_toggle();
  assert(play(1, &st) == 62 && st == 0x90);
  // Back to 1: unchanged
  pick(1);
  assert(play(1, &st) == 60 && st == 0x92);
  pick(2);
  assert(play(1, &st) == 62 && st == 0x90);
  printf("Custom 1 and 2 are separate\n");

  // Pad presses while picking don't play notes
  size_t a = midi_out.size();
  pick(1); pick(2);
  for (size_t i = a; i < midi_out.size(); i++) assert((midi_out[i][0] & 0xF0) != 0x90);

  // A quick tap still cycles Custom -> Drums -> HPD-15 -> back to the last Custom
  tap(BTN_PAD_MODE); assert(play(1) == 36);
  tap(BTN_PAD_MODE); assert(play(1) == 60);
  tap(BTN_PAD_MODE); assert(play(1, &st) == 62 && st == 0x90);
  printf("tap cycles back to Custom 2\n");

  // Holding Pad Mode just to look doesn't change anything
  press(BTN_PAD_MODE, true); run(700); press(BTN_PAD_MODE, false); run(10);
  assert(play(1) == 62);

  // Shift + pad while holding Pad Mode: copy Custom 2 to 5 without switching
  press(BTN_PAD_MODE, true); run(20); press(BTN_SHIFT, true); run(5); hit_printed(5);
  press(BTN_SHIFT, false); run(5); press(BTN_PAD_MODE, false); run(10);
  assert(play(1) == 62);
  pick(5);
  assert(play(1, &st) == 62 && st == 0x90);
  printf("copied Custom 2 to 5\n");

  // From a melodic layout: an empty slot copies it
  tap(BTN_KEYBOARD);       // Chromatic, root C3
  assert(play(1) == 48);
  pick(7);
  assert(play(1, &st) == 48 && st == 0x90 && play(16) == 63);
  printf("new Custom 7 copied from Chromatic\n");

  // Saved: settings v8 with slot 7 current, all layouts in the file
  run(6000);
  uint8_t back[57]; EEPROM.get(0, back);
  auto &f = g_files[STORAGE_LAYOUTS];
  uint16_t used = (uint16_t)(f[2] | (f[3] << 8));
  printf("saved: version %d, slot %d, layouts file %zu bytes, used slots 0x%04x\n", back[1], back[56] + 1, f.size(), used);
  assert(back[1] == 11 && back[3] == 5 && back[56] == 6 && f.size() == 4 + 2 * 16 * 16);
  assert(used == ((1 << 0) | (1 << 1) | (1 << 4) | (1 << 6)));

  // Restart: everything comes back
  app_init(); run(20);
  assert(play(1) == 48);
  pick(1); assert(play(1, &st) == 60 && st == 0x92);
  pick(2); assert(play(1, &st) == 62 && st == 0x90);
  printf("after restart: Custom 7, 1 and 2 as saved\n");

  // Factory reset keeps the layouts; Custom comes back as Custom 1
  tap(BTN_MASCHINE); turn(-1); tap(BTN_RIGHT); tap(BTN_MASCHINE); run(10);
  assert(play(1) == 48);    // default layout: Chromatic
  tap(BTN_PAD_MODE); tap(BTN_PAD_MODE); tap(BTN_PAD_MODE);
  assert(play(1, &st) == 60 && st == 0x92);
  pick(2); assert(play(1) == 62);
  printf("factory reset kept the layouts\n");
  printf("ALL LAYOUT CHECKS PASSED\n");
}
