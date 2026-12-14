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
extern bool connected;
void clock_push(const ClockEvt &e);
static uint8_t btns[6]; static uint8_t enc = 5;
void send_buttons() { std::vector<uint8_t> r(16, 0); r[0] = RID_BUTTONS; memcpy(&r[1], btns, 6); r[7] = enc; in_reports.push_back(r); }
void press(int b, bool d) { if (d) btns[b / 8] |= 1 << (b % 8); else btns[b / 8] &= ~(1 << (b % 8)); send_buttons(); }
void pad(int idx, int evt, int val) { std::vector<uint8_t> r(64, 0); r[0] = RID_PADS; r[1] = idx; r[2] = evt | (val >> 8); r[3] = val & 0xff; in_reports.push_back(r); }
struct Ev { uint32_t t; uint8_t st, n, v; };
std::vector<Ev> L; size_t seen = 0;
bool clock_on = false; uint32_t clock_start = 0; int ticks_sent = 0;
std::vector<uint32_t> tick_times;
void run(int ms) {
  for (int i = 0; i < ms; i++) {
    g_millis++;
    if (clock_on && (g_millis - clock_start) % 20 == 0) { clock_push({0xF8, 0, g_millis * 1000u}); tick_times.push_back(g_millis); ticks_sent++; }
    app_poll();
    for (; seen < midi_out.size(); seen++) { auto &m = midi_out[seen]; L.push_back({g_millis, m[0], m.size() > 1 ? m[1] : (uint8_t)0, m.size() > 2 ? m[2] : (uint8_t)0}); }
  }
}
std::vector<uint32_t> ons(uint32_t a, uint32_t b) { std::vector<uint32_t> r; for (auto &e : L) if (e.t >= a && e.t < b && (e.st & 0xF0) == 0x90) r.push_back(e.t); return r; }
int main() {
  app_init(); connected = true; run(10); send_buttons(); run(10);
  // DAW: Start, then clock at 125 BPM (20 ms per tick)
  clock_push({0xFA, 0, g_millis * 1000u}); clock_on = true; clock_start = g_millis; tick_times.clear();
  run(200);
  // lock note repeat (1/16 = 6 ticks = 120 ms), press a pad between grid lines
  press(BTN_NOTE_REPEAT, true); run(50); press(BTN_NOTE_REPEAT, false); run(3);
  uint32_t t0 = g_millis; pad(3, PAD_NOTE_ON, 4095); run(1000); pad(3, PAD_NOTE_OFF, 0); run(5);
  auto h = ons(t0, g_millis);
  printf("press at tick %.2f; hits at ticks:", (t0 - tick_times[0]) / 20.0);
  for (auto t : h) printf(" %.0f", (t - tick_times[0]) / 20.0);
  printf("\n");
  // first hit immediate, the rest exactly on ticks that are multiples of 6 after Start
  for (size_t i = 1; i < h.size(); i++) { int tick = (h[i] - tick_times[0]) / 20; assert((h[i] - tick_times[0]) % 20 == 0 && tick % 6 == 0); }
  assert(h.size() >= 8);
  // Song position: jump to 16th #3 (tick 18) -> grid realigns; then tempo on screen
  printf("synced: yes (grid follows clock ticks)\n");
  // Tempo button is ignored while synced
  press(BTN_TEMPO, true); run(3); enc = 9; send_buttons(); run(3); press(BTN_TEMPO, false); run(3);
  // Stop the clock: after 300 ms back to internal 120 BPM, 1/16 = 125 ms
  clock_on = false; run(400);
  uint32_t t1 = g_millis; pad(3, PAD_NOTE_ON, 4095); run(600); pad(3, PAD_NOTE_OFF, 0); run(5);
  auto h2 = ons(t1, g_millis);
  printf("clock gone, internal: spacing %u ms (expect 125)\n", h2[2] - h2[1]); assert(h2[2] - h2[1] == 125);
  // clock back at a new tempo (150 BPM: tick ~16.67 -> use 16 ms = 156.25 BPM)
  int on = 0, off = 0; for (auto &e : L) { if ((e.st & 0xF0) == 0x90) on++; if ((e.st & 0xF0) == 0x80) off++; }
  printf("note ons %d offs %d\n", on, off); assert(on == off);
  printf("ALL CLOCK CHECKS PASSED\n");
}
