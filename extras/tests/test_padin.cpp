// Pad input: notes 36-51 from USB play pads 1-16 through the current layout, on a
// channel range. Plus the thru filter that keeps those notes off the DIN jack.
#include <stdio.h>
#include <assert.h>
#include <string.h>
#include <vector>
#include <deque>
#include "EEPROM.h"
#include "../../app.h"
#include "../../link.h"
#include "../../mikro_hw.h"
#include "../../thru.h"
extern uint32_t g_millis; extern bool connected;
extern std::vector<std::vector<uint8_t>> midi_out;
extern std::deque<std::vector<uint8_t>> in_reports;
void clock_push(const ClockEvt &e);
static uint8_t btns[6]; static uint8_t enc = 5;
void send_buttons() { std::vector<uint8_t> r(16, 0); r[0] = RID_BUTTONS; memcpy(&r[1], btns, 6); r[7] = enc; in_reports.push_back(r); }
void press(int b, bool d) { if (d) btns[b / 8] |= 1 << (b % 8); else btns[b / 8] &= ~(1 << (b % 8)); send_buttons(); }
void run(int ms) { for (int i = 0; i < ms; i++) { g_millis++; app_poll(); } }
void tap(int b) { press(b, true); run(5); press(b, false); run(5); }
void turn(int d) { for (int i = 0; i < (d > 0 ? d : -d); i++) { enc = (uint8_t)((enc + (d > 0 ? 1 : 15)) % 16); send_buttons(); run(3); } }
void shift_turn(int d) { press(BTN_SHIFT, true); run(3); turn(d); press(BTN_SHIFT, false); run(3); }
void pad(int idx, int evt, int val) { std::vector<uint8_t> r(64, 0); r[0] = RID_PADS; r[1] = idx; r[2] = evt | (val >> 8); r[3] = val & 0xff; in_reports.push_back(r); }
int idx_of(int printed) { int pos = printed - 1; return (3 - pos / 4) * 4 + pos % 4; }

// A note from USB, as core 0 hands it over
void usb_on(int note, int ch, int vel) { clock_push({0x90, (uint16_t)(note | ((ch - 1) << 8)), g_millis * 1000u, (uint8_t)vel}); run(3); }
void usb_off(int note, int ch) { clock_push({0x80, (uint16_t)(note | ((ch - 1) << 8)), g_millis * 1000u, 0}); run(3); }
std::vector<std::vector<uint8_t>> since(size_t a) { return std::vector<std::vector<uint8_t>>(midi_out.begin() + a, midi_out.end()); }
bool has(const std::vector<std::vector<uint8_t>> &v, int s, int d1, int d2 = -1) {
  for (auto &m : v) if (m[0] == s && m.size() > 1 && m[1] == d1 && (d2 < 0 || (m.size() > 2 && m[2] == d2))) return true;
  return false;
}
int notes_in(const std::vector<std::vector<uint8_t>> &v) { int n = 0; for (auto &m : v) if ((m[0] & 0xE0) == 0x80) n++; return n; }

// Thru filter capture
std::vector<uint8_t> raw_out; std::vector<std::vector<uint8_t>> msg_out;
void cap_raw(uint8_t c) { raw_out.push_back(c); }
void cap_msg(const MidiMsg &m) { msg_out.push_back(std::vector<uint8_t>(m.b, m.b + m.len)); }

int main() {
  EEPROM.begin(512);
  app_init(); connected = true; run(10); send_buttons(); run(10);

  // Off by default: nothing plays
  size_t a = midi_out.size();
  usb_on(36, 1, 90); usb_off(36, 1);
  assert(notes_in(since(a)) == 0);

  // Settings: Pad input (item 22) On; channels (item 23) down to just 10
  tap(BTN_MASCHINE); turn(22); tap(BTN_RIGHT);
  turn(1);
  for (int i = 0; i < 6; i++) tap(BTN_LEFT);                              // 1-10
  press(BTN_SHIFT, true); run(3); for (int i = 0; i < 9; i++) tap(BTN_RIGHT); press(BTN_SHIFT, false); run(3);  // 10
  tap(BTN_MASCHINE); run(10);
  assert(g_pad_in == 1 && g_pad_in_lo == 9 && g_pad_in_hi == 9);
  printf("Pad input on, channel 10 only\n");

  // Chromatic from C3: note 36 = pad 1 = 48, note 51 = pad 16 = 63; on the MIDI channel, velocity kept
  a = midi_out.size();
  usb_on(36, 10, 90); usb_off(36, 10); usb_on(51, 10, 70); usb_off(51, 10);
  auto v = since(a);
  assert(has(v, 0x90, 48, 90) && has(v, 0x80, 48) && has(v, 0x90, 63, 70) && has(v, 0x80, 63));
  // Other channels and notes outside 36-51 don't play
  a = midi_out.size();
  usb_on(36, 1, 90); usb_off(36, 1); usb_on(52, 10, 90); usb_off(52, 10); usb_on(35, 10, 90); usb_off(35, 10);
  assert(notes_in(since(a)) == 0);
  printf("notes 36-51 on ch 10 play pads 1-16; others ignored\n");

  // Custom layout with pad 1 on its own channel 3: the USB note follows it
  press(BTN_SHIFT, true); run(3); tap(BTN_PAD_MODE); press(BTN_SHIFT, false); run(3);  // learn, from Chromatic
  pad(idx_of(1), PAD_NOTE_ON, 3000); run(3); pad(idx_of(1), PAD_NOTE_OFF, 0); run(3);
  shift_turn(3);
  a = midi_out.size();
  usb_on(40, 10, 100);  // in learn mode a USB note sets the note, it doesn't play
  assert(notes_in(since(a)) == 0);
  usb_off(40, 10);
  press(BTN_SHIFT, true); run(3); tap(BTN_PAD_MODE); press(BTN_SHIFT, false); run(3);  // done
  a = midi_out.size();
  usb_on(36, 10, 100); usb_off(36, 10);
  v = since(a);
  assert(has(v, 0x92, 40, 100) && has(v, 0x82, 40));
  printf("Custom layout: USB note 36 -> pad 1 -> note 40 on ch 3\n");

  // Fixed Vel applies
  tap(BTN_FIXED_VEL);
  a = midi_out.size();
  usb_on(36, 10, 20); usb_off(36, 10);
  assert(has(since(a), 0x92, 40, 100));
  tap(BTN_FIXED_VEL);

  // Two note-ons without a note-off: off, then on again
  a = midi_out.size();
  usb_on(36, 10, 80); usb_on(36, 10, 60); usb_off(36, 10);
  v = since(a);
  int ons = 0, offs = 0; for (auto &m : v) { if (m[0] == 0x92 && m[1] == 40) ons++; if (m[0] == 0x82 && m[1] == 40) offs++; }
  assert(ons == 2 && offs == 2);

  // Finger and USB note on the same pad: each ends only its own note
  a = midi_out.size();
  pad(idx_of(1), PAD_NOTE_ON, 3000); run(3);
  usb_on(36, 10, 80); usb_off(36, 10);          // ignored while the finger holds it
  v = since(a);
  ons = 0; offs = 0; for (auto &m : v) { if (m[0] == 0x92 && m[1] == 40) ons++; if (m[0] == 0x82 && m[1] == 40) offs++; }
  assert(ons == 1 && offs == 0);
  pad(idx_of(1), PAD_NOTE_OFF, 0); run(3);
  assert(has(since(a), 0x82, 40));
  printf("Fixed Vel, retrigger, finger + USB on one pad: ok\n");

  // Pad lights: a USB-played pad lights while it sounds (checked through the pad state
  // indirectly: note repeat runs on a USB-held pad, at the USB velocity)
  tap(BTN_NOTE_REPEAT);  // lock repeat
  a = midi_out.size();
  usb_on(36, 10, 77); run(400); usb_off(36, 10); run(200);
  v = since(a);
  ons = 0; for (auto &m : v) if (m[0] == 0x92 && m[2] == 77) ons++;
  printf("note repeat on a USB-held pad: %d hits at velocity 77\n", ons);
  assert(ons >= 3);
  tap(BTN_NOTE_REPEAT);

  // Recording: a USB hit while recording plays back on the next loop
  tap(BTN_REC); run(300);
  usb_on(36, 10, 90); usb_off(36, 10);
  a = midi_out.size();
  run(2100);
  tap(BTN_PLAY); run(20);  // stop
  v = since(a);
  assert(has(v, 0x92, 40));
  printf("recorded from USB and played back\n");

  // Saved with the settings
  run(5000);
  uint8_t back[61]; EEPROM.get(0, back);
  printf("saved: version %d, pad input %d, channels %d-%d\n", back[1], back[58], back[59] + 1, back[60] + 1);
  assert(back[1] == 12 && back[58] == 1 && back[59] == 9 && back[60] == 9);

  // ---- Thru filter (core 0): channel 10, notes 36-51 are left out ----
  const uint8_t in[] = {
    0x99, 36, 100,  37, 90,          // taken (running status too)
    0x89, 36, 0,                     // taken note-off
    0x99, 60, 100,                   // passes: outside 36-51
    0xF8,                            // clock passes
    0xF0, 0x7E, 0x01, 0xF7,          // SysEx passes as it is
    0xB9, 7, 100,                    // CC passes
    0xC9, 5,                         // program change passes (1 data byte)
    0x90, 36, 100,                   // passes: channel 1
    0x99, 36, 0xF8, 50,              // clock in the middle of a taken note
    0xA9, 40, 30,                    // poly pressure on a taken note: taken
  };
  for (uint8_t c : in) thru_feed(c, cap_raw, cap_msg);
  printf("thru: %zu raw bytes, %zu messages\n", raw_out.size(), msg_out.size());
  std::vector<uint8_t> raw_want = {0xF8, 0xF0, 0x7E, 0x01, 0xF7, 0xF8};
  std::vector<std::vector<uint8_t>> msg_want = {{0x99, 60, 100}, {0xB9, 7, 100}, {0xC9, 5}, {0x90, 36, 100}};
  assert(raw_out == raw_want && msg_out == msg_want);

  // Pad input off: everything passes
  tap(BTN_MASCHINE); turn(-1); tap(BTN_LEFT); tap(BTN_MASCHINE); run(10);  // item 22 again: Off
  assert(g_pad_in == 0);
  msg_out.clear();
  for (uint8_t c : {0x99, 36, 100}) thru_feed((uint8_t)c, cap_raw, cap_msg);
  assert(msg_out.size() == 1);
  printf("ALL PAD INPUT CHECKS PASSED\n");
}
