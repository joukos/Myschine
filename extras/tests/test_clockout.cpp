// MIDI clock out: steady clock while stopped, Start/Stop/Restart from the
// sequencer, tick spacing and tempo, quiet while following a USB clock, setting saved.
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
extern std::vector<uint32_t> midi_time;
extern std::deque<std::vector<uint8_t>> in_reports;
void clock_push(const ClockEvt &e);
static uint8_t btns[6]; static uint8_t enc = 5;
void send_buttons() { std::vector<uint8_t> r(16, 0); r[0] = RID_BUTTONS; memcpy(&r[1], btns, 6); r[7] = enc; in_reports.push_back(r); }
void press(int b, bool d) { if (d) btns[b / 8] |= 1 << (b % 8); else btns[b / 8] &= ~(1 << (b % 8)); send_buttons(); }
bool ext_clock = false; uint32_t ext_start = 0;
void run(int ms) {
  for (int i = 0; i < ms; i++) {
    g_millis++;
    if (ext_clock && (g_millis - ext_start) % 20 == 0) clock_push({0xF8, 0, g_millis * 1000u});
    app_poll();
  }
}
void tap(int b) { press(b, true); run(5); press(b, false); run(5); }
void turn(int d) { for (int i = 0; i < (d > 0 ? d : -d); i++) { enc = (uint8_t)((enc + (d > 0 ? 1 : 15)) % 16); send_buttons(); run(3); } }
void pad(int idx, int evt, int val) { std::vector<uint8_t> r(64, 0); r[0] = RID_PADS; r[1] = idx; r[2] = evt | (val >> 8); r[3] = val & 0xff; in_reports.push_back(r); }

int count(size_t from, uint8_t b) { int n = 0; for (size_t i = from; i < midi_out.size(); i++) if (midi_out[i][0] == b) n++; return n; }
// Gaps between clock ticks sent since `from`, in ms
void gaps(size_t from, int &lo, int &hi) {
  lo = 1 << 30; hi = 0; int last = -1;
  for (size_t i = from; i < midi_out.size(); i++) {
    if (midi_out[i][0] != 0xF8) continue;
    if (last >= 0) { int g = (int)midi_time[i] - last; lo = g < lo ? g : lo; hi = g > hi ? g : hi; }
    last = (int)midi_time[i];
  }
}

int main() {
  EEPROM.begin(512);
  app_init(); connected = true; run(10); send_buttons(); run(10);

  // Off by default
  size_t a = midi_out.size();
  run(1000);
  assert(count(a, 0xF8) == 0);

  // Settings: Clock out is item 16 (after Clock source); turn it on
  tap(BTN_MASCHINE); turn(16); tap(BTN_RIGHT); tap(BTN_MASCHINE); run(10);

  // Stopped: steady clock at 120 BPM = 48 ticks a second, about 20.8 ms apart
  a = midi_out.size();
  run(2000);
  int n = count(a, 0xF8), lo, hi;
  gaps(a, lo, hi);
  printf("stopped, 2 s at 120 BPM: %d ticks, gaps %d-%d ms\n", n, lo, hi);
  assert(n >= 95 && n <= 97 && lo >= 20 && hi <= 22 && count(a, 0xFA) == 0);

  // A step on step 1, so Start can be checked against the first note
  press(BTN_STEP, true); run(5); press(BTN_STEP, false); run(5);
  pad(0, PAD_NOTE_ON, 3000); run(3); pad(0, PAD_NOTE_OFF, 0); run(3);
  tap(BTN_STEP);

  // Play: Start, then a clock right before step 1's note
  a = midi_out.size();
  tap(BTN_PLAY);
  run(2000);
  size_t start = 0, first_tick = 0, first_note = 0;
  for (size_t i = a; i < midi_out.size(); i++) {
    if (!start && midi_out[i][0] == 0xFA) start = i;
    if (start && !first_tick && midi_out[i][0] == 0xF8) first_tick = i;
    if (start && !first_note && (midi_out[i][0] & 0xF0) == 0x90) first_note = i;
  }
  gaps(start, lo, hi);
  n = count(a, 0xF8);
  printf("playing: Start at #%zu, first clock #%zu, first note #%zu; %d ticks, gaps %d-%d ms\n",
         start, first_tick, first_note, n, lo, hi);
  assert(start && first_tick > start && first_note > first_tick && midi_time[first_note] == midi_time[first_tick]);
  assert(n >= 94 && n <= 98 && lo >= 20 && hi <= 22);
  assert(count(a, 0xFA) == 1);

  // Restart sends Start again; Stop sends Stop and the clock keeps going
  a = midi_out.size();
  tap(BTN_RESTART); run(200);
  assert(count(a, 0xFA) == 1);
  a = midi_out.size();
  tap(BTN_PLAY);  // stop
  run(1000);
  assert(count(a, 0xFC) == 1 && count(a, 0xF8) >= 46);
  printf("Restart -> Start, Stop -> Stop, clock continues\n");

  // Tempo + turn: 150 BPM = 16.7 ms
  press(BTN_TEMPO, true); run(5); turn(30); press(BTN_TEMPO, false); run(50);
  a = midi_out.size();
  run(1000);
  gaps(a, lo, hi);
  printf("150 BPM: %d ticks a second, gaps %d-%d ms\n", count(a, 0xF8), lo, hi);
  assert(count(a, 0xF8) >= 59 && count(a, 0xF8) <= 61 && lo >= 16 && hi <= 18);

  // A USB clock arrives (Clock source Auto): Myschine follows it and sends none
  ext_clock = true; ext_start = g_millis;
  run(200);  // takes a couple of ticks to lock on
  a = midi_out.size();
  clock_push({0xFA, 0, g_millis * 1000u});  // the master starts
  run(1000);
  clock_push({0xFC, 0, g_millis * 1000u});  // and stops
  run(500);
  printf("following USB clock: sent %d clocks, %d starts, %d stops\n", count(a, 0xF8), count(a, 0xFA), count(a, 0xFC));
  assert(count(a, 0xF8) == 0 && count(a, 0xFA) == 0 && count(a, 0xFC) == 0);
  ext_clock = false;
  run(400);  // USB clock gone: back to our own
  a = midi_out.size();
  run(1000);
  assert(count(a, 0xF8) >= 59);
  printf("USB clock gone: clock out resumes\n");

  // Saved with the settings
  run(5000);
  uint8_t back[58]; EEPROM.get(0, back);
  printf("saved: version %d, clock out %d\n", back[1], back[57]);
  assert(back[1] == 12 && back[57] == 1);

  // Off again: silence
  tap(BTN_MASCHINE); tap(BTN_RIGHT); tap(BTN_MASCHINE); run(10);
  a = midi_out.size();
  run(1000);
  assert(count(a, 0xF8) == 0);
  printf("ALL CLOCK OUT CHECKS PASSED\n");
}
