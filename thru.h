// USB -> DIN thru, parsed into whole messages so that notes taken by Pad input
// (played through the pads instead) can be left out. Core 0.
#pragma once
#include <stdint.h>
#include "link.h"

// Does Pad input take this note message (status, first data byte)?
bool pad_in_takes(uint8_t status, uint8_t note);

// Feed one byte from USB. raw() gets bytes that pass through as they are
// (real-time, system common, SysEx); msg() gets complete channel messages.
void thru_feed(uint8_t c, void (*raw)(uint8_t), void (*msg)(const MidiMsg &));
