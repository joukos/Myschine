#include <stdio.h>
#include <assert.h>
#include <vector>
#include <deque>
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
void step(int ms) { for (int i = 0; i < ms; i++) { g_millis++; app_poll(); } }
struct Ev { uint32_t t; uint8_t st, n, v; };
std::vector<Ev> log_; size_t seen = 0;
void collect() { for (; seen < midi_out.size(); seen++) { auto &m = midi_out[seen]; log_.push_back({g_millis, m[0], m.size() > 1 ? m[1] : (uint8_t)0, m.size() > 2 ? m[2] : (uint8_t)0}); } }
void run(int ms) { for (int i = 0; i < ms; i++) { g_millis++; app_poll(); collect(); } }
std::vector<Ev> ons(uint32_t from, uint32_t to) { std::vector<Ev> r; for (auto &e : log_) if (e.t >= from && e.t < to && (e.st & 0xF0) == 0x90) r.push_back(e); return r; }
int offs(uint32_t from, uint32_t to) { int c = 0; for (auto &e : log_) if (e.t >= from && e.t < to && (e.st & 0xF0) == 0x80) c++; return c; }
const std::vector<uint8_t>* last_lights() { for (int i = out_reports.size() - 1; i >= 0; i--) if (out_reports[i][0] == RID_LIGHTS) return &out_reports[i]; return nullptr; }
int main() {
  app_init(); connected = true; run(10); send_buttons(); run(10); collect();
  // 1) Momentary: hold Note Repeat, hold pad 12 for 1 s at 120 BPM 1/16 (125 ms) -> 8 hits
  press(BTN_NOTE_REPEAT, true); run(5);
  uint32_t t0 = g_millis; pad(12, PAD_NOTE_ON, 4095); run(1000);
  auto h = ons(t0, g_millis);
  printf("momentary 1/16 @120: %zu hits at", h.size()); for (auto &e : h) printf(" %u", e.t - t0); printf("\n");
  assert(h.size() == 8);
  for (size_t i = 1; i < h.size(); i++) assert(h[i].t - h[i - 1].t == 125);
  // gate 50% -> note offs between hits
  printf("note offs in that second: %d\n", offs(t0, g_millis)); assert(offs(t0, g_millis) >= 7);
  // pressure lowers velocity of next repeats
  uint32_t t1 = g_millis; pad(12, PAD_AFTERTOUCH, 1024); run(300);
  auto h2 = ons(t1, g_millis); printf("after lighter pressure, vel = %u (first hit was %u)\n", h2.back().v, h[0].v);
  assert(h2.back().v == 32 && h[0].v == 127);
  // release pad: note off at once, no more hits
  pad(12, PAD_NOTE_OFF, 0); run(2); uint32_t t2 = g_millis; run(500);
  assert(ons(t2, g_millis).empty()); printf("pad released: no more hits\n");
  // release Note Repeat (was used -> no latch)
  press(BTN_NOTE_REPEAT, false); run(5);
  t2 = g_millis; pad(5, PAD_NOTE_ON, 3000); run(600); pad(5, PAD_NOTE_OFF, 0); run(5);
  assert(ons(t2, g_millis).size() == 1); printf("after release: normal single note\n");
  // 2) Strip picks rate while Note Repeat held: zone 6 of 8 = 1/32
  press(BTN_NOTE_REPEAT, true); run(5); strip = 160; send_buttons(); run(5); strip = 0; send_buttons(); run(5);
  size_t ccs = 0; for (auto &e : log_) if ((e.st & 0xF0) == 0xB0 && e.t > t2) ccs++;
  assert(ccs == 0); printf("strip while held: no CC sent, rate changed\n");
  press(BTN_NOTE_REPEAT, false); run(5);
  // 3) Short tap = latch; tempo 150 via Tempo + encoder (+30 with shift x6)
  press(BTN_NOTE_REPEAT, true); run(50); press(BTN_NOTE_REPEAT, false); run(5);
  press(BTN_TEMPO, true); run(5); press(BTN_SHIFT, true); run(5);
  for (int v : {6, 7, 8, 9, 10, 11}) { enc = v; send_buttons(); run(3); }
  press(BTN_SHIFT, false); press(BTN_TEMPO, false); run(5);
  // latched, 1/32 @150 BPM = 50 ms
  uint32_t t3 = g_millis; pad(0, PAD_NOTE_ON, 4095); run(500); pad(0, PAD_NOTE_OFF, 0); run(5);
  auto h3 = ons(t3, g_millis);
  printf("latched 1/32 @150: %zu hits, spacing %u ms\n", h3.size(), h3[1].t - h3[0].t);
  assert(h3.size() == 10 && h3[1].t - h3[0].t == 50);
  // two pads joining: second pad mid-step plays at once, then on the shared grid
  uint32_t t4 = g_millis; pad(0, PAD_NOTE_ON, 4095); run(120); pad(1, PAD_NOTE_ON, 4095); run(200);
  auto h4 = ons(t4, g_millis); printf("two pads:"); for (auto &e : h4) printf(" %u:%u", e.t - t4, e.n); printf("\n");
  pad(0, PAD_NOTE_OFF, 0); pad(1, PAD_NOTE_OFF, 0); run(5);
  // 4) Tap tempo: taps 500 ms apart -> 120 BPM
  for (int i = 0; i < 4; i++) { press(BTN_TAP, true); run(5); press(BTN_TAP, false); run(495); }
  uint32_t t5 = g_millis; pad(0, PAD_NOTE_ON, 4095); run(200); pad(0, PAD_NOTE_OFF, 0); run(5);
  auto h5 = ons(t5, g_millis); printf("after tap tempo 120: spacing %u ms\n", h5[1].t - h5[0].t); assert(h5[1].t - h5[0].t == 62 || h5[1].t - h5[0].t == 63);
  // 5) unlatch with short tap
  press(BTN_NOTE_REPEAT, true); run(50); press(BTN_NOTE_REPEAT, false); run(5);
  uint32_t t6 = g_millis; pad(0, PAD_NOTE_ON, 4095); run(400); pad(0, PAD_NOTE_OFF, 0); run(5);
  assert(ons(t6, g_millis).size() == 1); printf("unlatched: single note\n");
  // no stuck notes: every note on has an off
  int on = 0, off = 0; for (auto &e : log_) { if ((e.st & 0xF0) == 0x90) on++; if ((e.st & 0xF0) == 0x80) off++; }
  printf("note ons %d, offs %d\n", on, off); assert(on == off);
  auto L = last_lights(); printf("NoteRepeat LED %02X, Tap LED %02X\n", (*L)[1 + BTN_NOTE_REPEAT], (*L)[1 + BTN_TAP]);
  printf("ALL REPEAT CHECKS PASSED\n");
}
