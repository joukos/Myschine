#include "config.h"

#if DISPLAY_PACK

#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include "hardware/dma.h"
#include "hardware/spi.h"

#include "display_pack.h"
#include "link.h"
#include "mikro_hw.h"

namespace {

// ---- Pico Display Pack pins (fixed by the pack) ---------------------------------
constexpr uint8_t PIN_LCD_DC = 16, PIN_LCD_CS = 17, PIN_LCD_SCK = 18, PIN_LCD_MOSI = 19, PIN_LCD_BL = 20;
constexpr uint8_t PIN_BTN[4] = {12, 13, 14, 15};  // A, B, X, Y (active low)
constexpr uint8_t PIN_LED_R = 6, PIN_LED_G = 7, PIN_LED_B = 8;  // active low

constexpr int W = 240, H = 135;

// ---- Colours ---------------------------------------------------------------------
constexpr uint16_t BLACK = 0x0000, WHITE = 0xFFFF, GREY = 0x9CF3, DARK = 0x2945, LIGHT = 0xD69A;

struct Col { uint16_t rgb565; uint8_t led; bool dark; };  // led bits: R=4 G=2 B=1
const Col COLS[C_COUNT] = {
  {0x4208, 0b000, true},  {0xF800, 0b100, true},  {0xFC00, 0b110, false}, {0xFD20, 0b110, false},
  {0xFE60, 0b110, false}, {0xFFE0, 0b110, false}, {0x9FE0, 0b110, false}, {0x07E0, 0b010, false},
  {0x07F3, 0b011, false}, {0x07FF, 0b011, false}, {0x055F, 0b011, false}, {0x2A7F, 0b001, true},
  {0x900F, 0b101, true},  {0x781F, 0b101, true},  {0x801F, 0b101, true},  {0xF81F, 0b101, false},
  {0xF810, 0b101, true},  {0xFFFF, 0b111, false},
};
const Col &col(uint8_t i) { return COLS[i < C_COUNT ? i : (uint8_t)C_BLUE]; }

// ---- Screen regions (landscape 240 x 135) ---------------------------------------
enum Region { R_HEADER, R_LABEL, R_BIG, R_BAR, R_STATUS, R_FOOTER, R_COUNT };
struct Box { int16_t y, h; };
const Box BOX[R_COUNT] = {{0, 24}, {24, 24}, {48, 42}, {90, 9}, {99, 18}, {117, 18}};

// ---- State ---------------------------------------------------------------------
Adafruit_ST7789 *tft = nullptr;
GFXcanvas16 *fb = nullptr;
int dma_ch = -1;
bool started = false;
bool in_flight = false;
int dirty_y0 = H, dirty_y1 = 0;  // rows [y0, y1) waiting to be sent

UiModel model;
uint32_t model_seen = 0;
bool region_dirty[R_COUNT];

uint32_t led_off_at = 0;
bool led_on = false;
uint8_t btn_stable = 0x0f, btn_last_raw = 0x0f;
uint32_t btn_changed_at = 0, btn_polled_at = 0;

// ---- Drawing ---------------------------------------------------------------------

void mark_rows(int y, int h) {
  if (y < dirty_y0) dirty_y0 = y;
  if (y + h > dirty_y1) dirty_y1 = y + h;
}

int text_width(const GFXfont *f, const char *s) {
  int16_t x, y;
  uint16_t w, h;
  fb->setFont(f);
  fb->getTextBounds(s, 0, 100, &x, &y, &w, &h);
  return w;
}

// Draw text, cut short if it would run past max_w pixels.
void draw_text(const GFXfont *f, const char *s, int x, int baseline, uint16_t c, int max_w) {
  char buf[64];
  snprintf(buf, sizeof buf, "%s", s);
  int n = strlen(buf);
  while (n > 0 && text_width(f, buf) > max_w) buf[--n] = 0;
  fb->setFont(f);
  fb->setTextColor(c);
  fb->setTextWrap(false);
  fb->setCursor(x, baseline);
  fb->print(buf);
}

// Star help: one line each, the part up to ':' in the accent colour
void render_help() {
  const Col &acc = col(model.accent);
  const int x = 6, y0 = BOX[R_LABEL].y, line_h = 18, max_w = W - 2 * x;
  fb->fillRect(0, y0, W, H - y0, BLACK);
  for (int i = 0; i < HELP_PACK_LINES; i++) {
    const char *t = model.help_lines[i];
    if (!t[0]) break;
    int base = y0 + 15 + i * line_h;
    const char *c = strchr(t, ':');
    if (!c) {
      draw_text(&FreeSans9pt7b, t, x, base, GREY, max_w);
      continue;
    }
    char key[24];
    snprintf(key, sizeof key, "%.*s", (int)(c - t + 1), t);
    draw_text(&FreeSansBold9pt7b, key, x, base, acc.dark ? LIGHT : acc.rgb565, max_w);
    int kw = text_width(&FreeSansBold9pt7b, key) + 6;
    draw_text(&FreeSans9pt7b, c[1] == ' ' ? c + 2 : c + 1, x + kw, base, WHITE, max_w - kw);
  }
  mark_rows(y0, H - y0);
}

void render(Region r) {
  const Box &b = BOX[r];
  const Col &acc = col(model.accent);
  const int x = 6, max_w = W - 2 * x;
  if (model.help && r != R_HEADER) {  // the help list covers everything under the header
    if (r == R_LABEL) render_help();
    return;
  }

  switch (r) {
    case R_HEADER:
      fb->fillRect(0, b.y, W, b.h, acc.rgb565);
      draw_text(&FreeSansBold9pt7b, model.header, x, b.y + 17, acc.dark ? WHITE : BLACK, max_w);
      break;
    case R_LABEL:
      fb->fillRect(0, b.y, W, b.h, BLACK);
      draw_text(&FreeSansBold9pt7b, model.label, x, b.y + 18, model.menu ? acc.rgb565 : LIGHT, max_w);
      break;
    case R_BIG: {
      fb->fillRect(0, b.y, W, b.h, BLACK);
      if (model.grid) {  // 16 steps in four groups of four; bar height = velocity
        const int cw = 11, gap = 2, group = 4, total = 16 * cw + 15 * gap + 3 * group;
        int cx = (W - total) / 2;
        int used = model.grid_len > 0 ? model.grid_len : 16;
        for (int i = 0; i < 16; i++) {
          int x = cx + i * (cw + gap) + (i / 4) * group, y = b.y + 3, h = 34;
          if (i >= used) {  // past the end of the pattern
            fb->drawFastHLine(x, y + h - 1, cw, DARK);
            continue;
          }
          bool ph = i == model.playhead;
          uint8_t v = model.vel[i];
          fb->fillRect(x, y, cw, h, (i % 4 == 0) ? 0x31A6 : DARK);
          if (v) {
            int vh = 4 + (h - 4) * v / 127;
            fb->fillRect(x, y + h - vh, cw, vh, ph ? WHITE : acc.rgb565);
          } else if (model.tail & (1u << i)) {  // a longer note goes on: a band from the left
            fb->fillRect(x - gap - ((i % 4 == 0) ? group : 0), y + h - 6, cw + gap + ((i % 4 == 0) ? group : 0), 4,
                         ph ? WHITE : acc.rgb565);
          }
          if (ph) fb->fillRect(x, y + h + 2, cw, 3, WHITE);
        }
        mark_rows(b.y, b.h);
        return;
      }
      // Big type if it fits, otherwise a size down
      const GFXfont *f = &FreeSansBold18pt7b;
      if (text_width(f, model.big) > max_w) f = &FreeSansBold12pt7b;
      draw_text(f, model.big, x, b.y + 32, WHITE, max_w);
      break;
    }
    case R_BAR: {
      fb->fillRect(0, b.y, W, b.h, BLACK);
      // Value bar; while a pad is held with aftertouch on, a thinner pressure bar under it
      bool at = model.at >= 0;
      if (model.bar >= 0) {
        int len = (int)((long)max_w * (model.bar > 127 ? 127 : model.bar) / 127);
        int h = at ? 4 : 6;
        fb->fillRect(x, b.y + 1, max_w, h, DARK);
        fb->fillRect(x, b.y + 1, len, h, acc.rgb565);
      }
      if (at) {
        int len = (int)((long)max_w * (model.at > 127 ? 127 : model.at) / 127);
        fb->fillRect(x, b.y + 6, max_w, 3, DARK);
        fb->fillRect(x, b.y + 6, len, 3, WHITE);
      }
      break;
    }
    case R_STATUS:
      fb->fillRect(0, b.y, W, b.h, BLACK);
      draw_text(&FreeSans9pt7b, model.status, x, b.y + 13, GREY, max_w);
      break;
    case R_FOOTER:
      fb->fillRect(0, b.y, W, b.h, BLACK);
      draw_text(&FreeSans9pt7b, model.footer, x, b.y + 14, model.menu ? GREY : WHITE, max_w);
      break;
    default:
      return;
  }
  mark_rows(b.y, b.h);
}

void on_new_model(const UiModel &old, const UiModel &m) {
  bool all = old.accent != m.accent || old.menu != m.menu || old.help != m.help;
  region_dirty[R_HEADER] |= all || strcmp(old.header, m.header);
  region_dirty[R_LABEL] |= all || strcmp(old.label, m.label) || memcmp(old.help_lines, m.help_lines, sizeof m.help_lines);
  region_dirty[R_BIG] |= all || strcmp(old.big, m.big) || old.grid != m.grid ||
                         old.playhead != m.playhead || old.grid_len != m.grid_len ||
                         memcmp(old.vel, m.vel, sizeof m.vel) || old.tail != m.tail;
  region_dirty[R_BAR] |= all || old.bar != m.bar || old.at != m.at;
  region_dirty[R_STATUS] |= all || strcmp(old.status, m.status);
  region_dirty[R_FOOTER] |= all || strcmp(old.footer, m.footer);
}

// ---- Sending pixels with DMA ---------------------------------------------------
// The frame buffer holds native-endian RGB565. Switching the SPI block to
// 16-bit frames makes it send each pixel high byte first, as the panel wants.

void spi_frame_bits(int bits) {
  spi_hw_t *hw = spi_get_hw(spi0);
  hw_clear_bits(&hw->cr1, SPI_SSPCR1_SSE_BITS);
  hw_write_masked(&hw->cr0, (uint32_t)(bits - 1) << SPI_SSPCR0_DSS_LSB, SPI_SSPCR0_DSS_BITS);
  hw_set_bits(&hw->cr1, SPI_SSPCR1_SSE_BITS);
}

void start_push() {
  int y0 = dirty_y0, y1 = dirty_y1;
  dirty_y0 = H;
  dirty_y1 = 0;
  tft->startWrite();
  tft->setAddrWindow(0, y0, W, y1 - y0);  // leaves CS low and DC in data mode
  spi_frame_bits(16);
  dma_channel_config c = dma_channel_get_default_config(dma_ch);
  channel_config_set_transfer_data_size(&c, DMA_SIZE_16);
  channel_config_set_read_increment(&c, true);
  channel_config_set_write_increment(&c, false);
  channel_config_set_dreq(&c, spi_get_dreq(spi0, true));
  dma_channel_configure(dma_ch, &c, &spi_get_hw(spi0)->dr, fb->getBuffer() + y0 * W, (uint32_t)(y1 - y0) * W, true);
  in_flight = true;
}

bool finish_push() {
  if (dma_channel_is_busy(dma_ch)) return false;
  while (spi_is_busy(spi0)) tight_loop_contents();
  while (spi_is_readable(spi0)) (void)spi_get_hw(spi0)->dr;  // discard what came back
  spi_get_hw(spi0)->icr = SPI_SSPICR_RORIC_BITS;
  spi_frame_bits(8);
  tft->endWrite();
  in_flight = false;
  return true;
}

// ---- Buttons and LED -----------------------------------------------------------

// Note LED brightness per level (PWM duty out of 255). Roughly doubles each
// step, so the levels look evenly spaced. Level 0 = off.
const uint8_t LED_DUTY[8] = {0, 1, 3, 8, 20, 45, 100, 255};

// bits: R=4 G=2 B=1. The LED is active low, so the PWM output is inverted.
void led_set(uint8_t bits, uint8_t level = 0) {
  uint8_t duty = LED_DUTY[level < 8 ? level : 7];
  analogWrite(PIN_LED_R, 255 - ((bits & 4) ? duty : 0));
  analogWrite(PIN_LED_G, 255 - ((bits & 2) ? duty : 0));
  analogWrite(PIN_LED_B, 255 - ((bits & 1) ? duty : 0));
}

void led_flash(uint32_t ms) {
  uint8_t level = g_led_level;
  if (level == 0) return;
  led_set(col(model.accent).led ? col(model.accent).led : 0b111, level);
  led_on = true;
  led_off_at = millis() + ms;
}

void poll_buttons() {
  uint32_t now = millis();
  if (now - btn_polled_at < 2) return;
  btn_polled_at = now;
  uint8_t raw = 0;
  for (int i = 0; i < 4; i++) raw |= digitalRead(PIN_BTN[i]) ? (1u << i) : 0;
  if (raw != btn_last_raw) {
    btn_last_raw = raw;
    btn_changed_at = now;
    return;
  }
  if (raw == btn_stable || now - btn_changed_at < 15) return;  // 15 ms debounce
  uint8_t pressed = btn_stable & ~raw;  // high -> low
  btn_stable = raw;
  for (int i = 0; i < 4; i++) if (pressed & (1u << i)) ui_button_push((uint8_t)i);
}

void begin() {
  // The pack has no MISO; keep GP16 free for the DC line.
  SPI.setRX(NOPIN);
  SPI.setSCK(PIN_LCD_SCK);
  SPI.setTX(PIN_LCD_MOSI);
  tft = new Adafruit_ST7789(&SPI, PIN_LCD_CS, PIN_LCD_DC, -1);
  tft->init(135, 240);
  tft->setRotation(DISPLAY_ROTATION);
  tft->setSPISpeed(62500000);
  tft->fillScreen(BLACK);

  fb = new GFXcanvas16(W, H);
  fb->fillScreen(BLACK);
  dma_ch = dma_claim_unused_channel(true);

  pinMode(PIN_LCD_BL, OUTPUT);
  analogWrite(PIN_LCD_BL, DISPLAY_BRIGHTNESS);
  for (uint8_t p : PIN_BTN) pinMode(p, INPUT_PULLUP);
  pinMode(PIN_LED_R, OUTPUT);
  pinMode(PIN_LED_G, OUTPUT);
  pinMode(PIN_LED_B, OUTPUT);
  led_set(0);

  for (bool &d : region_dirty) d = true;
  started = true;
}

}  // namespace

void dp_note_activity() {
#if DISPLAY_LED_FLASH
  if (!started) return;
  led_flash(40);
#endif
}

void dp_poll() {
  if (!started) {
    // Wait until the USB host has claimed its DMA channel, so we don't take it.
    if (!g_usb_host_ready && millis() < 3000) return;
    begin();
  }

  poll_buttons();
  static uint8_t shown_level = 0xff;
  static bool started_level_known = false;
  if (g_led_level != shown_level) {  // brightness changed in the menu: show it
    shown_level = g_led_level;
    if (shown_level == 0) { led_set(0); led_on = false; }
    else if (started_level_known) led_flash(300);
    started_level_known = true;
  }
  if (led_on && (int32_t)(millis() - led_off_at) >= 0) {
    led_set(0);
    led_on = false;
  }

  if (in_flight && !finish_push()) return;  // DMA still busy

  UiModel m;
  if (ui_fetch(&m, &model_seen)) {
    on_new_model(model, m);
    model = m;
  }

  // Draw at most one region per call so MIDI forwarding never waits long.
  for (int r = 0; r < R_COUNT; r++) {
    if (region_dirty[r]) {
      region_dirty[r] = false;
      render((Region)r);
      return;
    }
  }
  if (dirty_y1 > dirty_y0) start_push();
}

#ifdef HOST_PREVIEW
// Used by the PC-side preview/test build only
const uint16_t *dp_framebuffer() { return fb ? fb->getBuffer() : nullptr; }
#endif

#else  // !DISPLAY_PACK

void dp_poll() {}
void dp_note_activity() {}

#endif
