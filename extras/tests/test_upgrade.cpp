#include <stdio.h>
#include <assert.h>
#include <vector>
#include <deque>
#include <map>
#include "EEPROM.h"
#include "../../app.h"
#include "../../mikro_hw.h"
extern uint32_t g_millis; extern bool connected;
extern std::vector<std::vector<uint8_t>> midi_out;
extern std::deque<std::vector<uint8_t>> in_reports;
extern std::map<int, std::vector<uint8_t>> g_files;
int main() {
  // A version-3 board: settings v3 + one 16-step pattern in EEPROM
  EEPROM.begin(512);
  uint8_t s3[24] = {0x4d, 3, /*ch*/ 4, /*layout drums*/ 3, 48, 0, 0, 100, 0, 0, 1, 1, 0, 11, 1, 4, 120, 1, 0, 0};
  EEPROM.put(0, s3);
  struct { uint8_t magic, version, track; uint8_t vel[16][16]; } op = {0x53, 1, 1, {}};
  op.vel[0][0] = 100; op.vel[0][8] = 90; op.vel[1][4] = 110;
  EEPROM.put(64, op);
  app_init(); connected = true;
  std::vector<uint8_t> r(16, 0); r[0] = RID_BUTTONS; in_reports.push_back(r);
  for (int i = 0; i < 20; i++) { g_millis++; app_poll(); }
  // press Play (bit 22) and run one bar
  size_t start = midi_out.size();
  r[1 + BTN_PLAY / 8] |= 1 << (BTN_PLAY % 8); in_reports.push_back(r); for (int i = 0; i < 5; i++) { g_millis++; app_poll(); }
  r[1 + BTN_PLAY / 8] = 0; in_reports.push_back(r);
  for (int i = 0; i < 1990; i++) { g_millis++; app_poll(); }
  int kicks = 0, snares = 0, chan_ok = 1;
  for (size_t i = start; i < midi_out.size(); i++) { auto &m = midi_out[i]; if ((m[0] & 0xF0) == 0x90) { if (m[1] == 36) kicks++; if (m[1] == 38) snares++; if ((m[0] & 0x0F) != 4) chan_ok = 0; } }
  printf("imported pattern plays: kicks %d snares %d, channel 5 kept: %s\n", kicks, snares, chan_ok ? "yes" : "no");
  assert(kicks == 2 && snares == 1 && chan_ok);
  // stop -> autosave writes pattern 1 file
  r[1 + BTN_STOP / 8] |= 1 << (BTN_STOP % 8); in_reports.push_back(r); for (int i = 0; i < 5; i++) { g_millis++; app_poll(); }
  r[1 + BTN_STOP / 8] = 0; in_reports.push_back(r);
  for (int i = 0; i < 5000; i++) { g_millis++; app_poll(); }
  assert(g_files.count(0));
  printf("ALL UPGRADE CHECKS PASSED\n");
}
