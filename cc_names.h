// Names for MIDI CC numbers, shown on the screens instead of "CC 74".
//
// Add or rename entries to match whatever you're controlling. Button CCs (see
// the table in README.md) use the same list, so naming CC 20 "Reverb" makes the
// Star button show up as "Reverb". Keep names short: about 16 characters fit
// on the Display Pack and 12 on the Mikro's own screen. Plain ASCII only.
#pragma once
#include <stdint.h>

struct CcName { uint8_t cc; const char *name; };

const CcName CC_NAMES[] = {
  {1, "Mod wheel"},
  {2, "Breath"},
  {4, "Foot"},
  {5, "Portamento"},
  {7, "Volume"},
  {10, "Pan"},
  {11, "Expression"},
  {64, "Sustain"},
  {65, "Porta on/off"},
  {71, "Resonance"},
  {72, "Release"},
  {73, "Attack"},
  {74, "Cutoff"},
  {75, "Decay"},
  {91, "Reverb"},
  {93, "Chorus"},
  // Examples for the button CCs - uncomment and rename:
  // {20, "Arp on/off"},
  // {21, "Hold"},
};
