# Myschine

![Maschine Mikro MK3 with lit pads, next to a Pico Display Pack and an M-VAVE FM-1](extras/docs/myschine.jpg)

Use a Native Instruments **Maschine Mikro MK3** as a standalone MIDI controller with
no computer and no NI software. A small RP2040 or RP2350 board talks to the Mikro over USB and
sends MIDI out of a 3.5 mm TRS jack (for example into an M-VAVE FM-1). It also shows
up as a USB MIDI device when you plug it into a computer. On a Pico you can add a
Pimoroni **Pico Display Pack** for a colour screen that shows named controls.

```
Mikro MK3 ──USB──> [ Feather RP2040 USB Host ] ──TRS MIDI──> FM-1 MIDI IN
                          │
                          └─USB-C── power (and optional computer: USB MIDI + console)
```

The Mikro's own firmware isn't touched. It already sends raw pad, button, encoder and
touch-strip data over USB HID. NI's software normally turns that into MIDI on the
computer; this board does that job instead.

## Hardware

Either of these:

- **Adafruit Feather RP2040 with USB Type A Host** (product 5723). The Mikro plugs
  straight into its USB-A port.
- **Raspberry Pi Pico, Pico W, Pico 2 or Pico 2 W**, plus a female USB-A socket (a breakout board, or the
  socket end of a cut USB extension cable). See the wiring below. Optionally add a
  **Pimoroni Pico Display Pack** (the original 240×135 one).

You also need:

- A 3.5 mm TRS socket, a 10 Ω and a 33 Ω resistor.
- A USB power supply or power bank on the board's own USB port. That 5 V also powers
  the Mikro, so allow at least 500 mA for its LEDs and screen.

### USB-A socket wiring (Pico boards only)

The board's own micro-USB port stays free for power and an optional computer
connection. The Mikro gets a second USB port made from two GPIO pins.

| USB-A socket | Pico pin | Usual cable colour |
|---|---|---|
| VBUS (5 V) | **VBUS** (pin 40) | red |
| D+ | **GP2** (pin 4) | green |
| D− | **GP3** (pin 5) | white |
| GND | **GND** (pin 3 or 8) | black |

The pinout is the same on all four Pico boards. GP2/GP3 keep the USB port clear of the pins the Display Pack uses (GP6–8 and
GP12–20), so the wiring is the same with or without the pack.

- Cheap cables don't always follow the colour code. Check with a meter if you can.
- Direct wires work. 22–27 Ω resistors in series with D+ and D− are good practice but
  optional.
- VBUS only carries 5 V when the Pico is powered through its micro-USB port. If you
  power it through VSYS instead, feed the socket's 5 V from that same supply.
- **Keeping the USB link solid.** The USB port is made in software, so it is more
  sensitive to wiring than a real one. Keep D+ and D− short (under ~10 cm), twisted
  together, and next to GND; add **22 Ω resistors in series** with D+ and D− at the
  Pico (the PIO USB library recommends them); and avoid extra adapters and joints
  between the Pico and the Mikro. A solid socket and the shortest good cable make
  the biggest difference.
- **Pico W:** the firmware doesn't use Wi-Fi or Bluetooth. Build for (or flash) the plain
  **Raspberry Pi Pico** target. On a Pico W the Wi-Fi chip would otherwise start at boot
  and take over PIO blocks the USB port needs. The Pico W's on-board LED is wired to the
  Wi-Fi chip, so it stays off. The same applies to the Pico 2 W with the plain
  **Raspberry Pi Pico 2** target.
- **Pico 2 / Pico 2 W:** early RP2350 chips (stepping A2, marked on the chip) have
  erratum E9, which weakens the internal pull-downs the USB port relies on. If the
  Mikro isn't detected, or unplugging it isn't noticed, add a **15 kΩ resistor from
  D+ to GND and from D− to GND**. Chips from stepping A4 on don't need them.

### MIDI out wiring (3.3 V MIDI, per the MIDI Association's CA-033 spec)

| Feather pin | Pico pin | Through | TRS (Type A) | DIN equivalent |
|---|---|---|---|---|
| TX (GPIO0) | GP0 (pin 1) | 10 Ω | **Tip** | pin 5 |
| 3V | 3V3 OUT (pin 36) | 33 Ω | **Ring** | pin 4 |
| GND | GND (pin 3) | — | **Sleeve** | pin 2 |

Type B devices have tip and ring swapped. The FM-1 manual doesn't say which type its
jack is, so if Type A doesn't work, swap tip and ring. Getting it wrong does no harm.

**A DIN socket as well:** wire it as a second output with its own pair of resistors,
in parallel with the jack: GP0 → 10 Ω → DIN pin 5, 3V3 → 33 Ω → DIN pin 4, GND → DIN
pin 2. Leave pins 1 and 3 unconnected. Pin numbers are moulded into the socket; on the
solder side, looking at the pins, they run 1-4-2-5-3 in an arc. Both outputs then send
the same MIDI. The firmware sets GP0 to 12 mA drive so it can sink both loops.

On the FM-1, set **Note Channel** (Globe mode, page 1) to the bridge's MIDI channel
(default 1).

### Pico Display Pack

Plug the pack onto the Pico as usual. Nothing else to wire, and no settings to change:
the Pico firmware always drives it, and without the pack that output just goes nowhere.

The pack covers the Pico's pins, but you still need GP0, GP2, GP3, 3V3, VBUS and GND
for the USB-A socket and the MIDI jack. The easiest way is to solder those wires to
the header pins where they come through the top of the Pico, right after you solder
the headers. The top is the side facing away from the screen. Pimoroni's Pico
Omnibus or Decker also work: they give you a second set of pins.

What it shows:

- **Top bar:** MIDI channel, pad layout and root note, in the pad colour.
- **Middle:** the last thing you did, in big type, with its name. For example "Cutoff
  (strip, CC 74)" with the value and a bar, or the note name and velocity.
- **Pressure:** with aftertouch on, a thin white bar under the value bar shows the
  aftertouch being sent while you hold a pad, and disappears when you let go. The
  Mikro's own screen shows the same as a small meter at its right edge. It's display
  only: it doesn't change what's sent, and the Mikro's meter updates at most about
  8 times a second, so it doesn't crowd the pad lights.
- **Bottom:** velocity curve, aftertouch mode and the program number.
- **Settings menu:** the current item and its value, plus which item is next.

**Naming controls:** edit `cc_names.h`. Every CC number listed there is shown by name
on both screens: the touch strip's CC, the button CCs, and anything else. For example,
`{20, "Arp on/off"}` makes the Star button show "Arp on/off (Star, CC 20)".

**Pack buttons:**

| Button | Normal | In the settings menu |
|---|---|---|
| **A** | Open settings | Save and close |
| **B** | Send the chosen program change | Next item |
| **X** | Octave up | Value up |
| **Y** | Octave down | Value down |

The pack's RGB LED flashes in the pad colour on every note. Set its brightness
with **Note LED** in the settings menu: Off, or 1 to 7 (7 is full, the default).
It flashes at the new level as you change it. In `config.h`,
`DISPLAY_LED_FLASH 0` removes the flash entirely, `DISPLAY_BRIGHTNESS` sets the backlight, and
`DISPLAY_ROTATION 3` turns the picture upside down.

The screen redraws only what changed and sends it with DMA in the background, so
drawing never holds up MIDI.

## Flashing

**Prebuilt:** download the `.uf2` files from the repository's **Releases** page, put the
board in bootloader mode and copy the right file to the `RPI-RP2` drive that appears.
All files are built for 120 MHz.

- Feather: hold BOOT and tap RESET, then copy `Myschine-<version>-feather.uf2`.
- Pico or Pico W: hold BOOTSEL while plugging in USB, then copy `Myschine-<version>-pico.uf2`.
  It includes Display Pack support and works with or without the pack.
- Pico 2 or Pico 2 W: the same, with `Myschine-<version>-pico2.uf2` on the `RP2350` drive.

**From source (Arduino IDE 2):**

1. In Preferences, add this board manager URL:
   `https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json`
2. In Boards Manager, install **Raspberry Pi Pico/RP2040/RP2350** (Earle Philhower).
3. In Library Manager, install **Pico PIO USB**, **Adafruit GFX Library** (it pulls in
   Adafruit BusIO) and **Adafruit ST7735 and ST7789 Library**.
4. Under Tools, set:
   - Board: **Adafruit Feather RP2040 USB Host**, **Raspberry Pi Pico** (also for a
     Pico W) or **Raspberry Pi Pico 2** (also for a Pico 2 W)
   - CPU Speed: **120 MHz** (or 240). PIO USB needs a multiple of 12 MHz.
   - USB Stack: **Adafruit TinyUSB**
   - Flash Size: one **with FS: 256KB**, e.g. "2MB (Sketch: 1792KB, FS: 256KB)" on the
     Pico, "4MB (Sketch: 3840KB, FS: 256KB)" on the Pico 2. The patterns are stored there; without it they're lost at power-off (the
     console says so). The prebuilt files already use this.
5. Open `Myschine.ino` and upload.

Last compiled against arduino-pico 6.4.0 (Adafruit TinyUSB 3.7.7) and Pico PIO USB 0.7.3.

## Controls

**Pads** play notes. Bottom-left is the lowest note. They light dim in the pad colour,
root notes light white, and a pad turns bright while held.

| Control | Does |
|---|---|
| **Left / Right** | Octave down / up (**Shift**: semitone). In Custom layouts: the pads you're holding, or all pads if none (see below). Not in the GM and HPD-15 drum maps |
| **Keyboard** | Cycle layouts: Chromatic → Major → Minor |
| **Chords** (tap) | Chords mode on / off (see below) |
| **Chords + turn** | Chord type; **Shift**: inversion |
| **Pad Mode** | Drum layouts, cycling: Drums (GM map, editable in `config.h`) → HPD-15 → Custom |
| **Hold Pad Mode + pad** | Pick one of the 16 Custom layouts (see below) |
| **Shift + Pad Mode** | Learn mode for the current Custom layout (see below) |
| **Fixed Vel** | Toggle fixed velocity |
| **Lock + pad** | Hold the pad's note (or chord) after you let go; **Lock + pad** again ends it. For a drone, a bass note or a synth's own arpeggiator. The Lock button lights while any note is held |
| **Shift + Lock** | End all held notes |
| **Note Repeat** | Hold for note repeat, or tap to lock it on / off (see below) |
| **Tempo + encoder turn** | Tempo, 40–240 BPM (**Shift**: steps of 5) |
| **Tap** | Tap tempo (taps within 2 s of each other count) |
| **Pitch / Mod** | Touch strip sends pitch bend (snaps back when released) / CC 1 |
| **Encoder turn** | Choose a program number; **push** sends the Program Change |
| **Shift + encoder turn** | MIDI channel |
| **Maschine** or **Shift + encoder push** | Open / close settings |
| **Shift + Maschine** | Reconnect the Mikro (USB reset), if its screen or LEDs stop updating |
| **Star** | Help for the current mode (see below) |
| Every other button | Sends a CC: 127 when pressed, 0 when released (table below) |

**Help (Star).** Tap **Star** to list the controls for the current mode (play,
drums, Custom, learn, step or settings); tap it again, or press any other button, to
close it. That button still does its job, and the pads keep playing while help is
open. **Hold Star** to show the list only while held. **Star + a button, pad or the
touch strip** shows just what that control does in this mode, without triggering it.
Turn the encoder to scroll. The Mikro's screen shows three lines at a time, the
Display Pack six.

**Held notes (Lock + pad)** keep the note, chord and channel they started with, so
changing octave or layout doesn't cut them. Several can be held at once. Tapping a
held pad without Lock plays it as an ordinary note, which ends when you let go.
They don't use note repeat or aftertouch. While recording, a held note goes into the
pattern with its whole length. Unplugging the Mikro ends them.

**Settings menu:** turn the encoder to pick an item, use **Left / Right** to change it
(hold **Shift** for steps of 10), and push the encoder or press **Maschine** to save and
exit. The menu covers MIDI channel, pad layout, root note, velocity curve
(Linear/Soft/Hard), fixed velocity on/off and value, aftertouch (Off/Poly/Channel),
touch strip mode and CC, a "Mikro USB" counter of stalls and resets, note repeat rate, tempo, gate and velocity, swing, Rec quantize, clock source, clock out, button CCs on/off, MIDI outputs (DIN+USB / DIN / USB), pad
colour, Note LED brightness (Display Pack), USB→DIN thru, Pad input and its channels, and factory reset.

Settings from an earlier Myschine version are kept when you update; the new ones
start at their defaults. Settings changed with buttons are saved automatically after about 4 seconds of no
changes, once no pad is held.

### Drum layouts: HPD-15 and Custom

**HPD-15** plays a Roland HandSonic HPD-15 with its factory note numbers (manual
p. 76), laid out like the instrument. Pad colours follow its rings: inner pads (A)
in the pad colour, B orange, C green, kick red.

| Mikro row | Pads (HPD-15 pad: note) |
|---|---|
| top | B4: 65, B5: 66, C1: 68, C2: 69 |
| 2nd | B2: 62, B3: 63, C3: 70, C4: 72 |
| 3rd | B1: 61, A2: 64, A4: 71, C5: 73 |
| bottom | A1: 60, A3: 67, **Kick**: 77, A5: 74 |

- **Set the MIDI channel to 10** (Shift + turn): the HPD-15 receives its pads on
  its "Pad CH", which is 10 from the factory.
- The **Kick** pad sends Trigger 1's note (77). It only sounds if the patch has a
  sound on Trigger 1 (the kick trigger input).
- The HPD-15 only responds to the note numbers set in the current patch (EDIT >
  PAD MIDI > Note No.). Patches with changed note numbers won't match: use Custom.

**Custom** is a layout you set yourself. There are 16 of them, **Custom 1–16**, kept in
the board's flash like the patterns.

- **Hold Pad Mode and hit a pad** to pick a Custom layout. Pads are numbered as
  printed (1 = bottom-left). While you hold Pad Mode, the pads show the current
  layout in white, saved ones in the pad colour, and empty ones dark; the screens
  show the same.
- **Picking an empty one** starts it as a copy of whatever you were playing: another
  Custom layout (channels included), the HPD-15 or GM map, or a melodic layout.
- **Shift + pad** (while holding Pad Mode) copies the current Custom layout to that
  pad's slot, without switching to it.
- A **quick tap** of Pad Mode still cycles Drums → HPD-15 → Custom, coming back to the
  Custom layout you used last. Holding it to look and letting go changes nothing.
- Factory reset keeps the Custom layouts, like the patterns.

**Learn mode** (Shift + Pad Mode) edits the current Custom layout. Started from another
layout, it first copies that layout into the current Custom slot (replacing it). To
build a new one from, say, Chromatic without touching your others: switch to Chromatic,
hold Pad Mode and hit an empty pad (that copies Chromatic there), then start learn mode.
In learn mode:

1. Hit a Mikro pad to pick it (it plays, so you hear what it does).
2. Set its note: **turn the encoder** (**Left / Right**: octaves, **Shift**:
   semitones; it plays each new note, unless you're holding that pad), or **play the note on another instrument** that sends MIDI to the board
   over USB. With the mioXL, route the HPD-15's MIDI out to Myschine, then just hit
   the HPD pad you want. A note played in only sets the note, not the channel.
3. Optionally give it its own MIDI channel: **Shift + turn**. Turned all the way down,
   the pad follows the MIDI channel setting (the default); otherwise it always plays
   on its own channel, 1–16. You hear the note on the new channel as you turn.
4. Repeat for other pads, then **Shift + Pad Mode** again to finish.

Learn mode numbers the pads as they're printed on the Mikro (1 = bottom-left).

**Pitching pads while playing** doesn't need learn mode. In a Custom layout, hold one
or more pads and press **Left / Right** to move just those pads an octave (**Shift**:
a semitone); with no pads held it moves all 16. Notes already playing go on
unchanged and the new pitch sounds from the next hit, so nothing retriggers. The
change is saved into the layout; press the other way to undo it. A move that would
push a pad past note 0 or 127 is refused rather than squashing the intervals.

With per-pad channels, one Custom layout can play several instruments: say the kick
on one synth, a few melody pads on another, and percussion on a third. In the Custom
layout:

- Pads with their own channel light up in a colour for that channel (channel 1 red,
  2 orange, 3 yellow, 4 lime, 5 green, 6 mint, 7 cyan, 8 blue, 9 violet, 10 purple,
  11 magenta, 12 fuchsia, 13–16 light orange, warm yellow, turquoise, plum). Pads
  following the MIDI channel setting use the pad colour.
- Note repeat, the sequencer and aftertouch follow each pad's channel. Channel
  pressure goes to each channel separately, from the pads held on it.
- Pitch bend, the touch strip CC, button CCs and program changes still go to the MIDI
  channel setting.
- Shift + turn outside learn mode still changes the MIDI channel setting; only pads
  without their own channel move with it.
- Learning again from another layout starts a fresh map, with every pad back on the
  MIDI channel setting.

### Note repeat

Works like Maschine's: while it's on, any pad you hold keeps retriggering in time.

- **Hold Note Repeat** and play pads: they repeat for as long as you hold both.
- **Tap Note Repeat** (shorter than 0.4 s, without playing anything) to lock it on, so
  both hands are free. Tap again to switch it off. The button lights while locked.
- **Rate:** while holding Note Repeat, touch the strip (eight zones, left to right:
  1/4, 1/4T, 1/8, 1/8T, 1/16, 1/16T, 1/32, 1/32T) or turn the encoder. The strip LEDs
  show the zones and the current rate. Default 1/16.
- **Velocity follows how hard you hold the pad**, so you can swell and fade a roll by
  pressing harder or lighter. In settings, **Repeat velocity: First hit** keeps the
  velocity of the first hit instead, and Fixed Vel overrides both.
- **Note gate** (settings): how long each repeated note lasts, from 25 % of a step to
  legato. Sequencer steps use it too unless they have a length of their own.
- The first hit plays the moment you press the pad and starts the grid. Pads pressed
  later play at once and then join the same grid.
- The Tap button blinks on the beat while note repeat is on, and the screens show the
  rate and tempo.

### Syncing to a computer's clock

When the board is plugged into a computer and the DAW sends MIDI clock to the
"Myschine" MIDI port, note repeat follows it automatically:

- Repeats land on the DAW's grid, counted from when you press Play (MIDI Start) or
  from the song position the DAW sends, so 1/16 hits line up with the DAW's 16ths.
- The screens show **Synced to USB clock** and the DAW's tempo, marked "USB". Tempo
  and Tap are ignored while synced.
- If the clock stops arriving for 0.3 s (the DAW stops sending it), the internal tempo
  takes over again.
- With **USB → DIN thru** on (the default), the clock also goes out of the TRS jack, so
  the FM-1 can follow the DAW's tempo too, if its firmware listens to clock.
- **Clock source: Internal** in settings ignores the computer's clock.

In the DAW, enable "send MIDI clock" (sometimes called "MIDI sync" or "clock out")
for the Myschine port. Many DAWs only send clock while playing.

The same works with any USB host that passes clock along, for example a MIDI hub
like the mioXL routing clock from a drum machine. Start and Stop from the master also
start and stop the step sequencer.

### Chords

Tap **Chords** and each pad plays a chord built on its note; tap again for single notes.
The button is bright while chords are playing (dimmer if they're on but you're in a
drum layout, where pads always play single notes).

- **Major and Minor layouts** play the chord that belongs to the key on each pad's
  scale note: in C major, pad 1 is C, pad 2 Dm, pad 5 G, pad 7 Bdim. Hold Chords and
  turn to pick **Triads**, **Sevenths** (Cmaj7, Dm7, G7, ...) or **Power** chords
  (root, fifth, octave).
- **Chromatic and Custom layouts** play the same shape on every pad. Hold Chords and
  turn to pick Major, Minor, 7, Maj 7, Min 7, Sus 2, Sus 4, Dim or Power.
- **Chords + Shift + turn** picks the inversion: root position, 1st, 2nd or 3rd
  (sevenths). Inversions keep chord changes close together on the keyboard. Power
  chords aren't inverted.
- Turning while holding Chords also turns chords on; holding the button shows the
  current type and inversion on both screens.
- The screens name each chord as you play it, inversion included (G7/B).
- Note repeat repeats the whole chord, the sequencer plays chords for steps when Chords
  is on, Pad input notes from USB play chords, and poly aftertouch reaches every note.
  A chord's note-offs always match the notes it started with, even if you change the
  chord settings while holding a pad.
- Learn mode plays single notes, so you hear the note you're setting.
- Chords mode, its types and inversion are saved with the settings.

### Mute and solo

**Mute + pad** silences that sound in the sequencer; its steps keep running, so
unmuting brings it straight back in time. **Solo + pad** plays only the soloed sounds
(hit more pads to solo several; hit a soloed one again to unsolo it). A muted sound
stays silent even if soloed.

- While you hold Mute, the pads show the sounds: muted ones red, the others in the
  pad colour (brighter if they have steps). While you hold Solo, soloed ones are
  white. The screens show the same as a row of 16 cells.
- The Mute and Solo buttons light up while anything is muted or soloed.
  **Shift + Mute** unmutes everything; **Shift + Solo** ends the solo.
- Mutes apply to the sequencer only: you can still play a muted pad live, and Pad
  input notes from USB play too. Recording isn't affected.
- They're the same for every pattern, so switching patterns doesn't bring a muted
  sound back, and they aren't saved: after a restart everything plays.

### Pad input: play the pads from other gear

With **Pad input** on in settings, notes 36–51 coming in over USB play Mikro pads
1–16 (as printed: note 36 = pad 1, bottom-left). They go through the current layout
exactly like a finger on the pad, so Myschine works as a small MIDI router: a drum
pad controller, keyboard or sequencer plays whatever the layout says, and a Custom
layout with per-pad channels sends each pad to its own instrument. Switch Custom
layout and all the routing changes at once.

- **Pad input channels** picks which incoming channels count, shown as one range:
  "1-16 (all)", "10", "1-3" and so on. Left/Right move the last channel, Shift +
  Left/Right the first.
- The incoming velocity is kept (Fixed Vel still applies). The velocity curve is only
  for the Mikro's own pads.
- Pads light up, note repeat works on held notes, and with Rec on the sequencer records
  them, as with the real pads. In step mode, incoming notes play sounds; they don't set
  steps.
- A real finger and an incoming note on the same pad don't cut each other off: each
  ends only its own note.
- The notes Pad input takes don't also go out raw through USB → DIN thru, so nothing
  doubles. Everything else passes through as before.
- In learn mode, incoming notes set the selected pad's note instead of playing pads.
- Input is over USB only (there's no MIDI in jack); with a hub like the mioXL any
  instrument can reach it. Other gear that uses a different first note: change
  `PAD_INPUT_BASE` in `config.h`.

### Sending clock (Myschine as the master)

Turn on **Clock out** in settings (next to Clock source) and Myschine sends MIDI
clock at its own tempo, to the outputs chosen in **MIDI outputs** (TRS jack and/or
USB, so the mioXL can pass it on to other gear):

- The clock runs all the time, also while stopped, so followers always know the tempo.
  Tempo, Tap and Tempo + turn change it right away.
- **Play** sends Start (the next clock is beat 1, in time with the sequencer's step 1),
  **Stop** sends Stop, and **Restart** sends Start again.
- Swing isn't in the clock; followers use their own swing settings.
- While Myschine follows a USB clock (Clock source Auto with a clock coming in, or
  started by a USB master), it sends no clock or Start/Stop of its own. The master's
  clock reaches the TRS jack through USB → DIN thru instead, so followers never get two
  clocks.
- With **Clock source: Internal** and Clock out on, a computer's clock and Start/Stop
  are kept off the TRS jack, for the same reason.
- Don't route Myschine's own USB output back to its input (for example in the
  mioXL): it would see its own clock as a USB clock. Set Clock source to Internal if
  that routing is needed.

### Step sequencer

16 patterns, each 1–64 sixteenth-note steps (up to four bars), with every sound (pad)
as its own track. Plays on the internal tempo or the USB clock. Patterns are saved to
flash, so they're still there after power-off.

| Control | Does |
|---|---|
| **Step** | Step mode on / off |
| **Pads in step mode** | 16 steps of the shown page (top-left is the page's first step, reading like text). Tap to set or clear a step; how hard you tap sets its velocity |
| **Hold a step + turn encoder** | That step's note length, in whole steps (**Shift**: sixths of a step), up to four bars. Turning below the shortest gives **Gate** (the Note gate setting) |
| **Left / Right in step mode** | Previous / next page of 16 steps (turns Follow off). **Shift + Left / Right** still transposes by a semitone |
| **Follow** | Step mode page follows the playhead (on by default) |
| **Select + pad** | Choose which sound step mode edits (plays it briefly). Playing a pad in play mode also selects it |
| **Play** | Start from step 1 / stop |
| **Stop** | Stop |
| **Restart** | Back to step 1 while playing (internal tempo only) |
| **Rec** | Record what you play into the pattern, with how long you hold each pad (starts playback if stopped). Works with note repeat |
| **Shift + Rec** | Rec quantize on / off: hits go onto the nearest step (on, the default), or keep their exact timing (off). Also in the settings menu |
| **Erase + pad** | Clear that sound's steps |
| **Shift + Erase** | Clear the whole pattern |
| **Mute + pad** | Mute / unmute that sound in the sequencer |
| **Solo + pad** | Solo / unsolo that sound (several can be soloed) |
| **Shift + Mute** / **Shift + Solo** | Unmute everything / end solo |

**Patterns** (hold **Pattern**; the pads become the 16 patterns: current one white,
ones with notes in the pad colour, empty ones off, a queued one orange):

| While holding Pattern | Does |
|---|---|
| **Pad** | Switch to that pattern. While playing, the switch happens when the current pattern reaches its end |
| **Shift + pad** | Copy the current pattern to that pad (overwrites it) |
| **Turn encoder** | Length in whole bars, 16 → 32 → 48 → 64 steps (**Shift**: one step at a time) |
| **Duplicate** | Double: copy the steps after themselves and double the length (up to 64) |

Shortening a pattern hides its later steps but keeps them, so lengthening it again
brings them back.

**Swing:** hold **Swing** and turn the encoder, 50 % (straight, off) to 75 %. It delays
every second 16th: 54–58 % is a light shuffle, 66 % a triplet feel. It applies to the
sequencer and to 1/16 note repeat while the sequencer plays or a clock is synced.
Recording takes it into account, so a hit near a swung step lands on that step.
Also in the settings menu. The Swing button lights while swing is on.

- **In step mode** the pads show the selected sound's steps in the pad colour
  (brighter = louder), faint marks on beats 1–4, and the playhead in white. Pads past
  the end of the pattern are dark. For patterns over 16 steps, the touch strip shows
  the pages: the shown page bright, the playing one medium. The Display Pack shows a
  row of bars (height = velocity) and "page / pages" in the top bar.
- **Recording** overdubs: it adds and replaces steps but never removes them. A hit
  just before a step goes onto that step and isn't played twice. Letting go of the pad
  sets the note's length; note repeat hits use the Note gate.
- **Rec quantize off** keeps each hit's exact timing: it goes onto the step just
  played, with how late it came (to 1/96 of a step). Step mode shows it on that step.
  Swing changes later move such notes along with their step.
- **Note lengths:** a note lasts its own length, or until the same sound's next
  step, whichever comes first. A step without a length of its own uses Note gate,
  as do steps set by tapping and patterns from before version 0.4.0. In step mode,
  steps a long note reaches into light dimly in white, with a line on the Mikro's
  screen and a band on the Display Pack.
- **A pad held with note repeat on** plays live instead of its pattern.
- **Notes follow the layout:** a track is a pad, so it plays whatever note that pad
  plays now. Transposing or changing layout changes what the pattern plays.
- **Saving** happens when the sequencer is stopped, because writing to flash would
  interrupt playback for a moment. Changes made while playing are saved after you stop.
- **Updating from an earlier version** brings your single pattern over as pattern 1.

**Button CCs.** These use CC numbers the MIDI spec leaves undefined, so they won't
accidentally change synth parameters. Map them on the receiving end, or edit
`BUTTON_CC` in `app.cpp`.

| CC | Button | CC | Button | CC | Button |
|---|---|---|---|---|---|
| 21 | Browse | 27 | Perform | 30 | Auto |
| 22 | Volume | 28 | Notes | 106 | Scene |
| 25 | Plugin | 29 | Group | 108 | Events |
| 26 | Sampling | | | 109 | Variation |

Star, Tempo, Tap, Swing, Note Repeat, Lock, Play, Stop, Rec, Restart, Erase, Step, Select,
Pattern, Duplicate, Follow, Mute, Solo and Chords have their own jobs (above) and don't
send CCs.

**USB to a computer:** the board appears as a MIDI device called "Myschine" with the
same output as the DIN jack. MIDI sent from the computer is passed through to the DIN
jack (USB→DIN thru), so the board also works as a USB-to-MIDI interface for the FM-1.
The serial console (115200 baud) shows status messages.

## First power-up: things to check

The USB protocol comes from the open-source Linux driver, and the logic has been tested
on a PC with simulated Mikro input. It hasn't run on real hardware yet. If something is
off, it's most likely one of these. Open the serial console to see what's happening.

1. **LEDs and screen stay dark, but pads play.** On connect, the console prints whether
   the Mikro has an interrupt OUT endpoint. The code handles both cases, but this is the
   least certain part.
2. **Velocity feels low or notes double-trigger.** Set `PAD_DEBUG 1` in `config.h` and
   look at the raw pad events. If a light "PressOn" arrives before "NoteOn", set
   `PAD_TRIGGER_ON_PRESS 0`.
3. **Pads are upside down** (top-left plays the lowest note). Change `pad_pos()` in
   `app.cpp` to `return idx;`.
4. **Encoder runs backwards.** Set `ENCODER_REVERSE 1`.
5. **The Mikro isn't recognised at all.** TinyUSB in this core can only read USB
   configuration descriptors up to 256 bytes. If the Mikro's is bigger, enumeration
   fails. The console will show nothing after "waiting for the Mikro". Report that and
   it can be worked around.
6. **The Mikro's screen and pad LEDs freeze while notes keep working**, or the
   Mikro shows an error and needs replugging. The Mikro stopped accepting data, most
   often because of a flaky USB connection (see "Keeping the USB link solid" below).
   The board limits what it sends (about 33 LED and 20 screen updates a second, the
   screen only when it changes), and if the Mikro stops taking data for 1.5 s it
   resets its USB connection, like a replug without cutting power; playback carries
   on. At most once every 10 s, so a Mikro that a reset doesn't fix doesn't keep
   dropping out. **Shift + Maschine** does the same reset by hand. Settings > **Mikro
   USB** counts how often the board had to step in. If its own error screen stays up,
   only unplugging the Mikro (cutting its power) clears it.
7. Saving settings writes to flash, which pauses USB for about 50 ms. That's why saving
   waits until no pad is held.

## Files

| File | What it is |
|---|---|
| `Myschine.ino` | Core 0: USB MIDI device, serial MIDI out, thru. Core 1: USB host setup |
| `mikro_driver.*` | Small TinyUSB host class driver that claims the Mikro. TinyUSB's own HID driver can't send reports over 64 bytes, and the Mikro needs 81 and 265 |
| `app.*` | Controller logic: pads, buttons, encoder, strip, menu, LEDs, screen |
| `mikro_hw.h` | Mikro MK3 protocol constants |
| `mikro_screen.h` | Adafruit GFX canvas in the Mikro's screen format |
| `link.*` | Cross-core plumbing: MIDI and log queues, screen content, pack buttons |
| `config.h` | Pins and behaviour switches |
| `cc_names.h` | Names for CC numbers, shown on the screens |
| `help.h` | Star help: the controls for each mode, one line each, shared by both screens |
| `display_pack.*` | Pico Display Pack: drawing, DMA screen updates, buttons, LED |
| `thru.*` | Computer → DIN thru, message by message, leaving out notes Pad input plays |
| `storage.*` | Pattern and Custom layout files in the flash file system |
| `extras/tests/` | Host tests: the controller logic built and run on a PC (see below) |
| `extras/docs/` | Cheat sheets, tune sheet, wiring reference, Display Pack preview, and the scripts that make them |

The Arduino IDE builds only the files at the top level, so `extras/` never ends up in
the firmware.

## Development

**Building with arduino-cli** (the same settings as the release files):

```
arduino-cli compile --fqbn rp2040:rp2040:rpipico:freq=120,usbstack=tinyusb,flash=2097152_262144 Myschine
arduino-cli compile --fqbn rp2040:rp2040:adafruit_feather_usb_host:freq=120,usbstack=tinyusb,flash=8388608_262144 Myschine
```

Built and tested with arduino-pico 6.4.0 (Adafruit TinyUSB 3.7.7 bundled), Pico PIO
USB 0.7.3, Adafruit GFX and Adafruit ST7789. The folder must be called `Myschine`,
like the `.ino` file.

**Host tests.** `extras/tests/run_tests.sh` builds the controller logic (`app.cpp`,
`thru.cpp`) for the PC with the Mikro, USB, flash and clocks faked, and runs 15 test
programs: layouts, chords, note repeat, clock in and out, the sequencer, patterns,
mute and solo, Custom layouts and per-pad channels, Pad input and the thru filter,
settings upgrades from every earlier version, and the LED/screen traffic under load.
It needs only g++. Run it after every change.

**Display Pack preview.** `extras/tests/preview/make_preview.sh` draws the pack's
screens on the PC with the real Adafruit GFX library and saves
`extras/docs/Display Pack preview.png`, a quick way to check that text fits.

**Sheets.** `python3 extras/docs/make_dark.py` (and `make_cheatsheet.py`,
`make_tunes.py`) rebuild the PDFs. They need ReportLab and the DejaVu fonts
(`/usr/share/fonts/truetype/dejavu/`).

**Releases** are built by GitHub (`.github/workflows/release.yml`): it runs the host
tests, builds the `.uf2` files from the tagged commit with the pinned board package
and libraries, and attaches them to the release. Either publish a release on GitHub
(Releases → Draft a new release, a new tag such as `v1.2.3` on `main`, notes written
there) and the files appear on it a few minutes later, or push an annotated tag and
its message becomes the release notes:

```
git tag -a v1.2.3 --cleanup=verbatim -F notes.md
git push origin v1.2.3
```

GitHub runs the workflow as it is in the tagged commit. To build an existing tag with
a newer workflow, use Actions → Release → Run workflow and enter the tag.

**Settings layout.** Settings are a versioned struct in EEPROM (`SETTINGS_VERSION` in
`app.cpp`). New fields go at the end, with a step in the upgrade chain that fills in
their defaults, so updating never loses anyone's settings; `test_upgrade` and the
newer tests check this.

## Credits

The Display Pack pin assignments come from Pimoroni's pimoroni-pico library. The USB protocol details come from
[r00tman/maschine-mikro-mk3-driver](https://github.com/r00tman/maschine-mikro-mk3-driver)
(MIT). The USB host setup follows Adafruit's TinyUSB / Pico-PIO-USB examples. This code
is MIT licensed.
