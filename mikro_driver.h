// Minimal USB host class driver for the Maschine Mikro MK3.
// Runs on core 1, inside the TinyUSB host task. All functions must be called
// from core 1.
//
// Why not TinyUSB's own HID host driver? It limits outgoing reports to 64
// bytes, but the Mikro's lights report is 81 bytes and each screen report is
// 265. So we claim the Mikro's HID interface ourselves and move the data with
// plain endpoint (or control) transfers.
#pragma once
#include <stdint.h>

constexpr uint16_t MIKRO_IN_MAX  = 64;
constexpr uint16_t MIKRO_OUT_MAX = 9 + 256;  // biggest report: screen half

bool mikro_connected();

// Get the next input report (including its report ID byte). Returns false if none.
bool mikro_pop_report(uint8_t *buf, uint16_t *len);

// True when an output report can be sent now.
bool mikro_out_ready();

// Send one output report. data[0] must be the report ID. Returns false if busy
// or disconnected (try again later).
bool mikro_send(const uint8_t *data, uint16_t len);

// Counters for the debug console
struct MikroStats {
  uint32_t reports_in, reports_dropped, out_sent, out_failed;
  uint32_t out_timeouts;  // output reports that never completed
  uint32_t reconnects;    // USB resets of the Mikro (automatic or Shift + Maschine)
  bool has_ep_out;
};

// Call often. If an output report hasn't completed within `timeout_ms` (the
// Mikro stopped accepting data), reset the Mikro's USB connection, like
// replugging it. Returns true when it did.
bool mikro_out_watchdog(uint32_t timeout_ms);

// Reset the Mikro's USB connection and set it up again (it stays powered).
// It disappears for a moment and comes back; mikro_connected() follows that.
void mikro_reconnect();

// True from mikro_reconnect() until the Mikro is back (or 3 s have passed).
bool mikro_reconnecting();
MikroStats mikro_stats();
