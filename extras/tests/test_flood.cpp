#include <stdio.h>
#include <assert.h>
#include <vector>
#include <deque>
#include "../../app.h"
#include "../../mikro_hw.h"
extern uint32_t g_millis; extern bool connected, g_stuck, g_reset_fixes; extern uint32_t g_timeouts, g_reconnects; extern int g_publishes;
extern std::vector<std::vector<uint8_t>> midi_out, out_reports;
extern std::vector<uint32_t> out_times;
extern std::deque<std::vector<uint8_t>> in_reports;
static uint8_t btns[6]; static uint8_t enc = 5, strip = 0;
void send_buttons() { std::vector<uint8_t> r(16, 0); r[0] = RID_BUTTONS; memcpy(&r[1], btns, 6); r[7] = enc; r[10] = strip; in_reports.push_back(r); }
void press(int b, bool d) { if (d) btns[b / 8] |= 1 << (b % 8); else btns[b / 8] &= ~(1 << (b % 8)); send_buttons(); }
void pad(int idx, int evt, int val) { std::vector<uint8_t> r(64, 0); r[0] = RID_PADS; r[1] = idx; r[2] = evt | (val >> 8); r[3] = val & 0xff; in_reports.push_back(r); }
void run(int ms) { for (int i = 0; i < ms; i++) { g_millis++; app_poll(); } }
void turn(int d) { for (int i = 0; i < d; i++) { enc = (uint8_t)((enc + 1) % 16); send_buttons(); run(3); } }
struct Count { int lights, screen; };
Count count(uint32_t a, uint32_t b) { Count c{0, 0}; for (size_t i = 0; i < out_reports.size(); i++) if (out_times[i] >= a && out_times[i] < b) { if (out_reports[i][0] == RID_LIGHTS) c.lights++; else if (out_reports[i][0] == RID_SCREEN) c.screen++; } return c; }
int main() {
  app_init(); connected = true; run(10); send_buttons(); run(10);
  // 240 BPM, latched repeat at 1/32T, smash 6 pads with changing pressure
  press(BTN_TEMPO, true); run(3); press(BTN_SHIFT, true); turn(16); press(BTN_SHIFT, false); press(BTN_TEMPO, false); run(3);
  press(BTN_NOTE_REPEAT, true); run(3); strip = 200; send_buttons(); run(3); strip = 0; send_buttons(); run(3); press(BTN_NOTE_REPEAT, false); run(3);
  press(BTN_NOTE_REPEAT, true); run(50); press(BTN_NOTE_REPEAT, false); run(5);  // latch
  uint32_t t0 = g_millis;
  for (int k = 0; k < 200; k++) { int p = k % 6; pad(p, PAD_NOTE_ON, 1500 + (k * 37) % 2500); run(3); pad(p, PAD_AFTERTOUCH, 3000); run(2); if (k % 3 == 2) { pad((k + 3) % 6, PAD_NOTE_OFF, 0); } run(5); }
  Count c = count(t0, g_millis);
  double secs = (g_millis - t0) / 1000.0;
  size_t notes = 0; for (auto &m : midi_out) if ((m[0] & 0xF0) == 0x90) notes++;
  printf("flood %.1f s: %zu note-ons, %d LED reports (%.0f/s), %d screen halves (%.0f/s)\n", secs, notes, c.lights, c.lights / secs, c.screen, c.screen / secs);
  assert(c.lights / secs <= 34 && c.screen / secs <= 40 && c.screen / secs >= 10);
  // Mikro starts answering NAK to everything while the sequencer plays
  for (int p = 0; p < 6; p++) pad(p, PAD_NOTE_OFF, 0);
  run(50);
  press(BTN_NOTE_REPEAT, true); run(50); press(BTN_NOTE_REPEAT, false); run(5);  // unlatch
  press(BTN_PLAY, true); run(5); press(BTN_PLAY, false); run(5);
  g_stuck = true; int pub0 = g_publishes; size_t notes0 = midi_out.size();
  for (int k = 0; k < 20; k++) { pad(k % 4, PAD_NOTE_ON, 2000); run(50); pad(k % 4, PAD_NOTE_OFF, 0); run(50); }
  int pubs = g_publishes - pub0;
  printf("Mikro stuck: Display Pack frames %d, USB resets %u, MIDI kept flowing: %zu msgs\n", pubs, g_reconnects, midi_out.size() - notes0);
  assert(pubs >= 20 && g_reconnects == 1 && g_timeouts == 1);
  uint32_t t2 = g_millis; run(300);
  Count c2 = count(t2, g_millis);
  printf("after the reset: %d LED reports, %d screen halves in 300 ms\n", c2.lights, c2.screen);
  assert(c2.lights >= 1 && c2.screen >= 2);
  // A Mikro that a reset doesn't fix: at most one reset per 10 s
  g_reset_fixes = false; g_stuck = true; uint32_t r0 = g_reconnects;
  run(25000);
  printf("unfixable stall for 25 s: %u resets\n", g_reconnects - r0);
  assert(g_reconnects - r0 <= 3);
  g_stuck = false; run(12000);
  // Shift + Maschine reconnects on demand
  r0 = g_reconnects; press(BTN_SHIFT, true); run(3); press(BTN_MASCHINE, true); run(3); press(BTN_MASCHINE, false); press(BTN_SHIFT, false); run(300);
  assert(g_reconnects == r0 + 1); printf("Shift + Maschine: reconnect\n");
  printf("ALL FLOOD CHECKS PASSED\n");
}
