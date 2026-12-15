// Custom layout, Left / Right: held pads (or all) move an octave / semitone without
// retriggering; learn mode doesn't audition a pad you're playing.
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
  app_init(); connected = true; run(10); send_buttons(); run(10);
  auto last_on = [](size_t from) { int n = -1; for (size_t i = from; i < L.size(); i++) if (is_on(L[i])) n = L[i].n; return n; };
  auto ons_since = [](size_t from) { int c = 0; for (size_t i = from; i < L.size(); i++) if (is_on(L[i])) c++; return c; };
  auto hit = [&](int idx) { size_t m = L.size(); pad(idx, PAD_NOTE_ON, 3000); run(20); pad(idx, PAD_NOTE_OFF, 0); run(20); return last_on(m); };
  tap(BTN_PAD_MODE); tap(BTN_PAD_MODE); tap(BTN_PAD_MODE); run(10);  // Drums -> HPD-15 -> Custom
  int a0 = hit(12), b0 = hit(13);
  printf("Custom: pad 1 = %d, pad 2 = %d\n", a0, b0);
  assert(a0 >= 0 && b0 >= 0);

  // hold pad 1 + Right: no retrigger, the playing note ends as itself
  size_t m = L.size();
  pad(12, PAD_NOTE_ON, 3000); run(20);
  tap(BTN_RIGHT); run(20);
  assert(ons_since(m) == 1);
  pad(12, PAD_NOTE_OFF, 0); run(20);
  bool ended = false; for (size_t i = m; i < L.size(); i++) if (is_off(L[i]) && L[i].n == a0) ended = true;
  assert(ended);
  int a1 = hit(12), b1 = hit(13);
  printf("held pad 1 + Right: pad 1 = %d (no retrigger), pad 2 = %d\n", a1, b1);
  assert(a1 == a0 + 12 && b1 == b0);

  // two held + Shift + Left: both down a semitone
  pad(12, PAD_NOTE_ON, 3000); pad(13, PAD_NOTE_ON, 3000); run(20);
  press(BTN_SHIFT, true); run(5); tap(BTN_LEFT); press(BTN_SHIFT, false); run(5);
  pad(12, PAD_NOTE_OFF, 0); pad(13, PAD_NOTE_OFF, 0); run(20);
  int a2 = hit(12), b2 = hit(13), c2 = hit(14);
  // nothing held + Left: every pad an octave down
  tap(BTN_LEFT); run(20);
  int a3 = hit(12), b3 = hit(13), c3 = hit(14);
  printf("both held + Shift+Left: %d %d; then all + Left: %d %d %d (pad 3 %d -> %d)\n", a2, b2, a3, b3, c3, c2, c3);
  assert(a2 == a1 - 1 && b2 == b1 - 1);
  assert(a3 == a2 - 12 && b3 == b2 - 12 && c3 == c2 - 12);

  // learn mode: Right while playing the picked pad doesn't audition; when not, it does
  press(BTN_SHIFT, true); run(5); tap(BTN_PAD_MODE); press(BTN_SHIFT, false); run(20);
  pad(12, PAD_NOTE_ON, 3000); run(20);  // picks pad 1 and plays it
  m = L.size();
  tap(BTN_RIGHT); run(20);
  int held_aud = ons_since(m);
  pad(12, PAD_NOTE_OFF, 0); run(20);
  m = L.size();
  tap(BTN_RIGHT); run(20);
  int free_aud = ons_since(m);
  printf("learn: Right while playing the pad: %d note-ons; not playing: %d\n", held_aud, free_aud);
  assert(held_aud == 0 && free_aud == 1);
  press(BTN_SHIFT, true); run(5); tap(BTN_PAD_MODE); press(BTN_SHIFT, false); run(300);

  int on = 0, off = 0;
  for (auto &e : L) { if (is_on(e)) on++; if (is_off(e)) off++; }
  printf("note ons %d offs %d\n", on, off);
  assert(on == off);
  printf("ALL CUSTOM SHIFT CHECKS PASSED\n");
  return 0;
}
