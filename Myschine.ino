// Myschine: a Maschine Mikro MK3 as a standalone MIDI controller, no computer.
//
// Board:  Adafruit Feather RP2040 with USB Type A Host, or a Raspberry Pi
//         Pico / Pico W / Pico 2 / Pico 2 W with a USB-A socket on GP2/GP3 and optionally a
//         Pimoroni Pico Display Pack (see README)
// Arduino settings (Tools menu):
//   Board:      Adafruit Feather RP2040 USB Host, or Raspberry Pi Pico
//               (also for a Pico W), or Raspberry Pi Pico 2 (also for a
//               Pico 2 W) - see config.h            (arduino-pico core)
//   CPU Speed:  120 MHz (or 240 MHz)  - PIO USB needs a multiple of 12 MHz
//   USB Stack:  Adafruit TinyUSB
//
// Core 0: native USB device (USB MIDI to a computer + serial console) and the
//         serial MIDI out to the FM-1.
// Core 1: PIO USB host talking to the Mikro, plus all controller logic.

#include "config.h"

// pio_usb.h must come before Adafruit_TinyUSB.h: TinyUSB only enables PIO USB
// host support if it can already see this header.
#include "pio_usb.h"
#include <Adafruit_TinyUSB.h>
#include "hardware/clocks.h"

#include "app.h"
#include "display_pack.h"
#include "link.h"
#include "thru.h"

Adafruit_USBH_Host USBHost;
Adafruit_USBD_MIDI usb_midi;

// ============================== core 0 =======================================

static uint8_t din_running_status = 0;

static void din_write(const MidiMsg &m) {
  // Real-time bytes (clock, start, stop) don't affect running status.
  if (m.b[0] >= 0xF8) {
    Serial1.write(m.b[0]);
    return;
  }
  // Running status saves a byte per message on the slow 31.25 kbaud line.
  if (m.b[0] < 0xF0 && m.b[0] == din_running_status) {
    Serial1.write(m.b + 1, m.len - 1);
  } else {
    Serial1.write(m.b, m.len);
    din_running_status = (m.b[0] < 0xF0) ? m.b[0] : 0;
  }
}

// Pick MIDI clock, start/stop/continue, song position and note-ons out of the
// byte stream from the computer, timestamped, for core 1 (clock sync, and
// learning pad notes from another instrument).
static void clock_feed(uint8_t c) {
  static uint8_t spp_state = 0, spp_lsb = 0;
  static uint8_t running = 0, d1 = 0, nd = 0;  // channel messages, running status
  if (c >= 0xF8) {  // real-time bytes can appear anywhere, even mid-message
    if (c == 0xF8 || c == 0xFA || c == 0xFB || c == 0xFC) clock_push({c, 0, micros(), 0});
    return;
  }
  if (c & 0x80) {
    running = (c < 0xF0) ? c : 0;
    nd = 0;
  } else if (running) {
    if (nd == 0) { d1 = c; nd = 1; }
    else {
      nd = 0;
      // Notes: type 0x90 (velocity > 0) or 0x80, pos = note | channel << 8, val = velocity.
      // Note-ons always (learn mode uses them); note-offs only when Pad input wants them.
      uint8_t t = running & 0xF0;
      uint16_t pos = (uint16_t)(d1 | ((running & 0x0F) << 8));
      if (t == 0x90 && c > 0) clock_push({0x90, pos, micros(), c});
      else if ((t == 0x80 || t == 0x90) && g_pad_in) clock_push({0x80, pos, micros(), 0});
    }
    if ((running & 0xE0) == 0xC0) nd = 0;  // program change / channel pressure: one data byte
  }
  if (c & 0x80) {
    spp_state = (c == 0xF2) ? 1 : 0;
  } else if (spp_state == 1) {
    spp_lsb = c;
    spp_state = 2;
  } else if (spp_state == 2) {
    clock_push({0xF2, (uint16_t)(spp_lsb | (c << 7)), micros(), 0});
    spp_state = 0;
  }
}

// Computer -> DIN thru, a whole message at a time, so Pad input's notes can be left
// out (thru.cpp). Real-time, system common and SysEx bytes pass straight through.
static void thru_raw(uint8_t c) {
  Serial1.write(c);
  if (c < 0xF8) din_running_status = 0;
}

static void usb_in_service() {
  // Computer -> DIN thru, so the board also works as a USB-to-MIDI interface.
  // Clock passes through too, so the FM-1 can follow the computer's tempo.
  while (usb_midi.available()) {
    int c = usb_midi.read();
    if (c < 0) break;
    clock_feed((uint8_t)c);
    // With clock out on and the internal clock as master, the computer's clock and
    // transport stay off the DIN jack, so followers see one clock
    bool foreign_clock = g_thru_no_clock && (c == 0xF8 || c == 0xFA || c == 0xFB || c == 0xFC);
    if (g_usb_thru && !foreign_clock) thru_feed((uint8_t)c, thru_raw, din_write);
  }
}

static void usb_write(const MidiMsg &m) {
  uint8_t pkt[4] = {(uint8_t)(m.b[0] >> 4), m.b[0], m.b[1], m.b[2]};  // cable 0, CIN = status nibble
  usb_midi.writePacket(pkt);
}

void setup() {
  if (!TinyUSBDevice.isInitialized()) TinyUSBDevice.begin(0);
  // The name computers and MIDI hubs show: device and MIDI port alike
  TinyUSBDevice.setManufacturerDescriptor("Myschine");
  TinyUSBDevice.setProductDescriptor("Myschine");
  usb_midi.setStringDescriptor("Myschine");
  usb_midi.begin();
  Serial.begin(115200);

  Serial1.setTX(PIN_MIDI_TX);
  Serial1.begin(31250);
  // The TX pin sinks the MIDI loop current: ~5-8 mA per output, so two outputs
  // (a TRS jack and a DIN socket) need more than the default 4 mA drive.
  gpio_set_drive_strength(PIN_MIDI_TX, GPIO_DRIVE_STRENGTH_12MA);

  // Re-enumerate so the computer sees the MIDI interface if USB was already up.
  if (TinyUSBDevice.mounted()) {
    TinyUSBDevice.detach();
    delay(10);
    TinyUSBDevice.attach();
  }
}

void loop() {
#ifdef TINYUSB_NEED_POLLING_TASK
  TinyUSBDevice.task();
#endif

  usb_in_service();  // first, so clock timestamps are as fresh as possible

  // Mikro -> outputs
  MidiMsg m;
  for (int budget = 32; budget > 0 && midi_pop(&m); budget--) {
    uint8_t out = g_outputs;
    if (out != OUT_USB) din_write(m);
    if (out != OUT_DIN && TinyUSBDevice.mounted()) usb_write(m);
    if ((m.b[0] & 0xF0) == 0x90 && m.b[2] > 0) dp_note_activity();
  }

  // Pico Display Pack (does nothing if DISPLAY_PACK is 0)
  dp_poll();
  usb_in_service();

  // Debug log from core 1 -> USB serial console
  char line[100];
  while (log_pop(line, sizeof line)) {
    if (Serial) Serial.println(line);
  }
}

// ============================== core 1 =======================================

void setup1() {
  uint32_t cpu_hz = clock_get_hz(clk_sys);
  if (cpu_hz % 12000000UL) {
    // PIO USB bit-bangs USB and needs 120 or 240 MHz. Nag on the serial console.
    while (true) {
      dbg_printf("CPU clock is %lu Hz: set Tools > CPU Speed to 120 or 240 MHz", (unsigned long)cpu_hz);
      delay(2000);
    }
  }

#ifdef PIN_5V_EN
  pinMode(PIN_5V_EN, OUTPUT);
  digitalWrite(PIN_5V_EN, PIN_5V_EN_STATE);  // power the USB-A port
#endif

  pio_usb_configuration_t pio_cfg = PIO_USB_DEFAULT_CONFIG;
  pio_cfg.pin_dp = PIN_USB_HOST_DP;
  USBHost.configure_pio_usb(1, &pio_cfg);
  USBHost.begin(1);
  g_usb_host_ready = true;  // PIO USB has its DMA channel now; the display may claim one

  app_init();
  dbg_printf("Myschine running, waiting for the Mikro");
}

void loop1() {
  USBHost.task();
  app_poll();
}
