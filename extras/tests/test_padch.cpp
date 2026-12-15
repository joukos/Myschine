// Custom layout: MIDI channel per pad. Upgrade from v6, learn controls, note on/off,
// note repeat, sequencer, channel pressure, saving.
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
void turn(int d) { for (int i = 0; i < (d > 0 ? d : -d); i++) { enc = (uint8_t)((enc + (d > 0 ? 1 : 15)) % 16); send_buttons(); run(3); } }
void shift_turn(int d) { press(BTN_SHIFT, true); run(3); turn(d); press(BTN_SHIFT, false); run(3); }

struct Hit { int on_status, off_status, note; };
// Hit and release a pad; return the note-on's and note-off's status bytes
Hit hit(int idx) {
  size_t a = midi_out.size();
  pad(idx, PAD_NOTE_ON, 3000); run(3);
  size_t b = midi_out.size();
  pad(idx, PAD_NOTE_OFF, 0); run(3);
  Hit h{-1, -1, -1};
  for (size_t i = a; i < b; i++) if ((midi_out[i][0] & 0xF0) == 0x90) { h.on_status = midi_out[i][0]; h.note = midi_out[i][1]; }
  for (size_t i = b; i < midi_out.size(); i++)
    if ((midi_out[i][0] & 0xF0) == 0x80 && midi_out[i][1] == h.note) h.off_status = midi_out[i][0];
  return h;
}
// Last note-on sent since index a
int last_on(size_t a, int *note = nullptr) {
  int s = -1;
  for (size_t i = a; i < midi_out.size(); i++) if ((midi_out[i][0] & 0xF0) == 0x90) { s = midi_out[i][0]; if (note) *note = midi_out[i][1]; }
  return s;
}

int main() {
  EEPROM.begin(512);
  // Settings as saved by the previous firmware (v6): chromatic, channel 1, aftertouch = Channel
  uint8_t s6[40] = {0x4d, 6, 0, 0, 48, 0, 0, 100, 2, 0, 1, 1, 0, 11, 1, 4, 120, 1, 0, 0, 50, 0, 0};
  const uint8_t cust[16] = {60, 67, 77, 74, 61, 64, 71, 73, 62, 63, 70, 72, 65, 66, 68, 69};
  memcpy(&s6[23], cust, 16);
  s6[39] = 3;  // note LED level
  EEPROM.put(0, s6);
  app_init(); connected = true; run(10); send_buttons(); run(10);

  Hit h = hit(12);  // bottom-left, chromatic: C3 = 48 on channel 1
  printf("upgraded, chromatic bottom-left: %02x/%02x note %d\n", h.on_status, h.off_status, h.note);
  assert(h.on_status == 0x90 && h.off_status == 0x80 && h.note == 48);

  // Learn from the chromatic layout
  press(BTN_SHIFT, true); run(3); tap(BTN_PAD_MODE); press(BTN_SHIFT, false); run(3);
  hit(12);                                   // pick pad 1 (bottom-left)
  size_t a = midi_out.size(); int n;
  shift_turn(3);                             // its own channel: 3
  assert(last_on(a, &n) == 0x92 && n == 48);  // auditioned on channel 3
  hit(13);                                   // pick pad 2 (note 49)
  shift_turn(-5);                            // stays on "MIDI channel setting"
  shift_turn(10);                            // channel 10
  a = midi_out.size();
  tap(BTN_LEFT);                             // octave down: 37
  assert(last_on(a, &n) == 0x99 && n == 37);
  shift_turn(20);                            // clamps at 16
  shift_turn(-6);                            // back to 10
  press(BTN_SHIFT, true); run(3); tap(BTN_PAD_MODE); press(BTN_SHIFT, false); run(3);  // done

  Hit p1 = hit(12), p2 = hit(13), p16 = hit(3);
  printf("pad 1: %02x/%02x %d   pad 2: %02x/%02x %d   pad 16: %02x/%02x %d\n", p1.on_status, p1.off_status, p1.note,
         p2.on_status, p2.off_status, p2.note, p16.on_status, p16.off_status, p16.note);
  assert(p1.on_status == 0x92 && p1.off_status == 0x82 && p1.note == 48);
  assert(p2.on_status == 0x99 && p2.off_status == 0x89 && p2.note == 37);
  assert(p16.on_status == 0x90 && p16.off_status == 0x80 && p16.note == 63);

  // Global channel 1 -> 2: pads without their own channel follow, the others don't
  shift_turn(1);
  p1 = hit(12); p16 = hit(3);
  assert(p1.on_status == 0x92 && p16.on_status == 0x91);
  printf("global channel 2: pad 1 still %02x, pad 16 now %02x\n", p1.on_status, p16.on_status);

  // Channel pressure goes out per channel
  pad(12, PAD_NOTE_ON, 3000); pad(13, PAD_NOTE_ON, 3000); pad(3, PAD_NOTE_ON, 3000); run(20);
  a = midi_out.size();
  pad(12, PAD_AFTERTOUCH, 2000); run(15); pad(13, PAD_AFTERTOUCH, 4000); run(15); pad(3, PAD_AFTERTOUCH, 1000); run(15);
  int d2 = -1, d9 = -1, d1 = -1;
  for (size_t i = a; i < midi_out.size(); i++) {
    if (midi_out[i][0] == 0xD2) d2 = midi_out[i][1];
    if (midi_out[i][0] == 0xD9) d9 = midi_out[i][1];
    if (midi_out[i][0] == 0xD1) d1 = midi_out[i][1];
  }
  printf("channel pressure: ch3 %d, ch10 %d, ch2 %d\n", d2, d9, d1);
  assert(d2 == 2000 >> 5 && d9 == 4000 >> 5 && d1 == 1000 >> 5);
  a = midi_out.size();
  pad(12, PAD_NOTE_OFF, 0); pad(13, PAD_NOTE_OFF, 0); pad(3, PAD_NOTE_OFF, 0); run(20);
  int z = 0;
  for (size_t i = a; i < midi_out.size(); i++)
    if ((midi_out[i][0] == 0xD2 || midi_out[i][0] == 0xD9 || midi_out[i][0] == 0xD1) && midi_out[i][1] == 0) z++;
  assert(z == 3);

  // Note repeat: a held pad repeats on its own channel
  hit(13);
  tap(BTN_NOTE_REPEAT);  // lock repeat on
  a = midi_out.size();
  pad(13, PAD_NOTE_ON, 3000); run(400); pad(13, PAD_NOTE_OFF, 0); run(200);
  int ons = 0, wrong = 0, offs = 0;
  for (size_t i = a; i < midi_out.size(); i++) {
    uint8_t st = midi_out[i][0];
    if ((st & 0xF0) == 0x90) { ons++; if (st != 0x99) wrong++; }
    if ((st & 0xF0) == 0x80) { offs++; if (st != 0x89) wrong++; }
  }
  printf("note repeat on pad 2: %d note-ons, %d note-offs, %d on other channels\n", ons, offs, wrong);
  assert(ons >= 3 && offs == ons && wrong == 0);
  tap(BTN_NOTE_REPEAT);  // unlock

  // Sequencer: pad 1's track plays on channel 3
  hit(12);               // selects pad 1's sound
  tap(BTN_STEP);
  pad(0, PAD_NOTE_ON, 3000); run(3); pad(0, PAD_NOTE_OFF, 0); run(3);  // step 1 on
  tap(BTN_STEP);
  a = midi_out.size();
  tap(BTN_PLAY); run(600); tap(BTN_PLAY); run(50);
  int son = 0, soff = 0, sbad = 0;
  for (size_t i = a; i < midi_out.size(); i++) {
    uint8_t st = midi_out[i][0];
    if ((st & 0xF0) == 0x90) { if (st == 0x92 && midi_out[i][1] == 48) son++; else sbad++; }
    if ((st & 0xF0) == 0x80) { if (st == 0x82 && midi_out[i][1] == 48) soff++; else sbad++; }
  }
  printf("sequencer: %d note-ons and %d note-offs on ch3, %d elsewhere\n", son, soff, sbad);
  assert(son >= 1 && soff == son && sbad == 0);

  // Saved: version 7, channels after the LED level
  run(6000);
  uint8_t back[56]; EEPROM.get(0, back);
  printf("saved: version %d, layout %d, LED %d, pad channels %d %d %d\n", back[1], back[3], back[39], back[40], back[41], back[42]);
  assert(back[1] == 12 && back[3] == 5 && back[39] == 3 && back[40] == 3 && back[41] == 10 && back[42] == 0);

  // Learning again from another layout starts fresh: all pads back on the MIDI channel
  tap(BTN_KEYBOARD);  // a melodic layout
  press(BTN_SHIFT, true); run(3); tap(BTN_PAD_MODE); press(BTN_SHIFT, false); run(3);
  press(BTN_SHIFT, true); run(3); tap(BTN_PAD_MODE); press(BTN_SHIFT, false); run(3);
  p1 = hit(12);
  assert(p1.on_status == 0x91);
  printf("ALL PAD CHANNEL CHECKS PASSED\n");
}
