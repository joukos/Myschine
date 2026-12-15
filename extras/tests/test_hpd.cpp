#include <stdio.h>
#include <assert.h>
#include <vector>
#include <deque>
#include "EEPROM.h"
#include "../../app.h"
#include "../../link.h"
#include "../../mikro_hw.h"
extern uint32_t g_millis; extern bool connected;
extern std::vector<std::vector<uint8_t>> midi_out;
extern std::deque<std::vector<uint8_t>> in_reports;
void clock_push(const ClockEvt &e);
static uint8_t btns[6]; static uint8_t enc = 5;
void send_buttons() { std::vector<uint8_t> r(16, 0); r[0] = RID_BUTTONS; memcpy(&r[1], btns, 6); r[7] = enc; in_reports.push_back(r); }
void press(int b, bool d) { if (d) btns[b / 8] |= 1 << (b % 8); else btns[b / 8] &= ~(1 << (b % 8)); send_buttons(); }
void run(int ms) { for (int i = 0; i < ms; i++) { g_millis++; app_poll(); } }
void tap(int b) { press(b, true); run(5); press(b, false); run(5); }
void pad(int idx, int evt, int val) { std::vector<uint8_t> r(64, 0); r[0] = RID_PADS; r[1] = idx; r[2] = evt | (val >> 8); r[3] = val & 0xff; in_reports.push_back(r); }
int hit_note(int idx) { size_t a = midi_out.size(); pad(idx, PAD_NOTE_ON, 3000); run(3); pad(idx, PAD_NOTE_OFF, 0); run(3);
  for (size_t i = a; i < midi_out.size(); i++)
    if ((midi_out[i][0] & 0xF0) == 0x90) return midi_out[i][1];
  return -1;
}
void turn(int d) { for (int i = 0; i < (d > 0 ? d : -d); i++) { enc = (uint8_t)((enc + (d > 0 ? 1 : 15)) % 16); send_buttons(); run(3); } }
int main() {
  app_init(); connected = true; run(10); send_buttons(); run(10);
  tap(BTN_PAD_MODE);  // GM drums
  assert(hit_note(12) == 36);
  tap(BTN_PAD_MODE);  // HPD-15
  int expect[16] = {65, 66, 68, 69,  62, 63, 70, 72,  61, 64, 71, 73,  60, 67, 77, 74};  // pads top-left first
  printf("HPD-15 layout, Mikro pads by row:\n");
  for (int r = 0; r < 4; r++) { for (int c = 0; c < 4; c++) { int n = hit_note(r * 4 + c); printf(" %3d", n); assert(n == expect[r * 4 + c]); } printf("\n"); }
  // all 15 HPD pad notes 60..74 present once, plus 77
  // Learn: start from HPD layout, change bottom-left (A1) by encoder, set pad 2 by an incoming note
  press(BTN_SHIFT, true); run(3); tap(BTN_PAD_MODE); press(BTN_SHIFT, false); run(3);
  hit_note(12);               // pick bottom-left pad
  turn(-2);                   // 60 -> 58
  hit_note(13);               // pick next pad
  clock_push({0x90, (uint16_t)(46 | (9 << 8)), g_millis * 1000u}); run(5);  // HPD sends note 46 on ch 10
  press(BTN_SHIFT, true); run(3); tap(BTN_PAD_MODE); press(BTN_SHIFT, false); run(3);  // done
  int a = hit_note(12), b = hit_note(13), c = hit_note(0);
  printf("Custom after learning: bottom-left %d, next %d, top-left %d (kept from HPD layout)\n", a, b, c);
  assert(a == 58 && b == 46 && c == 65);
  // saved and reloaded
  run(5000);
  Settings_reload_check: {
    uint8_t buf[64]; EEPROM.get(0, buf);
    printf("saved settings version %d\n", buf[1]); assert(buf[1] == 12);
  }
  // Pad Mode cycles Custom -> GM; learn again from GM copies GM into custom
  tap(BTN_PAD_MODE); assert(hit_note(12) == 36);
  tap(BTN_PAD_MODE); tap(BTN_PAD_MODE); assert(hit_note(12) == 58);  // back on Custom, learnt notes kept
  int on = 0, off = 0; for (auto &m : midi_out) { if ((m[0] & 0xF0) == 0x90) on++; if ((m[0] & 0xF0) == 0x80) off++; }
  printf("note ons %d offs %d\n", on, off); assert(on == off);
  printf("ALL HPD CHECKS PASSED\n");
}
