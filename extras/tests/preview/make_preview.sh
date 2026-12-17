#!/bin/sh
# Render the Display Pack screens on a PC with the real Adafruit GFX library and
# write extras/docs/Display Pack preview.png. Needs g++, Python 3 with Pillow, and
# Adafruit GFX: set GFX to its src folder if it isn't found below.
set -eu
cd "$(dirname "$0")"
for d in "${GFX:-}" "$HOME/Arduino/libraries/Adafruit_GFX_Library/src" "$HOME/Arduino/libraries/Adafruit-GFX-Library/src" \
         "$HOME/Arduino/libraries/Adafruit_GFX_Library" "$HOME/Arduino/libraries/Adafruit-GFX-Library"; do
  if [ -n "$d" ] && [ -f "$d/Adafruit_GFX.cpp" ]; then GFX="$d"; break; fi
done
[ -f "${GFX:-}/Adafruit_GFX.cpp" ] || { echo "Adafruit GFX not found: set GFX=/path/to/Adafruit_GFX_Library"; exit 1; }
mkdir -p out
g++ -std=gnu++17 -O1 -w -DARDUINO=10819 -DHOST_PREVIEW -DDISPLAY_PACK=1 -include cstdint -include cstring \
  -I stubs -I "$GFX" -I ../../.. -o out/preview preview.cpp ../../../app.cpp ../../../display_pack.cpp \
  "$GFX/Adafruit_GFX.cpp" fakes_pv.cpp ../stubs/storage_fake.cpp
./out/preview > /dev/null
python3 - <<'PY'
from PIL import Image, ImageDraw
import struct
names = ["1_waiting", "2_note", "3_hpd15", "4_learn_channel", "5_custom_layouts", "6_step_sequencer", "7_mute", "8_menu", "9_help", "10_star_rec"]
W, H, pad, top = 480, 270, 20, 20
out = Image.new("RGB", (2 * W + 3 * pad, 5 * (H + top + pad) + pad), (40, 40, 40))
d = ImageDraw.Draw(out)
for i, n in enumerate(names):
    px = struct.unpack("<%dH" % (240 * 135), open(f"out/{n}.raw", "rb").read())
    im = Image.new("RGB", (240, 135))
    im.putdata([(((v >> 11) & 31) * 255 // 31, ((v >> 5) & 63) * 255 // 63, (v & 31) * 255 // 31) for v in px])
    x, y = pad + (i % 2) * (W + pad), pad + (i // 2) * (H + top + pad)
    d.text((x, y), n, fill=(200, 200, 200))
    out.paste(im.resize((W, H), Image.NEAREST), (x, y + top))
out.save("../../docs/Display Pack preview.png")
print("wrote extras/docs/Display Pack preview.png")
PY
