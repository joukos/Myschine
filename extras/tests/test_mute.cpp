// Sequencer mute / solo: Mute + pad and Solo + pad while playing, Shift clears,
// live playing unaffected, the same across patterns, no CCs from Mute / Solo.
#include <stdio.h>
#include <assert.h>
#include <string.h>
#include <vector>
#include <deque>
#include "EEPROM.h"
#include "../../app.h"
#include "../../link.h"
#include "../../mikro_hw.h"
extern uint32_t g_millis; extern bool connected;
extern std::vector<std::vector<uint8_t>> midi_out;
extern std::deque<std::vector<uint8_t>> in_reports;
static uint8_t btns[6]; static uint8_t enc = 5;
void send_buttons() { std::vector<uint8_t> r(16, 0); r[0] = RID_BUTTONS; memcpy(&r[1], btns, 6); r[7] = enc; in_reports.push_back(r); }
void press(int b, bool d) { if (d) btns[b / 8] |= 1 << (b % 8); else btns[b / 8] &= ~(1 << (b % 8)); send_buttons(); }
void run(int ms) { for (int i = 0; i < ms; i++) { g_millis++; app_poll(); } }
void tap(int b) { press(b, true); run(5); press(b, false); run(5); }
void pad(int idx, int evt, int val) { std::vector<uint8_t> r(64, 0); r[0] = RID_PADS; r[1] = idx; r[2] = evt | (val >> 8); r[3] = val & 0xff; in_reports.push_back(r); }
void hit(int idx) { pad(idx, PAD_NOTE_ON, 3000); run(3); pad(idx, PAD_NOTE_OFF, 0); run(3); }
int idx_of(int printed) { int pos = printed - 1; return (3 - pos / 4) * 4 + pos % 4; }
void with(int btn, int printed, bool shift = false) {
  press(btn, true); run(5);
  if (shift) { press(BTN_SHIFT, true); run(5); }
  hit(idx_of(printed));
  if (shift) { press(BTN_SHIFT, false); run(5); }
  press(btn, false); run(5);
}
void shift_tap(int b) { press(BTN_SHIFT, true); run(5); tap(b); press(BTN_SHIFT, false); run(5); }
int ons(size_t a, int note) { int n = 0; for (size_t i = a; i < midi_out.size(); i++) if (midi_out[i][0] == 0x90 && midi_out[i][1] == note) n++; return n; }
// Play the pattern twice round (16 steps at 120 BPM = 2 s) and count each sound
void play_twice(int &n1, int &n2) {
  size_t a = midi_out.size();
  tap(BTN_PLAY); run(3900); tap(BTN_PLAY); run(50);
  n1 = ons(a, 48); n2 = ons(a, 49);
}

int main() {
  EEPROM.begin(512);
  app_init(); connected = true; run(10); send_buttons(); run(10);
  // Chromatic from C3: pad 1 = 48, pad 2 = 49. Two steps each in pattern 1.
  hit(idx_of(1)); tap(BTN_STEP); hit(0); hit(8); tap(BTN_STEP);
  hit(idx_of(2)); tap(BTN_STEP); hit(4); hit(12); tap(BTN_STEP);
  int n1, n2;
  play_twice(n1, n2);
  printf("both playing: pad 1 x%d, pad 2 x%d\n", n1, n2); fflush(stdout);
  assert(n1 == 4 && n2 == 4);

  // Mute pad 1 while playing; Mute + pad plays no note itself
  size_t a = midi_out.size();
  tap(BTN_PLAY); run(300);
  size_t b = midi_out.size();
  with(BTN_MUTE, 1);
  assert(ons(b, 48) == 0);
  run(3550); tap(BTN_PLAY); run(50);
  printf("pad 1 muted mid-play: pad 1 x%d after muting, pad 2 x%d\n", ons(b, 48), ons(a, 49));
  assert(ons(b, 48) == 0 && ons(a, 49) == 4);

  // Live playing still works on a muted pad
  a = midi_out.size(); hit(idx_of(1));
  assert(ons(a, 48) == 1);

  // Mute holds across patterns: copy pattern 1 to 2, switch to 2
  press(BTN_PATTERN, true); run(5); press(BTN_SHIFT, true); run(5); hit(1); press(BTN_SHIFT, false); run(5);
  hit(1); press(BTN_PATTERN, false); run(10);
  play_twice(n1, n2);
  printf("pattern 2, pad 1 still muted: pad 1 x%d, pad 2 x%d\n", n1, n2);
  assert(n1 == 0 && n2 == 4);

  // Shift + Mute: all unmuted
  shift_tap(BTN_MUTE);
  play_twice(n1, n2);
  assert(n1 == 4 && n2 == 4);

  // Solo pad 2: only pad 2. Solo pad 1 as well: both. Shift + Solo: solo off.
  with(BTN_SOLO, 2);
  play_twice(n1, n2);
  printf("solo pad 2: pad 1 x%d, pad 2 x%d\n", n1, n2);
  assert(n1 == 0 && n2 == 4);
  with(BTN_SOLO, 1);
  play_twice(n1, n2);
  assert(n1 == 4 && n2 == 4);
  with(BTN_SOLO, 2);  // unsolo pad 2: only pad 1
  play_twice(n1, n2);
  assert(n1 == 4 && n2 == 0);
  shift_tap(BTN_SOLO);
  play_twice(n1, n2);
  assert(n1 == 4 && n2 == 4);

  // Mute beats solo: a soloed but muted sound stays silent
  with(BTN_SOLO, 1); with(BTN_MUTE, 1);
  play_twice(n1, n2);
  assert(n1 == 0 && n2 == 0);
  shift_tap(BTN_SOLO); shift_tap(BTN_MUTE);
  printf("solo / unsolo / mute + solo: ok\n");

  // Muting cuts a sequencer note that's still sounding
  a = midi_out.size();
  tap(BTN_PLAY); run(5);  // step 1: pad 1's note on
  with(BTN_MUTE, 1);
  int offs = 0;
  for (size_t i = a; i < midi_out.size(); i++) if (midi_out[i][0] == 0x80 && midi_out[i][1] == 48) offs++;
  tap(BTN_PLAY); run(50);
  assert(offs == 1);
  shift_tap(BTN_MUTE);

  // Mute and Solo send no CCs, even with Button CCs on (the default)
  a = midi_out.size();
  tap(BTN_MUTE); tap(BTN_SOLO); tap(BTN_BROWSE);
  int cc_mute = 0, cc_star = 0;
  for (size_t i = a; i < midi_out.size(); i++) {
    if ((midi_out[i][0] & 0xF0) == 0xB0 && (midi_out[i][1] == 112 || midi_out[i][1] == 113)) cc_mute++;
    if ((midi_out[i][0] & 0xF0) == 0xB0 && midi_out[i][1] == 21) cc_star++;
  }
  printf("CCs: mute/solo %d, browse %d\n", cc_mute, cc_star);
  assert(cc_mute == 0 && cc_star == 2);
  printf("ALL MUTE CHECKS PASSED\n");
}
