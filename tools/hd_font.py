#!/usr/bin/env python3
"""Draws HD letters for the game's small font (docs/PHASE3_PLAN.md).

    hd_font.py EXPORT_DIR PACK_DIR [--stem WIDTH] [--bar WIDTH]

The letters are our own drawing, below: strokes on the original letters' grid, in the style of
the game's font. EXPORT_DIR is what hd_export.py wrote (for the letters' names, widths and
colour); PACK_DIR gets the letters at twice the size.

A letter is a list of strokes, a stroke a list of points; a corner is rounded unless its
point ends with "!". A point is a column and a row: columns l, c, r (left, middle, right of
the letter's width), rows A (above the capitals), T (their top), X (top of the small letters),
M (middle of the capitals), m (of the small letters), B (the base line), D (below it).
A number after either moves it by that many original pixels: "l+1.5 B-2".

Needs numpy and Pillow.
"""
import argparse, json, os, re
import numpy as np
from PIL import Image

FIRST, HEIGHT = 699, 14   # the font's first sprite, the space; its letters' height
STEM, BAR = 1.5, 1.25     # the strokes' widths: upright ones, level ones
ROUND = 1.4               # a corner's radius
OVER = 8                  # samples a pixel, each way
# the rows' outer edges, as the original's
TOP, SMALL, BASE, BELOW = 2, 4, 10, 13

LETTERS = {
    "!": ["c T, c B-2.8", "c B-1, c B+.4"], '"': ["c-1.2 A, c-1.2 T+1.6", "c+1.2 A, c+1.2 T+1.6"],
    "#": ["c-1.2 T, c-1.2 B", "c+1.2 T, c+1.2 B", "l-.7 M-1.2, r+.7 M-1.2", "l-.7 M+1.2, r+.7 M+1.2"],
    "$": ["r T, l T, l M, r M, r B, l B", "c T-1.2, c B+1.2"],
    "%": ["r T-.4, l B+.4", "l T, l T+1.2", "r B-1.2, r B"],
    "&": ["r-2.5 T, l T, l M, r+.6 M", "l M, l B, r-1.5 B, r-1.5 M"],
    "'": ["c A, c T+1.2"], "(": ["r A, l A+.8, l B+.2, r B+1"], ")": ["l A, r A+.8, r B+.2, l B+1"],
    "*": ["l T+1, r T+1", "c T-.4, c T+2.4"], "+": ["l-.6 M+.3, r+.6 M+.3", "c M-1.9, c M+2.5"],
    ",": ["c B-.5, c B+1.6"], "-": ["l-.6 M+.3, r+.6 M+.3"], ".": ["c B-.9, c B+.6"],
    "/": ["r T-.6, l B+.6"],
    "0": ["c T, r T, r B, l B, l T, c T"], "1": ["c T-.6, c B+.6"],
    "2": ["l-.7 T, r T, r M, l M, l B, r+.7 B"], "3": ["l-.7 T, r T, r B, l-.7 B", "l+.8 M, r M"],
    "4": ["r-1 B+.6, r-1 T!, l M+1.2!, r+.7 M+1.2"], "5": ["r+.7 T, l T, l M, r M, r B, l-.7 B"],
    "6": ["r+.4 T, l T, l B, r B, r M, l M"], "7": ["l-.7 T, r T!, l+2 B+.6"],
    "8": ["c T, r T, r B, l B, l T, c T", "l M, r M"], "9": ["l-.4 B, r B, r T, l T, l M, r M"],
    ":": ["c X+.2, c X+1.7", "c B-.9, c B+.6"], ";": ["c X+.2, c X+1.7", "c B-.9, c B+1.6"],
    "<": ["r+.4 M-1.8, l M+.3!, r+.4 M+2.4"], ">": ["l-.4 M-1.8, r M+.3!, l-.4 M+2.4"],
    "=": ["l-.6 M-.8, r+.6 M-.8", "l-.6 M+1.4, r+.6 M+1.4"],
    "?": ["l-.7 T, r T, r M, c M, c B-2.6", "c B-.9, c B+.6"],
    "@": ["r-.4 m+1, c m+1, c m-1, r m-1, r B-1.2", "r m-1, r T, l T, l B, r B"],
    "A": ["l-.5 B+.6, c T!, r+.5 B+.6", "l+1.1 B-2, r-1.1 B-2"],
    "B": ["l M, r M, r B, l B!, l T!, r-.4 T, r-.4 M, l M"], "C": ["r+.7 T, l T, l B, r+.7 B"],
    "D": ["c T, r T, r B, l B!, l T!, c T"], "E": ["r+.7 T, l T, l B, r+.7 B", "l M, r+.2 M"],
    "F": ["r+.7 T, l T, l B+.6", "l M, r+.2 M"], "G": ["r+.7 T, l T, l B, r B!, r M!, c+.3 M"],
    "H": ["l T-.6, l B+.6", "r T-.6, r B+.6", "l M, r M"], "I": ["c T-.6, c B+.6"],
    "J": ["r T-.6, r B, l-.7 B"], "K": ["l T-.6, l B+.6", "r T-.6, l+.8 M, r+.1 B+.6"],
    "L": ["l T-.6, l B, r+.7 B"], "M": ["l B+.6, l T-.2!, c M+1.4!, r T-.2!, r B+.6"],
    "N": ["l B+.6, l T-.2!, r B+.2!, r T-.6"], "O": ["c T, r T, r B, l B, l T, c T"],
    "P": ["l B+.6, l T!, r T, r M+.6, l M+.6"], "Q": ["c T, r-1 T, r-1 B, l B, l T, c T", "c+.6 B, r+.7 B"],
    "R": ["l B+.6, l T!, r T, r M+.4, l M+.4", "c M+.4, r B+.6"], "S": ["r+.7 T, l T, l M, r M, r B, l-.7 B"],
    "T": ["l-.7 T, r+.7 T", "c T, c B+.6"], "U": ["l T-.6, l B, r B, r T-.6"],
    "V": ["l-.4 T-.6, c B-.1!, r+.4 T-.6"], "W": ["l-.4 T-.6, l+2.1 B-.1!, c T+1!, r-2.1 B-.1!, r+.4 T-.6"],
    "X": ["l T-.6, r B+.6", "r T-.6, l B+.6"], "Y": ["l-.4 T-.6, c M+.4!, r+.4 T-.6", "c M+.4, c B+.6"],
    "Z": ["l-.7 T, r T!, l B!, r+.7 B"],
    "[": ["r+.6 A, l A!, l B+1!, r+.6 B+1"], "\\": ["l T-.6, r B+.6"], "]": ["l-.6 A, r A!, r B+1!, l-.6 B+1"],
    "^": ["l T+1.4, c T!, r T+1.4"], "_": ["l-.7 D, r+.7 D"], "`": ["l T-.4, r T+1.2"],
    "a": ["l-.4 X, r X, r B!, l B, l m, r m"], "b": ["l T-.6, l B!, r B, r X, l X"],
    "c": ["r+.7 X, l X, l B, r+.7 B"], "d": ["r T-.6, r B!, l B, l X, r X"],
    "e": ["r+.5 B, l B, l X, r X, r m, l m"], "f": ["r+.7 T, c-.4 T, c-.4 B+.6", "l-.7 X, r+.4 X"],
    "g": ["r B, l B, l X, r X!, r D, l-.3 D"], "h": ["l T-.6, l B+.6", "l X, r X, r B+.6"],
    "i": ["c X-.6, c B+.6", "c T-.6, c T+.7"], "j": ["r X-.6, r D, l-.6 D", "r T-.6, r T+.7"],
    "k": ["l T-.6, l B+.6", "r X-.6, l+.8 m, r+.1 B+.6"], "l": ["c T-.6, c B+.6"],
    "m": ["l B+.6, l X!, r X, r B+.6", "c X, c B+.6"], "n": ["l B+.6, l X!, r X, r B+.6"],
    "o": ["c X, r X, r B, l B, l X, c X"], "p": ["l D+.6, l X!, r X, r B, l B"],
    "q": ["r D+.6, r X!, l X, l B, r B"], "r": ["l B+.6, l X, r+.7 X"],
    "s": ["r+.6 X, l X, l m, r m, r B, l-.6 B"], "t": ["c-.4 T-.2, c-.4 B, r+.7 B", "l-.7 X, r+.5 X"],
    "u": ["l X-.6, l B, r B!, r X-.6"], "v": ["l-.4 X-.6, c B-.1!, r+.4 X-.6"],
    "w": ["l-.4 X-.6, l+1.8 B-.1!, c X+.7!, r-1.8 B-.1!, r+.4 X-.6"], "x": ["l X-.6, r B+.6", "r X-.6, l B+.6"],
    "y": ["l X-.6, l B, r B", "r X-.6, r D, l-.3 D"], "z": ["l-.7 X, r X!, l B!, r+.7 B"],
}


def points(stroke, width):
    """[(x, y, rounded)], in original pixels"""
    s, b = STEM / 2, BAR / 2
    cols = {"l": 1 + s, "c": width / 2, "r": width - 1 - s}
    rows = {"A": 1 + b, "T": TOP + b, "X": SMALL + b, "M": 5.875, "m": (SMALL + BASE) / 2, "B": BASE - b, "D": BELOW - b}
    out = []
    for p in stroke.split(","):
        x, y = p.split()
        sharp = y.endswith("!")
        v = [at[q[0]] + float(q[1:] or 0) for q, at in ((x, cols), (y.rstrip("!"), rows))]
        out.append((v[0], v[1], not sharp))
    return out


def flatten(pts):
    """the stroke with its rounded corners as short lines"""
    out = [np.array(pts[0][:2])]
    for (ax, ay, _), (bx, by, rounded), (cx, cy, _) in zip(pts, pts[1:], pts[2:]):
        a, b, c = np.array((ax, ay)), np.array((bx, by)), np.array((cx, cy))
        la, lc = np.linalg.norm(a - b), np.linalg.norm(c - b)
        r = min(ROUND, la / 2, lc / 2) if rounded else 0
        if r < 0.05:
            out.append(b)
            continue
        p, q = b + (a - b) * r / la, b + (c - b) * r / lc
        for t in np.linspace(0, 1, 9):
            out.append((1 - t) ** 2 * p + 2 * t * (1 - t) * b + t * t * q)
    return out + [np.array(pts[-1][:2])]


def coverage(ch, width, size=2):
    """how much of each pixel the letter covers, 0-1, at `size` times the original's size"""
    n = size * OVER
    x = (np.arange(width * n) + 0.5) / n
    y = (np.arange(HEIGHT * n) + 0.5) / n
    ink = np.zeros((len(y), len(x)), bool)
    k = STEM / BAR  # rows stretched, so that level strokes come out BAR wide
    px, py = np.meshgrid(x, y * k)
    for stroke in LETTERS.get(ch, ()):
        line = [np.array((p[0], p[1] * k)) for p in flatten(points(stroke, width))]
        for i, (a, b) in enumerate(zip(line, line[1:])):
            d = b - a
            length = np.linalg.norm(d)
            if length < 1e-6:
                continue
            u = d / length
            along = (px - a[0]) * u[0] + (py - a[1]) * u[1]
            across = np.abs((py - a[1]) * u[0] - (px - a[0]) * u[1])
            ink |= (across <= STEM / 2) & (along >= 0) & (along <= length)
            if i:  # the joint
                bend = line[i] - line[i - 1]
                if abs(bend[0] * d[1] - bend[1] * d[0]) > 1e-6:
                    ink |= (px - a[0]) ** 2 + (py - a[1]) ** 2 <= (STEM / 2) ** 2
    return ink.reshape(HEIGHT * size, OVER, width * size, OVER).mean((1, 3))


def main():
    global STEM, BAR
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("export"), p.add_argument("pack")
    p.add_argument("--stem", type=float, default=STEM), p.add_argument("--bar", type=float, default=BAR)
    o = p.parse_args()
    STEM, BAR = o.stem, o.bar
    with open(os.path.join(o.export, "manifest.json")) as f:
        assets = json.load(f)["assets"]
    os.makedirs(o.pack, exist_ok=True)
    font = {}
    for name, a in assets.items():
        ch = chr(32 + a["id"] - FIRST) if a["kind"] == "sprite" and 0 < a["id"] - FIRST < 91 else None
        if ch in LETTERS:
            src = np.asarray(Image.open(os.path.join(o.export, name + ".png")).convert("RGBA")).astype(int)
            font[name] = ch, a["w"], src[src[..., 3] == 255][:, :3]
    # one colour for all: the brighter part of the original's
    on = np.concatenate([f[2] for f in font.values()])
    colour = on[on.sum(1) >= np.quantile(on.sum(1), 0.7)].mean(0)
    for name, (ch, width, _) in font.items():
        al = coverage(ch, width)
        out = np.zeros(al.shape + (4,), np.uint8)
        out[..., :3], out[..., 3] = colour + 0.5, al * 255 + 0.5
        out[out[..., 3] == 0] = 0
        Image.fromarray(out, "RGBA").save(os.path.join(o.pack, name + ".png"))
    print("%s: %d letters" % (o.pack, len(font)))


if __name__ == "__main__":
    main()
