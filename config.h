// Myschine - user configuration
// Things you may want to change before flashing. Everything else lives in the
// on-device settings menu (Maschine button, or Shift + encoder press).
#pragma once

// ---- Board -----------------------------------------------------------------
// Supported Arduino board selections:
//   "Adafruit Feather RP2040 USB Host"  - uses its built-in USB-A port
//   "Raspberry Pi Pico"                 - for a Pico OR a Pico W, with a USB-A
//                                         socket wired to GP2/GP3 (see README)
//   "Raspberry Pi Pico 2"               - for a Pico 2 OR a Pico 2 W, wired the same
#if defined(ARDUINO_RASPBERRY_PI_PICO_W)
#error "On a Pico W, select the plain 'Raspberry Pi Pico' board. The Pico W's Wi-Fi chip is started at boot and uses the same PIO blocks as the USB host port."
#endif
#if defined(ARDUINO_RASPBERRY_PI_PICO_2W)
#error "On a Pico 2 W, select the plain 'Raspberry Pi Pico 2' board. The Pico 2 W's Wi-Fi chip is started at boot and uses the same PIO blocks as the USB host port."
#endif

// ---- Pins -------------------------------------------------------------------
// USB host port D+ pin; D- is always the next pin up.
#ifndef PIN_USB_HOST_DP
#if defined(ARDUINO_ADAFRUIT_FEATHER_RP2040_USB_HOST)
#define PIN_USB_HOST_DP 16   // the Feather's USB-A port
#else
#define PIN_USB_HOST_DP 2    // Pico: GP2 = D+, GP3 = D- (clear of the Display Pack)
#endif
#endif

#if defined(ARDUINO_ADAFRUIT_FEATHER_RP2040_USB_HOST)
// The Feather switches 5 V to its USB-A port with this pin.
#ifndef PIN_5V_EN
#define PIN_5V_EN 18
#endif
#ifndef PIN_5V_EN_STATE
#define PIN_5V_EN_STATE 1
#endif
// Red LED, on while the Mikro is connected
#define STATUS_LED_PIN LED_BUILTIN
#endif
// On a plain Pico without the Display Pack you can add a status LED by
// defining STATUS_LED_PIN here (e.g. 25). Leave it off for a Pico W: there,
// GPIO25 belongs to the Wi-Fi chip (also on a Pico 2 W).

// Serial MIDI out (to the FM-1's 3.5 mm MIDI IN). GPIO0 = "TX" on the Feather,
// GP0 (physical pin 1) on a Pico.
#define PIN_MIDI_TX 0

// ---- Pimoroni Pico Display Pack (240x135 colour screen) ----------------------
// On by default for Pico builds. Harmless without the pack attached: the
// screen output just goes nowhere. Uses GP6-8 (RGB LED), GP12-15 (buttons),
// GP16-20 (screen). Set to 0 to free those pins.
#ifndef DISPLAY_PACK
#if defined(ARDUINO_RASPBERRY_PI_PICO) || defined(ARDUINO_RASPBERRY_PI_PICO_2)
#define DISPLAY_PACK 1
#else
#define DISPLAY_PACK 0
#endif
#endif
#define DISPLAY_ROTATION 1      // 1 or 3: flips the picture 180 degrees
#define DISPLAY_BRIGHTNESS 200  // backlight, 0-255
#define DISPLAY_LED_FLASH 1     // flash the pack's RGB LED on each note

// ---- Behaviour that's best confirmed on real hardware ------------------------
// The Mikro reports two kinds of "pad down" event (PressOn 0x00 and NoteOn 0x10)
// and two kinds of "pad up". The Linux driver triggers notes on both, and so do
// we (with a guard against double notes). If velocities feel too low, set this
// to 0 so notes only start on NoteOn. Use PAD_DEBUG to see what the pads send.
#define PAD_TRIGGER_ON_PRESS 1

// Flip if turning the encoder clockwise moves things the wrong way.
#define ENCODER_REVERSE 0

// Print every raw pad event and unknown report to the USB serial console.
#define PAD_DEBUG 0

// Pad input (settings): incoming USB notes PAD_INPUT_BASE .. PAD_INPUT_BASE + 15 play
// Mikro pads 1..16 (as printed: 1 = bottom-left). 36 is the usual pad-controller start.
#ifndef PAD_INPUT_BASE
#define PAD_INPUT_BASE 36
#endif

// Save settings to flash this many ms after the last change, while no pad is
// held. Writing flash pauses USB for ~50 ms, so we wait for a quiet moment.
#define AUTOSAVE_DELAY_MS 4000

// Default pad layout for the GM drum map, bottom-left pad first, row by row.
#define DRUM_MAP {36, 38, 42, 46,  37, 39, 44, 51,  41, 43, 45, 47,  48, 50, 49, 57}
