#!/usr/bin/env python3
"""Draws the Knulli artwork (logo, cover, screenshot frame) from the app's own pixel font and colours."""
import math, re, subprocess, sys, os

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
src = open(os.path.join(root, "src/font.h")).read()
body = src[src.index("FONT_DATA"):]
rows = [int(v, 0) for v in re.findall(r"0x[0-9a-fA-F]+", body)]
FONT = [rows[i * 16:(i + 1) * 16] for i in range(95)]

BG, FG, HI, YEL, DIM = (6, 5, 9), (182, 140, 255), (236, 222, 255), (255, 206, 48), (60, 44, 96)

class Img:
    def __init__(s, w, h, bg=None):
        s.w, s.h = w, h
        s.px = bytearray((list(bg) + [255] if bg else [0, 0, 0, 0]) * (w * h))
    def rect(s, x, y, w, h, c, a=255):
        for j in range(max(0, y), min(s.h, y + h)):
            for i in range(max(0, x), min(s.w, x + w)):
                k = (j * s.w + i) * 4
                if a == 255 or s.px[k + 3] == 0:
                    s.px[k:k + 4] = bytes(list(c) + [a])
                else:
                    t = a / 255
                    for q in range(3): s.px[k + q] = int(s.px[k + q] * (1 - t) + c[q] * t)
    def text(s, x, y, txt, c, sc):
        for ch in txt:
            g = FONT[ord(ch) - 32]
            for j in range(16):
                for i in range(8):
                    if g[j] & (0x80 >> i): s.rect(x + i * sc, y + j * sc, sc, sc, c)
            x += 8 * sc
        return x
    def sine(s, x0, x1, ymid, amp, cycles, c, sc, a=255):
        for x in range(x0, x1, sc):
            y = ymid + amp * math.sin(2 * math.pi * cycles * (x - x0) / (x1 - x0))
            s.rect(x, int(round(y / sc)) * sc, sc, sc, c, a)
    def save(s, path):
        subprocess.run(["magick", "-size", f"{s.w}x{s.h}", "-depth", "8", "rgba:-", path], input=bytes(s.px), check=True)

def logo(img, x, y, sc):
    """SINUS cut out of a violet block, BOX in yellow, as in the app's top-left corner."""
    img.rect(x - 2 * sc, y - sc, 44 * sc, 18 * sc, FG)
    img.text(x, y, "SINUS", BG, sc)
    return img.text(x + 40 * sc + 4 * sc, y, "BOX", YEL, sc)

out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(root, "art")
os.makedirs(out, exist_ok=True)

# marquee: the logo alone on transparent ground, with a sine running under it
sc = 10
m = Img(78 * sc, 36 * sc)
logo(m, 4 * sc, 2 * sc, sc)
credit = "MADE BY MARLON"
m.text(2 * sc + (70 * sc - len(credit) * 8 * 3) // 2, 20 * sc, credit, HI, 3)  # centred under the logo, smaller
m.sine(sc, 77 * sc, 31 * sc, 3 * sc, 3, FG, sc // 2)
m.save(os.path.join(out, "marquee.png"))

# cover: square, dark, layered sines, logo and a line of text
W = 640
c = Img(W, W, BG)
for k, (cyc, amp, col, a) in enumerate([(1.5, 120, DIM, 255), (3, 70, FG, 90), (2, 95, FG, 160), (6, 26, HI, 120)]):
    c.sine(0, W, 435, amp, cyc, col, 4, a)
for x in range(0, W, 32):  # step grid along the bottom, like the sequencer
    on = x // 32 in (0, 3, 6, 8, 11, 14, 16, 19)
    c.rect(x + 4, 570, 24, 24, FG if on else DIM, 255 if on else 140)
lsc = 7
logo(c, (W - 70 * lsc) // 2 + 2 * lsc, 110, lsc)  # block from -2 to 42, BOX from 46 to 70 glyph units
c.text((W - 14 * 16) // 2, 245, "MADE BY MARLON", HI, 2)
c.text((W - 20 * 24) // 2, 285, "GENERATIVE GROOVEBOX", FG, 3)
c.save(os.path.join(out, "cover.png"))
print("art written to", out)
