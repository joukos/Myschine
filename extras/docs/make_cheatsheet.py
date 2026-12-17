"""Myschine cheat sheet: landscape A4, three columns, grouped by function."""
import os
from reportlab.lib.pagesizes import A4, landscape
from reportlab.lib import colors
from reportlab.lib.units import mm
from reportlab.lib.styles import ParagraphStyle
from reportlab.platypus import (BaseDocTemplate, Frame, PageTemplate, Paragraph, Table,
                                TableStyle, Spacer, KeepTogether, FrameBreak)
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont

FONT_DIR = "/usr/share/fonts/truetype/dejavu/"
pdfmetrics.registerFont(TTFont("Sans", FONT_DIR + "DejaVuSansCondensed.ttf"))
pdfmetrics.registerFont(TTFont("Sans-Bold", FONT_DIR + "DejaVuSansCondensed-Bold.ttf"))
pdfmetrics.registerFont(TTFont("Sans-Oblique", FONT_DIR + "DejaVuSansCondensed-Oblique.ttf"))
from reportlab.pdfbase.pdfmetrics import registerFontFamily
registerFontFamily("Sans", normal="Sans", bold="Sans-Bold", italic="Sans-Oblique", boldItalic="Sans-Bold")

INK = colors.HexColor("#1d1d1f")
MUTED = colors.HexColor("#5f6368")
ACCENT = colors.HexColor("#2a5bd7")
RULE = colors.HexColor("#d9dce1")
TINT = colors.HexColor("#eef2fb")

SIZE = 8.6
body = ParagraphStyle("body", fontName="Sans", fontSize=SIZE, leading=SIZE * 1.22, textColor=INK)
key = ParagraphStyle("key", parent=body, fontName="Sans-Bold")
note = ParagraphStyle("note", parent=body, fontSize=SIZE - 0.6, leading=(SIZE - 0.6) * 1.25, textColor=MUTED)
head = ParagraphStyle("head", fontName="Sans-Bold", fontSize=10.5, leading=13, textColor=colors.white)
title = ParagraphStyle("title", fontName="Sans-Bold", fontSize=17, leading=20, textColor=INK)
sub = ParagraphStyle("sub", fontName="Sans", fontSize=9, leading=12, textColor=MUTED)
cell = ParagraphStyle("cell", parent=body, fontSize=7.6, leading=9, alignment=1)

PAGE = landscape(A4)
MARGIN = 11 * mm
GUTTER = 7 * mm
COL_W = (PAGE[0] - 2 * MARGIN - 2 * GUTTER) / 3
KEY_W = 33 * mm


def section(name, rows, footnote=None):
    """A heading bar and a two-column table of control -> what it does."""
    header = Table([[Paragraph(name, head)]], colWidths=[COL_W])
    header.setStyle(TableStyle([
        ("BACKGROUND", (0, 0), (-1, -1), ACCENT),
        ("LEFTPADDING", (0, 0), (-1, -1), 5), ("TOPPADDING", (0, 0), (-1, -1), 2.5),
        ("BOTTOMPADDING", (0, 0), (-1, -1), 3)]))
    data = [[Paragraph(k, key), Paragraph(v, body)] for k, v in rows]
    t = Table(data, colWidths=[KEY_W, COL_W - KEY_W])
    t.setStyle(TableStyle([
        ("VALIGN", (0, 0), (-1, -1), "TOP"),
        ("LEFTPADDING", (0, 0), (-1, -1), 4), ("RIGHTPADDING", (0, 0), (-1, -1), 3),
        ("TOPPADDING", (0, 0), (-1, -1), 2), ("BOTTOMPADDING", (0, 0), (-1, -1), 2.2),
        ("LINEBELOW", (0, 0), (-1, -2), 0.4, RULE),
        ("ROWBACKGROUNDS", (0, 0), (-1, -1), [colors.white, colors.HexColor("#f7f8fa")])]))
    parts = [header, t]
    if footnote:
        parts += [Spacer(1, 2), Paragraph(footnote, note)]
    return KeepTogether(parts + [Spacer(1, 7)])


def pad_grid(name, rows, colours=None, footnote=None):
    """A 4x4 picture of the pads, top row first."""
    header = Table([[Paragraph(name, head)]], colWidths=[COL_W])
    header.setStyle(TableStyle([
        ("BACKGROUND", (0, 0), (-1, -1), ACCENT),
        ("LEFTPADDING", (0, 0), (-1, -1), 5), ("TOPPADDING", (0, 0), (-1, -1), 2.5),
        ("BOTTOMPADDING", (0, 0), (-1, -1), 3)]))
    w = (COL_W - 4) / 4
    data = [[Paragraph(c, cell) for c in r] for r in rows]
    t = Table(data, colWidths=[w] * 4, rowHeights=[8.6 * mm] * 4)
    style = [("GRID", (0, 0), (-1, -1), 1.2, colors.white),
             ("VALIGN", (0, 0), (-1, -1), "MIDDLE"),
             ("BACKGROUND", (0, 0), (-1, -1), TINT),
             ("TOPPADDING", (0, 0), (-1, -1), 1), ("BOTTOMPADDING", (0, 0), (-1, -1), 1)]
    if colours:
        for (r, c), col in colours.items():
            style.append(("BACKGROUND", (c, r), (c, r), colors.HexColor(col)))
    t.setStyle(TableStyle(style))
    parts = [header, Spacer(1, 2), t]
    if footnote:
        parts += [Spacer(1, 2), Paragraph(footnote, note)]
    return KeepTogether(parts + [Spacer(1, 7)])


def on_page(c, doc):
    c.saveState()
    c.setFont("Sans", 7)
    c.setFillColor(MUTED)
    c.drawRightString(PAGE[0] - MARGIN, 6 * mm, f"Myschine cheat sheet  ·  page {doc.page}")
    c.drawString(MARGIN, 6 * mm, "Shift = hold Shift while pressing.  “+” = hold the first, then press/turn the second.")
    c.restoreState()


frames = []
top = PAGE[1] - MARGIN
for i in range(3):
    frames.append(Frame(MARGIN + i * (COL_W + GUTTER), 12 * mm, COL_W, top - 12 * mm,
                        leftPadding=0, rightPadding=0, topPadding=0, bottomPadding=0, id=f"c{i}"))
doc = BaseDocTemplate(os.path.join(os.path.dirname(os.path.abspath(__file__)), "Myschine cheat sheet.pdf"), pagesize=PAGE,
                      leftMargin=MARGIN, rightMargin=MARGIN, topMargin=MARGIN, bottomMargin=MARGIN,
                      title="Myschine cheat sheet", author="Myschine")
doc.addPageTemplates([PageTemplate(id="cols", frames=frames, onPage=on_page)])

s = []
s.append(Paragraph("Myschine — cheat sheet", title))
s.append(Paragraph("Maschine Mikro MK3 + Pico, firmware with patterns, swing and HPD-15 layout", sub))
s.append(Spacer(1, 8))

s.append(section("Playing", [
    ("Pads", "Play notes. Bottom-left is the lowest. Root notes light white."),
    ("Left / Right", "Octave down / up. <b>Shift</b>: semitone. Custom: held pads, or all."),
    ("Keyboard", "Melodic layouts: Chromatic → Major → Minor"),
    ("Chords (tap)", "Chords on / off: pads play chords (not in drum layouts)"),
    ("Chords + turn", "Major / Minor: triads, sevenths, power (in key). Chromatic / Custom: chord shape. <b>Shift</b>: inversion"),
    ("Pad Mode (tap)", "Drum layouts: Drums (GM) → HPD-15 → Custom (the last one used)"),
    ("Hold Pad Mode + pad", "Pick Custom layout 1–16 (as printed). Empty: starts as a copy of what's playing. <b>Shift</b> + pad: copy current there."),
    ("Fixed Vel", "Fixed velocity on / off (value in settings)"),
    ("Lock + pad", "Hold the note after letting go; again to end. <b>Shift</b> + Lock: end all."),
    ("Pitch", "Touch strip = pitch bend, springs back to centre"),
    ("Mod", "Touch strip = CC (default CC 1, mod wheel)"),
    ("Shift + turn", "MIDI channel (HPD-15 listens on 10)"),
    ("Turn / push encoder", "Choose a program number / send Program Change"),
]))

s.append(section("Note repeat & tempo", [
    ("Hold Note Repeat", "Held pads retrigger in time"),
    ("Tap Note Repeat", "Lock repeat on / off (quick tap, nothing played). Lit while locked."),
    ("Note Repeat + strip", "Rate, 8 zones: 1/4 · 1/4T · 1/8 · 1/8T · 1/16 · 1/16T · 1/32 · 1/32T"),
    ("Note Repeat + turn", "Rate, one step at a time"),
    ("Tempo + turn", "Tempo 40–240 BPM. <b>Shift</b>: steps of 5"),
    ("Tap", "Tap tempo (taps within 2 s). Blinks on the beat while repeat or the sequencer runs."),
    ("Swing + turn", "Swing 50 % (off) – 75 %. 66 % = triplet feel."),
], footnote="Repeat velocity follows pad pressure (or first hit: settings). With a USB clock "
            "coming in, everything follows it and Tempo / Tap are ignored."))

s.append(section("Sequencer: transport", [
    ("Play", "Start from step 1 / stop. Pulses on the beat."),
    ("Stop", "Stop"),
    ("Restart", "Back to step 1 (internal tempo only)"),
    ("Rec", "Record live playing, held lengths too; starts playback. Works with note repeat."),
    ("Shift + Rec", "Quantize on (nearest step) / off (exact timing)"),
    ("Erase + pad", "Clear that sound's steps"),
    ("Shift + Erase", "Clear the whole pattern"),
    ("Mute / Solo + pad", "Mute / solo that sound. <b>Shift</b> + Mute / Solo: clear all."),
], footnote="USB master's Start / Stop work too. Clock out (settings) sends clock + Start / Stop. "
            "Saved to flash when stopped."))

s.append(section("Step mode", [
    ("Step", "Step mode on / off"),
    ("Pads", "16 steps of the shown page, top-left first. Tap to set / clear; tap strength = velocity."),
    ("Hold step + turn", "Note length in steps (<b>Shift</b>: sixths). Below the shortest: Note gate."),
    ("Left / Right", "Previous / next page of 16 steps (Follow turns off)"),
    ("Shift + Left / Right", "Transpose a semitone"),
    ("Follow", "Page follows the playhead (on by default)"),
    ("Select + pad", "Choose the sound to edit. In play mode, just hit its pad."),
], footnote="Pads: filled steps in the pad colour (brighter = louder), beat marks faint, playhead "
            "white. Touch strip shows pages of long patterns."))

s.append(section("Patterns (hold Pattern)", [
    ("Pad", "Switch pattern. While playing: at the end of the current one (shown orange)."),
    ("Shift + pad", "Copy the current pattern there"),
    ("Turn", "Length in bars: 16 · 32 · 48 · 64 steps. <b>Shift</b>: one step"),
    ("Duplicate", "Double: copy the steps after themselves"),
], footnote="Pads while holding Pattern: current white, used in pad colour, empty dark."))

s.append(section("Settings & system", [
    ("Maschine", "Open / close settings. Also <b>Shift + push encoder</b>."),
    ("In settings", "Turn: choose item. Left / Right: change (<b>Shift</b>: ×10). Push or Maschine: save and close."),
    ("Shift + Maschine", "Reconnect the Mikro (USB reset) if its screen / LEDs freeze"),
    ("Star", "Help for this mode: tap to open / close, or hold. <b>Star + button / pad</b>: what it does here. Turn to scroll."),
    ("Pad input (setting)", "USB notes 36–51 play pads 1–16 through the current layout. Channels: L/R last, <b>Shift</b> + L/R first."),
], footnote="Items: MIDI channel · Pad layout · Root note · Velocity curve · Fixed velocity · "
            "Fixed vel value · Aftertouch · Touch strip · Strip CC · Repeat rate · Tempo · Note gate · "
            "Repeat velocity · Swing · Rec quantize · Clock source · Clock out · Button CCs · MIDI outputs · Pad colour · Note LED (pack flash: Off, 1–7) · "
            "USB → DIN thru · Pad input · Pad input channels · Mikro USB (stall counter) · Factory reset"))

s.append(section("Pico Display Pack buttons", [
    ("A", "Settings open / save and close"),
    ("B", "Send program change · in settings: next item"),
    ("X / Y", "Octave up / down · in settings: value up / down"),
]))

s.append(section("Learn mode (current Custom layout)", [
    ("Shift + Pad Mode", "Start / finish. From another layout, first copies it into the current Custom slot."),
    ("Hit a Mikro pad", "Pick it (it plays)"),
    ("Turn", "Change its note. Plays each note."),
    ("Left / Right", "Its note an octave (<b>Shift</b>: semitone) down / up"),
    ("Shift + turn", "Its own MIDI channel 1–16, or all the way down: the MIDI channel setting"),
    ("Play a note over USB", "Assign the note (not the channel), e.g. hit an HPD-15 pad via the mioXL"),
], footnote="Pads with their own channel light in a colour per channel; repeat, sequencer and "
            "aftertouch follow it. For a new layout, pick an empty slot first (hold Pad Mode + pad). "
            "Pads are numbered as printed (1 = bottom-left)."))

s.append(FrameBreak())
hpd_rows = [["B4<br/>65", "B5<br/>66", "C1<br/>68", "C2<br/>69"],
            ["B2<br/>62", "B3<br/>63", "C3<br/>70", "C4<br/>72"],
            ["B1<br/>61", "A2<br/>64", "A4<br/>71", "C5<br/>73"],
            ["A1<br/>60", "A3<br/>67", "Kick<br/>77", "A5<br/>74"]]
orange, green, blue, red = "#fde2c4", "#d5efd6", "#dbe5fb", "#f7cfcf"
cols = {}
for r, row in enumerate(hpd_rows):
    for c, txt in enumerate(row):
        cols[(r, c)] = red if txt.startswith("Kick") else orange if txt[0] == "B" else green if txt[0] == "C" else blue
s.append(pad_grid("HPD-15 layout (Pad Mode)", hpd_rows, cols,
                  footnote="Pad set and note, factory settings. MIDI channel 10. Kick = Trigger 1, "
                           "sounds only if the patch has a sound there. Colours match the pad LEDs "
                           "(A in the pad colour, B orange, C green, kick red)."))

gm = [["48<br/>Hi-mid tom", "50<br/>High tom", "49<br/>Crash", "57<br/>Crash 2"],
      ["41<br/>Low floor", "43<br/>High floor", "45<br/>Low tom", "47<br/>Low-mid tom"],
      ["37<br/>Stick", "39<br/>Clap", "44<br/>Pedal HH", "51<br/>Ride"],
      ["36<br/>Kick", "38<br/>Snare", "42<br/>Closed HH", "46<br/>Open HH"]]
s.append(pad_grid("Drums (GM) layout", gm, footnote="General MIDI drum notes. Change in config.h (DRUM_MAP)."))

s.append(section("Button CCs (127 pressed, 0 released)", [
    ("Navigation", "Browse <b>21</b> · Volume <b>22</b> · Plugin <b>25</b> · Sampling <b>26</b>"),
    ("Modes", "Perform <b>27</b> · Notes <b>28</b> · Group <b>29</b> · Auto <b>30</b>"),
    ("Edit / mix", "Scene <b>106</b> · Events <b>108</b> · Variation <b>109</b>"),
], footnote="On/off in settings (Button CCs). Name them in cc_names.h to see names on the screens."))

doc.build(s)
print("ok")
