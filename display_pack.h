// Pimoroni Pico Display Pack support (core 0 only).
// Draws the UiModel published by core 1 into a frame buffer and sends the
// changed rows to the screen with DMA, so MIDI is never held up by drawing.
#pragma once
#include <stdint.h>

void dp_poll();                     // call every loop() on core 0
void dp_note_activity();            // flash the RGB LED (a note was sent)
