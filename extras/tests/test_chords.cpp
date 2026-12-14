// Chords mode: tap to toggle, shapes in Chromatic, chords in the key in Major / Minor,
// inversions, drum layouts unaffected, note-offs, note repeat, sequencer, poly
// aftertouch, saving, no CC from the Chords button.
#include <stdio.h>
#include <assert.h>
#include <string.h>
#include <vector>
#include <deque>
#include <algorithm>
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
void turn(int d) { for (int i = 0; i < (d > 0 ? d : -d); i++) { enc = (uint8_t)((enc + (d > 0 ? 1 : 15)) % 16); send_buttons(); run(3); } }
void pad(int idx, int evt, int val) { std::vector<uint8_t> r(64, 0); r[0] = RID_PADS; r[1] = idx; r[2] = evt | (val >> 8); r[3] = val & 0xff; in_reports.push_back(r); }
int idx_of(int printed) { int pos = printed - 1; return (3 - pos / 4) * 4 + pos % 4; }
void chords_turn(int d, bool shift = false) {
  press(BTN_CHORDS, true); run(5);
  if (shift) { press(BTN_SHIFT, true); run(5); }
  turn(d);
  if (shift) { press(BTN_SHIFT, false); run(5); }
  run(500);  // held a while: no toggle on release
  press(BTN_CHORDS, false); run(5);
}
using Notes = std::vector<int>;
// Hit and release a printed pad: the note-ons, and whether every one got its note-off
Notes play(int printed, bool *all_off = nullptr) {
  size_t a = midi_out.size();
  pad(idx_of(printed), PAD_NOTE_ON, 3000); run(3);
  size_t b = midi_out.size();
  pad(idx_of(printed), PAD_NOTE_OFF, 0); run(3);
  Notes on, off;
  for (size_t i = a; i < b; i++) if ((midi_out[i][0] & 0xF0) == 0x90) on.push_back(midi_out[i][1]);
  for (size_t i = b; i < midi_out.size(); i++) if ((midi_out[i][0] & 0xF0) == 0x80) off.push_back(midi_out[i][1]);
  std::sort(on.begin(), on.end()); std::sort(off.begin(), off.end());
  if (all_off) *all_off = on == off;
  return on;
}
void show(const char *what, const Notes &n) { printf("%-28s", what); for (int x : n) printf(" %d", x); printf("\n"); }

int main() {
  EEPROM.begin(512);
  app_init(); connected = true; run(10); send_buttons(); run(10);
  bool offs;

  // Off: single notes. Chromatic from C3 (48).
  assert(play(1) == Notes({48}));

  // Tap Chords: major triads in Chromatic
  tap(BTN_CHORDS);
  Notes n = play(1, &offs); show("Chromatic pad 1, Major:", n);
  assert(n == Notes({48, 52, 55}) && offs);
  assert(play(3) == Notes({50, 54, 57}));  // D major on pad 3 (D)
  chords_turn(2);  // Major -> Minor -> 7
  n = play(1); show("Chromatic pad 1, 7:", n);
  assert(n == Notes({48, 52, 55, 58}));
  chords_turn(-2);

  // Major layout: chords in the key, built from the scale
  tap(BTN_KEYBOARD);  // Chromatic -> Major
  n = play(1); show("C major, pad 1 (I):", n);   assert(n == Notes({48, 52, 55}));
  n = play(2); show("pad 2 (ii):", n);           assert(n == Notes({50, 53, 57}));
  n = play(7); show("pad 7 (vii dim):", n);      assert(n == Notes({59, 62, 65}));
  n = play(8); show("pad 8 (I, octave up):", n); assert(n == Notes({60, 64, 67}));
  chords_turn(1);  // Sevenths
  n = play(1); show("Sevenths, pad 1 (Cmaj7):", n); assert(n == Notes({48, 52, 55, 59}));
  n = play(5); show("pad 5 (G7):", n);              assert(n == Notes({55, 59, 62, 65}));
  chords_turn(1, true);  // 1st inversion
  n = play(1); show("1st inversion, pad 1:", n);    assert(n == Notes({52, 55, 59, 60}));
  chords_turn(1);  // Power
  n = play(1); show("Power, pad 1:", n);            assert(n == Notes({48, 55, 60}));  // inversion ignored
  chords_turn(-2); chords_turn(-1, true);           // back to triads, root position

  // Minor layout
  tap(BTN_KEYBOARD);
  n = play(1); show("C minor, pad 1 (i):", n);  assert(n == Notes({48, 51, 55}));
  n = play(5); show("pad 5 (v):", n);           assert(n == Notes({55, 58, 62}));

  // Drum layouts stay single notes; Chords stays on for when you go back
  tap(BTN_PAD_MODE);
  assert(play(1) == Notes({36}));
  tap(BTN_KEYBOARD); tap(BTN_KEYBOARD);  // back through Chromatic to Major
  assert(play(1) == Notes({48, 52, 55}));
  printf("drum layouts: single notes\n");

  // Chords turned off while a chord is held: all its notes still end
  size_t a = midi_out.size();
  pad(idx_of(1), PAD_NOTE_ON, 3000); run(5);
  tap(BTN_CHORDS); run(5);
  pad(idx_of(1), PAD_NOTE_OFF, 0); run(5);
  int off_cnt = 0; for (size_t i = a; i < midi_out.size(); i++) if ((midi_out[i][0] & 0xF0) == 0x80) off_cnt++;
  assert(off_cnt == 3);
  assert(play(1) == Notes({48}));
  tap(BTN_CHORDS);

  // Note repeat repeats the whole chord
  tap(BTN_NOTE_REPEAT);
  a = midi_out.size();
  pad(idx_of(1), PAD_NOTE_ON, 3000); run(400); pad(idx_of(1), PAD_NOTE_OFF, 0); run(200);
  int on_cnt = 0; off_cnt = 0;
  for (size_t i = a; i < midi_out.size(); i++) {
    if ((midi_out[i][0] & 0xF0) == 0x90) on_cnt++;
    if ((midi_out[i][0] & 0xF0) == 0x80) off_cnt++;
  }
  printf("note repeat: %d note-ons, %d note-offs\n", on_cnt, off_cnt);
  assert(on_cnt >= 9 && on_cnt % 3 == 0 && off_cnt == on_cnt);
  tap(BTN_NOTE_REPEAT);

  // The sequencer plays chords
  play(1);  // select pad 1's sound
  tap(BTN_STEP); pad(0, PAD_NOTE_ON, 3000); run(3); pad(0, PAD_NOTE_OFF, 0); run(3); tap(BTN_STEP);
  a = midi_out.size();
  tap(BTN_PLAY); run(1000); tap(BTN_PLAY); run(50);
  Notes son, soff;
  for (size_t i = a; i < midi_out.size(); i++) {
    if ((midi_out[i][0] & 0xF0) == 0x90) son.push_back(midi_out[i][1]);
    if ((midi_out[i][0] & 0xF0) == 0x80) soff.push_back(midi_out[i][1]);
  }
  std::sort(son.begin(), son.end()); std::sort(soff.begin(), soff.end());
  show("sequencer step 1:", son);
  assert(son == Notes({48, 52, 55}) && soff == son);

  // Poly aftertouch reaches every note of the chord
  tap(BTN_MASCHINE); turn(6); tap(BTN_RIGHT); tap(BTN_MASCHINE); run(10);  // Aftertouch: Poly
  a = midi_out.size();
  pad(idx_of(1), PAD_NOTE_ON, 3000); run(5); pad(idx_of(1), PAD_AFTERTOUCH, 2000); run(30); pad(idx_of(1), PAD_NOTE_OFF, 0); run(5);
  Notes at;
  for (size_t i = a; i < midi_out.size(); i++) if ((midi_out[i][0] & 0xF0) == 0xA0) at.push_back(midi_out[i][1]);
  std::sort(at.begin(), at.end());
  show("poly aftertouch on:", at);
  assert(at == Notes({48, 52, 55}));

  // No CC from the Chords button
  a = midi_out.size();
  tap(BTN_CHORDS); tap(BTN_CHORDS);
  for (size_t i = a; i < midi_out.size(); i++) assert(!((midi_out[i][0] & 0xF0) == 0xB0 && midi_out[i][1] == 104));

  // Saved: chords on, shape, kind, inversion after the Pad input bytes
  chords_turn(1, true);  // 1st inversion
  run(5000);
  uint8_t back[65]; EEPROM.get(0, back);
  printf("saved: version %d, chords %d shape %d kind %d inversion %d\n", back[1], back[61], back[62], back[63], back[64]);
  assert(back[1] == 11 && back[61] == 1 && back[62] == 0 && back[63] == 0 && back[64] == 1);
  printf("ALL CHORD CHECKS PASSED\n");
}
