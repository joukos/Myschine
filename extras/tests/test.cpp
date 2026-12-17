#include <stdio.h>
#include <assert.h>
#include <vector>
#include <deque>
#include <string>
#include "../../app.h"
#include "../../mikro_hw.h"
extern uint32_t g_millis;
extern std::vector<std::vector<uint8_t>> midi_out;
extern std::deque<std::vector<uint8_t>> in_reports;
extern std::vector<std::vector<uint8_t>> out_reports;
extern bool connected;
static uint8_t btns[6]; static uint8_t enc = 5, strip = 0;
void send_buttons() { std::vector<uint8_t> r(16, 0); r[0] = RID_BUTTONS; memcpy(&r[1], btns, 6); r[7] = enc; r[10] = strip; in_reports.push_back(r); }
void press(int b, bool d) { if (d) btns[b / 8] |= 1 << (b % 8); else btns[b / 8] &= ~(1 << (b % 8)); send_buttons(); }
void pad(int idx, int evt, int val) { std::vector<uint8_t> r(64, 0); r[0] = RID_PADS; r[1] = idx; r[2] = evt | (val >> 8); r[3] = val & 0xff; in_reports.push_back(r); }
void step(int ms = 50) { for (int i = 0; i < ms; i++) { g_millis++; app_poll(); } }
std::string hex(const std::vector<uint8_t> &m) { std::string s; char b[4]; for (auto x : m) { snprintf(b, 4, "%02X ", x); s += b; } return s; }
void dump(const char *what) { printf("%s:", what); for (auto &m : midi_out) printf(" [%s]", hex(m).c_str()); printf("\n"); }
const std::vector<uint8_t>* last_lights() { for (int i = out_reports.size() - 1; i >= 0; i--) if (out_reports[i][0] == RID_LIGHTS) return &out_reports[i]; return nullptr; }
int main() {
  app_init(); connected = true; step();
  send_buttons(); step();
  // bottom-left pad = idx 12 -> root 48 (C3 in 60=C4 naming)
  midi_out.clear(); pad(12, PAD_PRESS_ON, 4095); pad(12, PAD_NOTE_ON, 4095); step(); pad(12, PAD_NOTE_OFF, 0); pad(12, PAD_PRESS_OFF, 0); step();
  dump("pad idx12 hit (expect one 90 30 7F, one 80 30 40)");
  assert(midi_out.size() == 2 && midi_out[0][0] == 0x90 && midi_out[0][1] == 48 && midi_out[0][2] == 127 && midi_out[1][0] == 0x80);
  midi_out.clear(); pad(3, PAD_NOTE_ON, 2048); step(); pad(3, PAD_NOTE_OFF, 0); step();
  dump("top-right pad idx3 half pressure (expect note 63, vel 64)"); assert(midi_out[0][1] == 63 && midi_out[0][2] == 64);
  // multiple events in one report
  { std::vector<uint8_t> r(64, 0); r[0] = RID_PADS; r[1] = 12; r[2] = PAD_NOTE_ON | 0x0f; r[3] = 0xff; r[4] = 13; r[5] = PAD_NOTE_ON | 0x08; r[6] = 0; in_reports.push_back(r); }
  midi_out.clear(); step(); dump("two pads in one report"); assert(midi_out.size() == 2 && midi_out[1][1] == 49);
  pad(12, PAD_NOTE_OFF, 0); pad(13, PAD_NOTE_OFF, 0); step();
  // octave up via RIGHT
  midi_out.clear(); press(BTN_RIGHT, true); step(); press(BTN_RIGHT, false); step(); pad(12, PAD_NOTE_ON, 4095); step(); pad(12, PAD_NOTE_OFF, 0); step();
  dump("after RIGHT (expect note 60)"); assert(midi_out[0][1] == 60);
  // CC button: BROWSE -> CC21 (Star is help and sends nothing)
  midi_out.clear(); press(BTN_BROWSE, true); step(); press(BTN_BROWSE, false); step(); dump("BROWSE (expect B0 15 7F, B0 15 00)"); assert(midi_out.size() == 2 && midi_out[0][1] == 21);
  // Encoder: wrap 15 -> 1 is +2; then push sends program change
  midi_out.clear(); for (int v : {6,7,8,9,10,11,12,13,14,15,0,1}) { enc = v; send_buttons(); step(5); }
  press(BTN_ENC_PRESS, true); step(); press(BTN_ENC_PRESS, false); step(); dump("encoder +10 then +2, push (expect C0 0C)"); assert(midi_out.back()[0] == 0xC0 && midi_out.back()[1] == 12);
  // Shift + encoder -> channel 2
  press(BTN_SHIFT, true); step(); enc = 2; send_buttons(); step(); press(BTN_SHIFT, false); step();
  midi_out.clear(); pad(0, PAD_NOTE_ON, 4095); step(); pad(0, PAD_NOTE_OFF, 0); step(); dump("shift+enc then pad (expect channel 2: 91 ..)"); assert(midi_out[0][0] == 0x91);
  // Strip: touch middle -> CC1 ~63, release keeps value
  midi_out.clear(); strip = 100; send_buttons(); step(); strip = 0; send_buttons(); step(); dump("strip mid (expect B1 01 3F)"); assert(midi_out.size() == 1 && midi_out[0][1] == 1);
  // Pitch mode: touch top -> bend max, release -> centre
  press(BTN_PITCH, true); step(); press(BTN_PITCH, false); step();
  midi_out.clear(); strip = 200; send_buttons(); step(); strip = 0; send_buttons(); step(); dump("pitch strip (expect E1 7F 7F then E1 00 40)"); assert(midi_out.size() == 2 && midi_out[1][1] == 0 && midi_out[1][2] == 0x40);
  // Poly aftertouch via menu: open, scroll to Aftertouch (index 6), RIGHT, close
  press(BTN_MASCHINE, true); step(); press(BTN_MASCHINE, false); step();
  enc = 8; send_buttons(); step();  // +6
  press(BTN_RIGHT, true); step(); press(BTN_RIGHT, false); step();
  press(BTN_ENC_PRESS, true); step(); press(BTN_ENC_PRESS, false); step();
  midi_out.clear(); pad(5, PAD_NOTE_ON, 3000); step(); pad(5, PAD_AFTERTOUCH, 4095); step(); pad(5, PAD_AFTERTOUCH, 4000); step(2); pad(5, PAD_AFTERTOUCH, 2000); step(20); assert(midi_out.back()[0]==0xA1 && midi_out.back()[2]==62); pad(5, PAD_NOTE_OFF, 0); step();
  dump("poly AT (expect A1 for 127, throttled skip, then 62)");
  // Drums
  press(BTN_PAD_MODE, true); step(); press(BTN_PAD_MODE, false); step();
  midi_out.clear(); pad(12, PAD_NOTE_ON, 4095); step(); pad(12, PAD_NOTE_OFF, 0); step(); dump("drum bottom-left (expect 36)"); assert(midi_out[0][1] == 36);
  // Lights report sanity
  auto L = last_lights(); assert(L && L->size() == 81);
  printf("lights: PadMode=%02X Keyboard=%02X Pitch=%02X Star=%02X pad12=%02X strip0=%02X strip12=%02X\n", (*L)[1 + BTN_PAD_MODE], (*L)[1 + BTN_KEYBOARD], (*L)[1 + BTN_PITCH], (*L)[1 + BTN_STAR], (*L)[1 + LIGHT_PAD_OFS + 12], (*L)[1 + LIGHT_STRIP_OFS], (*L)[1 + LIGHT_STRIP_OFS + 12]);
  int scr = 0; for (auto &r : out_reports) if (r[0] == RID_SCREEN) { scr++; assert(r.size() == 265); }
  printf("screen reports sent: %d (all 265 bytes)\n", scr);
  // autosave happened?
  step(5000);
  printf("ALL CHECKS PASSED\n");
}
