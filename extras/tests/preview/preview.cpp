#include <stdio.h>
#include <vector>
#include <deque>
#include "Arduino.h"
#include "../../../app.h"
#include "../../../mikro_hw.h"
#include "../../../display_pack.h"
#include "../../../link.h"
const uint16_t *dp_framebuffer();
const uint8_t *app_mikro_screen();
extern std::deque<std::vector<uint8_t>> in_reports;
extern bool connected;
extern int g_dma_pushes, g_dma_rows;
static uint8_t btns[6]; static uint8_t enc = 5, strip = 0;
void send_buttons() { std::vector<uint8_t> r(16, 0); r[0] = RID_BUTTONS; memcpy(&r[1], btns, 6); r[7] = enc; r[10] = strip; in_reports.push_back(r); }
void press(int b) { btns[b / 8] |= 1 << (b % 8); send_buttons(); }
void release(int b) { btns[b / 8] &= ~(1 << (b % 8)); send_buttons(); }
void pad(int idx, int evt, int val) { std::vector<uint8_t> r(64, 0); r[0] = RID_PADS; r[1] = idx; r[2] = evt | (val >> 8); r[3] = val & 0xff; in_reports.push_back(r); }
void run(int ms) { for (int i = 0; i < ms; i++) { g_millis++; app_poll(); for (int k = 0; k < 20; k++) dp_poll(); } }
void dump(const char *name) {
  run(100);
  char fn[64]; snprintf(fn, 64, "out/%s.raw", name);
  FILE *f = fopen(fn, "wb"); fwrite(dp_framebuffer(), 2, 240 * 135, f); fclose(f);
  snprintf(fn, 64, "out/%s.mikro", name);  // the Mikro's screen too
  f = fopen(fn, "wb"); fwrite(app_mikro_screen(), 1, 512, f); fclose(f);
  printf("%-10s dma pushes so far %d, rows %d\n", name, g_dma_pushes, g_dma_rows);
}
void turn(int d) { for (int i = 0; i < (d > 0 ? d : -d); i++) { enc = (uint8_t)((enc + (d > 0 ? 1 : 15)) % 16); send_buttons(); run(3); } }
void hit(int i, int v) { pad(i, PAD_NOTE_ON, v); run(3); pad(i, PAD_NOTE_OFF, 0); run(3); }
int main() {
  app_init(); run(10);
  dump("1_waiting");                                     // before the Mikro is plugged in
  connected = true; run(10); send_buttons(); run(10);
  pad(13, PAD_NOTE_ON, 3000); run(5); pad(13, PAD_NOTE_OFF, 0); run(5);
  dump("2_note");
  press(BTN_PAD_MODE); run(5); release(BTN_PAD_MODE); run(5);   // Drums
  press(BTN_PAD_MODE); run(5); release(BTN_PAD_MODE); run(5);   // HPD-15
  pad(12, PAD_NOTE_ON, 3000); run(5); pad(12, PAD_NOTE_OFF, 0); run(5);
  dump("3_hpd15");
  press(BTN_SHIFT); run(3); press(BTN_PAD_MODE); run(5); release(BTN_PAD_MODE); release(BTN_SHIFT); run(5);  // learn
  pad(12, PAD_NOTE_ON, 3000); run(5); pad(12, PAD_NOTE_OFF, 0); run(5);
  press(BTN_SHIFT); run(3); turn(10); release(BTN_SHIFT); run(5);
  dump("4_learn_channel");
  press(BTN_SHIFT); run(3); press(BTN_PAD_MODE); run(5); release(BTN_PAD_MODE); release(BTN_SHIFT); run(5);  // done
  press(BTN_PAD_MODE); run(20); pad(9, PAD_NOTE_ON, 3000); run(5); pad(9, PAD_NOTE_OFF, 0); run(5);
  dump("5_custom_layouts"); release(BTN_PAD_MODE); run(10);
  press(BTN_STEP); run(5); release(BTN_STEP); run(5);
  for (int i : {0, 4, 8, 12}) { pad(i, PAD_NOTE_ON, 3000); run(5); pad(i, PAD_NOTE_OFF, 0); run(5); }
  pad(8, PAD_NOTE_ON, 3000); run(5); turn(2); pad(8, PAD_NOTE_OFF, 0); run(5);  // step 9: 2 steps long
  press(BTN_PLAY); run(5); release(BTN_PLAY); run(700);
  dump("6_step_sequencer");
  press(BTN_PLAY); run(5); release(BTN_PLAY); run(5);
  press(BTN_STEP); run(5); release(BTN_STEP); run(5);
  press(BTN_MUTE); run(10); pad(12, PAD_NOTE_ON, 3000); run(5); pad(12, PAD_NOTE_OFF, 0); run(5);
  dump("7_mute"); release(BTN_MUTE); run(10);
  press(BTN_MASCHINE); run(5); release(BTN_MASCHINE); run(5);
  turn(22);
  dump("8_menu");
  press(BTN_MASCHINE); run(5); release(BTN_MASCHINE); run(5);
  press(BTN_STAR); run(5); release(BTN_STAR); run(5);   // tap Star: this mode's help
  dump("9_help");
  press(BTN_STAR); run(5); release(BTN_STAR); run(5);
  press(BTN_STAR); run(5); press(BTN_REC); run(5);        // hold Star + Rec
  dump("10_star_rec");
  release(BTN_REC); release(BTN_STAR); run(5);
  return 0;
}
