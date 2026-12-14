"""Myschine tune sheet: dark A4 portrait, pad numbers for Major / Minor / Chromatic."""
import os
from reportlab.lib.pagesizes import A4
from reportlab.lib import colors
from reportlab.lib.units import mm
from reportlab.lib.styles import ParagraphStyle
from reportlab.platypus import (BaseDocTemplate, Frame, PageTemplate, Paragraph, Table,
                                TableStyle, Spacer, KeepTogether)
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.pdfbase.pdfmetrics import registerFontFamily

FD = "/usr/share/fonts/truetype/dejavu/"
pdfmetrics.registerFont(TTFont("Sans", FD + "DejaVuSansCondensed.ttf"))
pdfmetrics.registerFont(TTFont("Sans-Bold", FD + "DejaVuSansCondensed-Bold.ttf"))
pdfmetrics.registerFont(TTFont("Sans-Oblique", FD + "DejaVuSansCondensed-Oblique.ttf"))
pdfmetrics.registerFont(TTFont("Mono", FD + "DejaVuSansMono.ttf"))
pdfmetrics.registerFont(TTFont("Mono-Bold", FD + "DejaVuSansMono-Bold.ttf"))
registerFontFamily("Sans", normal="Sans", bold="Sans-Bold", italic="Sans-Oblique", boldItalic="Sans-Bold")

BG = colors.HexColor("#15171c")
PANEL = colors.HexColor("#1b1e25")
INK = colors.HexColor("#e6e8ec")
MUTED = colors.HexColor("#9aa0aa")
ACCENT = colors.HexColor("#3b6fe6")
RULE = colors.HexColor("#2c3038")
TINT = colors.HexColor("#252a35")
KEYC = colors.HexColor("#8fb3ff")
MAJ = colors.HexColor("#e0a040")
MIN = colors.HexColor("#5fb0e8")
CHR = colors.HexColor("#c27be0")

title = ParagraphStyle("t", fontName="Sans-Bold", fontSize=16, leading=19, textColor=INK)
sub = ParagraphStyle("s", fontName="Sans", fontSize=8.8, leading=11.5, textColor=MUTED)
body = ParagraphStyle("b", fontName="Sans", fontSize=8.4, leading=10.6, textColor=INK)
small = ParagraphStyle("sm", fontName="Sans", fontSize=7.6, leading=9.6, textColor=MUTED)
head = ParagraphStyle("h", fontName="Sans-Bold", fontSize=10, leading=12, textColor=colors.white)
tname = ParagraphStyle("tn", fontName="Sans-Bold", fontSize=9.4, leading=11.5, textColor=INK)
bar = ParagraphStyle("bar", fontName="Mono", fontSize=11.2, leading=13.5, textColor=INK)
cell = ParagraphStyle("c", fontName="Sans", fontSize=6.6, leading=7.6, textColor=INK, alignment=1)

PAGE = A4
M = 10 * mm
W = PAGE[0] - 2 * M


def bar_text(b):
    """Pad numbers bright, holds and rests dim."""
    out = []
    for tok in b.split():
        if tok == "-":
            out.append('<font color="#5c6370">-</font>')
        elif tok == ".":
            out.append('<font color="#5c6370">·</font>')
        else:
            out.append(f'<font name="Mono-Bold">{tok}</font>')
    return " ".join(out)


def tune(name, note, bars, colour, per_row=4):
    rows = [bars[i:i + per_row] for i in range(0, len(bars), per_row)]
    data = []
    for r in rows:
        r = r + [""] * (per_row - len(r))
        data.append([Paragraph(bar_text(b), bar) if b else "" for b in r])
    t = Table(data, colWidths=[(W - 4) / per_row] * per_row)
    style = [("VALIGN", (0, 0), (-1, -1), "MIDDLE"),
             ("LEFTPADDING", (0, 0), (-1, -1), 6), ("RIGHTPADDING", (0, 0), (-1, -1), 4),
             ("TOPPADDING", (0, 0), (-1, -1), 3), ("BOTTOMPADDING", (0, 0), (-1, -1), 4),
             ("LINEBEFORE", (1, 0), (-1, -1), 0.8, RULE)]
    for ri, r in enumerate(rows):
        for ci in range(len(r)):
            style.append(("BACKGROUND", (ci, ri), (ci, ri), PANEL))
    t.setStyle(TableStyle(style))
    hdr = Table([[Paragraph(name, tname), Paragraph(note, small)]], colWidths=[W * 0.36, W * 0.64])
    hdr.setStyle(TableStyle([("LEFTPADDING", (0, 0), (-1, -1), 6), ("RIGHTPADDING", (0, 0), (-1, -1), 0),
                             ("TOPPADDING", (0, 0), (-1, -1), 0), ("BOTTOMPADDING", (0, 0), (-1, -1), 2),
                             ("VALIGN", (0, 0), (-1, -1), "BOTTOM"),
                             ("LINEBEFORE", (0, 0), (0, 0), 2.5, colour)]))
    return KeepTogether([hdr, t, Spacer(1, 7)])


def section(name, colour, explain):
    t = Table([[Paragraph(name, head), Paragraph(explain, ParagraphStyle("x", parent=small, textColor=colors.white))]],
              colWidths=[W * 0.36, W * 0.64])
    t.setStyle(TableStyle([("BACKGROUND", (0, 0), (-1, -1), colour),
                           ("LEFTPADDING", (0, 0), (-1, -1), 6), ("TOPPADDING", (0, 0), (-1, -1), 3),
                           ("BOTTOMPADDING", (0, 0), (-1, -1), 3.5), ("VALIGN", (0, 0), (-1, -1), "MIDDLE")]))
    return [Spacer(1, 2), t, Spacer(1, 5)]


NAMES = ["C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"]
MAJ_S, MIN_S = [0, 2, 4, 5, 7, 9, 11], [0, 2, 3, 5, 7, 8, 10]


def pad_note(layout, pos):
    if layout == "maj": n = 12 * (pos // 7) + MAJ_S[pos % 7]
    elif layout == "min": n = 12 * (pos // 7) + MIN_S[pos % 7]
    else: n = pos
    return NAMES[n % 12], n % 12 == 0


def pad_map(label, layout, colour, w):
    rows = []
    for row in range(3, -1, -1):  # top row first on paper
        rows.append([Paragraph(f'<font color="#9aa0aa" size="5.6">{row * 4 + c + 1}</font><br/><b>{pad_note(layout, row * 4 + c)[0]}</b>', cell)
                     for c in range(4)])
    cw = (w - 2) / 4
    t = Table(rows, colWidths=[cw] * 4, rowHeights=[7.6 * mm] * 4)
    st = [("GRID", (0, 0), (-1, -1), 1.4, BG), ("VALIGN", (0, 0), (-1, -1), "MIDDLE"),
          ("BACKGROUND", (0, 0), (-1, -1), TINT), ("TOPPADDING", (0, 0), (-1, -1), 0),
          ("BOTTOMPADDING", (0, 0), (-1, -1), 1)]
    for r in range(4):
        for c in range(4):
            if pad_note(layout, (3 - r) * 4 + c)[1]:
                st.append(("BACKGROUND", (c, r), (c, r), colour))
    t.setStyle(TableStyle(st))
    lab = Paragraph(f'<font color="{colour.hexval().replace("0x", "#")}"><b>{label}</b></font>', body)
    return [lab, Spacer(1, 2), t]


def on_page(c, doc):
    c.saveState()
    c.setFillColor(BG)
    c.rect(0, 0, PAGE[0], PAGE[1], stroke=0, fill=1)
    c.setFont("Sans", 6.8)
    c.setFillColor(MUTED)
    c.drawString(M, 5 * mm, "Tunes marked original were written for Myschine; Korobeiniki (folk) and Grieg (1875) are public domain.")
    c.drawRightString(PAGE[0] - M, 5 * mm, "Myschine tune sheet")
    c.restoreState()


doc = BaseDocTemplate(os.path.join(os.path.dirname(os.path.abspath(__file__)), "Myschine tune sheet.pdf"), pagesize=PAGE,
                      leftMargin=M, rightMargin=M, topMargin=M, bottomMargin=M,
                      title="Myschine tune sheet", author="Myschine")
doc.addPageTemplates([PageTemplate(id="p", frames=[Frame(M, 9 * mm, W, PAGE[1] - M - 9 * mm, 0, 0, 0, 0)],
                                   onPage=on_page)])

s = [Paragraph("Myschine — tune sheet", title),
     Paragraph("Short tunes for the Major, Minor and Chromatic layouts, numbered by pad", sub),
     Spacer(1, 6)]

# How to read + pad maps
gw = 37 * mm
read = Paragraph(
    "<b>Numbers are pads as printed</b> (1 = bottom-left). Each symbol is an eighth note: "
    '<font name="Mono-Bold">-</font> holds the previous note one more eighth, '
    '<font name="Mono-Bold">·</font> is a rest. Each box is one bar.<br/><br/>'
    "Pad numbers count from the root, so any key works. With the root on C the pads play "
    "the notes shown on the right (root notes highlighted).<br/><br/>"
    "<b>Keyboard</b> steps Chromatic → Major → Minor. For a medley: Major tunes, press "
    "Keyboard once for Minor, twice more (through Chromatic) to get back to Major.", body)
maps = Table([[pad_map("Major", "maj", MAJ, gw), pad_map("Minor", "min", MIN, gw), pad_map("Chromatic", "chr", CHR, gw)]],
             colWidths=[gw + 4] * 3)
maps.setStyle(TableStyle([("LEFTPADDING", (0, 0), (-1, -1), 2), ("RIGHTPADDING", (0, 0), (-1, -1), 2),
                          ("VALIGN", (0, 0), (-1, -1), "TOP")]))
intro = Table([[read, maps]], colWidths=[W - 3 * (gw + 4), 3 * (gw + 4)])
intro.setStyle(TableStyle([("VALIGN", (0, 0), (-1, -1), "TOP"), ("LEFTPADDING", (0, 0), (-1, -1), 0),
                           ("RIGHTPADDING", (0, 0), (0, 0), 10)]))
s += [intro, Spacer(1, 6)]

s += section("Major", MAJ, "Keyboard until Major. Bright, heroic, bouncy.")
s.append(tune("Pixel Hero", "original · stage-start theme", [
    "5 - 8 - 7 6 5 -", "3 - 5 - 4 3 2 -", "1 2 3 5 6 5 3 2", "1 - - - 5 - 1 -",
    "8 8 7 8 9 8 7 5", "6 6 5 6 8 7 5 -", "3 5 8 10 9 8 7 9", "8 - - - . . . ."], MAJ))
s.append(tune("Bubble Hop", "original · bouncy, loop it", [
    "1 3 5 3 6 5 3 -", "2 4 6 4 7 6 4 -", "3 5 8 5 9 8 5 3", "4 2 7 5 8 - - -"], MAJ))
s.append(tune("Stage Clear", "original · jingle", ["1 3 5 8 - 5 8 -", "10 - 9 - 8 - - -"], MAJ))

s += section("Minor", MIN, "Keyboard once from Major. Tense, driving, dark.")
s.append(tune("Korobeiniki", "Russian folk song (19th century), the melody behind the Tetris theme", [
    "5 - 2 3 4 - 3 2", "1 - 1 3 5 - 4 3", "2 - - 3 4 - 5 -", "3 - 1 - 1 - - -",
    "4 - - 6 8 - 7 6", "5 - - 3 5 - 4 3", "2 - 2 3 4 - 5 -", "3 - 1 - 1 - . ."], MIN))
s.append(tune("Castle Run", "original · the bouncing root gives it the NES drive", [
    "1 1 8 1 7 1 6 5", "1 1 8 1 7 1 6 -", "3 3 10 3 9 3 8 7", "5 6 7 8 - 5 8 -"], MIN))
s.append(tune("Boss Alarm", "original · fast, looped", [
    "8 7 8 6 8 5 8 4", "8 7 8 6 5 4 3 2", "8 7 8 6 8 5 8 10", "9 8 7 5 8 - - -"], MIN))
s.append(tune("Game Over", "original · slow sting", ["8 - 7 - 6 - 5 -", "4 - 3 - 2 - 1 -"], MIN))

s += section("Chromatic", CHR, "Keyboard once from Minor. One semitone per pad; pad 13 is the octave.")
s.append(tune("In the Hall of the Mountain King", "Grieg, 1875 · start slow, speed up each time round", [
    "1 3 4 6 8 4 8 -", "7 3 7 -", "6 2 6 -", "",
    "1 3 4 6 8 4 8 13", "11 8 4 8 11 - - -"], CHR))

tips = Table([[Paragraph(
    "<b>Tips</b>  ·  <b>Fixed Vel</b> keeps every note the same volume while you learn.  ·  Hold "
    "<b>Note Repeat</b> on pad 1 under Castle Run for a chiptune bass pulse.  ·  <b>Rec</b> a tune into "
    "the sequencer, then play another over it.  ·  Medley: Pixel Hero → Bubble Hop → (Keyboard) "
    "Castle Run → Boss Alarm → Game Over.", body)]], colWidths=[W])
tips.setStyle(TableStyle([("BACKGROUND", (0, 0), (-1, -1), TINT), ("LEFTPADDING", (0, 0), (-1, -1), 7),
                          ("TOPPADDING", (0, 0), (-1, -1), 5), ("BOTTOMPADDING", (0, 0), (-1, -1), 6)]))
s += [Spacer(1, 3), tips]

doc.build(s)
print("ok")
