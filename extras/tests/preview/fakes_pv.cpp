#include <stdio.h>
#include <stdarg.h>
#include <vector>
#include <deque>
#include "Arduino.h"
#include "EEPROM.h"
#include "SPI.h"
#include "hardware/spi.h"
#include "../../../link.h"
#include "../../../mikro_driver.h"
uint32_t g_millis = 0;
EEPROMClass EEPROM;
SPIClass SPI;
spi_hw_t g_spi_hw;
int g_dma_pushes = 0, g_dma_rows = 0;
volatile uint8_t g_outputs = 0, g_usb_thru = 1, g_led_level = 7, g_thru_no_clock = 0;
volatile uint8_t g_pad_in = 0, g_pad_in_lo = 0, g_pad_in_hi = 15;
std::vector<uint32_t> midi_time;
volatile bool g_usb_host_ready = true;
std::deque<std::vector<uint8_t>> in_reports;
bool connected = false;
static UiModel model; static uint32_t seq = 0;
static std::deque<uint8_t> btnq;
void link_init() {}
bool midi_push(uint8_t, uint8_t, uint8_t, uint8_t) { return true; }
bool midi_pop(MidiMsg *) { return false; }
void dbg_printf(const char *, ...) {}
bool log_pop(char *, int) { return false; }
void ui_publish(const UiModel &m) { model = m; seq++; }
bool ui_fetch(UiModel *m, uint32_t *seen) { if (*seen == seq) return false; *m = model; *seen = seq; return true; }
void ui_button_push(uint8_t b) { btnq.push_back(b); }
bool ui_button_pop(uint8_t *b) { if (btnq.empty()) return false; *b = btnq.front(); btnq.pop_front(); return true; }
bool mikro_connected() { return connected; }
bool mikro_pop_report(uint8_t *buf, uint16_t *len) { if (in_reports.empty()) return false; auto r = in_reports.front(); in_reports.pop_front(); memcpy(buf, r.data(), r.size()); *len = r.size(); return true; }
bool mikro_out_ready() { return connected; }
bool mikro_send(const uint8_t *, uint16_t) { return true; }
bool mikro_out_watchdog(uint32_t) { return false; }
void mikro_reconnect() {}
bool mikro_reconnecting() { return false; }
MikroStats mikro_stats() { return {}; }
void clock_push(const ClockEvt &) {}

bool clock_pop(ClockEvt *) { return false; }
