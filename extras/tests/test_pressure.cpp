// Pressure on the screens: display only. The Display Pack's bar follows the pad's
// aftertouch and hides on release; the Mikro's meter adds little screen traffic;
// the MIDI sent is the same as with the display unchanged.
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
extern std::vector<std::vector<uint8_t>> midi_out, out_reports;
extern std::vector<uint32_t> out_times;
extern std::deque<std::vector<uint8_t>> in_reports;
extern UiModel g_last_model;
static uint8_t btns[6]; static uint8_t enc = 5;
void send_buttons() { std::vector<uint8_t> r(16, 0); r[0] = RID_BUTTONS; memcpy(&r[1], btns, 6); r[7] = enc; in_reports.push_back(r); }
void press(int b, bool d) { if (d) btns[b / 8] |= 1 << (b % 8); else btns[b / 8] &= ~(1 << (b % 8)); send_buttons(); }
void run(int ms) { for (int i = 0; i < ms; i++) { g_millis++; app_poll(); } }
void tap(int b) { press(b, true); run(5); press(b, false); run(5); }
void turn(int d) { for (int i = 0; i < (d > 0 ? d : -d); i++) { enc = (uint8_t)((enc + (d > 0 ? 1 : 15)) % 16); send_buttons(); run(3); } }
void pad(int idx, int evt, int val) { std::vector<uint8_t> r(64, 0); r[0] = RID_PADS; r[1] = idx; r[2] = evt | (val >> 8); r[3] = val & 0xff; in_reports.push_back(r); }
struct Count { int lights, screen; };
Count count(uint32_t a, uint32_t b) {
  Count c{0, 0};
  for (size_t i = 0; i < out_reports.size(); i++)
    if (out_times[i] >= a && out_times[i] < b) {
      if (out_reports[i][0] == RID_LIGHTS) c.lights++;
      else if (out_reports[i][0] == RID_SCREEN) c.screen++;
    }
  return c;
}
// Hold pad 12 and sweep its pressure up and down for `ms`, a new value every 4 ms
void sweep(int ms) {
  pad(12, PAD_NOTE_ON, 3000); run(5);
  for (int t = 0; t < ms; t += 4) {
    int v = (t / 4) % 64; v = v < 32 ? v : 63 - v;  // 0..31..0
    pad(12, PAD_AFTERTOUCH, v * 128); run(4);
  }
  pad(12, PAD_NOTE_OFF, 0); run(50);
}

int main() {
  EEPROM.begin(512);
  app_init(); connected = true; run(10); send_buttons(); run(10);

  // Aftertouch Off: nothing shown
  pad(12, PAD_NOTE_ON, 3000); run(5); pad(12, PAD_AFTERTOUCH, 2000); run(60);
  assert(g_last_model.at == -1);
  pad(12, PAD_NOTE_OFF, 0); run(60);

  // Baseline traffic with aftertouch off
  uint32_t a0 = g_millis; sweep(3000); Count off = count(a0, g_millis);

  // Aftertouch: Poly (settings item 7, one step from Off)
  tap(BTN_MASCHINE); turn(6); tap(BTN_RIGHT); tap(BTN_MASCHINE); run(100);
  pad(12, PAD_NOTE_ON, 3000); run(5); pad(12, PAD_AFTERTOUCH, 2000); run(60);
  printf("held, pressure 2000/4095: bar %d (sent %d)\n", g_last_model.at, 2000 >> 5);
  assert(g_last_model.at == 2000 >> 5);
  pad(12, PAD_AFTERTOUCH, 4000); run(60);
  assert(g_last_model.at == 4000 >> 5);
  pad(12, PAD_NOTE_OFF, 0); run(60);
  assert(g_last_model.at == -1);
  printf("released: bar hidden\n");

  // A long sweep: the same MIDI as before, and bounded screen traffic
  size_t m0 = midi_out.size();
  uint32_t a1 = g_millis; sweep(3000); Count on = count(a1, g_millis);
  int pressure_msgs = 0;
  for (size_t i = m0; i < midi_out.size(); i++) if ((midi_out[i][0] & 0xF0) == 0xA0 || (midi_out[i][0] & 0xF0) == 0xD0) pressure_msgs++;
  double secs = (g_millis - a1) / 1000.0;
  printf("3 s sweep, aftertouch off: %d LED reports, %d screen halves\n", off.lights, off.screen);
  printf("3 s sweep, aftertouch on:  %d LED reports, %d screen halves (%.1f/s), %d pressure messages\n",
         on.lights, on.screen, on.screen / secs, pressure_msgs);
  assert(on.lights <= off.lights + 2);       // the pad lights don't change
  assert(on.screen / secs <= 20);            // meter: <= ~8 screen updates (2 halves each) a second
  assert(pressure_msgs > 50);                // aftertouch itself still flows

  // Channel pressure too
  tap(BTN_MASCHINE); tap(BTN_RIGHT); tap(BTN_MASCHINE); run(100);
  pad(12, PAD_NOTE_ON, 3000); run(5); pad(12, PAD_AFTERTOUCH, 3000); run(60);
  assert(g_last_model.at == 3000 >> 5);
  pad(12, PAD_NOTE_OFF, 0); run(60);
  assert(g_last_model.at == -1);

  // Overlays (settings menu) don't show it
  pad(12, PAD_NOTE_ON, 3000); run(5); pad(12, PAD_AFTERTOUCH, 3000); run(60);
  tap(BTN_MASCHINE); run(60);
  assert(g_last_model.at == -1);
  tap(BTN_MASCHINE); run(60);
  pad(12, PAD_NOTE_OFF, 0); run(60);
  // Worst case: the flood test's pad bashing with latched 1/32T repeat at 240 BPM,
  // with aftertouch on and pressure changing all the time. The same limits apply.
  press(BTN_TEMPO, true); run(3); press(BTN_SHIFT, true); turn(16); press(BTN_SHIFT, false); press(BTN_TEMPO, false); run(3);
  press(BTN_NOTE_REPEAT, true); run(50); press(BTN_NOTE_REPEAT, false); run(5);  // latch
  uint32_t t0 = g_millis;
  for (int k = 0; k < 200; k++) {
    int p = k % 6;
    pad(p, PAD_NOTE_ON, 1500 + (k * 37) % 2500); run(3);
    pad(p, PAD_AFTERTOUCH, (k * 53) % 4000); run(2);
    if (k % 3 == 2) pad((k + 3) % 6, PAD_NOTE_OFF, 0);
    run(5);
  }
  Count fl = count(t0, g_millis);
  double fs = (g_millis - t0) / 1000.0;
  printf("flood with pressure %.1f s: %d LED reports (%.0f/s), %d screen halves (%.0f/s)\n", fs, fl.lights, fl.lights / fs,
         fl.screen, fl.screen / fs);
  assert(fl.lights / fs <= 34 && fl.lights / fs >= 10 && fl.screen / fs <= 40);
  printf("ALL PRESSURE DISPLAY CHECKS PASSED\n");
}
