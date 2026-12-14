// Maschine Mikro MK3 USB protocol constants.
// Taken from r00tman/maschine-mikro-mk3-driver (MIT), crates/maschine_library.
#pragma once
#include <stdint.h>

constexpr uint16_t MIKRO_VID = 0x17cc;
constexpr uint16_t MIKRO_PID = 0x1700;

// HID report IDs (first byte of every report)
constexpr uint8_t RID_BUTTONS = 0x01;  // in:  buttons bitfield, encoder, touch strip
constexpr uint8_t RID_PADS    = 0x02;  // in:  pad events, 3 bytes each
constexpr uint8_t RID_LIGHTS  = 0x80;  // out: 80 bytes of LED state
constexpr uint8_t RID_SCREEN  = 0xe0;  // out: half a screen per report

// Button bit numbers in the RID_BUTTONS report (byte 1 bit 0 = 0, ...).
// The same numbers index the button LEDs in the lights report.
enum Btn : uint8_t {
  BTN_MASCHINE = 0, BTN_STAR, BTN_BROWSE, BTN_VOLUME,
  BTN_SWING, BTN_TEMPO, BTN_PLUGIN, BTN_SAMPLING,
  BTN_LEFT, BTN_RIGHT, BTN_PITCH, BTN_MOD,
  BTN_PERFORM, BTN_NOTES, BTN_GROUP, BTN_AUTO,
  BTN_LOCK, BTN_NOTE_REPEAT, BTN_RESTART, BTN_ERASE,
  BTN_TAP, BTN_FOLLOW, BTN_PLAY, BTN_REC,
  BTN_STOP, BTN_SHIFT, BTN_FIXED_VEL, BTN_PAD_MODE,
  BTN_KEYBOARD, BTN_CHORDS, BTN_STEP, BTN_SCENE,
  BTN_PATTERN, BTN_EVENTS, BTN_VARIATION, BTN_DUPLICATE,
  BTN_SELECT, BTN_SOLO, BTN_MUTE,
  BTN_ENC_PRESS, BTN_ENC_TOUCH,
  BTN_COUNT
};
constexpr uint8_t NUM_LIT_BUTTONS = 39;  // everything before BTN_ENC_PRESS has an LED

// Byte offsets inside the RID_BUTTONS report
constexpr uint8_t BTN_REPORT_FIRST_BYTE = 1;  // 6 bytes of button bits
constexpr uint8_t ENCODER_BYTE = 7;
constexpr uint8_t STRIP_BYTE   = 10;          // 0 = not touched, 1..200 = position

// Pad event types (high nibble of the 2nd byte of each 3-byte pad event)
enum PadEvt : uint8_t {
  PAD_PRESS_ON = 0x00, PAD_NOTE_ON = 0x10, PAD_PRESS_OFF = 0x20,
  PAD_NOTE_OFF = 0x30, PAD_AFTERTOUCH = 0x40,
};
constexpr uint16_t PAD_MAX = 4095;  // 12-bit pressure

// Lights report layout (after the report ID byte)
constexpr uint8_t LIGHT_BYTES     = 80;
constexpr uint8_t LIGHT_PAD_OFS   = 39;  // 16 pads
constexpr uint8_t LIGHT_STRIP_OFS = 55;  // 25 touch strip LEDs
constexpr uint8_t STRIP_LEDS      = 25;

// Button LED brightness values
enum Bright : uint8_t { B_OFF = 0x00, B_DIM = 0x7c, B_NORMAL = 0x7e, B_BRIGHT = 0x7f };

// Pad colours (pad LED byte = colour << 2 | (brightness & 3))
enum PadColor : uint8_t {
  C_OFF = 0, C_RED, C_ORANGE, C_LIGHT_ORANGE, C_WARM_YELLOW, C_YELLOW, C_LIME,
  C_GREEN, C_MINT, C_CYAN, C_TURQUOISE, C_BLUE, C_PLUM, C_VIOLET, C_PURPLE,
  C_MAGENTA, C_FUCHSIA, C_WHITE, C_COUNT
};

// Screen: 128x32, 1 bit per pixel, 4 pages of 128 columns, LSB = top pixel,
// bit CLEARED = pixel lit. Sent as two reports of 256 bytes, each with a header.
constexpr int SCREEN_W = 128, SCREEN_H = 32, SCREEN_BYTES = 512;
constexpr uint8_t SCREEN_HDR_TOP[9] = {0xe0, 0x00, 0x00, 0x00, 0x00, 0x80, 0x00, 0x02, 0x00};
constexpr uint8_t SCREEN_HDR_BOT[9] = {0xe0, 0x00, 0x00, 0x02, 0x00, 0x80, 0x00, 0x02, 0x00};
