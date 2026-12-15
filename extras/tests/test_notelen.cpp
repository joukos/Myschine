// Note lengths and unquantized recording: a held pad records its length, Shift + Rec
// turns quantize off (exact timing), step mode: hold a step + turn = length, tails on
// the screens, old (version 1) pattern files still load, no stuck notes.
#include <stdio.h>
#include <assert.h>
#include <string.h>
#include <map>
#include <vector>
#include <deque>
#include "EEPROM.h"
#include "../../app.h"
#include "../../link.h"
#include "../../mikro_hw.h"
extern uint32_t g_millis; extern bool connected;
extern std::vector<std::vector<uint8_t>> midi_out;
extern std::deque<std::vector<uint8_t>> in_reports;
extern std::map<int, std::vector<uint8_t>> g_files;
extern UiModel g_last_model;
static uint8_t btns[6]; static uint8_t enc = 5;
void send_buttons() { std::vector<uint8_t> r(16, 0); r[0] = RID_BUTTONS; memcpy(&r[1], btns, 6); r[7] = enc; in_reports.push_back(r); }
void press(int b, bool d) { if (d) btns[b / 8] |= 1 << (b % 8); else btns[b / 8] &= ~(1 << (b % 8)); send_buttons(); }
void pad(int idx, int evt, int val) { std::vector<uint8_t> r(64, 0); r[0] = RID_PADS; r[1] = idx; r[2] = evt | (val >> 8); r[3] = val & 0xff; in_reports.push_back(r); }
struct Ev { uint32_t t; uint8_t st, n, v; };
std::vector<Ev> L; size_t seen = 0;
void run(int ms) {
  for (int i = 0; i < ms; i++) {
    g_millis++;
    app_poll();
    for (; seen < midi_out.size(); seen++) { auto &m = midi_out[seen]; L.push_back({g_millis, m[0], m.size() > 1 ? m[1] : (uint8_t)0, m.size() > 2 ? m[2] : (uint8_t)0}); }
  }
}
void run_to(uint32_t t) { if (t > g_millis) run((int)(t - g_millis)); }
void tap(int b) { press(b, true); run(5); press(b, false); run(5); }
void shift_tap(int b) { press(BTN_SHIFT, true); run(5); tap(b); press(BTN_SHIFT, false); run(5); }
void turn(int d) { for (int i = 0; i < (d > 0 ? d : -d); i++) { enc = (uint8_t)((enc + (d > 0 ? 1 : 15)) % 16); send_buttons(); run(3); } }
bool is_on(const Ev &e) { return (e.st & 0xF0) == 0x90 && e.v > 0; }
bool is_off(const Ev &e) { return (e.st & 0xF0) == 0x80 || ((e.st & 0xF0) == 0x90 && e.v == 0); }
std::vector<Ev> ons(uint32_t a, uint32_t b, int note) { std::vector<Ev> r; for (auto &e : L) if (e.t >= a && e.t < b && is_on(e) && e.n == note) r.push_back(e); return r; }
// time of the first note-off of `note` at or after t
uint32_t off_after(uint32_t t, int note) { for (auto &e : L) if (e.t >= t && is_off(e) && e.n == note) return e.t; return 0; }
int near(int a, int b, int tol) { return a - b <= tol && b - a <= tol; }

int main() {
  setvbuf(stdout, NULL, _IONBF, 0);
  // A pattern file from before note lengths (version 1): pattern 1, a step on
  // step 1 of sound 1 (bottom-left pad). It must load with default lengths.
  {
    std::vector<uint8_t> f(4 + 16 * 64, 0);
    f[0] = 0x50; f[1] = 1; f[2] = 16;
    f[4 + 0 * 64 + 0] = 100;
    g_files[0] = f;
  }
  app_init(); connected = true; run(10); send_buttons(); run(10);
  tap(BTN_PAD_MODE);  // Drums: bottom row 36 38 42 46
  run(10);

  // --- play: the old pattern's kick on step 1, every 2 s (16 steps of 125 ms)
  uint32_t t0 = g_millis;
  tap(BTN_PLAY);
  run(2100);
  auto k = ons(t0, g_millis, 36);
  assert(k.size() == 2 && k[1].t - k[0].t == 2000);
  uint32_t k0 = k[0].t;
  // default length = Note gate (Half: 50 % of a step = 62.5 ms)
  int g = (int)(off_after(k[0].t, 36) - k[0].t);
  printf("old pattern loads: kick every %u ms, gate %d ms\n", k[1].t - k[0].t, g);
  assert(near(g, 62, 1));

  // --- live record, quantized: snare held 300 ms from 10 ms after step 3
  tap(BTN_REC);
  uint32_t bar = k0 + 2000 * ((g_millis - k0) / 2000 + 1);  // next loop start
  run_to(bar + 250 + 10);
  pad(13, PAD_NOTE_ON, 4095); run(300); pad(13, PAD_NOTE_OFF, 0); run(5);

  // --- Shift + Rec: quantize off (recording stays on). Hi-hat 40 ms after step 7, held 100 ms
  shift_tap(BTN_REC);
  run_to(bar + 750 + 40);
  pad(14, PAD_NOTE_ON, 4095); run(100); pad(14, PAD_NOTE_OFF, 0); run(5);
  tap(BTN_REC);  // recording off

  // next loop: snare on step 3 exactly, ~300 ms long; hat 40 ms after step 7, ~99 ms long
  uint32_t b2 = bar + 2000;
  run_to(b2 + 1990);
  auto sn = ons(b2, b2 + 1990, 38), hh = ons(b2, b2 + 1990, 42);
  assert(sn.size() == 1 && hh.size() == 1);
  int sn_at = (int)(sn[0].t - b2), sn_len = (int)(off_after(sn[0].t, 38) - sn[0].t);
  int hh_at = (int)(hh[0].t - b2), hh_len = (int)(off_after(hh[0].t, 42) - hh[0].t);
  printf("quantized snare: at %d ms (step 3 = 250), %d ms long (held 300)\n", sn_at, sn_len);
  printf("unquantized hat: at %d ms (step 7 + 40 = 790), %d ms long (held 100)\n", hh_at, hh_len);
  assert(sn_at == 250 && near(sn_len, 300, 2));
  assert(near(hh_at, 790, 2) && near(hh_len, 100, 2));

  // --- step mode: hold step 9 of the hat (pad idx 8 = top-left is step 1) + turn 2 = 2 steps
  tap(BTN_STEP);
  pad(8, PAD_NOTE_ON, 3000); run(5);
  turn(2);
  pad(8, PAD_NOTE_OFF, 0); run(5);
  // again: it's on now; Shift + turn adds a sixth of a step (2 1/6 steps = 270.8 ms)
  pad(8, PAD_NOTE_ON, 3000); run(5);
  press(BTN_SHIFT, true); run(3); turn(1); press(BTN_SHIFT, false); run(3);
  pad(8, PAD_NOTE_OFF, 0); run(50);
  // tails: steps 10 and 11 (bits 9, 10) show the long note going on; step 8 (bit 7):
  // the late recorded hat on step 7 lasts into it
  printf("tail mask on the Display Pack: 0x%04x\n", g_last_model.tail);
  assert(g_last_model.tail == ((1u << 7) | (1u << 9) | (1u << 10)));
  uint32_t b3 = b2 + 2000 * ((g_millis - b2) / 2000 + 1);
  run_to(b3 + 1990);
  auto h9 = ons(b3 + 1000, b3 + 1990, 42);
  assert(h9.size() == 1 && h9[0].t - b3 == 1000);
  int h9_len = (int)(off_after(h9[0].t, 42) - h9[0].t);
  printf("step 9 set in step mode: %d ms long (2 1/6 steps = 270)\n", h9_len);
  assert(near(h9_len, 270, 1));

  // tap without turning: clears it (on release)
  pad(8, PAD_NOTE_ON, 3000); run(5);
  pad(8, PAD_NOTE_OFF, 0); run(5);
  uint32_t b4 = b3 + 2000 * ((g_millis - b3) / 2000 + 1);
  run_to(b4 + 1990);
  assert(ons(b4 + 1000, b4 + 1990, 42).empty());
  assert(ons(b4, b4 + 1000, 42).size() == 1);  // the recorded hat is still there
  printf("tap clears the step; the recorded one plays on\n");

  // --- Gate: turning left past the shortest length goes back to Note gate
  pad(6, PAD_NOTE_ON, 3000); run(5);  // step 7: the recorded hat (on)
  turn(-3);
  pad(6, PAD_NOTE_OFF, 0); run(5);
  uint32_t b5 = b4 + 2000 * ((g_millis - b4) / 2000 + 1);
  run_to(b5 + 1990);
  auto h5 = ons(b5, b5 + 1000, 42);
  assert(h5.size() == 1);
  int h5_len = (int)(off_after(h5[0].t, 42) - h5[0].t);
  printf("turned back to Gate: %d ms (offset kept: at %d ms)\n", h5_len, (int)(h5[0].t - b5));
  assert(near(h5_len, 62, 1) && near((int)(h5[0].t - b5), 790, 2));

  // --- swing 66 %: exact timing still replays where it was played. Step 4 is swung
  // to 415 ms; hits at 400 (before it, so on step 3 + 150) and 435 (step 4 + 20).
  tap(BTN_STEP);  // play mode
  press(BTN_SWING, true); run(5); turn(16); press(BTN_SWING, false); run(5);
  tap(BTN_REC);
  uint32_t b6 = b5 + 2000 * ((g_millis - b5) / 2000 + 1);
  run_to(b6 + 400 - 1);
  pad(15, PAD_NOTE_ON, 4095); run(10); pad(15, PAD_NOTE_OFF, 0);
  run_to(b6 + 435 - 1);
  pad(0, PAD_NOTE_ON, 4095); run(10); pad(0, PAD_NOTE_OFF, 0);
  run(10);
  tap(BTN_REC);
  uint32_t b7 = b6 + 2000;
  run_to(b7 + 1990);
  auto o46 = ons(b7, b7 + 1990, 46);
  int n_top = -1;  // top-left pad's note in the drum layout
  for (auto &e : L) if (e.t >= b6 + 430 && e.t <= b6 + 440 && is_on(e)) n_top = e.n;
  auto otop = ons(b7, b7 + 1990, n_top);
  printf("swing 66%%: replayed at %d and %d ms (played at 400 and 435)\n",
         o46.empty() ? -1 : (int)(o46[0].t - b7), otop.empty() ? -1 : (int)(otop[0].t - b7));
  assert(o46.size() == 1 && near((int)(o46[0].t - b7), 400, 2));
  assert(otop.size() == 1 && near((int)(otop[0].t - b7), 435, 2));

  // --- stop: no stuck notes
  tap(BTN_STOP); run(500);
  int on = 0, off = 0;
  for (auto &e : L) { if (is_on(e)) on++; if (is_off(e)) off++; }
  printf("note ons %d offs %d\n", on, off);
  assert(on == off);

  // --- saved as version 2 with the lengths
  run(3000);
  assert(g_files[0].size() == 4 + 16 * 64 * 4 && g_files[0][1] == 2);
  printf("ALL NOTE LENGTH CHECKS PASSED\n");
  return 0;
}
