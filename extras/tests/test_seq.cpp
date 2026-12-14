#include <stdio.h>
#include <assert.h>
#include <vector>
#include <deque>
#include "../../app.h"
#include "../../link.h"
#include "../../mikro_hw.h"
extern uint32_t g_millis;
extern std::vector<std::vector<uint8_t>> midi_out;
extern std::deque<std::vector<uint8_t>> in_reports;
extern std::vector<std::vector<uint8_t>> out_reports;
extern bool connected;
extern struct EEPROMClass EEPROM;
void clock_push(const ClockEvt &e);
static uint8_t btns[6]; static uint8_t enc = 5;
void send_buttons() { std::vector<uint8_t> r(16, 0); r[0] = RID_BUTTONS; memcpy(&r[1], btns, 6); r[7] = enc; in_reports.push_back(r); }
void press(int b, bool d) { if (d) btns[b / 8] |= 1 << (b % 8); else btns[b / 8] &= ~(1 << (b % 8)); send_buttons(); }
void pad(int idx, int evt, int val) { std::vector<uint8_t> r(64, 0); r[0] = RID_PADS; r[1] = idx; r[2] = evt | (val >> 8); r[3] = val & 0xff; in_reports.push_back(r); }
struct Ev { uint32_t t; uint8_t st, n, v; };
std::vector<Ev> L; size_t seen = 0;
bool clock_on = false; uint32_t clock_start = 0;
void run(int ms) {
  for (int i = 0; i < ms; i++) {
    g_millis++;
    if (clock_on && (g_millis - clock_start) % 20 == 0) clock_push({0xF8, 0, g_millis * 1000u});
    app_poll();
    for (; seen < midi_out.size(); seen++) { auto &m = midi_out[seen]; L.push_back({g_millis, m[0], m.size() > 1 ? m[1] : (uint8_t)0, m.size() > 2 ? m[2] : (uint8_t)0}); }
  }
}
void tap_button(int b) { press(b, true); run(5); press(b, false); run(5); }
void hit(int idx, int val = 4095) { pad(idx, PAD_NOTE_ON, val); run(3); pad(idx, PAD_NOTE_OFF, 0); run(3); }
std::vector<Ev> ons(uint32_t a, uint32_t b, int note = -1) { std::vector<Ev> r; for (auto &e : L) if (e.t >= a && e.t < b && (e.st & 0xF0) == 0x90 && (note < 0 || e.n == note)) r.push_back(e); return r; }
int main() {
  app_init(); connected = true; run(10); send_buttons(); run(10);
  // Drums layout; select kick (bottom-left pad idx 12 = note 36) by playing it
  tap_button(BTN_PAD_MODE); hit(12);
  // Step mode: set steps 1, 5, 9, 13 (pads idx 0, 4, 8, 12)
  tap_button(BTN_STEP);
  uint32_t ts = g_millis; for (int s : {0, 4, 8, 12}) hit(s, 3000);
  assert(ons(ts, g_millis).empty()); printf("step mode: pad presses set steps, play no notes\n");
  // Select + pad idx 13 (snare 38), set steps 5 and 13
  press(BTN_SELECT, true); run(3); hit(13); press(BTN_SELECT, false); run(3);
  hit(4, 4095); hit(12, 4095);
  // Play at 120 BPM internal: step = 125 ms. Run 2 bars (4 s).
  uint32_t t0 = g_millis; tap_button(BTN_PLAY); run(3990);
  auto k = ons(t0, g_millis, 36), sn = ons(t0, g_millis, 38);
  printf("2 bars: kick hits %zu, snare hits %zu; kick at", k.size(), sn.size());
  for (auto &e : k) printf(" %u", e.t - k[0].t);
  printf("\n");
  assert(k.size() == 8 && sn.size() == 4);
  for (size_t i = 1; i < k.size(); i++) assert(k[i].t - k[i - 1].t == 500);
  printf("snare at"); for (auto &e : sn) printf(" %d", (int)e.t - (int)k[0].t); printf("\n");
  assert(sn[0].t - k[0].t == 500);   // snare on step 5 = beat 2
  assert(k[0].v == 93);              // velocity from the step press (3000/4095*127)
  // Live record: Rec, back to play mode, hit hi-hat (idx 8 = note 42) slightly late after a step
  tap_button(BTN_STEP);  // play mode
  tap_button(BTN_REC);
  // wait for a step boundary: find time of next kick then hit 20 ms after
  uint32_t ta = g_millis; run(600); auto kk = ons(ta, g_millis, 36); uint32_t kick_t = kk.back().t;
  while (kick_t + 500 <= g_millis + 5) kick_t += 500;   // next beat still ahead
  run((int)(kick_t + 500 + 20 - g_millis));   // 20 ms after the next kick (late)
  hit(14, 2000);
  // and one 100 ms after the kick (early for the following step 125 ms later)
  run((int)(kick_t + 500 + 100 - g_millis)); hit(14, 2000);
  { uint32_t a = ta; printf("during rec: kicks"); for (auto &e : ons(a, g_millis, 36)) printf(" %u", e.t - a); printf(" | hats"); for (auto &e : ons(a, g_millis, 42)) printf(" %u", e.t - a); printf("\n"); }
  tap_button(BTN_REC);
  uint32_t t1 = g_millis; run(2000);
  while (ons(t1, g_millis, 42).size() < 2 && g_millis - t1 < 3000) run(10);
  auto hh = ons(t1, g_millis, 42);
  printf("recorded hi-hats replay at (relative to kick):");
  auto k2 = ons(t1, g_millis, 36);
  for (auto &e : hh) printf(" %d", (int)e.t - (int)k2[0].t);
  printf("\n");
  // expect hats on the kick's step and on the next step (0 and +125 ms), every bar
  assert(hh.size() == 2 && hh[1].t - hh[0].t == 125 && (hh[0].t - k2[0].t) % 500 == 0);
  // Stop: everything off, no stuck notes
  tap_button(BTN_STOP); run(300);
  int on = 0, off = 0; for (auto &e : L) { if ((e.st & 0xF0) == 0x90) on++; if ((e.st & 0xF0) == 0x80) off++; }
  printf("note ons %d offs %d\n", on, off); assert(on == off);
  // Pattern saved to flash after stop
  run(5000);
  // Erase + pad clears the snare
  press(BTN_ERASE, true); run(3); hit(13); press(BTN_ERASE, false); run(3);
  // USB master: Start -> sequencer runs on the clock, Stop -> stops
  clock_push({0xFA, 0, g_millis * 1000u}); clock_on = true; clock_start = g_millis;
  uint32_t t2 = g_millis; printf("t2=%u midi_out %zu L %zu seen %zu\n", t2, midi_out.size(), L.size(), seen); run(1100); printf("after: midi_out %zu L %zu\n", midi_out.size(), L.size());
  auto k3 = ons(t2, g_millis, 36);
  printf("events after Start:"); for (auto &e : L) if (e.t >= t2) printf(" %u:%02X/%u", e.t - t2, e.st, e.n); printf("\n");
  printf("USB clock 125 BPM: kicks %zu at", k3.size()); for (auto &e : k3) printf(" %u", e.t - t2); printf(", snares %zu\n", ons(t2, g_millis, 38).size());
  assert(k3.size() >= 3 && k3[0].t - t2 == 20 && k3[1].t - k3[0].t == 480 && ons(t2, g_millis, 38).empty());
  clock_push({0xFC, 0, g_millis * 1000u}); run(100);
  uint32_t t3 = g_millis; run(600); assert(ons(t3, g_millis).empty()); printf("USB Stop stops the sequencer\n");
  clock_on = false; run(500);
  on = 0; off = 0; for (auto &e : L) { if ((e.st & 0xF0) == 0x90) on++; if ((e.st & 0xF0) == 0x80) off++; }
  assert(on == off);
  printf("ALL SEQUENCER CHECKS PASSED\n");
}
