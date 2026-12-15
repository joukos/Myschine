// Note LED brightness: v5 -> v6 upgrade keeps settings, adds full brightness; menu changes it.
#include <stdio.h>
#include <assert.h>
#include <string.h>
#include <vector>
#include <deque>
#include "EEPROM.h"
#include "../../app.h"
#include "../../link.h"
#include "../../mikro_hw.h"
extern uint32_t g_millis; extern bool connected;
extern std::deque<std::vector<uint8_t>> in_reports;
static std::vector<uint8_t> r(16, 0);
static void run(int ms) { for (int i = 0; i < ms; i++) { g_millis++; app_poll(); } }
static void press(int b) {
  r[1 + b / 8] |= 1 << (b % 8); in_reports.push_back(r); run(5);
  r[1 + b / 8] &= ~(1 << (b % 8)); in_reports.push_back(r); run(5);
}
static void turn(int d) { for (int i = 0; i < (d < 0 ? -d : d); i++) { r[7] = (r[7] + (d < 0 ? 15 : 1)) & 15; in_reports.push_back(r); run(3); } }
int main() {
  EEPROM.begin(512);
  // v5 settings: channel 10, HPD layout, custom map, everything else typical
  uint8_t s5[39] = {0x4d, 5, 9, 4, 48, 0, 0, 100, 0, 0, 1, 1, 0, 11, 1, 4, 120, 1, 0, 0, 60, 0, 0};
  for (int i = 0; i < 16; i++) s5[23 + i] = 40 + i;
  EEPROM.put(0, s5);
  app_init(); connected = true;
  r[0] = RID_BUTTONS; in_reports.push_back(r); run(20);
  printf("after upgrade: led level %d\n", g_led_level);
  assert(g_led_level == 7);
  uint8_t back[40]; EEPROM.get(0, back);
  // open settings and walk to "Note LED": it is item index 19 (after Pad colour)
  press(BTN_MASCHINE);
  turn(20);
  press(BTN_LEFT); press(BTN_LEFT); press(BTN_LEFT);
  printf("after 3x Left: %d\n", g_led_level); assert(g_led_level == 4);
  for (int i = 0; i < 9; i++) press(BTN_LEFT);
  printf("floor: %d\n", g_led_level); assert(g_led_level == 0);
  press(BTN_RIGHT); assert(g_led_level == 1);
  press(BTN_MASCHINE);  // save and close
  run(100);
  EEPROM.get(0, back);
  printf("saved: version %d channel %d layout %d custom[0] %d led %d\n", back[1], back[2] + 1, back[3], back[23], back[39]);
  assert(back[1] == 12 && back[2] == 9 && back[3] == 4 && back[23] == 40 && back[39] == 1);
  printf("ALL LED CHECKS PASSED\n");
}
