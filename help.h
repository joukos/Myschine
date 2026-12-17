// Star button help: what the controls do in each mode. One table for both screens:
// the Mikro shows 3 lines at a time, the Display Pack 6. Included by app.cpp only.
#pragma once
#include <stdint.h>
#include "mikro_hw.h"

// Modes a line applies to (bits)
enum HelpCtx : uint8_t {
  HC_PLAY = 1,    // Chromatic / Major / Minor
  HC_DRUM = 2,    // GM drums / HPD-15
  HC_CUSTOM = 4,  // a Custom layout
  HC_LEARN = 8,
  HC_STEP = 16,
  HC_MENU = 32,
  HC_LIVE = HC_PLAY | HC_DRUM | HC_CUSTOM,
  HC_SEQ = HC_LIVE | HC_STEP,  // where the sequencer and most buttons work
  HC_MOST = HC_SEQ | HC_LEARN,
};

// Not buttons, but things Star can explain too
constexpr int8_t HB_PAD = -2, HB_STRIP = -3;

// text: at most 21 characters (the Mikro's screen width); the tests check this.
// btn: the button (or HB_*) that Star + it explains. Right shares Left's lines,
// and Solo shares Mute's.
struct HelpItem { uint8_t ctx; int8_t btn; const char *text; };

const HelpItem HELP[] = {
  {HC_MOST | HC_MENU, BTN_STAR, "Star: help (tap/hold)"},
  {HC_MOST | HC_MENU, BTN_STAR, "Star+button: explain"},

  // Settings menu
  {HC_MENU, BTN_ENC_PRESS, "Turn: choose item"},
  {HC_MENU, BTN_LEFT, "L/R: change value"},
  {HC_MENU, BTN_LEFT, "Sh+L/R: change by 10"},
  {HC_MENU, BTN_ENC_PRESS, "Push: save and close"},
  {HC_MENU, BTN_MASCHINE, "Maschine: close"},

  // Learn mode
  {HC_LEARN, HB_PAD, "Pad: choose a pad"},
  {HC_LEARN, BTN_ENC_PRESS, "Turn: its note"},
  {HC_LEARN, BTN_LEFT, "L/R: note octave"},
  {HC_LEARN, BTN_LEFT, "Sh+L/R: note semitone"},
  {HC_LEARN, BTN_ENC_PRESS, "Sh+turn: its channel"},
  {HC_LEARN, BTN_PAD_MODE, "Sh+PadMode: done"},

  // Step mode
  {HC_STEP, HB_PAD, "Pad: set/clear step"},
  {HC_STEP, HB_PAD, "Hold step+turn: len"},
  {HC_STEP, BTN_SELECT, "Select+pad: sound"},
  {HC_STEP, BTN_LEFT, "L/R: step page"},
  {HC_STEP, BTN_LEFT, "Sh+L/R: semitone"},
  {HC_STEP, BTN_FOLLOW, "Follow: page follows"},
  {HC_STEP, BTN_STEP, "Step: back to play"},

  // Pads and layouts
  {HC_LIVE, HB_PAD, "Pads: play notes"},
  {HC_SEQ, BTN_LOCK, "Lock+pad: hold note"},
  {HC_SEQ, BTN_LOCK, "Sh+Lock: release all"},
  {HC_PLAY, BTN_LEFT, "L/R: octave"},
  {HC_PLAY, BTN_LEFT, "Sh+L/R: semitone"},
  {HC_CUSTOM, BTN_LEFT, "L/R: pads octave"},
  {HC_CUSTOM, BTN_LEFT, "Sh+L/R: pads semitone"},
  {HC_CUSTOM, BTN_LEFT, "(held pads, or all)"},
  {HC_SEQ, BTN_KEYBOARD, "Keyboard: Chr/Maj/Min"},
  {HC_SEQ, BTN_PAD_MODE, "PadMode: drum layouts"},
  {HC_SEQ, BTN_PAD_MODE, "PadMode+pad: Custom"},
  {HC_SEQ, BTN_PAD_MODE, "Sh+PadMode: learn"},
  {HC_PLAY | HC_CUSTOM | HC_STEP, BTN_CHORDS, "Chords: on/off"},
  {HC_PLAY | HC_CUSTOM | HC_STEP, BTN_CHORDS, "Chords+turn: type"},
  {HC_PLAY | HC_CUSTOM | HC_STEP, BTN_CHORDS, "Chords+Sh+turn: inv"},
  {HC_SEQ, BTN_FIXED_VEL, "FixedVel: on/off"},
  {HC_SEQ, BTN_NOTE_REPEAT, "NoteRep: hold or tap"},
  {HC_SEQ, BTN_NOTE_REPEAT, "NoteRep+turn: rate"},
  {HC_SEQ, BTN_PITCH, "Pitch/Mod: strip mode"},
  {HC_SEQ, HB_STRIP, "Strip: bend or CC"},

  // Sequencer
  {HC_LIVE, BTN_STEP, "Step: step mode"},
  {HC_SEQ, BTN_PLAY, "Play: start/stop"},
  {HC_SEQ, BTN_STOP, "Stop: stop"},
  {HC_SEQ, BTN_REC, "Rec: record"},
  {HC_SEQ, BTN_REC, "Sh+Rec: quantize"},
  {HC_SEQ, BTN_RESTART, "Restart: to step 1"},
  {HC_SEQ, BTN_ERASE, "Erase+pad: clear snd"},
  {HC_SEQ, BTN_ERASE, "Sh+Erase: clear all"},
  {HC_SEQ, BTN_PATTERN, "Pattern+pad: choose"},
  {HC_SEQ, BTN_PATTERN, "Pattern+turn: length"},
  {HC_SEQ, BTN_DUPLICATE, "Pattern+Dup: double"},
  {HC_SEQ, BTN_MUTE, "Mute+pad: mute sound"},
  {HC_SEQ, BTN_MUTE, "Solo+pad: solo sound"},
  {HC_SEQ, BTN_MUTE, "Sh+Mute/Solo: clear"},

  // Tempo
  {HC_SEQ, BTN_TEMPO, "Tempo+turn: BPM"},
  {HC_SEQ, BTN_TAP, "Tap: tap tempo"},
  {HC_SEQ, BTN_SWING, "Swing+turn: swing"},

  // Encoder and settings
  {HC_SEQ, BTN_ENC_PRESS, "Turn/push: program"},
  {HC_SEQ, BTN_ENC_PRESS, "Sh+turn: MIDI channel"},
  {HC_MOST, BTN_MASCHINE, "Maschine: settings"},
  {HC_MOST, BTN_MASCHINE, "Sh+Masch: reconnect"},
};
constexpr int HELP_COUNT = sizeof HELP / sizeof HELP[0];
