#include <stdio.h>
#include <stdarg.h>
#include <vector>
#include <deque>
#include <string>
#include "Arduino.h"
#include "EEPROM.h"
#include "../../link.h"
#include "../../mikro_driver.h"
uint32_t g_millis = 0;
EEPROMClass EEPROM;
volatile uint8_t g_outputs = 0, g_usb_thru = 1, g_led_level = 7, g_thru_no_clock = 0;
volatile uint8_t g_pad_in = 0, g_pad_in_lo = 0, g_pad_in_hi = 15;
std::vector<uint32_t> midi_time;
std::vector<std::vector<uint8_t>> midi_out;
std::deque<std::vector<uint8_t>> in_reports;
std::vector<std::vector<uint8_t>> out_reports;
bool connected = false;
void link_init() {}
bool midi_push(uint8_t a, uint8_t b, uint8_t c, uint8_t len) { std::vector<uint8_t> m{a, b, c}; m.resize(len); midi_out.push_back(m); midi_time.push_back(g_millis); return true; }
bool midi_pop(MidiMsg *) { return false; }
void dbg_printf(const char *fmt, ...) { va_list ap; va_start(ap, fmt); printf("  [log] "); vprintf(fmt, ap); printf("\n"); va_end(ap); }
bool log_pop(char *, int) { return false; }
bool mikro_pop_report(uint8_t *buf, uint16_t *len) { if (in_reports.empty()) return false; auto r = in_reports.front(); in_reports.pop_front(); memcpy(buf, r.data(), r.size()); *len = r.size(); return true; }
// Simulated output pipe: each report takes 1 ms; g_stuck = the Mikro answers NAK
// to everything. A reconnect takes 150 ms and clears g_stuck if g_reset_fixes.
bool g_out_busy = false, g_stuck = false, g_reset_fixes = true; uint32_t g_out_start = 0;
uint32_t g_timeouts = 0, g_reconnects = 0, g_back_at = 0; bool g_reconn = false;
std::vector<uint32_t> out_times;
bool mikro_connected() { if (g_reconn && g_millis >= g_back_at) g_reconn = false; return connected && !g_reconn; }
bool mikro_out_ready() {
  if (g_out_busy && !g_stuck && g_millis - g_out_start >= 1) g_out_busy = false;
  return mikro_connected() && !g_out_busy;
}
bool mikro_send(const uint8_t *d, uint16_t len) {
  if (!mikro_out_ready()) return false;
  out_reports.emplace_back(d, d + len); out_times.push_back(g_millis);
  g_out_busy = true; g_out_start = g_millis; return true;
}
void mikro_reconnect() { if (g_reconn) return; g_reconnects++; g_reconn = true; g_back_at = g_millis + 150; g_out_busy = false; if (g_reset_fixes) g_stuck = false; }
bool mikro_reconnecting() { return g_reconn; }
static uint32_t last_auto = 0; static bool autod = false;
bool mikro_out_watchdog(uint32_t t) {
  if (!mikro_connected() || !g_out_busy || g_millis - g_out_start < t) return false;
  if (autod && g_millis - last_auto < 10000) return false;
  autod = true; last_auto = g_millis; g_timeouts++; mikro_reconnect(); return true;
}
MikroStats mikro_stats() { MikroStats m = {}; m.out_timeouts = g_timeouts; m.reconnects = g_reconnects; return m; }
volatile bool g_usb_host_ready = true;
int g_publishes = 0;
UiModel g_last_model;  // the last screen content published for the Display Pack
void ui_publish(const UiModel &m) { g_publishes++; g_last_model = m; }
bool ui_fetch(UiModel *, uint32_t *) { return false; }
void ui_button_push(uint8_t) {}
bool ui_button_pop(uint8_t *) { return false; }
std::deque<ClockEvt> clock_q;
void clock_push(const ClockEvt &e) { clock_q.push_back(e); }
bool clock_pop(ClockEvt *e) { if (clock_q.empty()) return false; *e = clock_q.front(); clock_q.pop_front(); return true; }
