// Lock + pad holds a note until Lock + pad again; Shift + Lock releases all; chords
// and per-pad channels; layout changes keep held notes; the Lock button sends no CC;
// recording takes a held note's whole length; unplugging the Mikro ends them.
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
  // Chromatic from C3 (48): bottom-left pad idx 12 = 48, idx 13 = 49
  auto count = [](int note, bool on) { int n = 0; for (auto &e : L) if (e.n == note && (on ? is_on(e) : is_off(e))) n++; return n; };

  // --- Lock + pad: on, and the finger's release doesn't end it
  press(BTN_LOCK, true); run(5);
  pad(12, PAD_NOTE_ON, 3000); run(5); pad(12, PAD_NOTE_OFF, 0); run(5);
  press(BTN_LOCK, false); run(500);
  assert(count(48, true) == 1 && count(48, false) == 0);
  // no CC for the Lock button
  for (auto &e : L) assert(!((e.st & 0xF0) == 0xB0 && e.n == 31));
  printf("Lock + pad: note 48 held after release, no CC 31\n");

  // --- a second one, then Lock + the first again: only the first ends
  press(BTN_LOCK, true); run(5);
  pad(13, PAD_NOTE_ON, 3000); run(5); pad(13, PAD_NOTE_OFF, 0); run(5);
  pad(12, PAD_NOTE_ON, 3000); run(5); pad(12, PAD_NOTE_OFF, 0); run(5);
  press(BTN_LOCK, false); run(50);
  assert(count(48, false) == 1 && count(49, true) == 1 && count(49, false) == 0);
  printf("Lock + pad again ends it; the other keeps going\n");

  // --- changing octave keeps the held note, and its note-off is still 49
  tap(BTN_RIGHT); run(50);
  assert(count(49, false) == 0);
  // --- Shift + Lock: release all
  press(BTN_SHIFT, true); run(5); tap(BTN_LOCK); press(BTN_SHIFT, false); run(50);
  assert(count(49, false) == 1);
  tap(BTN_LEFT);
  printf("octave change keeps it; Shift + Lock releases it\n");

  // --- a normal tap on a held pad turns it into an ordinary note (ends on release)
  press(BTN_LOCK, true); run(5);
  pad(12, PAD_NOTE_ON, 3000); run(5); pad(12, PAD_NOTE_OFF, 0); run(5);
  press(BTN_LOCK, false); run(20);
  int on48 = count(48, true), off48 = count(48, false);
  pad(12, PAD_NOTE_ON, 3000); run(100); pad(12, PAD_NOTE_OFF, 0); run(20);
  assert(count(48, true) == on48 + 1 && count(48, false) == off48 + 2);  // held one ends, new one ends
  printf("plain tap on a held pad: retriggers and ends on release\n");

  // --- chords: Lock + pad holds the whole chord, Lock + pad ends all of it
  tap(BTN_CHORDS); run(20);
  size_t mark = L.size();
  press(BTN_LOCK, true); run(5);
  pad(12, PAD_NOTE_ON, 3000); run(5); pad(12, PAD_NOTE_OFF, 0); run(300);
  int ons_c = 0; for (size_t i = mark; i < L.size(); i++) if (is_on(L[i])) ons_c++;
  pad(12, PAD_NOTE_ON, 3000); run(5); pad(12, PAD_NOTE_OFF, 0); run(5);
  press(BTN_LOCK, false); run(20);
  int offs_c = 0; for (size_t i = mark; i < L.size(); i++) if (is_off(L[i])) offs_c++;
  printf("chord held: %d notes on, %d off after Lock + pad again\n", ons_c, offs_c);
  assert(ons_c >= 3 && offs_c == ons_c);
  tap(BTN_CHORDS); run(20);

  // --- recording: a held note records its whole length (Lock + pad to Lock + pad)
  tap(BTN_REC); run(10);  // starts playback at 120 BPM
  uint32_t r0 = g_millis;
  press(BTN_LOCK, true); run(5);
  pad(13, PAD_NOTE_ON, 3000); run(5); pad(13, PAD_NOTE_OFF, 0); run(5);
  press(BTN_LOCK, false);
  run_to(r0 + 600);
  press(BTN_LOCK, true); run(5);
  pad(13, PAD_NOTE_ON, 3000); run(5); pad(13, PAD_NOTE_OFF, 0); run(5);
  press(BTN_LOCK, false); run(5);
  tap(BTN_REC);
  run_to(r0 + 2000 + 1500);
  // the next loop's 49: as long as it was held
  uint32_t t49 = 0, o49 = 0;
  for (auto &e : L) if (e.t >= r0 + 1900 && e.n == 49 && is_on(e) && !t49) t49 = e.t;
  for (auto &e : L) if (e.t > t49 && e.n == 49 && is_off(e) && !o49) o49 = e.t;
  printf("recorded held note: %d ms long (held ~600)\n", (int)(o49 - t49));
  assert(t49 && near((int)(o49 - t49), 600, 5));
  tap(BTN_STOP); run(100);

  // --- unplugging the Mikro ends held notes
  press(BTN_LOCK, true); run(5);
  pad(15, PAD_NOTE_ON, 3000); run(5); pad(15, PAD_NOTE_OFF, 0); run(5);
  press(BTN_LOCK, false); run(20);
  connected = false; run(50);
  int on = 0, off = 0;
  for (auto &e : L) { if (is_on(e)) on++; if (is_off(e)) off++; }
  printf("after unplugging: note ons %d offs %d\n", on, off);
  assert(on == off);
  printf("ALL LOCK CHECKS PASSED\n");
  return 0;
}
