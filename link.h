// Cross-core plumbing: core 1 (Mikro + app) produces MIDI and log lines,
// core 0 (USB device + serial MIDI) consumes them.
#pragma once
#include <stdint.h>
#include <stdarg.h>

struct MidiMsg { uint8_t len; uint8_t b[3]; };

enum Outputs : uint8_t { OUT_BOTH = 0, OUT_DIN, OUT_USB, OUT_COUNT };

// Written by core 1, read by core 0
extern volatile uint8_t g_outputs;   // Outputs
extern volatile uint8_t g_usb_thru;  // forward computer -> DIN
extern volatile uint8_t g_led_level; // Display Pack note LED brightness, 0 (off) .. 7
extern volatile uint8_t g_thru_no_clock; // don't pass the computer's clock to DIN (we send our own)
extern volatile uint8_t g_pad_in;        // notes from USB play the pads (PAD_INPUT_BASE..+15)
extern volatile uint8_t g_pad_in_lo, g_pad_in_hi;  // ... on these channels (0..15)

// core 1 -> core 0
void link_init();
bool midi_push(uint8_t b0, uint8_t b1, uint8_t b2, uint8_t len);
bool midi_pop(MidiMsg *m);
void dbg_printf(const char *fmt, ...);            // printf-style line to USB serial
bool log_pop(char *buf, int bufsize);

// ---- Screen content for the Pico Display Pack ---------------------------------
// Built on core 1 (which owns all controller state), drawn on core 0.
constexpr int HELP_PACK_LINES = 6;  // Star help lines on the Display Pack
struct UiModel {
  uint8_t accent;   // PadColor used for highlights
  bool menu;        // settings menu is open
  char header[40];  // top bar
  char label[48];   // what the last event was ("Cutoff (CC 74)", "Root note", ...)
  char big[24];     // its value, in large type ("64", "C#3", ...)
  int16_t bar;      // 0..127 value bar, or -1 for none
  int16_t at;       // 0..127 pressure (aftertouch) under the bar while a pad is held, or -1
  char status[48];
  char footer[56];
  bool grid;        // step mode: draw the 16-step grid instead of `big`
  int8_t playhead;  // step being played, -1 = stopped
  int8_t grid_len;  // cells in use (the rest are past the pattern end); 0 means 16
  uint8_t vel[16];  // step velocities of the selected sound, 0 = empty
  uint16_t tail;    // steps a longer note reaches into (bit per cell)
  bool help;        // Star help: header + help_lines instead of everything else
  char help_lines[HELP_PACK_LINES][24];
};
void ui_publish(const UiModel &m);           // core 1
bool ui_fetch(UiModel *m, uint32_t *seen);   // core 0: true if newer than *seen

// Display Pack buttons, core 0 -> core 1
enum UiButton : uint8_t { UIB_A, UIB_B, UIB_X, UIB_Y };
void ui_button_push(uint8_t b);
bool ui_button_pop(uint8_t *b);

// MIDI clock and transport from the computer (USB MIDI in), core 0 -> core 1.
// type: 0xF8 clock, 0xFA start, 0xFB continue, 0xFC stop, 0xF2 song position
// (pos = position in 16th notes). t_us = when core 0 received it.
// type: 0xF8/FA/FB/FC/F2 clock and transport (pos = song position for F2);
// 0x90 note-on / 0x80 note-off from USB: pos = note | channel << 8, val = velocity
struct ClockEvt { uint8_t type; uint16_t pos; uint32_t t_us; uint8_t val; };
void clock_push(const ClockEvt &e);
bool clock_pop(ClockEvt *e);

// Set by core 1 once the USB host has claimed its PIO and DMA resources.
extern volatile bool g_usb_host_ready;
