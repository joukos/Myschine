// Star help: tap opens it until Star again or another button (which still works);
// holding shows it while held; Star + button / pad / strip explains that control
// without doing anything; the encoder scrolls; each mode has its own list; Star
// sends no CC; every line fits the Mikro's 21-character screen.
#include <stdio.h>
#include <assert.h>
#include <string.h>
#include <string>
#include <map>
#include <vector>
#include <deque>
#include "EEPROM.h"
#include "../../app.h"
#include "../../link.h"
#include "../../mikro_hw.h"
#include "../../help.h"
extern uint32_t g_millis; extern bool connected;
extern std::vector<std::vector<uint8_t>> midi_out;
extern std::deque<std::vector<uint8_t>> in_reports;
extern UiModel g_last_model;
static uint8_t btns[6]; static uint8_t enc = 5, strip = 0;
void send_buttons() { std::vector<uint8_t> r(16, 0); r[0] = RID_BUTTONS; memcpy(&r[1], btns, 6); r[7] = enc; r[10] = strip; in_reports.push_back(r); }
void press(int b, bool d) { if (d) btns[b / 8] |= 1 << (b % 8); else btns[b / 8] &= ~(1 << (b % 8)); send_buttons(); }
void pad(int idx, int evt, int val) { std::vector<uint8_t> r(64, 0); r[0] = RID_PADS; r[1] = idx; r[2] = evt | (val >> 8); r[3] = val & 0xff; in_reports.push_back(r); }
void run(int ms) { for (int i = 0; i < ms; i++) { g_millis++; app_poll(); } }
void tap(int b) { press(b, true); run(5); press(b, false); run(50); }
void shift_tap(int b) { press(BTN_SHIFT, true); run(5); tap(b); press(BTN_SHIFT, false); run(50); }
void turn(int d) { for (int i = 0; i < (d > 0 ? d : -d); i++) { enc = (uint8_t)((enc + (d > 0 ? 1 : 15)) % 16); send_buttons(); run(3); } run(50); }
const UiModel &M() { return g_last_model; }
bool has_line(const char *t) { for (auto &l : M().help_lines) if (!strcmp(l, t)) return true; return false; }
std::string hdr() { return M().header; }
int notes_on() { int n = 0; for (auto &m : midi_out) if ((m[0] & 0xF0) == 0x90 && m[2]) n++; return n; }

int main() {
  setvbuf(stdout, NULL, _IONBF, 0);

  // --- the table: every line fits, every mode has lines
  for (const HelpItem &h : HELP) {
    if (strlen(h.text) > 21) { printf("too long for the Mikro: \"%s\"\n", h.text); assert(0); }
  }
  for (uint8_t c : {HC_PLAY, HC_DRUM, HC_CUSTOM, HC_LEARN, HC_STEP, HC_MENU}) {
    int n = 0;
    for (const HelpItem &h : HELP) n += (h.ctx & c) != 0;
    printf("mode %2d: %d lines\n", c, n);
    assert(n >= 3);
  }

  app_init(); connected = true; run(10); send_buttons(); run(50);
  midi_out.clear();

  // --- tap: open, stays open; no CC from Star
  tap(BTN_STAR);
  assert(M().help && hdr().find("HELP   Play") == 0);
  assert(!strcmp(M().help_lines[0], "Star: help (tap/hold)"));
  run(1000);
  assert(M().help);
  assert(midi_out.empty());
  printf("tap Star: help open (%s), no MIDI\n", M().header);

  // --- the encoder scrolls, and doesn't change the program
  std::string first = M().help_lines[0];
  turn(2);
  assert(M().help && first != M().help_lines[0]);
  tap(BTN_STAR);
  assert(!M().help);
  assert(midi_out.empty());
  printf("turn scrolls (now from \"%s\"), tap Star closes\n", first.c_str());

  // --- another button closes it and still works: Keyboard -> Major
  tap(BTN_STAR); assert(M().help);
  tap(BTN_KEYBOARD);
  assert(!M().help && hdr().find("Major") != std::string::npos);
  tap(BTN_KEYBOARD); tap(BTN_KEYBOARD);  // back to Chromatic
  assert(hdr().find("Chromatic") != std::string::npos);
  printf("Keyboard with help open: help closes, layout changes\n");

  // --- a pad with help open plays as usual and keeps help open
  tap(BTN_STAR);
  pad(12, PAD_NOTE_ON, 3000); run(5); pad(12, PAD_NOTE_OFF, 0); run(50);
  assert(notes_on() == 1 && M().help);
  tap(BTN_STAR); assert(!M().help);
  midi_out.clear();
  printf("pads play with help open\n");

  // --- hold Star + Rec: explains, doesn't record; release Rec after Star
  press(BTN_STAR, true); run(5);
  press(BTN_REC, true); run(50);
  assert(M().help && hdr().find("HELP   Rec") == 0 && has_line("Rec: record") && has_line("Sh+Rec: quantize"));
  press(BTN_STAR, false); run(50);
  assert(!M().help);
  press(BTN_REC, false); run(50);
  assert(strstr(M().footer, "REC") == nullptr && strstr(M().footer, "playing") == nullptr);
  printf("Star + Rec: explained, not recording (%s)\n", M().footer);

  // --- Star + Chords, Chords let go last: chords stay off (a pad plays one note)
  press(BTN_STAR, true); run(5); press(BTN_CHORDS, true); run(50);
  assert(has_line("Chords: on/off"));
  press(BTN_STAR, false); run(50); press(BTN_CHORDS, false); run(50);
  pad(12, PAD_NOTE_ON, 3000); run(5); pad(12, PAD_NOTE_OFF, 0); run(50);
  assert(notes_on() == 1);
  midi_out.clear();
  printf("Star + Chords: chords not toggled\n");

  // --- Star + Right shares Left's lines; Star + Browse says its CC and sends nothing
  press(BTN_STAR, true); run(5);
  press(BTN_RIGHT, true); run(50);
  assert(hdr().find("HELP   Right") == 0 && has_line("L/R: octave"));
  press(BTN_RIGHT, false); run(50);
  press(BTN_BROWSE, true); run(50);
  assert(hdr().find("HELP   Browse") == 0 && !strcmp(M().help_lines[0], "Sends CC 21"));
  press(BTN_BROWSE, false); run(50);
  // Star + pad: the pad's lines, no note
  pad(5, PAD_NOTE_ON, 3000); run(50);
  assert(hdr().find("HELP   Pads") == 0 && has_line("Pads: play notes") && has_line("Lock+pad: hold note"));
  pad(5, PAD_NOTE_OFF, 0); run(50);
  // Star + touch strip
  strip = 100; send_buttons(); run(50);
  assert(hdr().find("HELP   Touch strip") == 0);
  strip = 0; send_buttons(); run(50);
  press(BTN_STAR, false); run(50);
  assert(!M().help && midi_out.empty());
  printf("Star + Right / Browse / pad / strip: explained, no MIDI at all\n");

  // --- holding Star longer and letting go closes it
  press(BTN_STAR, true); run(600); assert(M().help);
  press(BTN_STAR, false); run(50); assert(!M().help);
  printf("hold Star: help while held\n");

  // --- each mode its own list
  tap(BTN_STEP);
  tap(BTN_STAR);
  assert(hdr().find("HELP   Step") == 0);
  { // the step lines come first, after Star's own two
    assert(!strcmp(M().help_lines[2], "Pad: set/clear step"));
  }
  tap(BTN_STAR); tap(BTN_STEP);
  tap(BTN_PAD_MODE); tap(BTN_PAD_MODE); tap(BTN_PAD_MODE);  // Drums, HPD-15, Custom
  press(BTN_STAR, true); run(5); press(BTN_LEFT, true); run(50);
  assert(hdr().find("HELP   Left") == 0 && has_line("L/R: pads octave"));
  press(BTN_LEFT, false); run(5); press(BTN_STAR, false); run(50);
  shift_tap(BTN_PAD_MODE);  // learn
  tap(BTN_STAR);
  assert(hdr().find("HELP   Learn") == 0 && has_line("Pad: choose a pad"));
  tap(BTN_STAR); shift_tap(BTN_PAD_MODE);
  tap(BTN_PAD_MODE);  // Drums
  press(BTN_STAR, true); run(5); press(BTN_LEFT, true); run(50);
  assert(!strcmp(M().help_lines[0], "Nothing in this mode"));
  press(BTN_LEFT, false); run(5); press(BTN_STAR, false); run(50);
  tap(BTN_MASCHINE);  // settings
  tap(BTN_STAR);
  assert(hdr().find("HELP   Settings") == 0 && has_line("L/R: change value"));
  tap(BTN_STAR);
  assert(M().menu);
  tap(BTN_MASCHINE);
  printf("Step, Custom, Learn, Drums and Settings have their own lines\n");

  // --- unplugging closes it
  tap(BTN_STAR); assert(M().help);
  connected = false; run(50); connected = true; run(50); send_buttons(); run(50);
  assert(!M().help);
  printf("ALL HELP CHECKS PASSED\n");
}
