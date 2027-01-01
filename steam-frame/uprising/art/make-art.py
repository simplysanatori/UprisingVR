#!/usr/bin/env python3
"""make-art.py FONT_FOLDER: draws the Steam art and the icon next to this file. Everything is drawn here: a wing that rises
through a ring, on the menu's paper. Nothing comes from the game. The letters are Playfair Display SC (SIL Open Font License),
which isn't in the package: FONT_FOLDER has PlayfairDisplaySC-Black.ttf. Needs rsvg-convert and Pillow, on the desktop."""
import os, subprocess, sys, tempfile
from PIL import Image

HERE = os.path.dirname(os.path.realpath(__file__))
FONTS = os.path.realpath(sys.argv[1])
assert os.path.isfile(FONTS + "/PlayfairDisplaySC-Black.ttf"), "no PlayfairDisplaySC-Black.ttf in " + FONTS

DEFS = """<defs>
<linearGradient id="rule" x1="0" y1="0" x2="1" y2="0"><stop offset="0" stop-color="#ff17d4"/><stop offset=".5" stop-color="#4a2fd8"/><stop offset="1" stop-color="#29d9cf"/></linearGradient>
<linearGradient id="ring" gradientUnits="userSpaceOnUse" x1="-150" y1="150" x2="150" y2="-150"><stop offset="0" stop-color="#ff3b1f"/><stop offset=".5" stop-color="#ff9a1a"/><stop offset="1" stop-color="#ffdf3a"/></linearGradient>
<linearGradient id="paper" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#fbdcf7"/><stop offset=".38" stop-color="#fdfdfd"/><stop offset=".68" stop-color="#e2f9f5"/><stop offset="1" stop-color="#d3daf9"/></linearGradient>
<linearGradient id="feather" gradientUnits="userSpaceOnUse" x1="-150" y1="150" x2="190" y2="-190"><stop offset="0" stop-color="#d9f6ff"/><stop offset=".5" stop-color="#ffffff"/><stop offset="1" stop-color="#ffe9fb"/></linearGradient>
</defs>"""

def mark(cx, cy, scale):
    """The wing through the ring, about 420 units wide at scale 1: long feathers, one over the other, all swept up to the right."""
    ring = '<circle r="150" fill="none" stroke="#0a0906" stroke-width="46"/><circle r="150" fill="none" stroke="url(#ring)" stroke-width="26"/>'
    wing = ""
    for i in range(5): # from the back and longest to the front and shortest
        x, y = 262 - 38 * i, -232 + 66 * i # the tip
        wing += (f'<path d="M-92 {96 + 4 * i} C{-150 + 10 * i} {-20 + 26 * i} {-70 + 12 * i} {-128 + 44 * i} {x - 92} {y + 34} '
                 f'Q{x - 36} {y + 22} {x} {y} Q{x + 2} {y + 74} {x - 62} {y + 118} C{x - 130} {y + 162 - 10 * i} {20 - 10 * i} {112 + 3 * i} -92 {96 + 4 * i}Z"/>')
    return (f'<g transform="translate({cx} {cy}) scale({scale})">{ring}'
            f'<g stroke="#0a0906" stroke-width="12" stroke-linejoin="round" fill="url(#feather)">{wing}</g></g>')

def text(s, x, y, size, anchor="middle", fill="#0a0906", halo=0):
    h = f'stroke="#fff" stroke-width="{halo}" stroke-linejoin="round" paint-order="stroke"' if halo else ""
    return f'<text x="{x}" y="{y}" font-family="Playfair Display SC" font-weight="900" font-size="{size}" text-anchor="{anchor}" fill="{fill}" {h}>{s}</text>'

def paper(w, h):
    """Large soft arcs on the paper, so a wide picture isn't empty."""
    arcs = "".join(f'<circle cx="{w * .82}" cy="{h * 1.15}" r="{r}" fill="none" stroke="#fff" stroke-opacity=".75" stroke-width="{h * .035}"/>'
                   for r in (h * .55, h * .8, h * 1.05, h * 1.3))
    return f'<rect width="{w}" height="{h}" fill="url(#paper)"/>{arcs}'

def frame(w, h, m, r):
    return (f'<rect x="{m}" y="{m}" width="{w - 2 * m}" height="{h - 2 * m}" rx="{r}" fill="none" stroke="#fff" stroke-width="{m * .28}"/>')

def svg(w, h, body): return f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}">{DEFS}{body}</svg>'

def render(name, w, h, body, alpha=False):
    with tempfile.TemporaryDirectory() as t:
        open(t + "/a.svg", "w").write(svg(w, h, body))
        open(t + "/fonts.conf", "w").write(f'<?xml version="1.0"?><!DOCTYPE fontconfig SYSTEM "fonts.dtd"><fontconfig><dir>{FONTS}</dir><cachedir>{t}/cache</cachedir></fontconfig>')
        subprocess.run(["rsvg-convert", "-o", t + "/a.png", t + "/a.svg"], check=True, env=dict(os.environ, FONTCONFIG_FILE=t + "/fonts.conf"))
        Image.open(t + "/a.png").convert("RGBA" if alpha else "RGB").save(f"{HERE}/{name}", optimize=True)

def rule(x, y, w, t): return f'<rect x="{x}" y="{y}" width="{w}" height="{t}" rx="{t / 2}" fill="url(#rule)"/>'

render("portrait.png", 600, 900, paper(600, 900) + frame(600, 900, 22, 34) + mark(270, 372, 1.08)
       + text("Uprising", 300, 694, 98) + rule(90, 724, 420, 8) + text("VR", 300, 822, 92))
render("wide.png", 920, 430, paper(920, 430) + frame(920, 430, 16, 28) + mark(190, 246, .78)
       + text("Uprising", 636, 226, 92) + rule(420, 252, 424, 8) + text("VR", 632, 346, 88))
render("hero.png", 1920, 620, paper(1920, 620) + mark(1440, 370, 1.3))
render("logo.png", 1400, 563, text("Uprising", 700, 262, 262, halo=24) + rule(150, 312, 1100, 16) + text("VR", 700, 520, 215, halo=22), alpha=True)
render("icon.png", 512, 512, paper(512, 512) + mark(222, 292, .98))
big = Image.open(HERE + "/icon.png")
for s in (64, 128, 256): big.resize((s, s), Image.LANCZOS).save(f"{HERE}/icon-{s}.png", optimize=True)
