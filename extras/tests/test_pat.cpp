#include <stdio.h>
#include <assert.h>
#include <vector>
#include <deque>
#include <map>
#include "../../app.h"
#include "../../link.h"
#include "../../mikro_hw.h"
extern uint32_t g_millis;
extern std::vector<std::vector<uint8_t>> midi_out;
extern std::deque<std::vector<uint8_t>> in_reports;
extern bool connected;
extern std::map<int, std::vector<uint8_t>> g_files;
extern int g_file_writes;
static uint8_t btns[6]; static uint8_t enc = 5;
void send_buttons() { std::vector<uint8_t> r(16, 0); r[0] = RID_BUTTONS; memcpy(&r[1], btns, 6); r[7] = enc; in_reports.push_back(r); }
void press(int b, bool d) { if (d) btns[b / 8] |= 1 << (b % 8); else btns[b / 8] &= ~(1 << (b % 8)); send_buttons(); }
void pad(int idx, int evt, int val) { std::vector<uint8_t> r(64, 0); r[0] = RID_PADS; r[1] = idx; r[2] = evt | (val >> 8); r[3] = val & 0xff; in_reports.push_back(r); }
struct Ev { uint32_t t; uint8_t st, n, v; };
std::vector<Ev> L; size_t seen = 0;
void run(int ms) { for (int i = 0; i < ms; i++) { g_millis++; app_poll(); for (; seen < midi_out.size(); seen++) { auto &m = midi_out[seen]; L.push_back({g_millis, m[0], m.size() > 1 ? m[1] : (uint8_t)0, m.size() > 2 ? m[2] : (uint8_t)0}); } } }
void tap(int b) { press(b, true); run(5); press(b, false); run(5); }
void hit(int idx, int val = 4095) { pad(idx, PAD_NOTE_ON, val); run(3); pad(idx, PAD_NOTE_OFF, 0); run(3); }
void turn(int d) { for (int i = 0; i < (d > 0 ? d : -d); i++) { enc = (uint8_t)((enc + (d > 0 ? 1 : 15)) % 16); send_buttons(); run(3); } }
std::vector<uint32_t> ons(uint32_t a, uint32_t b, int note) { std::vector<uint32_t> r; for (auto &e : L) if (e.t >= a && e.t < b && (e.st & 0xF0) == 0x90 && e.n == note) r.push_back(e.t); return r; }
void dump(const char *what, const std::vector<uint32_t> &v, uint32_t base) { printf("%s:", what); for (auto t : v) printf(" %d", (int)(t - base)); printf("\n"); }
int main() {
  app_init(); connected = true; run(10); send_buttons(); run(10);
  tap(BTN_PAD_MODE); hit(12);  // drums, select kick (36)
  // --- Pattern 1: length 32 via Pattern + encoder (one detent = +16 steps)
  press(BTN_PATTERN, true); run(3); turn(1); press(BTN_PATTERN, false); run(3);
  // step mode: page 1 step 1, page 2 step 1 (= step 17)
  tap(BTN_STEP); hit(0); tap(BTN_RIGHT); hit(0); tap(BTN_STEP);
  uint32_t t0 = g_millis; tap(BTN_PLAY); run(8000 - 10);
  auto k = ons(t0, g_millis, 36); dump("P1 32 steps, kicks at", k, k[0]);
  assert(k.size() == 4 && k[1] - k[0] == 2000 && k[2] - k[1] == 2000);  // steps 1 and 17 = every 2 s at 120 BPM
  // --- Pattern 2 (copy of 1 via Shift+Pattern+pad 1), then queue it while playing
  // hi-hat on every step in pattern 1 page 1? no: set swing and check offbeats
  tap(BTN_STOP);
  // Pattern 3: 16 steps, hats (note 42 = pad idx 14) on every step, swing 66
  press(BTN_PATTERN, true); run(3); hit(2); press(BTN_PATTERN, false); run(3);  // pad idx 2 = pattern 3
  hit(14);  // select hat
  tap(BTN_STEP); for (int i = 0; i < 8; i++) hit(i); tap(BTN_STEP);
  press(BTN_SWING, true); run(3); turn(16); press(BTN_SWING, false); run(3);  // 50 + 16 = 66 %
  uint32_t t1 = g_millis; tap(BTN_PLAY); run(1200);
  auto h = ons(t1, g_millis, 42); dump("P3 hats with swing 66%, at", h, h[0]);
  // straight would be 125 ms apart; with 66 % the 2nd 16th lands 0.32 step = 40 ms late
  assert(h.size() == 8 && h[1] - h[0] == 165 && h[2] - h[0] == 250 && h[3] - h[2] == 165);
  // --- live record with swing: hit kick near the swung offbeat (step 10 at 1125+40 ms)
  tap(BTN_REC);
  uint32_t loop0 = h[0] + 2000;  // next bar's step 1 (bar = 2 s)
  while (g_millis + 5 < loop0) run(1);
  run((int)(loop0 + 9 * 125 + 30 - g_millis));  // 10 ms before the swung step 10 (at +1165)
  hit(12);
  tap(BTN_REC);
  uint32_t t2 = g_millis; run(4000);
  auto k2 = ons(t2, g_millis, 36), h2 = ons(t2, g_millis, 42);
  printf("recorded kick vs bar start:"); for (auto t : k2) printf(" %d", (int)(t - h2[0]) % 2000); printf("\n");
  assert(!k2.empty() && (k2[0] - h2[0]) % 2000 == 1165);  // landed on step 10, swung
  tap(BTN_STOP); run(50);
  // --- queue a pattern switch while playing: P3 -> P1 happens at P3's loop end
  uint32_t t3 = g_millis; tap(BTN_PLAY); run(500);
  press(BTN_PATTERN, true); run(3); hit(0); press(BTN_PATTERN, false); run(3);
  run(4000);
  auto h3 = ons(t3, g_millis, 42), k3 = ons(t3, g_millis, 36);
  dump("after queueing P1: hats", h3, t3); dump("kicks", k3, t3);
  assert(h3.back() < t3 + 2000);           // no hats after P3's first loop
  assert(k3[0] - t3 == 1166);  // P3's own recorded kick (step 10) in its last loop
  assert(k3.size() >= 3 && k3[1] - t3 == 2001 && k3[2] - k3[1] == 2000);  // then P1: step 1 at the loop point, step 17
  tap(BTN_STOP); run(50);
  // --- double: P1 32 -> 64 steps, kicks at 1, 17, 33, 49
  press(BTN_PATTERN, true); run(3); tap(BTN_DUPLICATE); press(BTN_PATTERN, false); run(3);
  uint32_t t4 = g_millis; tap(BTN_PLAY); run(8000 - 10);
  auto k4 = ons(t4, g_millis, 36); dump("P1 doubled to 64", k4, k4[0]); assert(k4.size() == 4 && k4[3] - k4[0] == 6000);
  tap(BTN_STOP);
  // --- copy P1 to P5 with Shift + Pattern + pad 4
  press(BTN_PATTERN, true); press(BTN_SHIFT, true); run(3); hit(4); press(BTN_SHIFT, false); press(BTN_PATTERN, false); run(3);
  // --- saving: wait for autosave, check files
  run(5000);
  printf("pattern files: %zu, writes %d\n", g_files.size(), g_file_writes);
  assert(g_files.count(0) && g_files.count(2) && g_files.count(4));
  assert(g_files[0][2] == 64 && g_files[4][2] == 64 && g_files[2][2] == 16);  // lengths
  int on = 0, off = 0; for (auto &e : L) { if ((e.st & 0xF0) == 0x90) on++; if ((e.st & 0xF0) == 0x80) off++; }
  printf("note ons %d offs %d\n", on, off); assert(on == off);
  printf("ALL PATTERN CHECKS PASSED\n");
}
