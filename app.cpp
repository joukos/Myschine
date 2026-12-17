#include <Arduino.h>
#include <EEPROM.h>
#include <math.h>
#include <stdio.h>

#include "app.h"
#include "cc_names.h"
#include "help.h"
#include "config.h"
#include "link.h"
#include "mikro_driver.h"
#include "mikro_hw.h"
#include "mikro_screen.h"
#include "storage.h"

namespace {

// =============================================================================
// Settings
// =============================================================================

enum Layout : uint8_t { LAY_CHROM, LAY_MAJOR, LAY_MINOR, LAY_DRUMS, LAY_HPD, LAY_CUSTOM, LAY_COUNT };
bool is_drum_layout(uint8_t l) { return l >= LAY_DRUMS; }
const char *layout_name();  // "Custom 3" for the Custom layouts
enum VelCurve : uint8_t { VC_LINEAR, VC_SOFT, VC_HARD, VC_COUNT };
enum AtMode : uint8_t { AT_OFF, AT_POLY, AT_CHANNEL, AT_COUNT };
enum StripMode : uint8_t { STRIP_CC, STRIP_BEND, STRIP_COUNT };
enum RepVel : uint8_t { RV_PRESSURE, RV_FIRST, RV_COUNT };
enum ClockSrc : uint8_t { CLK_AUTO, CLK_INTERNAL, CLK_COUNT };

constexpr uint8_t SETTINGS_MAGIC = 0x4d;
constexpr uint8_t LED_LEVELS = 8;  // note LED brightness: off + 7 levels
constexpr uint8_t SETTINGS_VERSION = 12;  // 2: note repeat, 3: clock, 4: patterns + swing, 5: custom map,
                                         // 6: note LED brightness, 7: custom channel per pad,
                                         // 8: 16 Custom layouts (current slot), 9: clock out,
                                         // 10: pad input, 11: chords,
                                         // 12: record quantize

struct Settings {
  uint8_t magic, version;
  uint8_t channel;       // 0..15 (shown as 1..16)
  uint8_t layout;        // Layout
  uint8_t root;          // note of the bottom-left pad in melodic layouts
  uint8_t vel_curve;     // VelCurve
  uint8_t fixed_vel_on;  // 0/1
  uint8_t fixed_vel;     // 1..127
  uint8_t aftertouch;    // AtMode
  uint8_t strip_mode;    // StripMode
  uint8_t strip_cc;      // 0..127
  uint8_t button_ccs;    // 0/1
  uint8_t outputs;       // Outputs (link.h)
  uint8_t pad_color;     // PadColor 1..17
  uint8_t usb_thru;      // 0/1
  // version 2
  uint8_t rep_rate;      // index into REPEAT_RATES
  uint8_t bpm;           // 40..240
  uint8_t rep_gate;      // index into GATE_PCT
  uint8_t rep_vel;       // RepVel
  // version 3
  uint8_t clock_src;     // ClockSrc
  // version 4
  uint8_t swing;         // 50 (straight) .. 75
  uint8_t cur_pattern;   // 0..15
  uint8_t sel_track;     // sound that step mode edits (pad position 0..15)
  // version 5
  uint8_t custom[16];    // Custom layout: note of each pad position (bottom-left first)
  // version 6
  uint8_t led_level;     // Display Pack note LED: 0 = off, 1..LED_LEVELS-1
  // version 7
  uint8_t custom_ch[16]; // Custom layout: MIDI channel of each pad position, 1..16; 0 = the MIDI channel setting
  // version 8
  uint8_t custom_slot;   // which of the 16 Custom layouts custom / custom_ch hold (0..15)
  // version 9
  uint8_t clock_out;     // send MIDI clock + Start/Stop when Myschine is the master
  // version 10
  uint8_t pad_in;        // notes PAD_INPUT_BASE..+15 from USB play pads 1..16
  uint8_t pad_in_lo, pad_in_hi;  // on MIDI channels lo..hi (0..15)
  // version 11
  uint8_t chords;        // Chords mode: pads play chords (melodic and Custom layouts)
  uint8_t chord_q;       // chord shape in Chromatic / Custom (ChordShape)
  uint8_t chord_s;       // chord kind in Major / Minor: triads, sevenths, power (ChordKind)
  uint8_t chord_inv;     // inversion: 0 = root position, 1..3
  // version 12
  uint8_t rec_quant;     // live recording: 1 = hits snap to the nearest step, 0 = exact timing
};

const Settings DEFAULTS = {
  SETTINGS_MAGIC, SETTINGS_VERSION,
  /*channel*/ 0, /*layout*/ LAY_CHROM, /*root*/ 48, /*vel_curve*/ VC_LINEAR,
  /*fixed_vel_on*/ 0, /*fixed_vel*/ 100, /*aftertouch*/ AT_OFF,
  /*strip_mode*/ STRIP_CC, /*strip_cc*/ 1, /*button_ccs*/ 1,
  /*outputs*/ OUT_BOTH, /*pad_color*/ C_BLUE, /*usb_thru*/ 1,
  /*rep_rate*/ 4 /* 1/16 */, /*bpm*/ 120, /*rep_gate*/ 1, /*rep_vel*/ 0,
  /*clock_src*/ CLK_AUTO,
  /*swing*/ 50, /*cur_pattern*/ 0, /*sel_track*/ 0,
  /*custom*/ {60, 67, 77, 74, 61, 64, 71, 73, 62, 63, 70, 72, 65, 66, 68, 69},
  /*led_level*/ LED_LEVELS - 1,
  /*custom_ch*/ {0},
  /*custom_slot*/ 0,
  /*clock_out*/ 0,
  /*pad_in*/ 0, /*pad_in_lo*/ 0, /*pad_in_hi*/ 15,
  /*chords*/ 0, /*chord_q*/ 0, /*chord_s*/ 0, /*chord_inv*/ 0,
  /*rec_quant*/ 1,
};

Settings S;
bool settings_dirty = false;
uint32_t settings_changed_at = 0;

// =============================================================================
// Static tables
// =============================================================================

// ---- Chords ----
// Chromatic / Custom: every pad plays the same shape on its note.
enum ChordShape { CQ_MAJ, CQ_MIN, CQ_7, CQ_MAJ7, CQ_MIN7, CQ_SUS2, CQ_SUS4, CQ_DIM, CQ_POWER, CQ_COUNT };
const char *const CQ_NAMES[CQ_COUNT] = {"Major", "Minor", "7", "Maj 7", "Min 7", "Sus 2", "Sus 4", "Dim", "Power"};
const int8_t CQ_IV[CQ_COUNT][4] = {{0, 4, 7, -1}, {0, 3, 7, -1}, {0, 4, 7, 10}, {0, 4, 7, 11}, {0, 3, 7, 10},
                                   {0, 2, 7, -1}, {0, 5, 7, -1}, {0, 3, 6, -1}, {0, 7, 12, -1}};
// Major / Minor: each pad plays the chord in the key on its scale note.
enum ChordKind { CK_TRIAD, CK_SEVENTH, CK_POWER, CK_COUNT };
const char *const CK_NAMES[CK_COUNT] = {"Triads", "Sevenths", "Power"};
const char *const INV_NAMES[4] = {"Root", "1st inv", "2nd inv", "3rd inv"};

const uint8_t SCALE_MAJOR[7] = {0, 2, 4, 5, 7, 9, 11};
const uint8_t SCALE_MINOR[7] = {0, 2, 3, 5, 7, 8, 10};
const uint8_t DRUMS[16] = DRUM_MAP;

const char *const LAYOUT_NAMES[LAY_COUNT] = {"Chromatic", "Major", "Minor", "Drums", "HPD-15", "Custom"};

const char *layout_name() {
  static char buf[16];
  if (S.layout != LAY_CUSTOM) return LAYOUT_NAMES[S.layout];
  snprintf(buf, sizeof buf, "Custom %d", S.custom_slot + 1);
  return buf;
}

// Roland HandSonic HPD-15, factory note numbers (manual p. 76), laid out like
// the instrument. Mikro rows, top to bottom:
//   outer arc  B4 B5 C1 C2      65 66 68 69
//   outer arc  B2 B3 C3 C4      62 63 70 72
//   ends/inner B1 A2 A4 C5      61 64 71 73
//   bottom     A1 A3 Kick A5    60 67 77 74   (Kick = Trigger 1)
// Listed by pad position, bottom-left first, like DRUMS.
const uint8_t HPD15[16] = {60, 67, 77, 74,  61, 64, 71, 73,  62, 63, 70, 72,  65, 66, 68, 69};
// HPD pad set of each position (0 = A, inner; 1 = B; 2 = C; 3 = kick), for colours
const uint8_t HPD15_SET[16] = {0, 0, 3, 0,  1, 0, 0, 2,  1, 1, 2, 2,  1, 1, 2, 2};
const char *const HPD15_NAMES[16] = {"A1", "A3", "Kick (Trig 1)", "A5",  "B1", "A2", "A4", "C5",
                                     "B2", "B3", "C3", "C4",  "B4", "B5", "C1", "C2"};
const char *const VEL_NAMES[VC_COUNT] = {"Linear", "Soft", "Hard"};
const char *const AT_NAMES[AT_COUNT] = {"Off", "Poly", "Channel"};
const char *const STRIP_NAMES[STRIP_COUNT] = {"Mod (CC)", "Pitch bend"};
const char *const OUT_NAMES[OUT_COUNT] = {"DIN + USB", "DIN only", "USB only"};
const char *const COLOR_NAMES[C_COUNT] = {
  "Off", "Red", "Orange", "Light orange", "Warm yellow", "Yellow", "Lime", "Green",
  "Mint", "Cyan", "Turquoise", "Blue", "Plum", "Violet", "Purple", "Magenta",
  "Fuchsia", "White"};
// Note repeat rates, in the same order as Maschine. Step length = beats * num / den.
struct Rate { const char *name; uint8_t num, den; };
constexpr int NUM_RATES = 8;
const Rate REPEAT_RATES[NUM_RATES] = {
  {"1/4", 1, 1}, {"1/4T", 2, 3}, {"1/8", 1, 2}, {"1/8T", 1, 3},
  {"1/16", 1, 4}, {"1/16T", 1, 6}, {"1/32", 1, 8}, {"1/32T", 1, 12},
};
constexpr int NUM_GATES = 4;
const uint8_t GATE_PCT[NUM_GATES] = {25, 50, 75, 95};
const char *const GATE_NAMES[NUM_GATES] = {"Short (25%)", "Half (50%)", "Long (75%)", "Legato"};
const char *const REPVEL_NAMES[RV_COUNT] = {"Pressure", "First hit"};
const char *const CLOCK_NAMES[CLK_COUNT] = {"Auto (USB)", "Internal"};
constexpr uint8_t BPM_MIN = 40, BPM_MAX = 240;

const char *const NOTE_NAMES[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

// CC numbers for buttons without a built-in job. Drawn from the CCs the MIDI
// spec leaves undefined (20-31, 85-90, 102-119) so they won't clash with
// synth parameters. -1 = button has a built-in function (see on_button).
const int8_t BUTTON_CC[NUM_LIT_BUTTONS] = {
  /*Maschine*/ -1, /*Star*/ -1, /*Browse*/ 21, /*Volume*/ 22,
  /*Swing*/ -1, /*Tempo*/ -1, /*Plugin*/ 25, /*Sampling*/ 26,
  /*Left*/ -1, /*Right*/ -1, /*Pitch*/ -1, /*Mod*/ -1,
  /*Perform*/ 27, /*Notes*/ 28, /*Group*/ 29, /*Auto*/ 30,
  /*Lock*/ -1, /*NoteRepeat*/ -1, /*Restart*/ -1, /*Erase*/ -1,
  /*Tap*/ -1, /*Follow*/ -1, /*Play*/ -1, /*Rec*/ -1,
  /*Stop*/ -1, /*Shift*/ -1, /*FixedVel*/ -1, /*PadMode*/ -1,
  /*Keyboard*/ -1, /*Chords*/ -1, /*Step*/ -1, /*Scene*/ 106,
  /*Pattern*/ -1, /*Events*/ 108, /*Variation*/ 109, /*Duplicate*/ -1,
  /*Select*/ -1, /*Solo*/ -1, /*Mute*/ -1,  // Solo / Mute: sequencer mute and solo; Lock: hold notes; Star: help
};

const char *const BUTTON_NAMES[NUM_LIT_BUTTONS] = {
  "Maschine", "Star", "Browse", "Volume", "Swing", "Tempo", "Plugin", "Sampling",
  "Left", "Right", "Pitch", "Mod", "Perform", "Notes", "Group", "Auto",
  "Lock", "Note Repeat", "Restart", "Erase", "Tap", "Follow", "Play", "Rec",
  "Stop", "Shift", "Fixed Vel", "Pad Mode", "Keyboard", "Chords", "Step", "Scene",
  "Pattern", "Events", "Variation", "Duplicate", "Select", "Solo", "Mute",
};

// =============================================================================
// Runtime state
// =============================================================================

struct Pad {
  bool on;              // finger on the pad
  bool sounding;        // note-ons are out for chord[0..nchord-1]
  uint8_t note;         // the pad's own note (the chord's root)
  uint8_t chord[4];     // notes sounding for this pad: one, or a chord in Chords mode
  uint8_t nchord;
  uint8_t at;           // last aftertouch value sent
  uint32_t at_ms;
  int16_t at_pending;
  uint16_t pressure;    // latest raw pressure (12 bit), drives note repeat velocity
  uint8_t first_vel;    // velocity of the initial hit
  uint32_t off_due_us;  // note repeat: when this note's gate ends (0 = held note, no auto off)
  uint32_t hold_us;     // note repeat: don't retrigger before this time
  bool consumed;        // press was used by step mode / Select / Erase: no note
  uint8_t chan;         // MIDI channel the note went out on (0..15)
  bool midi;            // played by a note from USB (Pad input), not a finger
  bool latched;         // Lock + pad: keeps sounding until Lock + pad again
};
Pad pads[16];

// ---- Note repeat ----
bool nr_held = false;      // Note Repeat button is down (momentary repeat)
bool nr_latched = false;   // switched on with a short press
bool nr_used = false;      // something was played/changed while it was held
uint32_t nr_down_ms = 0;
bool rep_running = false;  // grid is running (repeat on and at least one pad held)
uint32_t next_tick_us = 0;
uint32_t beat_origin_us = 0;
bool beat_led = false;
uint32_t taps[4];
int tap_count = 0;

// ---- MIDI clock from the computer (USB) ----
int32_t clock_tick = -1;        // 24 per beat, 0 = the first tick after Start
uint32_t tick_ts[25];           // timestamps of the last ticks, for the tempo
int tick_n = 0, tick_head = 0;
uint32_t ext_tick_us = 20833;   // measured time per tick (120 BPM until measured)
uint32_t last_clock_ms = 0;
bool was_ext = false;
float shown_bpm = 0;

// ---- Learn mode (Custom layout) ----
bool learn_mode = false;
int learn_pos = 0;  // pad position being set (0 = bottom-left)

// ---- Step sequencer ----
// 16 patterns of 1..64 sixteenth-note steps. A "track" is a pad position (0 =
// bottom-left pad, like the note layout), so each track plays whatever note
// that pad plays in the current layout. vel[track][step] = velocity, 0 = empty.
// Timing within a step is in 1/96ths of a step (STEP_RES): off = how long after the
// step the note starts (recorded without quantize), len = how long it lasts
// (0 = the Note gate setting).
constexpr int MAX_STEPS = 64;
constexpr int NUM_PATTERNS = 16;
constexpr uint8_t PATTERN_MAGIC = 0x50;
constexpr int STEP_RES = 96;
constexpr int MAX_NOTE_LEN = MAX_STEPS * STEP_RES;  // four bars
struct Pattern {
  uint8_t magic, version, length, reserved;
  uint8_t vel[16][MAX_STEPS];
  uint8_t off[16][MAX_STEPS];
  uint16_t len[16][MAX_STEPS];
};
struct PatternV1 {  // before note lengths: loaded and converted
  uint8_t magic, version, length, reserved;
  uint8_t vel[16][MAX_STEPS];
};
Pattern pats[NUM_PATTERNS];
uint16_t pat_dirty = 0;        // patterns to write to flash
bool pattern_dirty = false;
bool storage_ok = false;

// 16 Custom layouts, kept in /layouts.bin. S.custom / S.custom_ch are the working
// copy of the current one (S.custom_slot); sync_layout() writes it back here.
constexpr int NUM_LAYOUTS = 16;
constexpr uint8_t LAYOUTS_MAGIC = 0x4c;
struct LayoutsFile {
  uint8_t magic, version;
  uint16_t used;        // bit per slot: has a layout (empty slots start as a copy when picked)
  uint8_t notes[NUM_LAYOUTS][16];
  uint8_t chans[NUM_LAYOUTS][16];
};
LayoutsFile LF;
bool layouts_dirty = false;
bool padmode_used = false;     // Pad Mode held: a pad was hit, so don't cycle on release
bool padmode_learn = false;    // Pad Mode went down with Shift (learn), not to pick a layout
bool chords_used = false;      // Chords held: the encoder was turned, so don't toggle on release
uint32_t chords_down_ms = 0;
uint32_t padmode_down_ms = 0;

// Version 3 kept one 16-step pattern in the emulated EEPROM; imported once.
constexpr int OLD_PATTERN_ADDR = 64;
struct OldPattern { uint8_t magic, version, track; uint8_t vel[16][16]; };

bool step_mode = false;
bool seq_running = false;
bool seq_rec = false;
bool seq_follow = true;        // step mode page follows the playhead
int step_page = 0;             // page (16 steps) shown in step mode
int queued_pattern = -1;       // switch to this one at the end of the current pattern
int seq_step = 0;              // step being played
int seq_next = 0;              // step to play next
uint32_t seq_step_us = 0;      // when the current step actually played
uint32_t seq_nominal_us = 0;   // when it was due before swing
int pending_step = -1;         // swung step waiting to play
uint32_t pending_at_us = 0;
bool rep_pending = false;      // swung note repeat hit waiting
uint32_t rep_pending_at_us = 0;
uint32_t int_next_tick_us = 0; // internal clock: next tick
bool ext_transport = false;    // started by the USB master's Start / Continue
uint16_t seq_skip = 0;         // tracks to skip once at the next step (just recorded)
// Sequencer mute / solo per sound (track = pad position). Not saved, and the same
// for every pattern: a performance state, like the mute buttons on a drum machine.
uint16_t seq_mute = 0, seq_solo = 0;
bool track_audible(int t) {
  if (seq_mute & (1u << t)) return false;
  return !seq_solo || (seq_solo & (1u << t));
}
bool seq_sounding[16];
uint8_t seq_note[16][4], seq_nnotes[16];  // notes each sequencer track has sounding
uint8_t seq_chan[16];  // channel each sequencer note went out on
uint32_t seq_off_us[16];
// Steps recorded without quantize start a little after their step: waiting here
uint16_t seq_pend = 0;          // tracks with a note waiting
uint32_t seq_pend_at[16];
uint8_t seq_pend_vel[16];
uint16_t seq_pend_len[16];
// Live recording: where each held pad's note went, so releasing it sets the length
int8_t rec_step[16];            // step, or -1
uint8_t rec_pat[16];
uint32_t rec_start_us[16];
// Step mode: the step pad being held (hold + turn = note length; release clears a
// step that was already on, unless the length was changed)
int step_hold = -1, step_hold_pad = -1;
bool step_hold_was_on = false, step_hold_turned = false;
uint8_t chan_at[16];  // channel pressure last sent, per MIDI channel
uint32_t channel_at_ms = 0;
bool channel_at_pending = false;

// Pressure can stream fast; send at most one aftertouch message per pad (or for
// channel pressure overall) every this many ms, so DIN MIDI doesn't choke.
constexpr uint32_t AT_INTERVAL_MS = 10;

uint8_t btn_prev[6];
bool btn_down[BTN_COUNT];
bool shift = false;

bool enc_init = false;
uint8_t enc_last = 0;
int enc_mod = 16;  // the encoder reports a 4-bit position; switches to 256 if we see more

bool strip_touched = false;
uint8_t strip_cc_val = 0;
uint16_t bend_val = 8192;

int pending_program = 0;
int sent_program = 0;  // nothing sent yet, but don't nag until the encoder is turned

// The last thing that happened, in two forms: one short line for the Mikro's
// 21-character screen, and a label + big value (+ optional bar) for the Display Pack.
char last_event[24] = "Ready";
char ev_label[48] = "Ready";
char ev_big[24] = "";
int16_t ev_bar = -1;

bool menu_open = false;
int menu_sel = 0;

bool was_connected = false;
bool ui_dirty = true;      // state changed: redraw screens and LEDs
bool lights_dirty = false; // only LEDs changed (repeat flashes, beat blink)

uint8_t lights[1 + LIGHT_BYTES];
uint8_t lights_sent[1 + LIGHT_BYTES];
uint32_t lights_sent_ms = 0;
bool last_out_was_lights = false;

// The Mikro needs a breather between reports: at most ~33 LED updates a second
// (fast note repeat would otherwise send one per note), and a report that
// hasn't gone through in 250 ms is cancelled and everything sent again.
constexpr uint32_t LIGHTS_MIN_INTERVAL_MS = 30;
constexpr uint32_t OUT_TIMEOUT_MS = 1500;
// The Mikro's screen is only sent when its picture changed, at most 20 times a
// second, plus a refresh every 2 s in case a frame got lost.
constexpr uint32_t MIKRO_SCREEN_MIN_MS = 50;
constexpr uint32_t MIKRO_SCREEN_REFRESH_MS = 2000;
uint8_t scr_sent[SCREEN_BYTES];
bool scr_sent_valid = false;
uint32_t scr_sent_ms = 0;

MikroScreen scr;
bool screen_dirty = true;

// Pressure on the screens: display only, read from the pads' aftertouch state once
// per loop; nothing here sends MIDI. The Mikro's meter moves in 8 steps and at most
// every AT_METER_MS, so it adds little to the USB traffic the Mikro's screen gets.
constexpr uint32_t AT_METER_MS = 120;
int16_t shown_at = -1;          // Display Pack: 0..127, -1 = no pad held / aftertouch off
int8_t shown_at_meter = -1;     // Mikro screen: 0..7, -1 = hidden
uint32_t at_meter_ms = 0;
bool mikro_screen_pending = false;  // a newer frame waits for the Mikro's screen
int screen_stage = 0;  // 0 idle, 1 send top half, 2 send bottom half
uint32_t last_draw = 0;
uint8_t out_tmp[MIKRO_OUT_MAX];

// =============================================================================
// Helpers
// =============================================================================

template <typename T> T clampv(T v, T lo, T hi) { return v < lo ? lo : (v > hi ? hi : v); }

void note_name(int n, char *buf, size_t sz) {
  snprintf(buf, sz, "%s%d", NOTE_NAMES[n % 12], n / 12 - 1);  // 60 = C4
}

const char *cc_name(uint8_t cc) {
  for (const auto &n : CC_NAMES) if (n.cc == cc) return n.name;
  return nullptr;
}

void ev(const char *mikro, const char *label, const char *big, int bar) {
  snprintf(last_event, sizeof last_event, "%s", mikro);
  snprintf(ev_label, sizeof ev_label, "%s", label);
  snprintf(ev_big, sizeof ev_big, "%s", big);
  ev_bar = (int16_t)bar;
}

// Event for a CC value, using its name if it has one. `who` says what sent it.
void ev_cc(uint8_t cc, uint8_t val, const char *who) {
  char m[24], l[48], b[8];
  const char *name = cc_name(cc);
  if (name) {
    snprintf(m, sizeof m, "%.16s %d", name, val);
    if (who) snprintf(l, sizeof l, "%s (%s, CC %d)", name, who, cc);
    else snprintf(l, sizeof l, "%s (CC %d)", name, cc);
  } else {
    snprintf(m, sizeof m, "CC%d = %d", cc, val);
    if (who) snprintf(l, sizeof l, "%s: CC %d", who, cc);
    else snprintf(l, sizeof l, "CC %d", cc);
  }
  snprintf(b, sizeof b, "%d", val);
  ev(m, l, b, val);
}

void apply_settings() {
  g_outputs = S.outputs;
  g_usb_thru = S.usb_thru;
  g_led_level = S.led_level;
  // Myschine is the clock master: keep a computer's clock off the DIN thru
  g_thru_no_clock = S.clock_out && S.clock_src == CLK_INTERNAL;
  g_pad_in_lo = S.pad_in_lo;
  g_pad_in_hi = S.pad_in_hi;
  g_pad_in = S.pad_in;
}

bool custom_ok(const Settings &s) {
  for (uint8_t n : s.custom) if (n > 127) return false;
  for (uint8_t c : s.custom_ch) if (c > 16) return false;
  return true;
}

bool valid(const Settings &s) {
  return s.magic == SETTINGS_MAGIC && s.version == SETTINGS_VERSION && s.channel < 16 &&
         s.layout < LAY_COUNT && s.root < 128 && s.vel_curve < VC_COUNT && s.fixed_vel_on < 2 &&
         s.fixed_vel >= 1 && s.fixed_vel < 128 && s.aftertouch < AT_COUNT &&
         s.strip_mode < STRIP_COUNT && s.strip_cc < 128 && s.button_ccs < 2 &&
         s.outputs < OUT_COUNT && s.pad_color >= 1 && s.pad_color < C_COUNT && s.usb_thru < 2 &&
         s.rep_rate < NUM_RATES && s.bpm >= BPM_MIN && s.bpm <= BPM_MAX && s.rep_gate < NUM_GATES &&
         s.rep_vel < RV_COUNT && s.clock_src < CLK_COUNT && s.swing >= 50 && s.swing <= 75 &&
         s.cur_pattern < 16 && s.sel_track < 16 && custom_ok(s) && s.led_level < LED_LEVELS && s.custom_slot < 16 && s.clock_out < 2 &&
         s.pad_in < 2 && s.pad_in_lo <= s.pad_in_hi && s.pad_in_hi < 16 &&
         s.chords < 2 && s.chord_q < CQ_COUNT && s.chord_s < CK_COUNT && s.chord_inv < 4 && s.rec_quant < 2;
}

void settings_changed() {
  apply_settings();
  settings_dirty = true;
  settings_changed_at = millis();
  ui_dirty = true;
}

bool any_pad_held() {
  for (auto &p : pads) if (p.on) return true;
  return false;
}

Pattern &CP() { return pats[S.cur_pattern]; }
int pat_len() { return CP().length; }

bool pattern_has_notes(int i) {
  const Pattern &pt = pats[i];
  for (int t = 0; t < 16; t++)
    for (int s2 = 0; s2 < pt.length; s2++) if (pt.vel[t][s2]) return true;
  return false;
}

bool layout_used(int i) { return (LF.used >> i) & 1; }

// Copy the working Custom layout back into its slot
void sync_layout() {
  int sl = S.custom_slot;
  if (!layout_used(sl) || memcmp(LF.notes[sl], S.custom, 16) || memcmp(LF.chans[sl], S.custom_ch, 16)) {
    memcpy(LF.notes[sl], S.custom, 16);
    memcpy(LF.chans[sl], S.custom_ch, 16);
    LF.used |= (uint16_t)(1u << sl);
    layouts_dirty = true;
  }
}

// Load slot i into the working copy
void load_layout(int i) {
  S.custom_slot = (uint8_t)i;
  memcpy(S.custom, LF.notes[i], 16);
  memcpy(S.custom_ch, LF.chans[i], 16);
}

void save_settings() {
  sync_layout();
  if (layouts_dirty) {
    storage_save(STORAGE_LAYOUTS, &LF, sizeof LF);  // without a file system only the current one is kept
    layouts_dirty = false;
  }
  if (settings_dirty) {
    EEPROM.put(0, S);
    EEPROM.commit();  // pauses both cores for a few tens of ms
  }
  for (int i = 0; i < NUM_PATTERNS; i++) {
    if (!(pat_dirty & (1u << i))) continue;
    if (!storage_save(i, &pats[i], sizeof(Pattern))) break;  // no file system
  }
  settings_dirty = false;
  pattern_dirty = false;
  pat_dirty = 0;
  dbg_printf("Saved");
}

void pattern_changed(int which = -1) {
  pat_dirty |= 1u << (which < 0 ? S.cur_pattern : which);
  pattern_dirty = true;
  settings_changed_at = millis();
  ui_dirty = true;
}

// ---- MIDI out ------------------------------------------------------------------

void midi3(uint8_t status, uint8_t d1, uint8_t d2) { midi_push(status, d1, d2, 3); }
void midi2(uint8_t status, uint8_t d1) { midi_push(status, d1, 0, 2); }
uint8_t ch() { return S.channel & 0x0f; }

// Channel for a pad position: the Custom layout can give each pad its own.
uint8_t pad_ch(int pos) {
  if (S.layout == LAY_CUSTOM && pos >= 0 && pos < 16 && S.custom_ch[pos]) return (S.custom_ch[pos] - 1) & 0x0f;
  return ch();
}
bool pad_has_own_ch(int pos) { return S.layout == LAY_CUSTOM && S.custom_ch[pos] != 0; }

// Colours for pads with their own channel (channel 1..16), so the groups show
const uint8_t CHAN_COL[16] = {C_RED, C_ORANGE, C_YELLOW, C_LIME, C_GREEN, C_MINT, C_CYAN, C_BLUE,
                              C_VIOLET, C_PURPLE, C_MAGENTA, C_FUCHSIA, C_LIGHT_ORANGE,
                              C_WARM_YELLOW, C_TURQUOISE, C_PLUM};

void send_cc(uint8_t cc, uint8_t val) { midi3(0xB0 | ch(), cc & 0x7f, val & 0x7f); }

void send_bend(uint16_t v) {
  if (v == bend_val) return;
  bend_val = v;
  midi3(0xE0 | ch(), v & 0x7f, (v >> 7) & 0x7f);
  char m[24], b[12];
  snprintf(m, sizeof m, "Bend %+d", (int)v - 8192);
  snprintf(b, sizeof b, "%+d", (int)v - 8192);
  ev(m, "Pitch bend", b, v >> 7);
}

// =============================================================================
// Pads
// =============================================================================

// Pad index 0 is the top-left pad (row-major). Position 0 is bottom-left, so
// notes go up from the bottom like on most pad controllers.
int pad_pos(int idx) { return (3 - idx / 4) * 4 + (idx % 4); }

int pad_note(int idx) {
  int pos = pad_pos(idx), n;
  switch (S.layout) {
    case LAY_MAJOR: n = S.root + 12 * (pos / 7) + SCALE_MAJOR[pos % 7]; break;
    case LAY_MINOR: n = S.root + 12 * (pos / 7) + SCALE_MINOR[pos % 7]; break;
    case LAY_DRUMS: n = DRUMS[pos]; break;
    case LAY_HPD: n = HPD15[pos]; break;
    case LAY_CUSTOM: n = S.custom[pos]; break;
    default: n = S.root + pos; break;
  }
  return (n < 0 || n > 127) ? -1 : n;
}

bool is_scale_layout() { return S.layout == LAY_MAJOR || S.layout == LAY_MINOR; }
// Chords play in the melodic layouts and Custom, not the drum maps, and not while learning
bool chords_apply() {
  return S.chords && !learn_mode && (S.layout <= LAY_MINOR || S.layout == LAY_CUSTOM);
}

// Name a chord from its root and the intervals of its root-position notes
void chord_name(int root, const int *iv, int k, int bass, char *buf, size_t sz) {
  const char *q = "";
  int a = k > 1 ? iv[1] : 0, b = k > 2 ? iv[2] : 0, c = k > 3 ? iv[3] : -1;
  if (k == 3 && a == 7 && b == 12) q = "5";
  else if (c < 0) {
    q = a == 4 && b == 7 ? "" : a == 3 && b == 7 ? "m" : a == 3 && b == 6 ? "dim" : a == 4 && b == 8 ? "aug"
      : a == 2 && b == 7 ? "sus2" : a == 5 && b == 7 ? "sus4" : "";
  } else {
    q = a == 4 && b == 7 && c == 11 ? "maj7" : a == 4 && b == 7 && c == 10 ? "7" : a == 3 && b == 7 && c == 10 ? "m7"
      : a == 3 && b == 6 && c == 10 ? "m7b5" : a == 3 && b == 6 && c == 9 ? "dim7" : a == 3 && b == 7 && c == 11 ? "mMaj7"
      : a == 4 && b == 8 && c == 11 ? "augMaj7" : "";
  }
  if (bass % 12 != root % 12) snprintf(buf, sz, "%s%s/%s", NOTE_NAMES[root % 12], q, NOTE_NAMES[bass % 12]);
  else snprintf(buf, sz, "%s%s", NOTE_NAMES[root % 12], q);
}

// The notes a pad plays: its own note, or in Chords mode a chord built on it.
// Returns how many (0 if the pad has no note); name gets the chord name if given.
int chord_for(int idx, uint8_t out[4], char *name, size_t name_sz) {
  int base = pad_note(idx);
  if (base < 0) return 0;
  if (!chords_apply()) {
    out[0] = (uint8_t)base;
    if (name) note_name(base, name, name_sz);
    return 1;
  }
  int n[4], k = 0;
  if (is_scale_layout() && S.chord_s != CK_POWER) {
    // Stack thirds in the scale: degrees d, d+2, d+4 (, d+6)
    const uint8_t *sc = S.layout == LAY_MAJOR ? SCALE_MAJOR : SCALE_MINOR;
    int d = pad_pos(idx);
    k = S.chord_s == CK_SEVENTH ? 4 : 3;
    for (int i = 0; i < k; i++) {
      int deg = d + 2 * i;
      n[i] = S.root + 12 * (deg / 7) + sc[deg % 7];
    }
  } else if (is_scale_layout()) {  // power chord: root, fifth, octave
    n[0] = base; n[1] = base + 7; n[2] = base + 12; k = 3;
  } else {
    for (int i = 0; i < 4 && CQ_IV[S.chord_q][i] >= 0; i++) n[k++] = base + CQ_IV[S.chord_q][i];
  }
  int iv[4];
  for (int i = 0; i < k; i++) iv[i] = n[i] - n[0];
  // Inversion: the lowest notes move up an octave
  int inv = S.chord_inv < k ? S.chord_inv : k - 1;
  if (k == 3 && iv[1] == 7 && iv[2] == 12) inv = 0;  // power chords stay as they are
  for (int i = 0; i < inv; i++) n[i] += 12;
  int bass = n[inv];
  // Sorted, and only notes MIDI can play
  for (int i = 1; i < k; i++)
    for (int j = i; j > 0 && n[j - 1] > n[j]; j--) { int t = n[j]; n[j] = n[j - 1]; n[j - 1] = t; }
  int cnt = 0;
  for (int i = 0; i < k; i++) if (n[i] >= 0 && n[i] <= 127) out[cnt++] = (uint8_t)n[i];
  if (name) chord_name(base, iv, k, bass, name, name_sz);
  return cnt;
}

uint8_t velocity_from(uint16_t raw) {
  if (S.fixed_vel_on) return S.fixed_vel;
  float x = clampv(raw / (float)PAD_MAX, 0.0f, 1.0f);
  if (S.vel_curve == VC_SOFT) x = sqrtf(x);
  else if (S.vel_curve == VC_HARD) x = x * x;
  return (uint8_t)clampv((int)lroundf(x * 127.0f), 1, 127);
}

// Channel pressure = the hardest-pressed held pad on each channel
void update_channel_pressure(bool force = false) {
  uint8_t m[16] = {0};
  for (auto &p : pads) if (p.on && p.at > m[p.chan & 15]) m[p.chan & 15] = p.at;
  channel_at_pending = false;
  uint32_t now = millis();
  bool sent = false;
  for (int c = 0; c < 16; c++) {
    if (m[c] == chan_at[c]) continue;
    if (!force && m[c] != 0 && now - channel_at_ms < AT_INTERVAL_MS) {
      channel_at_pending = true;  // flushed by flush_aftertouch()
      continue;
    }
    chan_at[c] = m[c];
    midi2(0xD0 | c, m[c]);
    sent = true;
  }
  if (sent) channel_at_ms = now;
}

// ---- Note on/off for a pad ----
void pad_note_on(Pad &p, uint8_t vel) {
  if (p.sounding)  // retrigger
    for (int i = 0; i < p.nchord; i++) midi3(0x80 | p.chan, p.chord[i], 64);
  for (int i = 0; i < p.nchord; i++) midi3(0x90 | p.chan, p.chord[i], vel);
  p.sounding = true;
  lights_dirty = true;
}

void pad_note_off(Pad &p) {
  if (p.sounding)
    for (int i = 0; i < p.nchord; i++) midi3(0x80 | p.chan, p.chord[i], 64);
  p.sounding = false;
  p.off_due_us = 0;
  lights_dirty = true;
}

// ---- Note repeat timing ----
bool due(uint32_t now, uint32_t t) { return (int32_t)(now - t) >= 0; }
bool repeat_active() { return nr_held || nr_latched; }

// Following the computer's clock: Auto mode and ticks seen in the last 300 ms.
bool ext_active() {
  return S.clock_src == CLK_AUTO && tick_n >= 2 && millis() - last_clock_ms < 300;
}

uint32_t beat_us() { return ext_active() ? ext_tick_us * 24 : 60000000UL / S.bpm; }

float current_bpm() { return 60000000.0f / beat_us(); }

// Note repeat step in clock ticks (24 per beat): 1/16 = 6, 1/32T = 2, ...
int step_ticks() {
  const Rate &r = REPEAT_RATES[S.rep_rate];
  return 24 * r.num / r.den;
}
uint32_t step_us() {
  const Rate &r = REPEAT_RATES[S.rep_rate];
  return (uint32_t)((uint64_t)beat_us() * r.num / r.den);
}
uint32_t gate_for(uint32_t st);
uint32_t gate_us() { return gate_for(step_us()); }
uint32_t gate_for(uint32_t st) {
  uint32_t g = (uint32_t)((uint64_t)st * GATE_PCT[S.rep_gate] / 100);
  if (g < 3000) g = 3000;                 // at least 3 ms
  if (g + 1000 > st) g = st > 2000 ? st - 1000 : st / 2;  // always a gap before the next hit
  return g;
}

uint8_t repeat_velocity(const Pad &p) {
  if (S.fixed_vel_on || S.rep_vel == RV_FIRST || p.midi) return S.fixed_vel_on ? S.fixed_vel : p.first_vel;
  return velocity_from(p.pressure);
}

void record_hit(int track, uint8_t vel, uint32_t now, bool held);
int pad_index_of(const Pad &p) { return (int)(&p - pads); }
int pad_pos(int idx);

// Retrigger every held pad whose hold-off is over.
void repeat_fire(uint32_t now) {
  uint32_t gate = gate_us();
  for (auto &p : pads) {
    if (!p.on || !due(now, p.hold_us)) continue;
    uint8_t v = repeat_velocity(p);
    pad_note_on(p, v);
    p.off_due_us = now + gate;
    record_hit(pad_pos(pad_index_of(p)), v, now, false);
  }
}

// ---- Sequencer playback ----
uint32_t seq_step_len() { return beat_us() / 4; }

void seq_note_off(int t) {
  if (seq_sounding[t])
    for (int i = 0; i < seq_nnotes[t]; i++) midi3(0x80 | seq_chan[t], seq_note[t][i], 64);
  seq_sounding[t] = false;
  lights_dirty = true;
}

void seq_all_off() {
  for (int t = 0; t < 16; t++) seq_note_off(t);
  seq_pend = 0;
}

int pad_note(int idx);
int chord_for(int idx, uint8_t out[4], char *name = nullptr, size_t name_sz = 0);

void seq_note_on(int t, uint8_t vel, uint32_t now, uint16_t len = 0) {
  uint8_t notes[4];
  int k = chord_for(pad_pos(t), notes);
  if (k == 0) return;
  seq_note_off(t);
  uint8_t c = pad_ch(t);
  for (int i = 0; i < k; i++) midi3(0x90 | c, notes[i], vel);
  seq_chan[t] = c;
  seq_sounding[t] = true;
  memcpy(seq_note[t], notes, 4);
  seq_nnotes[t] = (uint8_t)k;
  uint32_t g = gate_for(seq_step_len());
  if (len) {
    g = (uint32_t)((uint64_t)seq_step_len() * len / STEP_RES);
    if (g < 3000) g = 3000;  // at least 3 ms
  }
  seq_off_us[t] = now + g;
  lights_dirty = true;
}

// Play a note that was waiting for its exact time (recorded without quantize)
void seq_pend_fire(int t, uint32_t now) {
  seq_pend &= (uint16_t)~(1u << t);
  if (!track_audible(t)) return;
  if (pads[pad_pos(t)].on && repeat_active()) return;
  seq_note_on(t, seq_pend_vel[t], now, seq_pend_len[t]);
}

void seq_fire_step(int step, uint32_t now) {
  seq_step = step;
  seq_step_us = now;
  pending_step = -1;
  for (int t = 0; t < 16; t++) {
    if (seq_skip & (1u << t)) continue;  // just recorded live; don't play it twice
    if (!track_audible(t)) continue;     // muted, or another sound is soloed
    if (seq_pend & (1u << t)) seq_pend_fire(t, now);  // late note of an earlier step: now
    uint8_t v = CP().vel[t][step];
    if (!v) continue;
    // A pad held with note repeat on plays live instead of the pattern
    if (pads[pad_pos(t)].on && repeat_active()) continue;
    uint8_t off = CP().off[t][step];
    if (off) {  // recorded without quantize: a little after the step
      seq_pend |= (uint16_t)(1u << t);
      seq_pend_at[t] = now + (uint32_t)((uint64_t)seq_step_len() * off / STEP_RES);
      seq_pend_vel[t] = v;
      seq_pend_len[t] = CP().len[t][step];
    } else {
      seq_note_on(t, v, now, CP().len[t][step]);
    }
  }
  seq_skip = 0;
  if (step_mode && seq_follow) step_page = step / 16;
  ui_dirty = true;  // move the playhead on the screens
  lights_dirty = true;
}

// Swing delays every second 16th: 50 % = straight, 66 % = triplet feel, 75 % max.
uint32_t swing_delay_us() { return (uint32_t)((uint64_t)seq_step_len() * (2 * S.swing - 100) / 100); }

// A 16th step is due (every 6 ticks): work out which step, apply pattern
// switches at the loop point, and play it now or after the swing delay.
void seq_step_due(uint32_t now) {
  int s2 = seq_next;
  if (s2 >= pat_len()) s2 = 0;
  if (s2 == 0 && queued_pattern >= 0) {  // switch patterns at the loop point
    seq_all_off();
    S.cur_pattern = (uint8_t)queued_pattern;
    queued_pattern = -1;
    if (!seq_follow) step_page = 0;
    settings_changed();
    char m[24], b[8];
    snprintf(m, sizeof m, "Pattern %d", S.cur_pattern + 1);
    snprintf(b, sizeof b, "%d", S.cur_pattern + 1);
    ev(m, "Pattern playing", b, -1);
  }
  seq_next = s2 + 1;
  seq_nominal_us = now;
  if ((s2 & 1) && S.swing > 50) {
    pending_step = s2;
    pending_at_us = now + swing_delay_us();
  } else {
    seq_fire_step(s2, now);
  }
}

// Record a hit into the pattern: on the nearest step (swing taken into account), or
// with Rec quantize off on the step just played, with how long after it the hit came.
// held: a pad press whose release will set the note's length (not a note repeat hit).
void record_hit(int track, uint8_t vel, uint32_t now, bool held) {
  if (track < 0 || track > 15) return;
  rec_step[track] = -1;
  if (!seq_rec || !seq_running) return;
  int len = pat_len();
  if (!S.rec_quant) {
    int s2 = seq_step < len ? seq_step : 0;
    uint32_t off = (uint32_t)((uint64_t)(now - seq_step_us) * STEP_RES / seq_step_len());
    if (off > 255) off = 255;
    seq_pend &= (uint16_t)~(1u << track);  // a waiting note of the step being replaced
    CP().vel[track][s2] = vel;
    CP().off[track][s2] = (uint8_t)off;
    CP().len[track][s2] = 0;
    if (held) {
      rec_step[track] = (int8_t)s2;
      rec_pat[track] = S.cur_pattern;
      rec_start_us[track] = now;
    }
    pattern_changed();
    return;
  }
  int next = (pending_step >= 0) ? pending_step : (seq_next >= len ? 0 : seq_next);
  uint32_t next_at = (pending_step >= 0) ? pending_at_us
                   : seq_nominal_us + seq_step_len() + ((next & 1) && S.swing > 50 ? swing_delay_us() : 0);
  int s2 = seq_step;
  if ((int32_t)(now - seq_step_us) >= (int32_t)(next_at - seq_step_us) / 2) {  // closer to the next step
    s2 = next;
    seq_skip |= 1u << track;
  }
  if (s2 >= len) s2 = 0;
  CP().vel[track][s2] = vel;
  CP().off[track][s2] = 0;
  CP().len[track][s2] = 0;
  if (held) {
    rec_step[track] = (int8_t)s2;
    rec_pat[track] = S.cur_pattern;
    rec_start_us[track] = now;
  }
  pattern_changed();
}

// A recorded pad was let go: its note lasts as long as it was held
void record_release(int track, uint32_t now) {
  if (track < 0 || track > 15 || rec_step[track] < 0) return;
  int s2 = rec_step[track];
  rec_step[track] = -1;
  if (rec_pat[track] != S.cur_pattern || !seq_running) return;
  uint64_t l = (uint64_t)(now - rec_start_us[track]) * STEP_RES / seq_step_len();
  if (l < 1) l = 1;
  if (l > MAX_NOTE_LEN) l = MAX_NOTE_LEN;
  Pattern &pt = pats[rec_pat[track]];
  if (!pt.vel[track][s2]) return;
  pt.len[track][s2] = (uint16_t)l;
  pattern_changed();
}

// One clock tick (24 per beat), from the USB clock or the internal clock
void on_tick(uint32_t now) {
  if (clock_tick < 0) return;
  if (seq_running && clock_tick % 6 == 0) seq_step_due(now);
  if (repeat_active() && any_pad_held() && clock_tick % step_ticks() == 0) {
    // 1/16 repeats swing along with the sequencer
    if (step_ticks() == 6 && clock_tick % 12 == 6 && S.swing > 50) {
      rep_pending = true;
      rep_pending_at_us = now + swing_delay_us();
    } else {
      repeat_fire(now);
    }
  }
}

// The internal clock runs only while the sequencer plays and no USB clock is
// driving it. After a master's Start, wait for its ticks (unless they never come).
bool internal_clock() {
  if (!seq_running || ext_active()) return false;
  return !(ext_transport && millis() - last_clock_ms < 300);
}

// ---- MIDI clock out ----
// Sent only while Myschine is the master: not while following a USB clock or a
// USB master's Start (that clock reaches the DIN jack through the USB thru).
uint32_t out_next_tick_us = 0;
bool clock_out_active() {
  return S.clock_out && !ext_active() && !(seq_running && ext_transport);
}
void send_realtime(uint8_t b) { midi_push(b, 0, 0, 1); }

void seq_start(bool from_master = false) {
  seq_running = true;
  seq_skip = 0;
  seq_next = 0;
  pending_step = -1;
  ext_transport = from_master;
  if (from_master) {
    last_clock_ms = millis();
  } else if (!ext_active()) {  // internal clock: start at step 1 right now
    clock_tick = -1;
    int_next_tick_us = micros();
  }
  if (clock_out_active()) send_realtime(0xFA);  // Start: the next clock is beat 1
  ev("Playing", "Sequencer", seq_rec ? "Recording" : "Playing", -1);
  ui_dirty = true;
}

void seq_stop() {
  if (clock_out_active()) send_realtime(0xFC);  // Stop (a master's own Stop passes through)
  seq_running = false;
  seq_rec = false;
  seq_all_off();
  seq_skip = 0;
  seq_step = 0;
  seq_next = 0;
  pending_step = -1;
  rep_pending = false;
  if (queued_pattern >= 0) {  // a queued pattern switch happens right away
    S.cur_pattern = (uint8_t)queued_pattern;
    queued_pattern = -1;
    settings_changed();
  }
  ev("Stopped", "Sequencer", "Stopped", -1);
  ui_dirty = true;
}

void repeat_poll(uint32_t now) {
  // End notes whose gate is over
  for (auto &p : pads)
    if (p.sounding && p.off_due_us && due(now, p.off_due_us)) pad_note_off(p);

  if (ext_active() || seq_running) {  // repeats fire on clock ticks, see on_tick()
    rep_running = false;
    return;
  }

  if (!repeat_active() || !any_pad_held()) {
    rep_running = false;
    return;
  }
  if (!rep_running) {  // repeat switched on while pads were already held
    rep_running = true;
    next_tick_us = now;
    beat_origin_us = now;
  }
  if (!due(now, next_tick_us)) return;

  repeat_fire(now);
  next_tick_us += step_us();
  if (due(now, next_tick_us)) next_tick_us = now + step_us();  // fell behind: resync
}

// ---- Learn mode: set the Custom layout's note for each pad ----
void learn_show() {
  int n = S.custom[learn_pos], c = S.custom_ch[learn_pos];
  char nn[6], m[40], b[24];
  note_name(n, nn, sizeof nn);
  if (c) snprintf(m, sizeof m, "Pad %d %s (%d) ch%d", learn_pos + 1, nn, n, c);  // numbers printed on the pads
  else snprintf(m, sizeof m, "Pad %d = %s (%d)", learn_pos + 1, nn, n);
  snprintf(b, sizeof b, "%s (%d)", nn, n);
  ev(m, "Learn: pad note", b, -1);
  ui_dirty = true;
}

// Is the pad at this position playing (held, or held with Lock)?
bool pos_sounding(int pos) {
  for (int i = 0; i < 16; i++)
    if (pad_pos(i) == pos && pads[i].sounding) return true;
  return false;
}

// Learn edits play the new note so you hear it, unless you're playing that pad
// already (no retrigger while playing live)
void learn_set(int n, bool audition) {
  S.custom[learn_pos] = (uint8_t)clampv(n, 0, 127);
  settings_changed();
  if (audition && !pos_sounding(learn_pos)) seq_note_on(learn_pos, 100, micros());
  learn_show();
}

// Custom layout, Left / Right: move the held pads' notes (none held: all 16 pads) by
// an octave or (Shift) a semitone. Notes already playing go on unchanged; the new
// pitch plays from the next hit. Saved into the layout.
void custom_shift(int semis) {
  bool held[16] = {false};
  int nheld = 0;
  for (int i = 0; i < 16; i++)
    if (pads[i].on) { held[pad_pos(i)] = true; nheld++; }
  int lo = 127, hi = 0;
  for (int pos = 0; pos < 16; pos++) {
    if (nheld && !held[pos]) continue;
    int n = S.custom[pos];
    if (n < lo) lo = n;
    if (n > hi) hi = n;
  }
  char m[32], l[40], b[12];
  snprintf(b, sizeof b, "%+d", semis);
  if (lo + semis < 0 || hi + semis > 127) {  // keep the pads' intervals: don't squash at the ends
    ev("Out of range", "Notes would go past 0-127", b, -1);
    ui_dirty = true;
    return;
  }
  for (int pos = 0; pos < 16; pos++)
    if (!nheld || held[pos]) S.custom[pos] = (uint8_t)(S.custom[pos] + semis);
  settings_changed();
  const char *what = semis == 12 ? "octave up" : semis == -12 ? "octave down" : semis > 0 ? "semitone up" : "semitone down";
  if (nheld) {
    snprintf(m, sizeof m, "%d pad%s %+d", nheld, nheld == 1 ? "" : "s", semis);
    snprintf(l, sizeof l, "Held pads %s", what);
  } else {
    snprintf(m, sizeof m, "All pads %+d", semis);
    snprintf(l, sizeof l, "Custom %d %s", S.custom_slot + 1, what);
  }
  ev(m, l, b, -1);
  lights_dirty = true;
  ui_dirty = true;
}

void learn_note(uint8_t n) { learn_set(n, false); }  // no echo back to the instrument that sent it

// Shift + turn in learn mode: the pad's channel. 0 = follow the MIDI channel setting.
void learn_set_ch(int c) {
  S.custom_ch[learn_pos] = (uint8_t)clampv(c, 0, 16);
  settings_changed();
  if (!pos_sounding(learn_pos)) seq_note_on(learn_pos, 100, micros());  // hear it on the new channel
  learn_show();
  lights_dirty = true;
}

void set_learn(bool on) {
  if (on == learn_mode) return;
  if (on) {
    // Start from the layout that's playing now, unless it's already Custom
    if (S.layout != LAY_CUSTOM) {
      for (int pos = 0; pos < 16; pos++) {
        int n = pad_note(pad_pos(pos));
        S.custom[pos] = (uint8_t)(n < 0 ? 0 : n);
      }
      memset(S.custom_ch, 0, sizeof S.custom_ch);  // a fresh map: all pads on the MIDI channel
      S.layout = LAY_CUSTOM;
    }
    learn_mode = true;
    learn_pos = 0;
    learn_show();
  } else {
    learn_mode = false;
    ev("Custom map saved", "Custom layout saved", "Custom", -1);
  }
  settings_changed();
}

// ---- Pad input: notes from USB play the pads, through the current layout ----
// =============================================================================
// Star: help for the current mode (help.h). Tap: open until Star again or another
// button. Hold: open while held. Hold + a button, pad or the strip: what that does
// here (the button itself does nothing). Turning the encoder scrolls.
// =============================================================================

constexpr int8_t HELP_ALL = -1;
bool help_open = false;
bool help_sticky = false;    // opened with a tap
bool help_was_open = false;  // when Star went down
bool help_used = false;      // Star held and used: letting go closes
uint32_t help_down_ms = 0;
int8_t help_btn = HELP_ALL;  // the control being explained, or the whole list
const char *help_name = "";
char help_extra[24];         // the line for a control with nothing in the list
int help_top = 0;            // first line shown (the screens share it)
uint64_t help_eaten = 0;     // buttons pressed with Star: their release does nothing too

uint8_t help_ctx() {
  if (menu_open) return HC_MENU;
  if (learn_mode) return HC_LEARN;
  if (step_mode) return HC_STEP;
  if (S.layout == LAY_CUSTOM) return HC_CUSTOM;
  return is_drum_layout(S.layout) ? HC_DRUM : HC_PLAY;
}

const char *help_ctx_name() {
  switch (help_ctx()) {
    case HC_MENU: return "Settings";
    case HC_LEARN: return "Learn";
    case HC_STEP: return "Step";
    case HC_CUSTOM: return "Custom";
    case HC_DRUM: return "Drums";
    default: return "Play";
  }
}

// Buttons that share lines
int8_t help_key(int b) {
  switch (b) {
    case BTN_RIGHT: return BTN_LEFT;
    case BTN_SOLO: return BTN_MUTE;
    case BTN_MOD: return BTN_PITCH;
    default: return (int8_t)b;
  }
}

// Lines for the current mode (and control), from line `from`: up to `max` into out.
// Returns how many there are in all.
int help_lines(const char **out, int from, int max) {
  uint8_t ctx = help_ctx();
  int n = 0;
  for (const HelpItem &h : HELP) {
    if (!(h.ctx & ctx)) continue;
    // Star + pad: the pads' own lines and every "<button>+pad" one
    if (help_btn == HB_PAD ? h.btn != HB_PAD && !strstr(h.text, "+pad")
                           : help_btn != HELP_ALL && h.btn != help_btn) continue;
    if (n >= from && n - from < max) out[n - from] = h.text;
    n++;
  }
  if (n == 0) {
    if (max > 0 && from == 0) out[0] = help_extra;
    n = 1;
  }
  return n;
}

void help_close() {
  if (!help_open) return;
  help_open = help_sticky = false;
  ui_dirty = true;
}

void help_star(bool down) {
  ui_dirty = true;
  if (down) {
    help_was_open = help_open;
    help_open = true;
    help_sticky = help_used = false;
    help_btn = HELP_ALL;
    help_top = 0;
    help_down_ms = millis();
    return;
  }
  if (!help_used && millis() - help_down_ms < 400 && !help_was_open) help_sticky = true;  // a tap
  else help_close();
}

void help_explain(int b, const char *name) {
  help_used = true;
  help_btn = help_key(b);
  help_name = name;
  help_top = 0;
  if (b >= 0 && b < NUM_LIT_BUTTONS && BUTTON_CC[b] >= 0 && S.button_ccs)
    snprintf(help_extra, sizeof help_extra, "Sends CC %d", BUTTON_CC[b]);
  else snprintf(help_extra, sizeof help_extra, "Nothing in this mode");
  ui_dirty = true;
}

void help_scroll(int d) {
  help_used = true;
  int n = help_lines(nullptr, 0, 0);
  help_top = clampv(help_top + d, 0, n > 3 ? n - 3 : 0);
  ui_dirty = true;
}

void pad_event(uint8_t idx, uint8_t evt, uint16_t val, int midi_vel = -1);

void pad_input(const ClockEvt &e, bool on) {
  if (!S.pad_in) return;
  int note = e.pos & 0x7F, ch = (e.pos >> 8) & 0x0F;
  int pos = note - PAD_INPUT_BASE;  // 0 = pad 1 (bottom-left)
  if (ch < S.pad_in_lo || ch > S.pad_in_hi || pos < 0 || pos > 15) return;
  int idx = pad_pos(pos);
  if (on) {
    // Another note-on before the note-off: play it again
    if (pads[idx].on && pads[idx].midi) pad_event((uint8_t)idx, PAD_NOTE_OFF, 0, 0);
    pad_event((uint8_t)idx, PAD_NOTE_ON, (uint16_t)(e.val * PAD_MAX / 127), e.val);
  } else {
    pad_event((uint8_t)idx, PAD_NOTE_OFF, 0, 0);
  }
}

void clock_event(const ClockEvt &e) {
  switch (e.type) {
    case 0xFA:  // Start: next tick is beat 1
      clock_tick = -1;
      if (S.clock_src == CLK_AUTO) {
        if (seq_running) seq_all_off();
        seq_start(true);
      }
      seq_next = 0;
      break;
    case 0xFB:  // Continue
      if (S.clock_src == CLK_AUTO && !seq_running) seq_start(true);
      break;
    case 0x90:  // a note from the computer / MIDI hub: learn it, or play a pad (Pad input)
      if (learn_mode) learn_note(e.pos & 0x7F);
      else pad_input(e, true);
      break;
    case 0x80:
      if (!learn_mode) pad_input(e, false);
      break;
    case 0xFC:  // Stop
      if (S.clock_src == CLK_AUTO && seq_running) seq_stop();
      break;
    case 0xF2:  // song position (16ths)
      clock_tick = (int32_t)e.pos * 6 - 1;
      seq_next = e.pos % pat_len();
      break;
    case 0xF8: {
      // Tempo: average over the last 24 ticks (one beat). A gap means a new clock.
      if (tick_n > 0 && e.t_us - tick_ts[(tick_head + 24) % 25] > 300000) tick_n = 0;
      tick_ts[tick_head] = e.t_us;
      tick_head = (tick_head + 1) % 25;
      if (tick_n < 25) tick_n++;
      if (tick_n >= 2) {
        uint32_t oldest = tick_ts[(tick_head + 25 - tick_n) % 25];
        uint32_t newest = tick_ts[(tick_head + 24) % 25];
        ext_tick_us = (newest - oldest) / (tick_n - 1);
      }
      last_clock_ms = millis();
      clock_tick++;
      // After a master's Start, follow its very first tick (the downbeat), before
      // there are enough ticks to measure the tempo
      if (ext_active() || (S.clock_src == CLK_AUTO && ext_transport && seq_running)) on_tick(micros());
      break;
    }
    default: break;
  }
}

// Tempo and Tap do nothing while the computer sets the tempo; say so.
bool tempo_is_external() {
  if (!ext_active()) return false;
  char b[16];
  snprintf(b, sizeof b, "%d BPM", (int)lroundf(current_bpm()));
  ev("Tempo: USB clock", "Tempo follows USB clock", b, -1);
  ui_dirty = true;
  return true;
}

void set_rate(int r) {
  S.rep_rate = (uint8_t)clampv(r, 0, NUM_RATES - 1);
  char m[24];
  snprintf(m, sizeof m, "Repeat %s", REPEAT_RATES[S.rep_rate].name);
  ev(m, "Note repeat rate", REPEAT_RATES[S.rep_rate].name, -1);
  settings_changed();
}

void set_bpm(int bpm, const char *how) {
  S.bpm = (uint8_t)clampv(bpm, (int)BPM_MIN, (int)BPM_MAX);
  char m[24], b[16];
  snprintf(m, sizeof m, "Tempo %d BPM", S.bpm);
  snprintf(b, sizeof b, "%d BPM", S.bpm);
  ev(m, how, b, -1);
  settings_changed();
}

void tap_tempo() {
  if (tempo_is_external()) return;
  uint32_t now = millis();
  if (tap_count > 0 && now - taps[tap_count - 1] > 2000) tap_count = 0;  // start over
  if (tap_count == 4) {
    memmove(taps, taps + 1, 3 * sizeof taps[0]);
    tap_count = 3;
  }
  taps[tap_count++] = now;
  beat_origin_us = micros();
  if (tap_count >= 2) {
    uint32_t span = taps[tap_count - 1] - taps[0];
    set_bpm((int)lroundf(60000.0f * (tap_count - 1) / span), "Tempo (tap)");
  } else {
    ev("Tap...", "Tempo (tap)", "Tap again", -1);
    ui_dirty = true;
  }
}

void select_pattern(int i) {
  if (i == S.cur_pattern && queued_pattern < 0) return;
  char m[32], b[16];
  snprintf(b, sizeof b, "%d", i + 1);
  if (seq_running) {  // switch at the end of the current pattern
    queued_pattern = (i == S.cur_pattern) ? -1 : i;
    snprintf(m, sizeof m, "Pattern %d next", i + 1);
    ev(m, "Pattern next (at loop end)", b, -1);
  } else {
    S.cur_pattern = (uint8_t)i;
    step_page = 0;
    snprintf(m, sizeof m, "Pattern %d", i + 1);
    ev(m, "Pattern", b, -1);
    settings_changed();
  }
  ui_dirty = true;
}

void set_length(int len) {
  len = clampv(len, 1, MAX_STEPS);
  CP().length = (uint8_t)len;
  step_page = clampv(step_page, 0, (len - 1) / 16);
  char m[24], b[16], l[40];
  snprintf(m, sizeof m, "P%d length %d", S.cur_pattern + 1, len);
  snprintf(b, sizeof b, "%d steps", len);
  snprintf(l, sizeof l, "Pattern %d length (%d.%d bars)", S.cur_pattern + 1, len / 16, (len % 16) * 10 / 16);
  ev(m, l, b, -1);
  pattern_changed();
}

// Pad pressed while holding Pattern: choose a pattern; with Shift, copy the
// current pattern there first.
void pattern_pad(int idx) {
  char m[32], b[16];
  if (shift && idx != S.cur_pattern) {
    pats[idx] = CP();
    pattern_changed(idx);
    snprintf(m, sizeof m, "Copied to P%d", idx + 1);
    snprintf(b, sizeof b, "P%d", idx + 1);
    ev(m, "Pattern copied to", b, -1);
    return;
  }
  select_pattern(idx);
  (void)m; (void)b;
}

void release_all(bool latched_too = false);

// Pad pressed while holding Pad Mode: pick Custom layout 1..16 (as printed on the
// pads). An empty one starts as a copy of what was playing. With Shift: copy the
// current Custom layout there.
void layout_pad(int idx) {
  int sl = pad_pos(idx);
  char m[32], b[20];
  padmode_used = true;
  snprintf(b, sizeof b, "Custom %d", sl + 1);
  if (shift) {
    if (sl == S.custom_slot) return;
    sync_layout();
    memcpy(LF.notes[sl], S.custom, 16);
    memcpy(LF.chans[sl], S.custom_ch, 16);
    LF.used |= (uint16_t)(1u << sl);
    layouts_dirty = true;
    settings_changed_at = millis();
    snprintf(m, sizeof m, "Copied to Custom %d", sl + 1);
    ev(m, "Custom layout copied to", b, -1);
    lights_dirty = true;
    return;
  }
  release_all();
  sync_layout();
  bool was_empty = !layout_used(sl);
  if (was_empty) {  // start from the layout that's playing now
    for (int pos = 0; pos < 16; pos++) {
      int n = pad_note(pad_pos(pos));
      LF.notes[sl][pos] = (uint8_t)(n < 0 ? 0 : n);
      LF.chans[sl][pos] = (S.layout == LAY_CUSTOM) ? S.custom_ch[pos] : 0;
    }
    LF.used |= (uint16_t)(1u << sl);
    layouts_dirty = true;
  }
  load_layout(sl);
  S.layout = LAY_CUSTOM;
  if (learn_mode) learn_pos = clampv(learn_pos, 0, 15);
  snprintf(m, sizeof m, was_empty ? "New Custom %d" : "Custom %d", sl + 1);
  ev(m, was_empty ? "New layout, copied from before" : "Pad layout", b, -1);
  settings_changed();
  lights_dirty = true;
}

// Pad pressed in step mode, or with Select / Erase held
void step_show_len(int step);

void seq_pad(int idx, uint16_t val) {
  int pos = pad_pos(idx);
  int n = pad_note(idx);
  char nn[6] = "-", m[24];
  if (n >= 0) note_name(n, nn, sizeof nn);

  if (btn_down[BTN_PATTERN]) {
    pattern_pad(idx);
    return;
  }
  if (btn_down[BTN_PAD_MODE] && !padmode_learn) {
    layout_pad(idx);
    return;
  }
  if (btn_down[BTN_MUTE] || btn_down[BTN_SOLO]) {  // mute / solo this sound
    bool solo = btn_down[BTN_SOLO] && !btn_down[BTN_MUTE];
    uint16_t &mask = solo ? seq_solo : seq_mute;
    mask ^= (uint16_t)(1u << pos);
    bool on = mask & (1u << pos);
    for (int t = 0; t < 16; t++)
      if (!track_audible(t)) seq_note_off(t);  // cut what just went silent
    snprintf(m, sizeof m, "%s pad %d", on ? (solo ? "Solo" : "Mute") : (solo ? "Unsolo" : "Unmute"), pos + 1);
    ev(m, solo ? "Solo sound" : "Mute sound", nn, -1);
    lights_dirty = true;
    return;
  }
  if (btn_down[BTN_ERASE]) {  // clear this sound's steps
    memset(CP().vel[pos], 0, sizeof CP().vel[pos]);
    memset(CP().off[pos], 0, sizeof CP().off[pos]);
    memset(CP().len[pos], 0, sizeof CP().len[pos]);
    snprintf(m, sizeof m, "Cleared %s", nn);
    ev(m, "Steps cleared", nn, -1);
    pattern_changed();
    return;
  }
  if (btn_down[BTN_SELECT]) {  // pick the sound (and play it briefly)
    S.sel_track = (uint8_t)pos;
    settings_changed();
    seq_note_on(pos, velocity_from(val), micros());
    snprintf(m, sizeof m, "Sound %s", nn);
    ev(m, "Step mode sound", nn, -1);
    pattern_changed();
    return;
  }
  // Step mode: pad = step on the shown page (top-left is the page's first step).
  // Velocity = how hard you hit.
  int step = step_page * 16 + idx;
  if (step >= pat_len()) {
    ev("Past pattern end", "Past the end of the pattern", "-", -1);
    ui_dirty = true;
    return;
  }
  // A step that's on is cleared when the pad is let go (step_release), so holding
  // it and turning the encoder can change its length instead.
  uint8_t &v = CP().vel[S.sel_track][step];
  step_hold = step;
  step_hold_pad = idx;
  step_hold_was_on = v != 0;
  step_hold_turned = false;
  if (v) {
    step_show_len(step);
    return;
  }
  v = velocity_from(val);
  CP().off[S.sel_track][step] = 0;
  CP().len[S.sel_track][step] = 0;
  int tn = pad_note(pad_pos(S.sel_track));
  if (tn >= 0) note_name(tn, nn, sizeof nn);
  char l[32], b[12];
  snprintf(m, sizeof m, "Step %d on", step + 1);
  snprintf(l, sizeof l, "%s  step %d", nn, step + 1);
  snprintf(b, sizeof b, "Vel %d", v);
  ev(m, l, b, v);
  pattern_changed();
}

// A step pad was let go: clear the step if it was on before, unless its length
// was changed while it was held
void step_release(int idx) {
  if (idx != step_hold_pad) return;
  int step = step_hold;
  step_hold = step_hold_pad = -1;
  if (!step_hold_was_on || step_hold_turned || step >= pat_len()) return;
  int t = S.sel_track;
  CP().vel[t][step] = 0;
  CP().off[t][step] = 0;
  CP().len[t][step] = 0;
  char m[24], l[32], nn[12] = "-";
  int tn = pad_note(pad_pos(t));
  if (tn >= 0) note_name(tn, nn, sizeof nn);
  snprintf(m, sizeof m, "Step %d off", step + 1);
  snprintf(l, sizeof l, "%s  step %d", nn, step + 1);
  ev(m, l, "Off", -1);
  pattern_changed();
}

// Note length as text: "Gate" (the Note gate setting) or steps, e.g. "2.5 st"
void len_text(uint16_t len, char *b, size_t n, bool long_form) {
  if (!len) {
    snprintf(b, n, "%s", long_form ? "Note gate" : "Gate");
    return;
  }
  int tenths = (len * 10 + STEP_RES / 2) / STEP_RES;
  if (tenths < 1) tenths = 1;
  snprintf(b, n, "%d.%d%s", tenths / 10, tenths % 10, long_form ? (tenths == 10 ? " step" : " steps") : " st");
}

void step_show_len(int step) {
  uint16_t len = CP().len[S.sel_track][step];
  char m[48], l[48], b[16], lt[16];
  len_text(len, lt, sizeof lt, true);
  snprintf(m, sizeof m, "Step %d: %s", step + 1, lt);
  snprintf(l, sizeof l, "Note length, step %d", step + 1);
  len_text(len, b, sizeof b, false);
  ev(m, l, b, -1);
}

// Hold a step + turn: its length, in whole steps (Shift: sixths of a step).
// Below the shortest comes "Gate": the Note gate setting.
void step_turn(int d) {
  int step = step_hold;
  if (step < 0 || step >= pat_len()) return;
  uint16_t &len = CP().len[S.sel_track][step];
  if (!CP().vel[S.sel_track][step]) return;
  step_hold_turned = true;
  int unit = shift ? STEP_RES / 6 : STEP_RES;
  int l = len;
  if (d > 0) l = (l / unit + 1) * unit;
  else l = l > 0 ? ((l - 1) / unit) * unit : 0;
  len = (uint16_t)clampv(l, 0, MAX_NOTE_LEN);
  step_show_len(step);
  pattern_changed();
}

// Steps a long note of the selected sound reaches into (bit per step): they light
// dimly in step mode
uint64_t tail_mask() {
  uint64_t m = 0;
  int t = S.sel_track, n = pat_len();
  for (int s2 = 0; s2 < n; s2++) {
    if (!CP().vel[t][s2]) continue;
    int end = CP().len[t][s2] ? CP().off[t][s2] + CP().len[t][s2] : 0;
    for (int k = s2 + 1; k < n && (k - s2) * STEP_RES < end && !CP().vel[t][k]; k++) m |= 1ULL << k;
  }
  return m;
}

// midi_vel >= 0: a note from USB (Pad input) playing the pad, with that velocity
// Lock + pad: start a note that keeps sounding after the pad is let go, or end it.
// No note repeat or aftertouch; recording takes it from start to end.
void latch_toggle(int idx, uint16_t val) {
  Pad &p = pads[idx];
  char m[32], nn[12];
  if (p.latched) {
    p.latched = false;
    pad_note_off(p);
    record_release(pad_pos(idx), micros());
    note_name(p.note, nn, sizeof nn);
    snprintf(m, sizeof m, "%s released", nn);
    ev(m, "Lock + pad: note released", nn, -1);
    ui_dirty = true;
    return;
  }
  uint8_t notes[4];
  int k = chord_for(idx, notes, nn, sizeof nn);
  if (k == 0) return;
  uint8_t v = velocity_from(val);
  if (p.sounding) pad_note_off(p);
  p.midi = false;
  p.on = false;
  p.latched = true;
  p.note = (uint8_t)pad_note(idx);
  memcpy(p.chord, notes, 4);
  p.nchord = (uint8_t)k;
  p.chan = pad_ch(pad_pos(idx));
  p.at = 0;
  p.at_pending = -1;
  p.off_due_us = 0;
  p.hold_us = 0;
  pad_note_on(p, v);
  S.sel_track = (uint8_t)pad_pos(idx);
  record_hit(S.sel_track, v, micros(), true);
  snprintf(m, sizeof m, "%s locked", nn);
  ev(m, "Lock + pad: held until Lock + pad again", nn, v);
  ui_dirty = true;
}

// Shift + Lock: end every Lock-held note
void latch_release_all() {
  int n = 0;
  for (int i = 0; i < 16; i++) {
    Pad &p = pads[i];
    if (!p.latched) continue;
    p.latched = false;
    pad_note_off(p);
    record_release(pad_pos(i), micros());
    n++;
  }
  ev(n ? "Held notes released" : "No held notes", "Shift + Lock", n ? "Released" : "None", -1);
  ui_dirty = true;
}

bool any_latched() {
  for (auto &p : pads) if (p.latched) return true;
  return false;
}

void pad_event(uint8_t idx, uint8_t evt, uint16_t val, int midi_vel) {
#if PAD_DEBUG
  dbg_printf("pad %2u evt 0x%02x val %4u", idx, evt, val);
#endif
  if (idx >= 16) return;
  Pad &p = pads[idx];
  bool from_midi = midi_vel >= 0;
  bool down = evt == PAD_NOTE_ON || (PAD_TRIGGER_ON_PRESS && evt == PAD_PRESS_ON);
  bool up = evt == PAD_NOTE_OFF || evt == PAD_PRESS_OFF;
  // A finger and a USB note on the same pad: each only ends its own note
  if (p.on && p.midi != from_midi) return;

  // Track pressure while held (note repeat velocity follows it)
  if (p.on && !up) p.pressure = val;

  // Presses used by step mode, Select + pad or Erase + pad don't play notes
  if (p.consumed && !from_midi) {
    if (up) {
      p.consumed = false;
      step_release(idx);
    }
    return;
  }
  if (down && !p.on && !from_midi && btn_down[BTN_STAR]) {  // Star + pad: help for the pads
    p.consumed = true;
    help_explain(HB_PAD, "Pads");
    return;
  }
  if (down && !p.on && !from_midi && (step_mode || btn_down[BTN_SELECT] || btn_down[BTN_ERASE] || btn_down[BTN_PATTERN] ||
                         btn_down[BTN_MUTE] || btn_down[BTN_SOLO] ||
                         (btn_down[BTN_PAD_MODE] && !padmode_learn))) {
    p.consumed = true;
    seq_pad(idx, val);
    return;
  }
  if (down && !p.on && !from_midi && btn_down[BTN_LOCK]) {
    p.consumed = true;  // the finger's release doesn't end it
    latch_toggle(idx, val);
    return;
  }

  if (down && !p.on) {
    uint8_t notes[4];
    char nn[12];
    int k = chord_for(idx, notes, nn, sizeof nn);
    if (k == 0) return;
    int n = pad_note(idx);
    uint8_t v = !from_midi ? velocity_from(val) : S.fixed_vel_on ? S.fixed_vel : (uint8_t)clampv(midi_vel, 1, 127);
    p.midi = from_midi;
    if (p.sounding) pad_note_off(p);  // gate tail of a previous repeat, or a Lock-held note
    p.latched = false;
    p.on = true;
    p.note = (uint8_t)n;
    memcpy(p.chord, notes, 4);
    p.nchord = (uint8_t)k;
    p.chan = pad_ch(pad_pos(idx));
    p.at = 0;
    p.at_ms = 0;
    p.at_pending = -1;
    p.pressure = val;
    p.first_vel = v;
    p.off_due_us = 0;
    p.hold_us = 0;
    pad_note_on(p, v);
    S.sel_track = (uint8_t)pad_pos(idx);  // playing a pad selects its sound for step mode
    if (learn_mode) {
      learn_pos = pad_pos(idx);
      learn_show();
    }
    record_hit(S.sel_track, v, micros(), !repeat_active());
    if (repeat_active()) {
      uint32_t now = micros();
      if (nr_held) nr_used = true;
      if (ext_active() || seq_running) {  // on the clock's grid: don't double-hit if a tick is close
        p.hold_us = now + step_us() / 2;
      } else if (!rep_running) {  // first pad: start the grid on this hit
        rep_running = true;
        next_tick_us = now + step_us();
        beat_origin_us = now;
      } else {
        p.hold_us = now + step_us() / 2;  // don't double-hit if the next tick is close
      }
      p.off_due_us = now + gate_us();
    }
    char m[32], l[40];
    if (k > 1) {
      snprintf(m, sizeof m, "%s  vel %d", nn, v);
      snprintf(l, sizeof l, "Chord  -  velocity %d", v);
    } else if (pad_has_own_ch(pad_pos(idx))) {
      snprintf(m, sizeof m, "%s ch%d vel %d", nn, p.chan + 1, v);
      snprintf(l, sizeof l, "Note  -  ch %d  -  vel %d", p.chan + 1, v);
    } else {
      snprintf(m, sizeof m, "Note %s  vel %d", nn, v);
      snprintf(l, sizeof l, "Note  -  velocity %d", v);
    }
    ev(m, l, nn, v);
    ui_dirty = true;
  } else if (up && p.on) {
    p.on = false;
    p.at_pending = -1;
    pad_note_off(p);
    record_release(pad_pos(idx), micros());
    if (S.aftertouch == AT_CHANNEL) update_channel_pressure(true);
    ui_dirty = true;
  } else if (evt == PAD_AFTERTOUCH && p.on && S.aftertouch != AT_OFF) {
    uint8_t a = (uint8_t)clampv(val >> 5, 0, 127);
    if (S.aftertouch == AT_POLY) {
      uint32_t now = millis();
      p.at_pending = -1;
      if (a == p.at) return;
      if (a != 0 && now - p.at_ms < AT_INTERVAL_MS) {
        p.at_pending = a;  // flushed by flush_aftertouch()
        return;
      }
      p.at = a;
      p.at_ms = now;
      if (p.sounding)
        for (int i = 0; i < p.nchord; i++) midi3(0xA0 | p.chan, p.chord[i], a);
    } else {
      p.at = a;
      update_channel_pressure();
    }
  }
}

// Send aftertouch values that were held back by the rate limit.
void flush_aftertouch() {
  uint32_t now = millis();
  for (auto &p : pads) {
    if (p.on && p.at_pending >= 0 && now - p.at_ms >= AT_INTERVAL_MS) {
      p.at = (uint8_t)p.at_pending;
      p.at_ms = now;
      p.at_pending = -1;
      if (p.sounding)
        for (int i = 0; i < p.nchord; i++) midi3(0xA0 | p.chan, p.chord[i], p.at);
    }
  }
  if (channel_at_pending && now - channel_at_ms >= AT_INTERVAL_MS) update_channel_pressure(true);
}

// End every note. Notes held with Lock keep going unless latched_too (they don't
// depend on a finger, and keep the notes and channel they started with).
void release_all(bool latched_too) {
  for (auto &p : pads) {
    p.on = false;
    if (p.latched && !latched_too) continue;
    pad_note_off(p);
    p.latched = false;
  }
  rep_running = false;
  seq_all_off();
  for (int c = 0; c < 16; c++)
    if (chan_at[c]) { chan_at[c] = 0; midi2(0xD0 | c, 0); }
  if (strip_touched && S.strip_mode == STRIP_BEND) send_bend(8192);
  strip_touched = false;
}

// =============================================================================
// Touch strip
// =============================================================================

void strip_event(uint8_t raw) {
  if (raw == 0) {  // finger lifted
    if (strip_touched) {
      strip_touched = false;
      if (S.strip_mode == STRIP_BEND) send_bend(8192);
      ui_dirty = true;
    }
    return;
  }
  raw = clampv<uint8_t>(raw, 1, 200);
  if (btn_down[BTN_STAR]) {
    help_explain(HB_STRIP, "Touch strip");
    return;
  }
  if (nr_held) {  // Note Repeat held: the strip picks the rate
    nr_used = true;
    int r = (raw - 1) * NUM_RATES / 200;
    if (r != S.rep_rate) set_rate(r);
    return;
  }
  strip_touched = true;
  if (S.strip_mode == STRIP_BEND) {
    send_bend((uint16_t)((uint32_t)(raw - 1) * 16383 / 199));
  } else {
    uint8_t v = (uint8_t)((raw - 1) * 127 / 199);
    if (v == strip_cc_val) return;
    strip_cc_val = v;
    send_cc(S.strip_cc, v);
    ev_cc(S.strip_cc, v, "strip");
  }
  ui_dirty = true;
}

// =============================================================================
// Settings menu
// =============================================================================

enum MenuId {
  M_CHANNEL, M_LAYOUT, M_ROOT, M_VELCURVE, M_FIXED_ON, M_FIXED_VAL, M_AT, M_STRIP,
  M_STRIP_CC, M_RATE, M_BPM, M_GATE, M_REPVEL, M_SWING, M_QUANT, M_CLOCK, M_CLOCK_OUT, M_BTN_CC, M_OUTPUTS, M_COLOR, M_LED, M_THRU, M_PAD_IN, M_PAD_IN_CH,
  M_DIAG, M_RESET, M_COUNT
};
const char *const MENU_NAMES[M_COUNT] = {
  "MIDI channel", "Pad layout", "Root note", "Velocity curve", "Fixed velocity",
  "Fixed vel value", "Aftertouch", "Touch strip", "Strip CC number", "Repeat rate",
  "Tempo (BPM)", "Note gate", "Repeat velocity", "Swing", "Rec quantize", "Clock source", "Clock out", "Button CCs",
  "MIDI outputs", "Pad colour", "Note LED", "USB -> DIN thru", "Pad input", "Pad input channels", "Mikro USB", "Factory reset"};

struct Range { uint8_t *f; int lo, hi; bool wrap; };

Range menu_range(int id) {
  switch (id) {
    case M_CHANNEL:   return {&S.channel, 0, 15, false};
    case M_LAYOUT:    return {&S.layout, 0, LAY_COUNT - 1, true};
    case M_ROOT:      return {&S.root, 0, 112, false};
    case M_VELCURVE:  return {&S.vel_curve, 0, VC_COUNT - 1, true};
    case M_FIXED_ON:  return {&S.fixed_vel_on, 0, 1, true};
    case M_FIXED_VAL: return {&S.fixed_vel, 1, 127, false};
    case M_AT:        return {&S.aftertouch, 0, AT_COUNT - 1, true};
    case M_STRIP:     return {&S.strip_mode, 0, STRIP_COUNT - 1, true};
    case M_STRIP_CC:  return {&S.strip_cc, 0, 127, false};
    case M_RATE:      return {&S.rep_rate, 0, NUM_RATES - 1, false};
    case M_BPM:       return {&S.bpm, BPM_MIN, BPM_MAX, false};
    case M_GATE:      return {&S.rep_gate, 0, NUM_GATES - 1, true};
    case M_REPVEL:    return {&S.rep_vel, 0, RV_COUNT - 1, true};
    case M_SWING:     return {&S.swing, 50, 75, false};
    case M_QUANT:     return {&S.rec_quant, 0, 1, true};
    case M_CLOCK:     return {&S.clock_src, 0, CLK_COUNT - 1, true};
    case M_CLOCK_OUT: return {&S.clock_out, 0, 1, true};
    case M_BTN_CC:    return {&S.button_ccs, 0, 1, true};
    case M_OUTPUTS:   return {&S.outputs, 0, OUT_COUNT - 1, true};
    case M_COLOR:     return {&S.pad_color, 1, C_COUNT - 1, true};
    case M_LED:       return {&S.led_level, 0, LED_LEVELS - 1, false};
    case M_THRU:      return {&S.usb_thru, 0, 1, true};
    case M_PAD_IN:    return {&S.pad_in, 0, 1, true};
    default:          return {nullptr, 0, 0, false};
  }
}

void menu_value_text(int id, char *b, size_t n) {
  switch (id) {
    case M_CHANNEL:   snprintf(b, n, "%d", S.channel + 1); break;
    case M_LAYOUT:    snprintf(b, n, "%s", layout_name()); break;
    case M_ROOT:      note_name(S.root, b, n); break;
    case M_VELCURVE:  snprintf(b, n, "%s", VEL_NAMES[S.vel_curve]); break;
    case M_FIXED_ON:  snprintf(b, n, "%s", S.fixed_vel_on ? "On" : "Off"); break;
    case M_FIXED_VAL: snprintf(b, n, "%d", S.fixed_vel); break;
    case M_AT:        snprintf(b, n, "%s", AT_NAMES[S.aftertouch]); break;
    case M_STRIP:     snprintf(b, n, "%s", STRIP_NAMES[S.strip_mode]); break;
    case M_STRIP_CC:  snprintf(b, n, "CC %d", S.strip_cc); break;
    case M_RATE:      snprintf(b, n, "%s", REPEAT_RATES[S.rep_rate].name); break;
    case M_BPM:       snprintf(b, n, "%d BPM", S.bpm); break;
    case M_GATE:      snprintf(b, n, "%s", GATE_NAMES[S.rep_gate]); break;
    case M_REPVEL:    snprintf(b, n, "%s", REPVEL_NAMES[S.rep_vel]); break;
    case M_SWING:     if (S.swing == 50) snprintf(b, n, "Off (50%%)"); else snprintf(b, n, "%d%%", S.swing); break;
    case M_QUANT:     snprintf(b, n, "%s", S.rec_quant ? "On (nearest step)" : "Off (exact timing)"); break;
    case M_CLOCK:     snprintf(b, n, "%s", CLOCK_NAMES[S.clock_src]); break;
    case M_CLOCK_OUT: snprintf(b, n, "%s", S.clock_out ? "On" : "Off"); break;
    case M_BTN_CC:    snprintf(b, n, "%s", S.button_ccs ? "On" : "Off"); break;
    case M_OUTPUTS:   snprintf(b, n, "%s", OUT_NAMES[S.outputs]); break;
    case M_COLOR:     snprintf(b, n, "%s", COLOR_NAMES[S.pad_color]); break;
    case M_LED:
#if DISPLAY_PACK
      if (S.led_level == 0) snprintf(b, n, "Off");
      else snprintf(b, n, "%d of %d", S.led_level, LED_LEVELS - 1);
#else
      snprintf(b, n, "No Display Pack");
#endif
      break;
    case M_THRU:      snprintf(b, n, "%s", S.usb_thru ? "On" : "Off"); break;
    case M_PAD_IN:
      if (S.pad_in) snprintf(b, n, "Notes %d-%d", PAD_INPUT_BASE, PAD_INPUT_BASE + 15);
      else snprintf(b, n, "Off");
      break;
    case M_PAD_IN_CH:
      if (S.pad_in_lo == 0 && S.pad_in_hi == 15) snprintf(b, n, "1-16 (all)");
      else if (S.pad_in_lo == S.pad_in_hi) snprintf(b, n, "%d", S.pad_in_lo + 1);
      else snprintf(b, n, "%d-%d", S.pad_in_lo + 1, S.pad_in_hi + 1);
      break;
    case M_DIAG: {
      MikroStats st = mikro_stats();
      snprintf(b, n, "%lu stuck, %lu resets", (unsigned long)st.out_timeouts, (unsigned long)st.reconnects);
      break;
    }
    case M_RESET:     snprintf(b, n, "Press RIGHT"); break;
    default:          b[0] = 0;
  }
}

void menu_change(int d) {
  if (menu_sel == M_RESET) {
    if (d > 0) {
      release_all(true);
      sync_layout();  // Custom layouts are kept, like patterns
      S = DEFAULTS;
      if (layout_used(0)) load_layout(0);
      settings_changed();
      ev("Settings reset", "Settings", "Reset", -1);
    }
    return;
  }
  if (menu_sel == M_PAD_IN_CH) {  // Left/Right: last channel; Shift: first channel
    int step = d > 0 ? 1 : -1;
    int lo = S.pad_in_lo, hi = S.pad_in_hi;
    if (shift) {
      lo = clampv(lo + step, 0, 15);
      if (hi < lo) hi = lo;
    } else {
      hi = clampv(hi + step, 0, 15);
      if (lo > hi) lo = hi;
    }
    release_all();  // notes held from the old range would hang
    S.pad_in_lo = (uint8_t)lo;
    S.pad_in_hi = (uint8_t)hi;
    settings_changed();
    return;
  }
  Range r = menu_range(menu_sel);
  if (!r.f) return;
  // Changing channel or layout while notes are held would strand them; release first.
  if (menu_sel == M_CHANNEL || menu_sel == M_STRIP || menu_sel == M_PAD_IN) release_all();
  int span = r.hi - r.lo + 1;
  int v = *r.f + d;
  if (r.wrap) v = ((v - r.lo) % span + span) % span + r.lo;
  else v = clampv(v, r.lo, r.hi);
  *r.f = (uint8_t)v;
  settings_changed();
}

void menu_set_open(bool open) {
  menu_open = open;
  if (!open && (settings_dirty || pattern_dirty) && !any_pad_held() && !seq_running) save_settings();
  ui_dirty = true;
}

// =============================================================================
// Buttons and encoder
// =============================================================================

void send_program() {
  midi2(0xC0 | ch(), (uint8_t)pending_program);
  sent_program = pending_program;
  char m[24], b[8];
  snprintf(m, sizeof m, "Program %d sent", pending_program);
  snprintf(b, sizeof b, "%d", pending_program);
  ev(m, "Program change sent", b, -1);
}

void transpose(int semis) {
  if (is_drum_layout(S.layout)) {
    ev("Drum map is fixed", "Drum maps don't transpose", layout_name(), -1);
    ui_dirty = true;
    return;
  }
  S.root = (uint8_t)clampv((int)S.root + semis, 0, 112);
  char nn[6];
  note_name(S.root, nn, sizeof nn);
  char m[24];
  snprintf(m, sizeof m, "Root %s", nn);
  ev(m, "Root note", nn, -1);
  settings_changed();
}

void on_button(uint8_t b, bool down) {
  btn_down[b] = down;
  ui_dirty = true;
  if (b == BTN_SHIFT) { shift = down; return; }
  if (b == BTN_ENC_TOUCH) return;

  if (b == BTN_STAR) { help_star(down); return; }
  if (!down && (help_eaten & (1ULL << b))) {  // pressed with Star: nothing on release either
    help_eaten &= ~(1ULL << b);
    return;
  }
  if (down && btn_down[BTN_STAR]) {  // Star + button: show what it does here
    help_eaten |= 1ULL << b;
    help_explain(b, b == BTN_ENC_PRESS ? "Encoder" : BUTTON_NAMES[b]);
    return;
  }
  if (down && help_sticky) help_close();  // any other button closes help and works as usual

  // Note Repeat: hold for momentary repeat, short press to latch on/off.
  if (b == BTN_NOTE_REPEAT) {
    if (down && !menu_open) {
      nr_held = true;
      nr_used = false;
      nr_down_ms = millis();
      char m[24];
      snprintf(m, sizeof m, "Repeat %s", REPEAT_RATES[S.rep_rate].name);
      ev(m, nr_latched ? "Note repeat (locked)" : "Note repeat (hold)", REPEAT_RATES[S.rep_rate].name, -1);
    } else if (!down && nr_held) {
      nr_held = false;
      if (!nr_used && millis() - nr_down_ms < 400) {
        nr_latched = !nr_latched;
        ev(nr_latched ? "Repeat locked" : "Repeat off", "Note repeat",
           nr_latched ? "Locked" : "Off", -1);
      }
    }
    return;
  }

  if (menu_open) {
    if (!down) return;
    switch (b) {
      case BTN_LEFT:  menu_change(shift ? -10 : -1); break;
      case BTN_RIGHT: menu_change(shift ? 10 : 1); break;
      case BTN_ENC_PRESS:
      case BTN_MASCHINE: menu_set_open(false); break;
      default: break;
    }
    return;
  }

  switch (b) {
    case BTN_MASCHINE:
      if (down && shift) {  // Shift + Maschine: reset the Mikro's USB connection
        ev("Reconnecting...", "Reconnecting the Mikro", "...", -1);
        mikro_reconnect();
      } else if (down) {
        menu_set_open(true);
      }
      return;
    case BTN_ENC_PRESS:
      if (!down) return;
      if (shift) { menu_set_open(true); return; }
      send_program();
      return;
    case BTN_LEFT:
    case BTN_RIGHT:
      if (down && step_mode && !shift) {  // step mode: page through long patterns
        int pages = (pat_len() + 15) / 16;
        step_page = clampv(step_page + (b == BTN_LEFT ? -1 : 1), 0, pages - 1);
        seq_follow = false;
        char m[32], b2[24];
        snprintf(m, sizeof m, "Page %d/%d", step_page + 1, pages);
        snprintf(b2, sizeof b2, "%d / %d", step_page + 1, pages);
        ev(m, "Step page (steps of 16)", b2, -1);
        ui_dirty = true;
        return;
      }
      if (down && learn_mode) {  // learn: the selected pad's note an octave (Shift: semitone) down / up
        learn_set((int)S.custom[learn_pos] + (b == BTN_LEFT ? -1 : 1) * (shift ? 1 : 12), true);
        return;
      }
      if (down && S.layout == LAY_CUSTOM) {  // held pads (or all) an octave / semitone
        custom_shift((b == BTN_LEFT ? -1 : 1) * (shift ? 1 : 12));
        return;
      }
      if (down) transpose((b == BTN_LEFT ? -1 : 1) * (shift ? 1 : 12));
      return;
    case BTN_KEYBOARD:  // cycle the melodic layouts
      if (down) {
        if (learn_mode) set_learn(false);
        release_all();
        S.layout = (S.layout == LAY_CHROM) ? LAY_MAJOR : (S.layout == LAY_MAJOR) ? LAY_MINOR : LAY_CHROM;
        char m[24];
        snprintf(m, sizeof m, "Layout %s", LAYOUT_NAMES[S.layout]);
        ev(m, "Pad layout", LAYOUT_NAMES[S.layout], -1);
        settings_changed();
      }
      return;
    case BTN_PAD_MODE:
      // Shift + Pad Mode: learn mode. Quick tap: cycle GM -> HPD-15 -> Custom.
      // Hold + pad: pick one of the 16 Custom layouts (layout_pad).
      if (down) {
        padmode_used = shift;
        padmode_learn = shift;
        padmode_down_ms = millis();
        if (shift) set_learn(!learn_mode);
        lights_dirty = true;
      } else {
        lights_dirty = true;  // drop the layout overview
        if (padmode_used || millis() - padmode_down_ms >= 400) return;  // held to look or pick
        if (learn_mode) set_learn(false);
        release_all();
        S.layout = (S.layout == LAY_DRUMS) ? LAY_HPD : (S.layout == LAY_HPD) ? LAY_CUSTOM : LAY_DRUMS;
        char m[24];
        snprintf(m, sizeof m, "Layout %s", layout_name());
        ev(m, "Pad layout", layout_name(), -1);
        settings_changed();
      }
      return;
    case BTN_PITCH:
    case BTN_MOD:
      if (down) {
        uint8_t m = (b == BTN_PITCH) ? STRIP_BEND : STRIP_CC;
        if (m != S.strip_mode) {
          if (strip_touched && S.strip_mode == STRIP_BEND) send_bend(8192);
          strip_touched = false;
          S.strip_mode = m;
          settings_changed();
        }
        char t[24];
        snprintf(t, sizeof t, "Strip: %s", STRIP_NAMES[m]);
        ev(t, "Touch strip", STRIP_NAMES[m], -1);
      }
      return;
    case BTN_TAP:
      if (down) tap_tempo();
      return;
    case BTN_LOCK:  // hold + pad: lock a note on / off. Shift + Lock: release them all
      if (down && shift) latch_release_all();
      lights_dirty = true;
      return;
    case BTN_STEP:
      if (down) {
        release_all();
        step_mode = !step_mode;
        int tn = pad_note(pad_pos(S.sel_track));
        char nn[6] = "-";
        if (tn >= 0) note_name(tn, nn, sizeof nn);
        if (step_mode && !(seq_running && seq_follow)) step_page = 0;
        ev(step_mode ? "Step mode" : "Play mode", step_mode ? "Step mode: pads are steps" : "Play mode",
           step_mode ? nn : "Pads", -1);
      }
      return;
    case BTN_PLAY:
      if (down) { if (seq_running) seq_stop(); else seq_start(); }
      return;
    case BTN_STOP:
      if (down && seq_running) seq_stop();
      return;
    case BTN_REC:
      if (down && shift) {  // Shift + Rec: record quantize on / off
        S.rec_quant = !S.rec_quant;
        settings_changed();
        ev(S.rec_quant ? "Quantize on" : "Quantize off", "Rec quantize",
           S.rec_quant ? "On" : "Off", -1);
        return;
      }
      if (down) {
        seq_rec = !seq_rec;
        if (seq_rec && !seq_running) seq_start();
        ev(seq_rec ? "Recording" : "Record off", "Sequencer", seq_rec ? "Recording" : "Playing", -1);
      }
      return;
    case BTN_RESTART:
      if (down && seq_running && !ext_active()) {
        clock_tick = -1;
        seq_next = 0;
        pending_step = -1;
        int_next_tick_us = micros();
        if (clock_out_active()) send_realtime(0xFA);  // restart followers at beat 1 too
        ev("Restart", "Sequencer", "Step 1", -1);
      }
      return;
    case BTN_ERASE:
      if (down && shift) {  // Shift + Erase: clear the whole pattern
        seq_all_off();
        memset(CP().vel, 0, sizeof CP().vel);
        memset(CP().off, 0, sizeof CP().off);
        memset(CP().len, 0, sizeof CP().len);
        ev("Pattern cleared", "Sequencer", "Cleared", -1);
        pattern_changed();
      }
      return;
    case BTN_SELECT:
      return;
    case BTN_PATTERN:
      if (down) {
        char m[24], l[40], b[16];
        snprintf(m, sizeof m, "Pattern %d, %d steps", S.cur_pattern + 1, pat_len());
        snprintf(l, sizeof l, "Pattern + pad: choose, + Shift: copy");
        snprintf(b, sizeof b, "P%d  %d", S.cur_pattern + 1, pat_len());
        ev(m, l, b, -1);
      }
      ui_dirty = true;
      return;
    case BTN_DUPLICATE:  // with Pattern held: double the pattern (copy its steps after it)
      if (down && btn_down[BTN_PATTERN]) {
        int len = pat_len();
        if (len * 2 > MAX_STEPS) {
          ev("Max 64 steps", "Can't double: max 64 steps", "64", -1);
          ui_dirty = true;
        } else {
          for (int t = 0; t < 16; t++) {
            memcpy(&CP().vel[t][len], &CP().vel[t][0], len);
            memcpy(&CP().off[t][len], &CP().off[t][0], len);
            memcpy(&CP().len[t][len], &CP().len[t][0], len * sizeof CP().len[t][0]);
          }
          set_length(len * 2);
        }
      }
      return;
    case BTN_FOLLOW:  // step mode page follows the playhead
      if (down) {
        seq_follow = !seq_follow;
        ev(seq_follow ? "Follow on" : "Follow off", "Step page follows playhead", seq_follow ? "On" : "Off", -1);
        ui_dirty = true;
      }
      return;
    case BTN_SWING:  // hold and turn the encoder
      if (down) {
        char b2[16];
        if (S.swing == 50) snprintf(b2, sizeof b2, "Off");
        else snprintf(b2, sizeof b2, "%d%%", S.swing);
        ev("Swing: turn knob", "Swing (hold + turn)", b2, -1);
      }
      return;
    case BTN_TEMPO:  // hold and turn the encoder
      if (down && !tempo_is_external()) {
        char b2[16];
        snprintf(b2, sizeof b2, "%d BPM", S.bpm);
        ev("Tempo: turn knob", "Tempo (hold + turn)", b2, -1);
      }
      return;
    case BTN_FIXED_VEL:
      if (down) {
        S.fixed_vel_on ^= 1;
        char m[24], b[16];
        snprintf(m, sizeof m, "Fixed vel %s", S.fixed_vel_on ? "on" : "off");
        if (S.fixed_vel_on) snprintf(b, sizeof b, "On (%d)", S.fixed_vel);
        else snprintf(b, sizeof b, "Off");
        ev(m, "Fixed velocity", b, -1);
        settings_changed();
      }
      return;
    case BTN_CHORDS:
      // Quick tap: Chords mode on / off. Held + turn: chord type (Shift: inversion).
      lights_dirty = true;
      ui_dirty = true;
      if (down) {
        chords_used = false;
        chords_down_ms = millis();
      } else if (!chords_used && millis() - chords_down_ms < 400) {
        S.chords = !S.chords;
        ev(S.chords ? "Chords on" : "Chords off", "Chords", S.chords ? "On" : "Off", -1);
        settings_changed();
      }
      return;
    case BTN_MUTE:
    case BTN_SOLO:
      // Held + pad: mute / solo a sound (seq_pad). Shift + button: clear them all.
      lights_dirty = true;
      ui_dirty = true;
      if (down && shift) {
        if (b == BTN_MUTE) seq_mute = 0;
        else seq_solo = 0;
        ev(b == BTN_MUTE ? "All unmuted" : "Solo off", "Sequencer", b == BTN_MUTE ? "All unmuted" : "Solo off", -1);
      }
      return;
    default:
      break;
  }

  if (b < NUM_LIT_BUTTONS && BUTTON_CC[b] >= 0 && S.button_ccs) {
    send_cc((uint8_t)BUTTON_CC[b], down ? 127 : 0);
    if (down) ev_cc((uint8_t)BUTTON_CC[b], 127, BUTTON_NAMES[b]);
  }
}

void buttons_event(const uint8_t *r) {
  for (int i = 0; i < 6; i++) {
    uint8_t now = r[BTN_REPORT_FIRST_BYTE + i];
    uint8_t changed = now ^ btn_prev[i];
    btn_prev[i] = now;
    for (int j = 0; j < 8 && changed; j++) {
      if (!(changed & (1u << j))) continue;
      int b = i * 8 + j;
      if (b < BTN_COUNT) on_button((uint8_t)b, now & (1u << j));
    }
  }
}

void on_encoder(int d) {
  if (ENCODER_REVERSE) d = -d;
  ui_dirty = true;
  if (help_open) {
    help_scroll(d);
    return;
  }
  if (menu_open) {
    menu_sel = ((menu_sel + d) % M_COUNT + M_COUNT) % M_COUNT;
    return;
  }
  if (learn_mode && !menu_open) {  // learn: the selected pad's note (Shift: its channel)
    if (shift) learn_set_ch((int)S.custom_ch[learn_pos] + d);
    else learn_set((int)S.custom[learn_pos] + d, true);
    return;
  }
  if (step_mode && step_hold >= 0) {  // hold a step + turn: its note length
    step_turn(d);
    return;
  }
  if (btn_down[BTN_PATTERN]) {  // Pattern + turn: length in bars (Shift: single steps)
    int len = pat_len();
    if (shift) set_length(len + d);
    else set_length(d > 0 ? (len / 16 + 1) * 16 : ((len - 1) / 16) * 16);
    return;
  }
  if (btn_down[BTN_CHORDS]) {  // Chords + turn: chord type (Shift: inversion); turns Chords on
    chords_used = true;
    S.chords = 1;
    char m[24], b2[16];
    int step = d > 0 ? 1 : -1;
    if (shift) {
      S.chord_inv = (uint8_t)clampv((int)S.chord_inv + step, 0, 3);
      snprintf(m, sizeof m, "Chords: %s", INV_NAMES[S.chord_inv]);
      snprintf(b2, sizeof b2, "%s", INV_NAMES[S.chord_inv]);
    } else if (is_scale_layout()) {
      S.chord_s = (uint8_t)clampv((int)S.chord_s + step, 0, CK_COUNT - 1);
      snprintf(m, sizeof m, "Chords: %s", CK_NAMES[S.chord_s]);
      snprintf(b2, sizeof b2, "%s", CK_NAMES[S.chord_s]);
    } else {
      S.chord_q = (uint8_t)clampv((int)S.chord_q + step, 0, CQ_COUNT - 1);
      snprintf(m, sizeof m, "Chords: %s", CQ_NAMES[S.chord_q]);
      snprintf(b2, sizeof b2, "%s", CQ_NAMES[S.chord_q]);
    }
    ev(m, "Chords", b2, -1);
    settings_changed();
    lights_dirty = true;
    return;
  }
  if (btn_down[BTN_SWING]) {  // Swing + turn
    S.swing = (uint8_t)clampv((int)S.swing + d, 50, 75);
    char m[24], b2[16];
    snprintf(m, sizeof m, "Swing %d%%", S.swing);
    if (S.swing == 50) snprintf(b2, sizeof b2, "Off");
    else snprintf(b2, sizeof b2, "%d%%", S.swing);
    ev(m, "Swing", b2, (S.swing - 50) * 127 / 25);
    settings_changed();
    return;
  }
  if (nr_held) {  // Note Repeat + turn: rate
    nr_used = true;
    set_rate((int)S.rep_rate + (d > 0 ? 1 : -1));
    return;
  }
  if (btn_down[BTN_TEMPO]) {  // Tempo + turn: BPM (Shift: steps of 5)
    if (tempo_is_external()) return;
    set_bpm((int)S.bpm + d * (shift ? 5 : 1), "Tempo");
    return;
  }
  if (shift) {  // Shift + turn: MIDI channel
    release_all();
    S.channel = (uint8_t)clampv((int)S.channel + d, 0, 15);
    char m[24], b2[8];
    snprintf(m, sizeof m, "Channel %d", S.channel + 1);
    snprintf(b2, sizeof b2, "%d", S.channel + 1);
    ev(m, "MIDI channel", b2, -1);
    settings_changed();
    return;
  }
  pending_program = clampv(pending_program + d, 0, 127);
}

void encoder_event(uint8_t v) {
  if (!enc_init) { enc_last = v; enc_init = true; return; }
  if (v > 15) enc_mod = 256;
  int d = (int)v - (int)enc_last;
  enc_last = v;
  d = ((d % enc_mod) + enc_mod + enc_mod / 2) % enc_mod - enc_mod / 2;  // shortest way round
  if (d) on_encoder(d);
}

// =============================================================================
// Reports from the Mikro
// =============================================================================

void handle_report(const uint8_t *r, uint16_t len) {
  if (r[0] == RID_BUTTONS && len > STRIP_BYTE) {
    buttons_event(r);
    encoder_event(r[ENCODER_BYTE]);
    strip_event(r[STRIP_BYTE]);
  } else if (r[0] == RID_PADS) {
    for (uint16_t i = 1; i + 2 < len; i += 3) {
      uint8_t idx = r[i];
      uint8_t evt = r[i + 1] & 0xf0;
      uint16_t val = (uint16_t)((r[i + 1] & 0x0f) << 8) | r[i + 2];
      if (i > 1 && idx == 0 && evt == 0 && val == 0) break;  // end of list
      pad_event(idx, evt, val);
    }
  }
#if PAD_DEBUG
  else {
    dbg_printf("report 0x%02x len %u", r[0], len);
  }
#endif
}

// =============================================================================
// LEDs and screen
// =============================================================================

void render_lights() {
  lights[0] = RID_LIGHTS;
  uint8_t *L = lights + 1;
  memset(L, 0, LIGHT_BYTES);

  // Buttons: dim = does something, normal = active state, bright = held down.
  for (int b = 0; b < NUM_LIT_BUTTONS; b++) {
    uint8_t br = (BUTTON_CC[b] >= 0 && S.button_ccs) ? B_DIM : B_OFF;
    switch (b) {
      case BTN_SHIFT: br = B_DIM; break;
      case BTN_LOCK: br = any_latched() ? B_NORMAL : B_DIM; break;
      case BTN_STAR: br = help_open ? B_NORMAL : B_DIM; break;
      case BTN_MASCHINE: br = menu_open ? B_NORMAL : B_DIM; break;
      case BTN_LEFT:
      case BTN_RIGHT: br = (menu_open || !is_drum_layout(S.layout) || S.layout == LAY_CUSTOM) ? B_NORMAL : B_DIM; break;
      case BTN_KEYBOARD: br = !is_drum_layout(S.layout) ? B_NORMAL : B_DIM; break;
      case BTN_PAD_MODE: br = learn_mode ? (beat_led ? B_BRIGHT : B_NORMAL) : is_drum_layout(S.layout) ? B_NORMAL : B_DIM; break;
      case BTN_PITCH: br = (S.strip_mode == STRIP_BEND) ? B_NORMAL : B_DIM; break;
      case BTN_MOD: br = (S.strip_mode == STRIP_CC) ? B_NORMAL : B_DIM; break;
      case BTN_FIXED_VEL: br = S.fixed_vel_on ? B_NORMAL : B_DIM; break;
      case BTN_NOTE_REPEAT: br = nr_latched ? B_NORMAL : B_DIM; break;
      case BTN_TEMPO: br = B_DIM; break;
      case BTN_TAP: br = ((repeat_active() || seq_running) && beat_led) ? B_BRIGHT : B_DIM; break;
      case BTN_STEP: br = step_mode ? B_NORMAL : B_DIM; break;
      case BTN_PLAY: br = seq_running ? (beat_led ? B_BRIGHT : B_NORMAL) : B_DIM; break;
      case BTN_REC: br = seq_rec ? B_BRIGHT : B_DIM; break;
      case BTN_STOP: case BTN_RESTART: case BTN_ERASE: case BTN_SELECT: br = B_DIM; break;
      case BTN_PATTERN: br = B_DIM; break;
      case BTN_DUPLICATE: br = btn_down[BTN_PATTERN] ? B_NORMAL : B_DIM; break;
      case BTN_FOLLOW: br = seq_follow ? B_NORMAL : B_DIM; break;
      case BTN_SWING: br = S.swing > 50 ? B_NORMAL : B_DIM; break;
      case BTN_MUTE: br = seq_mute ? B_NORMAL : B_DIM; break;
      case BTN_CHORDS: br = chords_apply() ? B_BRIGHT : S.chords ? B_NORMAL : B_DIM; break;
      case BTN_SOLO: br = seq_solo ? B_NORMAL : B_DIM; break;
      default: break;
    }
    if (btn_down[b] && br != B_OFF) br = B_BRIGHT;
    L[b] = br;
  }

  // Pads: dim in the pad colour, root notes in white, bright while held.
  uint8_t root_col = (S.pad_color == C_WHITE) ? C_YELLOW : C_WHITE;
  for (int i = 0; i < 16; i++) {
    int n = pad_note(i);
    if (n < 0) continue;
    uint8_t col = S.pad_color;
    if (!is_drum_layout(S.layout) && (n % 12) == (S.root % 12)) col = root_col;
    // HPD-15: colour by pad set, like the rings on the instrument
    if (S.layout == LAY_HPD) {
      static const uint8_t SET_COL[4] = {0, C_ORANGE, C_GREEN, C_RED};
      uint8_t set = HPD15_SET[pad_pos(i)];
      col = set ? SET_COL[set] : S.pad_color;
    }
    if (S.layout == LAY_CUSTOM && S.custom_ch[pad_pos(i)]) col = CHAN_COL[S.custom_ch[pad_pos(i)] - 1];
    if (learn_mode && pad_pos(i) == learn_pos) col = root_col;
    // Bright while the note sounds; during note repeat a held pad drops to
    // half brightness between hits, so you can see the repeats.
    uint8_t br = (pads[i].sounding || seq_sounding[pad_pos(i)]) ? 3 : (pads[i].on ? 1 : 0);
    L[LIGHT_PAD_OFS + i] = (uint8_t)((col << 2) | br);
  }

  // Step mode: pads are the 16 steps of the selected sound. Filled steps in the
  // pad colour, empty ones dark except the first of each beat, playhead white.
  if (step_mode) {
    uint64_t tails = tail_mask();
    for (int i = 0; i < 16; i++) {
      int st = step_page * 16 + i;
      uint8_t byte = 0;
      if (st < pat_len()) {
        uint8_t v = CP().vel[S.sel_track][st];
        if (v) byte = (uint8_t)((S.pad_color << 2) | (v >= 100 ? 3 : v >= 50 ? 2 : 1));
        else if (tails & (1ULL << st)) byte = (uint8_t)(root_col << 2);  // a long note goes on
        else if (i % 4 == 0) byte = (uint8_t)(S.pad_color << 2);
        if (seq_running && st == seq_step) byte = (uint8_t)((root_col << 2) | 3);
      }
      L[LIGHT_PAD_OFS + i] = byte;
    }
  }

  // Holding Pattern: pads are the 16 patterns. Current white, queued orange,
  // ones with notes in the pad colour, empty ones off.
  if (btn_down[BTN_PATTERN]) {
    for (int i = 0; i < 16; i++) {
      uint8_t byte = pattern_has_notes(i) ? (uint8_t)(S.pad_color << 2) : 0;
      if (i == queued_pattern) byte = (uint8_t)((C_ORANGE << 2) | 3);
      if (i == S.cur_pattern) byte = (uint8_t)((root_col << 2) | 3);
      L[LIGHT_PAD_OFS + i] = byte;
    }
  }

  // Holding Mute / Solo: pads are the sequencer's sounds. Mute: muted red, others in
  // the pad colour (brighter if they have steps). Solo: soloed white.
  if (btn_down[BTN_MUTE] || btn_down[BTN_SOLO]) {
    bool solo = btn_down[BTN_SOLO] && !btn_down[BTN_MUTE];
    for (int i = 0; i < 16; i++) {
      int t = pad_pos(i);
      bool steps = false;
      for (int s2 = 0; s2 < pat_len() && !steps; s2++) steps = CP().vel[t][s2] != 0;
      uint8_t byte = (uint8_t)((S.pad_color << 2) | (steps ? 2 : 0));
      if (!solo && (seq_mute & (1u << t))) byte = (uint8_t)((C_RED << 2) | 1);
      if (solo && (seq_solo & (1u << t))) byte = (uint8_t)((root_col << 2) | 3);
      L[LIGHT_PAD_OFS + i] = byte;
    }
  }

  // Holding Pad Mode: pads are the 16 Custom layouts (numbered as printed).
  // Current white, saved ones in the pad colour, empty ones off.
  if (btn_down[BTN_PAD_MODE] && !padmode_learn) {
    for (int i = 0; i < 16; i++) {
      int sl = pad_pos(i);
      uint8_t byte = layout_used(sl) ? (uint8_t)(S.pad_color << 2) : 0;
      if (sl == S.custom_slot) byte = (uint8_t)((root_col << 2) | 3);
      L[LIGHT_PAD_OFS + i] = byte;
    }
  }

  // Touch strip
  uint8_t *T = L + LIGHT_STRIP_OFS;
  if (step_mode && pat_len() > 16 && !nr_held) {  // pages of a long pattern; current one bright
    int pages = (pat_len() + 15) / 16;
    int play_page = seq_running ? seq_step / 16 : -1;
    for (int pg = 0; pg < pages; pg++) {
      int lo = pg * STRIP_LEDS / pages, hi = (pg + 1) * STRIP_LEDS / pages;
      for (int i = lo; i < hi - 1; i++)
        T[i] = (pg == step_page) ? B_BRIGHT : (pg == play_page ? B_NORMAL : B_DIM);
    }
  } else if (nr_held) {  // rate picker: a dim mark per rate, the chosen one bright
    for (int r = 0; r < NUM_RATES; r++) {
      int lo = r * STRIP_LEDS / NUM_RATES, hi = (r + 1) * STRIP_LEDS / NUM_RATES;
      for (int i = lo; i < hi; i++) T[i] = (r == S.rep_rate) ? B_BRIGHT : (i == lo ? B_DIM : B_OFF);
    }
  } else if (S.strip_mode == STRIP_BEND) {
    int centre = STRIP_LEDS / 2;
    int pos = (int)((uint32_t)bend_val * (STRIP_LEDS - 1) / 16383);
    int lo = pos < centre ? pos : centre, hi = pos < centre ? centre : pos;
    for (int i = lo; i <= hi; i++) T[i] = B_NORMAL;
    T[centre] = B_BRIGHT;
  } else {
    int lit = (strip_cc_val * STRIP_LEDS + 63) / 127;
    for (int i = 0; i < lit; i++) T[i] = (i == lit - 1) ? B_BRIGHT : B_DIM;
  }
}

void draw_screen() {
  scr.fillScreen(0);
  scr.setTextSize(1);
  scr.setTextWrap(false);
  char buf[32], val[24];

  if (help_open) {  // title, then three lines; the encoder scrolls
    const char *ln[3] = {};
    int n = help_lines(ln, help_top, 3);
    scr.fillRect(0, 0, SCREEN_W, 8, 1);
    scr.setTextColor(0);
    scr.setCursor(1, 0);
    const char *what = help_btn == HELP_ALL ? help_ctx_name() : help_name;
    if (n > 3) snprintf(buf, sizeof buf, "HELP %.12s %u/%u", what, (uint8_t)(help_top + 1), (uint8_t)n);
    else snprintf(buf, sizeof buf, "HELP %.12s", what);
    scr.print(buf);
    scr.setTextColor(1);
    for (int i = 0; i < 3; i++) {
      if (!ln[i]) break;
      scr.setCursor(0, 9 + i * 8);
      scr.print(ln[i]);
    }
    return;
  }

  if (menu_open) {
    scr.fillRect(0, 0, SCREEN_W, 9, 1);
    scr.setTextColor(0);
    scr.setCursor(1, 1);
    if (menu_sel == M_PAD_IN_CH) snprintf(buf, sizeof buf, "</>=last Sh+</>=1st");
    else snprintf(buf, sizeof buf, "SETUP %d/%d  </> chg", menu_sel + 1, M_COUNT);
    scr.print(buf);
    scr.setTextColor(1);
    scr.setCursor(0, 12);
    scr.print(MENU_NAMES[menu_sel]);
    menu_value_text(menu_sel, val, sizeof val);
    scr.setCursor(8, 23);
    scr.print("> ");
    scr.print(val);
    return;
  }

  if (btn_down[BTN_CHORDS]) {  // chords overview
    scr.fillRect(0, 0, SCREEN_W, 8, 1);
    scr.setTextColor(0);
    scr.setCursor(1, 0);
    scr.print(S.chords ? "CHORDS ON" : "CHORDS OFF");
    scr.setTextColor(1);
    scr.setCursor(0, 12);
    if (S.layout == LAY_DRUMS || S.layout == LAY_HPD) scr.print("not in drum layouts");
    else {
      snprintf(buf, sizeof buf, "%s  %s", is_scale_layout() ? CK_NAMES[S.chord_s] : CQ_NAMES[S.chord_q],
               INV_NAMES[S.chord_inv]);
      scr.print(buf);
    }
    scr.setCursor(0, 23);
    scr.print("turn=type sh=inv");
    return;
  }

  if (btn_down[BTN_MUTE] || btn_down[BTN_SOLO]) {  // mute / solo overview, pads as printed
    bool solo = btn_down[BTN_SOLO] && !btn_down[BTN_MUTE];
    uint16_t mask = solo ? seq_solo : seq_mute;
    scr.fillRect(0, 0, SCREEN_W, 8, 1);
    scr.setTextColor(0);
    scr.setCursor(1, 0);
    scr.print(solo ? "SOLO" : "MUTE");
    for (int i = 0; i < 16; i++) {
      int x = i * 8 + 1;
      if (mask & (1u << i)) scr.fillRect(x, 11, 6, 6, 1);
      else scr.drawRect(x, 11, 6, 6, 1);
    }
    scr.setTextColor(1);
    scr.setCursor(0, 23);
    scr.print("pad=toggle sh=clear");
    return;
  }

  if (btn_down[BTN_PAD_MODE] && !padmode_learn) {  // Custom layout overview
    scr.fillRect(0, 0, SCREEN_W, 8, 1);
    scr.setTextColor(0);
    scr.setCursor(1, 0);
    snprintf(buf, sizeof buf, "CUSTOM LAYOUT %d", S.custom_slot + 1);
    scr.print(buf);
    for (int i = 0; i < NUM_LAYOUTS; i++) {
      int x = i * 8 + 1;
      if (layout_used(i)) scr.fillRect(x, 11, 6, 6, 1);
      else scr.drawRect(x, 11, 6, 6, 1);
      if (i == S.custom_slot) scr.drawFastHLine(x - 1, 19, 8, 1);
    }
    scr.setTextColor(1);
    scr.setCursor(0, 23);
    scr.print(shift ? "pad=copy here" : "pad=pick  tap=cycle");
    return;
  }

  if (btn_down[BTN_PATTERN]) {  // pattern overview
    scr.fillRect(0, 0, SCREEN_W, 8, 1);
    scr.setTextColor(0);
    scr.setCursor(1, 0);
    snprintf(buf, sizeof buf, "PATTERN %d  %d steps", S.cur_pattern + 1, pat_len());
    scr.print(buf);
    for (int i = 0; i < NUM_PATTERNS; i++) {
      int x = i * 8 + 1;
      if (pattern_has_notes(i)) scr.fillRect(x, 11, 6, 6, 1);
      else scr.drawRect(x, 11, 6, 6, 1);
      if (i == S.cur_pattern) scr.drawFastHLine(x - 1, 19, 8, 1);
      if (i == queued_pattern) scr.drawFastHLine(x + 1, 20, 4, 1);
    }
    scr.setTextColor(1);
    scr.setCursor(0, 23);
    scr.print(shift ? "pad=copy here" : "pad=pick Dup=double");
    return;
  }

  if (step_mode) {
    int tn = pad_note(pad_pos(S.sel_track));
    char nn[6] = "-";
    if (tn >= 0) note_name(tn, nn, sizeof nn);
    int pages = (pat_len() + 15) / 16;
    scr.fillRect(0, 0, SCREEN_W, 8, 1);
    scr.setTextColor(0);
    scr.setCursor(1, 0);
    char title[48];
    snprintf(title, sizeof title, "STEP %s P%d pg%d/%d%s", nn, S.cur_pattern + 1, step_page + 1, pages,
             seq_running ? (seq_rec ? " R" : " >") : "");
    scr.print(title);
    // 16 cells: filled = step on, dot = off, line under the playhead; a long note
    // continues as a line through the cells it reaches into
    uint64_t tails = tail_mask();
    for (int i = 0; i < 16; i++) {
      int st = step_page * 16 + i, x = i * 8 + 1;
      if (st >= pat_len()) continue;
      if (CP().vel[S.sel_track][st]) scr.fillRect(x, 11, 6, 6, 1);
      else if (tails & (1ULL << st)) scr.fillRect(x - 2, 13, 8, 2, 1);
      else if (i % 4 == 0) scr.drawRect(x, 11, 6, 6, 1);
      else scr.drawPixel(x + 2, 14, 1);
      if (seq_running && st == seq_step) scr.drawFastHLine(x - 1, 19, 8, 1);
    }
    scr.setTextColor(1);
    scr.setCursor(0, 23);
    scr.print(last_event);
    return;
  }

  // Title bar: channel, layout, root
  scr.fillRect(0, 0, SCREEN_W, 8, 1);
  scr.setTextColor(0);
  scr.setCursor(1, 0);
  if (S.layout == LAY_DRUMS) {
    snprintf(buf, sizeof buf, "CH%-2d Drums (GM)", S.channel + 1);
  } else if (is_drum_layout(S.layout)) {
    snprintf(buf, sizeof buf, "CH%-2d %s%s", S.channel + 1, layout_name(), learn_mode ? " LEARN" : "");
  } else {
    note_name(S.root, val, sizeof val);
    snprintf(buf, sizeof buf, "CH%-2d %s %s", S.channel + 1, LAYOUT_NAMES[S.layout], val);
  }
  scr.print(buf);

  // Three text lines at y = 9, 17, 25 (the 5x7 font fits; descenders of the
  // last line fall off the bottom, which is fine)
  scr.setTextColor(1);
  scr.setCursor(0, 9);
  if (repeat_active())
    snprintf(buf, sizeof buf, "%s %s %d%s", nr_latched ? "Rpt lock" : "Repeat", REPEAT_RATES[S.rep_rate].name,
             (int)lroundf(shown_bpm), ext_active() ? "USB" : "BPM");
  else if (S.fixed_vel_on) snprintf(buf, sizeof buf, "Vel =%d AT %s", S.fixed_vel, AT_NAMES[S.aftertouch]);
  else snprintf(buf, sizeof buf, "Vel %s AT %s", VEL_NAMES[S.vel_curve], AT_NAMES[S.aftertouch]);
  scr.print(buf);

  scr.setCursor(0, 17);
  scr.print(last_event);

  // Pressure meter in the free columns at the right edge (text ends at x 125)
  if (shown_at_meter >= 0) {
    int h = 1 + shown_at_meter * 3;
    scr.fillRect(SCREEN_W - 2, SCREEN_H - h, 2, h, 1);
  }

  scr.setCursor(0, 25);
  if (seq_running) snprintf(buf, sizeof buf, "P%d %02d/%d %s", S.cur_pattern + 1, seq_step + 1, pat_len(), seq_rec ? "REC" : "play");
  else if (pending_program != sent_program) snprintf(buf, sizeof buf, "Prog %d? push=send", pending_program);
  else snprintf(buf, sizeof buf, "Prog %d", pending_program);
  scr.print(buf);
}

// Content for the Pico Display Pack (drawn on core 0 by display_pack.cpp)
void update_pressure_display() {
  int a = -1;
  if (S.aftertouch != AT_OFF)
    for (auto &p : pads)
      if (p.on && (int)p.at > a) a = p.at;
  if (a != shown_at) {
    shown_at = (int16_t)a;
    screen_dirty = true;
  }
  int8_t lvl = (int8_t)(a < 0 ? -1 : a * 8 / 128);
  uint32_t now = millis();
  if (lvl != shown_at_meter && (lvl < 0 || now - at_meter_ms >= AT_METER_MS)) {  // hide at once
    shown_at_meter = lvl;
    at_meter_ms = now;
    screen_dirty = true;
  }
}

void build_model(UiModel &m, bool connected) {
  memset(&m, 0, sizeof m);
  m.at = -1;  // pressure only on the main view (set at the end)
  m.accent = S.pad_color;
  m.menu = menu_open && connected;
  char val[24];

  if (!connected) {
    snprintf(m.header, sizeof m.header, "Myschine");
    snprintf(m.label, sizeof m.label, "Waiting for the Mikro");
    snprintf(m.big, sizeof m.big, "Plug in");
    m.bar = -1;
    snprintf(m.status, sizeof m.status, "MIDI channel %d", S.channel + 1);
    snprintf(m.footer, sizeof m.footer, "USB-A socket: GP%d / GP%d", (int)PIN_USB_HOST_DP, (int)PIN_USB_HOST_DP + 1);
    return;
  }

  if (help_open) {  // up to six lines, from the Mikro's first line (or the last six)
    int n = help_lines(nullptr, 0, 0);
    int top = help_top + HELP_PACK_LINES > n ? n - HELP_PACK_LINES : help_top;
    if (top < 0) top = 0;
    const char *ln[HELP_PACK_LINES] = {};
    help_lines(ln, top, HELP_PACK_LINES);
    m.help = true;
    m.menu = false;
    for (int i = 0; i < HELP_PACK_LINES; i++)
      if (ln[i]) snprintf(m.help_lines[i], sizeof m.help_lines[i], "%s", ln[i]);
    const char *what = help_btn == HELP_ALL ? help_ctx_name() : help_name;
    if (n > HELP_PACK_LINES)
      snprintf(m.header, sizeof m.header, "HELP   %.12s   %u-%u / %u", what, (uint8_t)(top + 1),
               (uint8_t)(top + HELP_PACK_LINES), (uint8_t)n);
    else snprintf(m.header, sizeof m.header, "HELP   %.12s", what);
    return;
  }

  if (m.menu) {
    snprintf(m.header, sizeof m.header, "Settings   %d / %d", menu_sel + 1, M_COUNT);
    snprintf(m.label, sizeof m.label, "%s", MENU_NAMES[menu_sel]);
    menu_value_text(menu_sel, val, sizeof val);
    if (menu_sel == M_RESET) snprintf(val, sizeof val, "Right / X");
    snprintf(m.big, sizeof m.big, "%s", val);
    m.bar = -1;
    snprintf(m.status, sizeof m.status, "Next: %s", MENU_NAMES[(menu_sel + 1) % M_COUNT]);
    if (menu_sel == M_PAD_IN_CH) snprintf(m.footer, sizeof m.footer, "L/R: last ch  Shift+L/R: first");
    else snprintf(m.footer, sizeof m.footer, "L/R, X/Y change   A done");
    return;
  }

  if (btn_down[BTN_CHORDS]) {  // chords: type and inversion
    snprintf(m.header, sizeof m.header, "CHORDS    %s", S.chords ? "On" : "Off");
    if (S.layout == LAY_DRUMS || S.layout == LAY_HPD) {
      snprintf(m.label, sizeof m.label, "Not in drum layouts");
      snprintf(m.big, sizeof m.big, "-");
    } else {
      snprintf(m.label, sizeof m.label, "%s", is_scale_layout() ? "In the key" : "Same shape on every pad");
      snprintf(m.big, sizeof m.big, "%s", is_scale_layout() ? CK_NAMES[S.chord_s] : CQ_NAMES[S.chord_q]);
    }
    m.bar = -1;
    snprintf(m.status, sizeof m.status, "%s   Tap: on / off", INV_NAMES[S.chord_inv]);
    snprintf(m.footer, sizeof m.footer, "Turn: type  Shift+turn: inv");
    return;
  }

  if (btn_down[BTN_MUTE] || btn_down[BTN_SOLO]) {  // mute / solo: one cell per sound
    bool solo = btn_down[BTN_SOLO] && !btn_down[BTN_MUTE];
    uint16_t mask = solo ? seq_solo : seq_mute;
    int count = 0;
    for (int i = 0; i < 16; i++) count += (mask >> i) & 1;
    snprintf(m.header, sizeof m.header, "%s", solo ? "SOLO" : "MUTE");
    snprintf(m.label, sizeof m.label, "%s", solo ? "Pad: solo / unsolo" : "Pad: mute / unmute");
    m.grid = true;
    m.grid_len = 16;
    m.playhead = -1;
    for (int i = 0; i < 16; i++) m.vel[i] = (mask & (1u << i)) ? 90 : 0;
    m.bar = -1;
    snprintf(m.status, sizeof m.status, "%d %s", count, solo ? "soloed" : "muted");
    snprintf(m.footer, sizeof m.footer, "Shift + %s: clear all", solo ? "Solo" : "Mute");
    return;
  }

  if (btn_down[BTN_PAD_MODE] && !padmode_learn) {  // Custom layouts: one cell each
    snprintf(m.header, sizeof m.header, "LAYOUTS    Custom %d", S.custom_slot + 1);
    snprintf(m.label, sizeof m.label, "%s", shift ? "Pad: copy this layout there" : "Pad: choose a layout");
    m.grid = true;
    m.grid_len = NUM_LAYOUTS;
    m.playhead = (int8_t)S.custom_slot;
    for (int i = 0; i < NUM_LAYOUTS; i++) m.vel[i] = layout_used(i) ? 90 : 0;
    m.bar = -1;
    snprintf(m.status, sizeof m.status, "Empty pad: copy of current");
    snprintf(m.footer, sizeof m.footer, "Shift + pad: copy to pad");
    return;
  }

  if (btn_down[BTN_PATTERN]) {  // pattern overview: one cell per pattern
    snprintf(m.header, sizeof m.header, "PATTERNS  P%d  %d steps", S.cur_pattern + 1, pat_len());
    snprintf(m.label, sizeof m.label, "%s", shift ? "Pad: copy this pattern there" : "Pad: choose   Dup: double");
    m.grid = true;
    m.grid_len = NUM_PATTERNS;
    m.playhead = (int8_t)S.cur_pattern;
    for (int i = 0; i < NUM_PATTERNS; i++) m.vel[i] = pattern_has_notes(i) ? 90 : 0;
    m.bar = -1;
    if (queued_pattern >= 0) snprintf(m.status, sizeof m.status, "Next: pattern %d", queued_pattern + 1);
    else snprintf(m.status, sizeof m.status, "Turn: length (Shift: by step)");
    snprintf(m.footer, sizeof m.footer, "Shift + pad: copy to pad");
    return;
  }

  if (step_mode) {
    int tn = pad_note(pad_pos(S.sel_track));
    char nn[6] = "-";
    if (tn >= 0) note_name(tn, nn, sizeof nn);
    int pages = (pat_len() + 15) / 16;
    snprintf(m.header, sizeof m.header, "STEP    %s    P%d    %d/%d", nn, S.cur_pattern + 1, step_page + 1, pages);
    snprintf(m.label, sizeof m.label, "%s", ev_label);
    m.grid = true;
    m.grid_len = (int8_t)clampv(pat_len() - step_page * 16, 0, 16);
    int ph = seq_step - step_page * 16;
    m.playhead = (seq_running && ph >= 0 && ph < 16) ? (int8_t)ph : (int8_t)-1;
    memcpy(m.vel, &CP().vel[S.sel_track][step_page * 16], 16);
    m.tail = (uint16_t)(tail_mask() >> (step_page * 16));
    m.bar = -1;
    if (seq_running)
      snprintf(m.status, sizeof m.status, "%s  %d / %d", seq_rec ? "Recording" : "Playing", seq_step + 1, pat_len());
    else snprintf(m.status, sizeof m.status, "Stopped   Play to start");
    if (pages > 1) snprintf(m.footer, sizeof m.footer, "Left/Right: page   Follow: %s", seq_follow ? "on" : "off");
    else snprintf(m.footer, sizeof m.footer, "Select + pad: other sound");
    return;
  }

  if (learn_mode) {
    int n = S.custom[learn_pos];
    char nn[6];
    note_name(n, nn, sizeof nn);
    int c = S.custom_ch[learn_pos];
    snprintf(m.header, sizeof m.header, "LEARN    %s", layout_name());
    // pad number as printed on the pad; channel: its own, or the MIDI channel setting
    if (c) snprintf(m.label, sizeof m.label, "Pad %d  -  ch %d (own)", learn_pos + 1, c);
    else snprintf(m.label, sizeof m.label, "Pad %d  -  ch %d (setting)", learn_pos + 1, S.channel + 1);
    snprintf(m.big, sizeof m.big, "%s  (%d)", nn, n);
    m.bar = -1;
    snprintf(m.status, sizeof m.status, "Shift+turn: ch   L/R: octave");
    snprintf(m.footer, sizeof m.footer, "Shift + Pad Mode: done");
    return;
  }
  if (S.layout == LAY_DRUMS) {
    snprintf(m.header, sizeof m.header, "CH %d    Drums (GM)", S.channel + 1);
  } else if (is_drum_layout(S.layout)) {
    snprintf(m.header, sizeof m.header, "CH %d    %s", S.channel + 1, layout_name());
  } else {
    note_name(S.root, val, sizeof val);
    snprintf(m.header, sizeof m.header, "CH %d    %s    %s", S.channel + 1, LAYOUT_NAMES[S.layout], val);
  }
  snprintf(m.label, sizeof m.label, "%s", ev_label);
  snprintf(m.big, sizeof m.big, "%s", ev_big);
  m.bar = ev_bar;
  m.at = shown_at;
  if (repeat_active())
    snprintf(m.status, sizeof m.status, "%s %s   %s%d BPM", nr_latched ? "Locked" : "Repeat",
             REPEAT_RATES[S.rep_rate].name, ext_active() ? "USB " : " ", (int)lroundf(shown_bpm));
  else if (S.fixed_vel_on)
    snprintf(m.status, sizeof m.status, "Vel fixed %d    AT %s", S.fixed_vel, AT_NAMES[S.aftertouch]);
  else
    snprintf(m.status, sizeof m.status, "Vel %s    AT %s", VEL_NAMES[S.vel_curve], AT_NAMES[S.aftertouch]);
  if (seq_running)
    snprintf(m.footer, sizeof m.footer, "P%d  %s  %d / %d", S.cur_pattern + 1, seq_rec ? "REC" : "playing", seq_step + 1, pat_len());
  else if (pending_program != sent_program)
    snprintf(m.footer, sizeof m.footer, "Program %d: push to send", pending_program);
  else
    snprintf(m.footer, sizeof m.footer, "Program %d", pending_program);
}

// Display Pack buttons: A = settings, B = send program / next item,
// X / Y = octave up / down, or change the value in the menu.
void on_pack_button(uint8_t b) {
  bool connected = mikro_connected();
  ui_dirty = true;
  if (menu_open && connected) {
    switch (b) {
      case UIB_A: menu_set_open(false); break;
      case UIB_B: menu_sel = (menu_sel + 1) % M_COUNT; break;
      case UIB_X: menu_change(1); break;
      case UIB_Y: menu_change(-1); break;
    }
    return;
  }
  switch (b) {
    case UIB_A: if (connected) menu_set_open(true); break;
    case UIB_B: send_program(); break;
    case UIB_X: transpose(12); break;
    case UIB_Y: transpose(-12); break;
  }
}

void service_output() {
  if (mikro_out_watchdog(OUT_TIMEOUT_MS)) {
    MikroStats st = mikro_stats();
    dbg_printf("Mikro stopped taking LED/screen data; reconnecting it (%lu so far)", (unsigned long)st.out_timeouts);
    return;
  }
  if (!mikro_out_ready()) return;

  bool lights_due = memcmp(lights, lights_sent, sizeof lights) != 0 &&
                    millis() - lights_sent_ms >= LIGHTS_MIN_INTERVAL_MS;
  bool screen_due = screen_stage == 1 || screen_stage == 2;
  // Take turns, so constant LED changes can't starve the screen (or the reverse)
  if (lights_due && (!screen_due || !last_out_was_lights)) {
    if (mikro_send(lights, sizeof lights)) {
      memcpy(lights_sent, lights, sizeof lights);
      lights_sent_ms = millis();
      last_out_was_lights = true;
    }
  } else if (screen_due) {
    const uint8_t *hdr = (screen_stage == 1) ? SCREEN_HDR_TOP : SCREEN_HDR_BOT;
    memcpy(out_tmp, hdr, 9);
    memcpy(out_tmp + 9, scr.half(screen_stage - 1), 256);
    if (mikro_send(out_tmp, 9 + 256)) {
      screen_stage = (screen_stage == 1) ? 2 : 0;
      last_out_was_lights = false;
    }
  }
}

void on_connect() {
  MikroStats st = mikro_stats();
  dbg_printf("Mikro connected (interrupt OUT endpoint: %s)", st.has_ep_out ? "yes" : "no, using SET_REPORT");
  memset(btn_prev, 0, sizeof btn_prev);
  memset(btn_down, 0, sizeof btn_down);
  shift = false;
  enc_init = false;
  memset(lights_sent, 0xff, sizeof lights_sent);  // force a full LED refresh
  scr_sent_valid = false;
  mikro_screen_pending = true;
  screen_stage = 0;
  screen_dirty = true;
  ui_dirty = true;
  ev("Ready", "Mikro connected", "Ready", -1);
}

void on_disconnect() {
  bool quick = mikro_reconnecting();  // our own USB reset: back in a moment
  dbg_printf(quick ? "Mikro reconnecting" : "Mikro disconnected");
  if (seq_running && !quick) seq_stop();
  release_all(!quick);  // unplugged: Lock-held notes too, or nothing could end them
  menu_open = false;
  help_open = help_sticky = false;
  help_eaten = 0;
  screen_stage = 0;
  ui_dirty = true;
}

}  // namespace

// =============================================================================
// Entry points
// =============================================================================

bool layouts_valid() {
  for (auto &row : LF.notes)
    for (uint8_t n : row) if (n > 127) return false;
  for (auto &row : LF.chans)
    for (uint8_t c : row) if (c > 16) return false;
  return true;
}

void app_init() {
  memset(rec_step, -1, sizeof rec_step);
  EEPROM.begin(512);
  EEPROM.get(0, S);

  // Patterns: one file each in the flash file system
  storage_ok = storage_begin();
  if (!storage_ok) dbg_printf("No file system: patterns won't be kept (set Tools > Flash Size with FS)");
  bool any_file = false;
  for (int i = 0; i < NUM_PATTERNS; i++) {
    Pattern &pt = pats[i];
    bool ok = storage_load(i, &pt, sizeof pt) && pt.magic == PATTERN_MAGIC && pt.version == 2 &&
              pt.length >= 1 && pt.length <= MAX_STEPS;
    if (!ok) {
      memset(&pt, 0, sizeof pt);
      static PatternV1 v1;  // a pattern saved before note lengths: same steps, default lengths
      if (storage_load(i, &v1, sizeof v1) && v1.magic == PATTERN_MAGIC && v1.version == 1 &&
          v1.length >= 1 && v1.length <= MAX_STEPS) {
        memcpy(pt.vel, v1.vel, sizeof pt.vel);
        pt.length = v1.length;
        ok = true;
      }
      pt.magic = PATTERN_MAGIC;
      pt.version = 2;
      if (!ok) pt.length = 16;
    }
    any_file |= ok;
    for (auto &row : pt.vel)
      for (auto &v : row) if (v > 127) v = 127;
    for (auto &row : pt.len)
      for (auto &l : row) if (l > MAX_NOTE_LEN) l = MAX_NOTE_LEN;
  }
  uint8_t old_track = 0;
  if (!any_file) {  // first start after updating: bring over the old single pattern
    OldPattern op = {};
    EEPROM.get(OLD_PATTERN_ADDR, op);
    if (op.magic == 0x53 && op.version == 1 && op.track < 16) {
      for (int t = 0; t < 16; t++)
        for (int s2 = 0; s2 < 16; s2++) pats[0].vel[t][s2] = op.vel[t][s2] > 127 ? 127 : op.vel[t][s2];
      old_track = op.track;
      pat_dirty |= 1;
      pattern_dirty = true;
      dbg_printf("Imported the old pattern as pattern 1");
    }
  }
  if (S.magic == SETTINGS_MAGIC && S.version >= 1 && S.version < SETTINGS_VERSION) {
    // Upgrade: keep old settings, give the newer ones their defaults
    if (S.version < 2) {
      S.rep_rate = DEFAULTS.rep_rate;
      S.bpm = DEFAULTS.bpm;
      S.rep_gate = DEFAULTS.rep_gate;
      S.rep_vel = DEFAULTS.rep_vel;
    }
    if (S.version < 3) S.clock_src = DEFAULTS.clock_src;
    if (S.version < 4) {
      S.swing = DEFAULTS.swing;
      S.cur_pattern = 0;
      S.sel_track = old_track;
    }
    if (S.version < 5) memcpy(S.custom, DEFAULTS.custom, sizeof S.custom);
    if (S.version < 6) S.led_level = DEFAULTS.led_level;
    if (S.version < 7) memset(S.custom_ch, 0, sizeof S.custom_ch);
    if (S.version < 8) S.custom_slot = 0;  // the one Custom layout becomes Custom 1
    if (S.version < 9) S.clock_out = 0;
    if (S.version < 10) {
      S.pad_in = DEFAULTS.pad_in;
      S.pad_in_lo = DEFAULTS.pad_in_lo;
      S.pad_in_hi = DEFAULTS.pad_in_hi;
    }
    if (S.version < 11) {
      S.chords = DEFAULTS.chords;
      S.chord_q = DEFAULTS.chord_q;
      S.chord_s = DEFAULTS.chord_s;
      S.chord_inv = DEFAULTS.chord_inv;
    }
    if (S.version < 12) S.rec_quant = DEFAULTS.rec_quant;
    S.version = SETTINGS_VERSION;
  }
  bool fresh = false;
  if (!valid(S)) {
    S = DEFAULTS;
    fresh = true;
    dbg_printf("No saved settings, using defaults");
  }
  // Custom layouts. The settings hold the current one; the file holds all 16.
  if (!(storage_load(STORAGE_LAYOUTS, &LF, sizeof LF) && LF.magic == LAYOUTS_MAGIC && LF.version == 1 &&
        layouts_valid())) {
    memset(&LF, 0, sizeof LF);
    LF.magic = LAYOUTS_MAGIC;
    LF.version = 1;
    for (auto &n : LF.notes) memcpy(n, DEFAULTS.custom, 16);
  }
  if (fresh && layout_used(0)) load_layout(0);
  sync_layout();  // first start after updating: the one Custom layout becomes Custom 1
  apply_settings();
#ifdef STATUS_LED_PIN
  pinMode(STATUS_LED_PIN, OUTPUT);
#endif
}

void app_poll() {
  bool c = mikro_connected();
  if (c != was_connected) {
    was_connected = c;
#ifdef STATUS_LED_PIN
    digitalWrite(STATUS_LED_PIN, c ? HIGH : LOW);
#endif
    if (c) on_connect();
    else on_disconnect();
  }

  uint8_t pb;
  while (ui_button_pop(&pb)) on_pack_button(pb);

  if (c) {
    uint8_t r[MIKRO_IN_MAX];
    uint16_t len;
    for (int n = 0; n < 8 && mikro_pop_report(r, &len); n++) handle_report(r, len);
    flush_aftertouch();
  }
  // Clock, sequencer and note timing keep running through a quick USB reset of
  // the Mikro, so playback doesn't stutter while it reconnects
  if (c || mikro_reconnecting()) {
    ClockEvt ce;
    for (int n = 0; n < 16 && clock_pop(&ce); n++) clock_event(ce);

    uint32_t now = micros();
    // Internal clock while the sequencer runs without a USB clock
    if (internal_clock()) {
      if (due(now, int_next_tick_us)) {
        uint32_t tick = beat_us() / 24;
        int_next_tick_us += tick;
        if (due(now, int_next_tick_us)) int_next_tick_us = now + tick;  // fell behind
        clock_tick++;
        if (clock_out_active()) send_realtime(0xF8);  // before the step's notes
        on_tick(now);
        out_next_tick_us = int_next_tick_us;
      }
    } else if (clock_out_active() && due(now, out_next_tick_us)) {
      // Stopped: keep the clock going so followers know the tempo
      uint32_t tick = beat_us() / 24;
      out_next_tick_us += tick;
      if (due(now, out_next_tick_us)) out_next_tick_us = now + tick;
      send_realtime(0xF8);
    }
    // Swung steps and note repeat hits whose delay is over
    if (pending_step >= 0 && due(now, pending_at_us)) seq_fire_step(pending_step, now);
    for (int t = 0; seq_pend && t < 16; t++)
      if ((seq_pend & (1u << t)) && due(now, seq_pend_at[t])) seq_pend_fire(t, now);
    if (rep_pending && due(now, rep_pending_at_us)) {
      rep_pending = false;
      if (repeat_active()) repeat_fire(now);
    }
    for (int t = 0; t < 16; t++)
      if (seq_sounding[t] && due(now, seq_off_us[t])) seq_note_off(t);
    repeat_poll(now);
    // Tap LED blinks on the beat while note repeat is on
    bool ticks = ext_active() || seq_running;
    bool b = (repeat_active() || seq_running) &&
             (ticks ? (clock_tick >= 0 && clock_tick % 24 < 3) : (now - beat_origin_us) % beat_us() < 60000);
    if (b != beat_led) { beat_led = b; lights_dirty = true; }
  }

  // Clock appeared or went away; tempo shown on the screens
  bool ext = ext_active();
  if (ext != was_ext) {
    was_ext = ext;
    if (!ext) int_next_tick_us = micros();  // carry on with the internal clock
    char b[16];
    snprintf(b, sizeof b, "%d BPM", (int)lroundf(current_bpm()));
    if (ext) ev("USB clock", "Synced to USB clock", b, -1);
    else ev("Internal tempo", "USB clock stopped: internal tempo", b, -1);
    ui_dirty = true;
  }
  float bpm = current_bpm();
  if (fabsf(bpm - shown_bpm) > 0.6f) {  // hysteresis, so USB jitter doesn't flicker it
    shown_bpm = bpm;
    if (repeat_active()) ui_dirty = true;
  }

  update_pressure_display();
  if (ui_dirty || lights_dirty) {
    if (c) render_lights();
    if (ui_dirty) screen_dirty = true;
    ui_dirty = lights_dirty = false;
  }
  // Redraw at most ~30 times a second. Both screens show the same state, but the
  // Display Pack doesn't wait for the Mikro: if the Mikro's screen is still
  // being sent, it gets the next frame when it's done.
  if (screen_dirty && millis() - last_draw >= 33) {
    UiModel m;
    build_model(m, c);
    ui_publish(m);
    last_draw = millis();
    screen_dirty = false;
    mikro_screen_pending = true;
  }
  if (mikro_screen_pending && screen_stage == 0 && millis() - scr_sent_ms >= MIKRO_SCREEN_MIN_MS) {
    if (c) {
      draw_screen();
      if (!scr_sent_valid || memcmp(scr.half(0), scr_sent, SCREEN_BYTES) != 0) {
        memcpy(scr_sent, scr.half(0), SCREEN_BYTES);
        scr_sent_valid = true;
        scr_sent_ms = millis();
        screen_stage = 1;
      }
    }
    mikro_screen_pending = false;
  }
  if (c && screen_stage == 0 && scr_sent_valid && millis() - scr_sent_ms >= MIKRO_SCREEN_REFRESH_MS) {
    scr_sent_ms = millis();  // same picture again, in case the last one got lost
    screen_stage = 1;
  }
  if (c) service_output();

  // Writing flash pauses everything for ~50 ms, so never while the sequencer plays
  if ((settings_dirty || pattern_dirty || layouts_dirty) && !menu_open && !any_pad_held() && !seq_running &&
      millis() - settings_changed_at >= AUTOSAVE_DELAY_MS) {
    save_settings();
  }
}

#ifdef HOST_PREVIEW
// Used by the PC-side preview build only: the Mikro's screen, as last drawn
const uint8_t *app_mikro_screen() { return scr.half(0); }
#endif
