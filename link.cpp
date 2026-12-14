#include <Arduino.h>
#include <stdio.h>
#include "pico/util/queue.h"
#include "pico/critical_section.h"
#include "link.h"

volatile uint8_t g_outputs = OUT_BOTH;
volatile uint8_t g_usb_thru = 1;
volatile uint8_t g_led_level = 7;
volatile uint8_t g_thru_no_clock = 0;
volatile uint8_t g_pad_in = 0, g_pad_in_lo = 0, g_pad_in_hi = 15;
volatile bool g_usb_host_ready = false;

namespace {
constexpr int LOG_LEN = 96;
struct LogLine { char s[LOG_LEN]; };

queue_t midi_q;
queue_t log_q;
queue_t button_q;
queue_t clock_q;
critical_section_t model_cs;
UiModel model;
volatile uint32_t model_seq = 0;
bool ready = false;
}  // namespace

// Initialise the queues before either core's setup() runs.
static struct LinkInit { LinkInit() { link_init(); } } link_init_at_boot;

void link_init() {
  if (ready) return;
  queue_init(&midi_q, sizeof(MidiMsg), 256);
  queue_init(&log_q, sizeof(LogLine), 32);
  queue_init(&button_q, sizeof(uint8_t), 16);
  queue_init(&clock_q, sizeof(ClockEvt), 64);
  critical_section_init(&model_cs);
  ready = true;
}

bool midi_push(uint8_t b0, uint8_t b1, uint8_t b2, uint8_t len) {
  if (!ready) return false;
  MidiMsg m{len, {b0, b1, b2}};
  return queue_try_add(&midi_q, &m);
}

bool midi_pop(MidiMsg *m) { return ready && queue_try_remove(&midi_q, m); }

void dbg_printf(const char *fmt, ...) {
  if (!ready) return;
  LogLine l;
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(l.s, LOG_LEN, fmt, ap);
  va_end(ap);
  queue_try_add(&log_q, &l);  // drop if full
}

bool log_pop(char *buf, int bufsize) {
  LogLine l;
  if (!ready || !queue_try_remove(&log_q, &l)) return false;
  strncpy(buf, l.s, bufsize - 1);
  buf[bufsize - 1] = 0;
  return true;
}

void ui_publish(const UiModel &m) {
  if (!ready) return;
  critical_section_enter_blocking(&model_cs);
  model = m;
  model_seq = model_seq + 1;
  critical_section_exit(&model_cs);
}

bool ui_fetch(UiModel *m, uint32_t *seen) {
  if (!ready || model_seq == *seen) return false;
  critical_section_enter_blocking(&model_cs);
  *m = model;
  *seen = model_seq;
  critical_section_exit(&model_cs);
  return true;
}

void ui_button_push(uint8_t b) {
  if (ready) queue_try_add(&button_q, &b);
}

bool ui_button_pop(uint8_t *b) { return ready && queue_try_remove(&button_q, b); }

void clock_push(const ClockEvt &e) {
  if (ready) queue_try_add(&clock_q, &e);
}

bool clock_pop(ClockEvt *e) { return ready && queue_try_remove(&clock_q, e); }
