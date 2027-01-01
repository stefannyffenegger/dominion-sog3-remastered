#!/usr/bin/env python3
"""Draws HD letters for the game's fonts (docs/PHASE3_PLAN.md).

    hd_font.py EXPORT_DIR PACK_DIR [--weight FACTOR]

The letters are our own drawing, below, in the style of the game's: the menus' font as
strokes on the original letters' grid, the panel's display font as slanted segments.
EXPORT_DIR is what hd_export.py wrote (for the letters' names, sizes, places and colour);
PACK_DIR gets the letters at twice the size. The fonts whose letters have a background of
their own (the parchment and terminal ones) are not drawn here.

A letter of the menus' font is a list of strokes, a stroke a list of points; a corner is rounded unless its
point ends with "!". A point is a column and a row: columns l, c, r (left, middle, right of
the letter's width), rows A (above the capitals), T (their top), X (top of the small letters),
M (middle of the capitals), m (of the small letters), B (the base line), D (below it).
A number after either moves it by that many original pixels: "l+1.5 B-2" (of the small font;
more in the medium one).

A letter of the display font is a list of segments: a-g as on any seven-segment display (a the
top, then clockwise, g the middle), h and i the upper and lower half of an upright in the
middle, or "x,y>x,y" from one point to another; x is 0-1 from left to right, y 0-2 from the top
bar to the bottom one. "x,y" alone is a dot, "x,y*" a diamond.

Needs numpy and Pillow.
"""
import argparse, json, os
import numpy as np
from PIL import Image

OVER = 8                  # samples a pixel, each way


class Strokes:
    """a font of the menus: its sprites, rows (outer edges, as the original's) and strokes"""

    def __init__(self, first, height, rows, left, right, stem, bar, skip=""):
        self.first, self.height, self.left, self.right = first, height, left, right
        self.above, self.top, self.small, self.base, self.below = rows
        self.stem, self.bar, self.skip = stem, bar, skip  # strokes' widths: upright, level
        self.unit = (self.base - self.top) / 8            # the small font's pixel
        self.round = 1.4 * self.unit                      # a corner's radius


SMALL = [Strokes(first, 14, (1, 2, 4, 10, 13), 1, 1, 1.5, 1.25) for first in (699, 791)]
# the medium one has its shadow in the sprite (the renderer draws it), and small pictures of
# units in the place of some signs
MEDIUM = Strokes(883, 41, (12, 14, 17, 25, 28), 0, 2, 2.0, 1.7, skip="!\"#$&'(^")
DISPLAY = (1096, 1156, 1216, 1276)
# the lobby's race labels: a word to a sprite, its letters' widths in the small font's proportion
LABELS = {1033: "HUMAN", 1034: "DARKEN", 1035: "SCORP", 1036: "MERC"}
LABEL = Strokes(0, 7, (0, 0, 2, 7, 7), 0.35, 0.35, 1.2, 1.1)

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


DOT = ".5,2"
SEGMENTS = {
    "0": "a b c d e f", "1": ".5,0>1,0 b c", "2": "a b g e d", "3": "a b g c d", "4": "f g b c", "5": "a f g c d",
    "6": "a f g e c d", "7": "a b c", "8": "a b c d e f g", "9": "a b c d f g",
    "A": "a b c e f g", "B": "a b c d e f g", "C": "a d e f", "D": "a b c d e f", "E": "a d e f g", "F": "a e f g",
    "G": "a f e d c .5,1>1,1", "H": "b c e f g", "I": "h i", "J": "b c d e", "K": "e f 0,1>1,0 g c", "L": "d e f",
    "M": "a b c e f .5,.1>.5,.8", "N": "b c e f .1,0>.9,1", "O": "a b c d e f", "P": "a b e f g",
    "Q": "a b c d e f .7,1.6>1,2.1", "R": "a b e f g 0,1>1,2", "S": "a f g c d", "T": "a h i", "U": "b c d e f",
    "V": "b e f 0,2>1,1", "W": "b c d e f .5,1.2>.5,1.9", "X": "0,0>.5,1 .5,1>1,2 1,0>.5,1 .5,1>0,2", "Y": "b c d f g",
    "Z": "a d 1,0>.5,1 .5,1>0,2", "$": "a f g c d .6,-.4>.6,0 .4,2>.4,2.4", "#": "a f g c d .6,-.4>.6,0 .4,2>.4,2.4",
    "%": "0,0>.5,0 .5,0>.5,1 0,0>0,1 0,1>.5,1 0,2>1.2,.2 .8,1>1.3,1 .8,1>.8,2 .8,2>1.3,2 1.3,1>1.3,2",
    "&": "a f g e c d 1,.5>1,1 1,1>1.3,1", "!": "h .5,1>.5,1.75 " + DOT, "?": "a b g 0,1>0,1.75 0,2", "@": "a b g 0,1>0,1.75 0,2",
    '"': ".35,-.05>.35,.45 .7,-.05>.7,.45", "'": ".5,-.05>.5,.45", "(": ".1,0>.6,0 0,0>0,1 0,1>0,2 .1,2>.5,2",
    ")": ".5,0>.9,0 1,0>1,1 1,1>1,2 .4,2>.9,2", "*": ".5,.3*", "+": ".5,.3*", ",": ".5,1.85>.5,2.35", "-": ".2,1>.8,1",
    ".": DOT, "/": "-.2,2.15>1.2,-.15", ":": ".5,1.2 " + DOT, ";": ".5,1.2 .5,1.85>.5,2.35",
}
SIDES = {"a": "0,0>1,0", "b": "1,0>1,1", "c": "1,1>1,2", "d": "0,2>1,2", "e": "0,1>0,2", "f": "0,0>0,1", "g": "0,1>1,1",
         "h": ".5,0>.5,1", "i": ".5,1>.5,2"}


def points(font, stroke, width):
    """[(x, y, rounded)], in original pixels"""
    s, b, u = font.stem / 2, font.bar / 2, font.unit
    left, right = font.left, width - font.right
    cols = {"l": left + s, "c": (left + right) / 2, "r": right - s}
    rows = {"A": font.above + b, "T": font.top + b, "X": font.small + b, "M": (font.top + font.base) / 2 - 0.125,
            "m": (font.small + font.base) / 2, "B": font.base - b, "D": font.below - b}
    out = []
    for p in stroke.split(","):
        x, y = p.split()
        sharp = y.endswith("!")
        v = [at[q[0]] + float(q[1:] or 0) * u for q, at in ((x, cols), (y.rstrip("!"), rows))]
        out.append((v[0], v[1], not sharp))
    return out


def flatten(pts, radius):
    """the stroke with its rounded corners as short lines"""
    out = [np.array(pts[0][:2])]
    for (ax, ay, _), (bx, by, rounded), (cx, cy, _) in zip(pts, pts[1:], pts[2:]):
        a, b, c = np.array((ax, ay)), np.array((bx, by)), np.array((cx, cy))
        la, lc = np.linalg.norm(a - b), np.linalg.norm(c - b)
        r = min(radius, la / 2, lc / 2) if rounded else 0
        if r < 0.05:
            out.append(b)
            continue
        p, q = b + (a - b) * r / la, b + (c - b) * r / lc
        for t in np.linspace(0, 1, 9):
            out.append((1 - t) ** 2 * p + 2 * t * (1 - t) * b + t * t * q)
    return out + [np.array(pts[-1][:2])]


def grid(width, height, size):
    n = size * OVER
    return np.meshgrid((np.arange(width * n) + 0.5) / n, (np.arange(height * n) + 0.5) / n)


def shrink(ink, width, height, size):
    """how much of each pixel is covered, 0-1"""
    return ink.reshape(height * size, OVER, width * size, OVER).mean((1, 3))


def draw_strokes(font, ch, width, size=2, at=0, whole=None):
    """the letter at `size` times the original's size; `at` a column of a picture `whole` wide"""
    whole = whole or width
    px, py = grid(whole, font.height, size)
    px = px - at
    ink = np.zeros(px.shape, bool)
    k = font.stem / font.bar  # rows stretched, so that level strokes come out as wide as `bar`
    py, half = py * k, font.stem / 2
    for stroke in LETTERS[ch]:
        line = [np.array((p[0], p[1] * k)) for p in flatten(points(font, stroke, width), font.round)]
        for i, (a, b) in enumerate(zip(line, line[1:])):
            d = b - a
            length = np.linalg.norm(d)
            if length < 1e-6:
                continue
            u = d / length
            along = (px - a[0]) * u[0] + (py - a[1]) * u[1]
            across = np.abs((py - a[1]) * u[0] - (px - a[0]) * u[1])
            ink |= (across <= half) & (along >= 0) & (along <= length)
            if i:  # the joint
                bend = line[i] - line[i - 1]
                if abs(bend[0] * d[1] - bend[1] * d[0]) > 1e-6:
                    ink |= (px - a[0]) ** 2 + (py - a[1]) ** 2 <= half ** 2
    return shrink(ink, whole, font.height, size)


def draw_segments(ch, cell, shape, weight=1, size=2):
    """`shape`: the left bars' x at the middle, the bars' distance, the top bar's y, the distance
    to the middle one, the slant"""
    left, wide, top, tall, slant = shape
    thick = max(0.135 * (2 * tall), 1.3) * weight
    px, py = grid(cell[0], cell[1], size)
    px = px - slant * (top + tall - py)
    ink = np.zeros(px.shape, bool)
    at = lambda p: np.array((left + wide * float(p.split(",")[0]), top + tall * float(p.split(",")[1])))
    for seg in SEGMENTS[ch].split():
        seg = SIDES.get(seg, seg)
        if ">" not in seg:
            c = at(seg.rstrip("*"))
            dx, dy = np.abs(px - c[0]), np.abs(py - c[1])
            ink |= dx + dy <= 1.6 * thick if seg.endswith("*") else np.maximum(dx, dy) <= 0.6 * thick
            continue
        a, b = map(at, seg.split(">"))
        length = np.linalg.norm(b - a)
        u = (b - a) / length
        along = (px - a[0]) * u[0] + (py - a[1]) * u[1]
        across = np.abs((py - a[1]) * u[0] - (px - a[0]) * u[1])
        end = np.minimum(along, length - along) - 0.1 * thick  # pointed ends, a little apart
        ink |= across <= np.minimum(thick / 2, end)
    return shrink(ink, cell[0], cell[1], size)


def fit(ch, light, shape, steps):
    """the shape changed by `steps` as long as the letter covers the original's better"""
    cell = light.shape[1], light.shape[0]
    score = lambda q: -np.abs(draw_segments(ch, cell, q, size=1) - light).sum()
    best, shape = score(shape), list(shape)
    for k in (1, 0.5, 0.25):
        better = True
        while better:
            better = False
            for i, d in enumerate(steps):
                for q in (d * k, -d * k):
                    t = shape[:i] + [shape[i] + q] + shape[i + 1:]
                    if q and score(t) > best + 1e-9:
                        best, shape, better = score(t), t, True
    return shape


def place(ch, light, shape):
    """the shape moved sideways to where it overlaps the original's letter most"""
    cell = light.shape[1], light.shape[0]
    over = lambda x: (draw_segments(ch, cell, [shape[0] + x] + shape[1:], size=1) * light).sum()
    return [shape[0] + max(np.arange(-0.35, 0.36, 0.0125) * cell[0], key=lambda x: (round(over(x), 6), -abs(x)))] + shape[1:]


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("export"), p.add_argument("pack"), p.add_argument("--weight", type=float, default=1)
    o = p.parse_args()
    with open(os.path.join(o.export, "manifest.json")) as f:
        names = {a["id"]: n for n, a in json.load(f)["assets"].items() if a["kind"] == "sprite"}
    os.makedirs(o.pack, exist_ok=True)

    def letters(first, known):
        """{letter: (name, original)}"""
        found = {ch: names.get(first + ord(ch) - 32) for ch in known}
        return {ch: (n, np.asarray(Image.open(os.path.join(o.export, n + ".png")).convert("RGBA")).astype(int))
                for ch, n in found.items() if n}

    def colour(font):
        """one for all: the brighter part of the original's"""
        on = np.concatenate([a[a[..., 3] == 255][:, :3] for _, a in font.values()])
        return on[on.sum(1) >= np.quantile(on.sum(1), 0.7)].mean(0)

    def save(name, al, rgb):
        out = np.zeros(al.shape + (4,), np.uint8)
        out[..., :3], out[..., 3] = rgb + 0.5, al * 255 + 0.5
        out[out[..., 3] == 0] = 0
        Image.fromarray(out, "RGBA").save(os.path.join(o.pack, name + ".png"))

    for style in SMALL + [MEDIUM]:
        style.stem, style.bar = style.stem * o.weight, style.bar * o.weight
        font = letters(style.first, [c for c in LETTERS if c not in style.skip])
        rgb = colour(font)
        for ch, (name, a) in font.items():
            save(name, draw_strokes(style, ch, a.shape[1]), rgb)
        print("font %d: %d letters" % (style.first, len(font)))
    LABEL.stem, LABEL.bar = LABEL.stem * o.weight, LABEL.bar * o.weight
    small = letters(SMALL[0].first, LETTERS)
    for first, word in LABELS.items():
        for name, a in letters(first, " ").values():
            wide = np.array([small[c][1].shape[1] for c in word], float)
            wide *= a.shape[1] / wide.sum()
            al = sum(draw_strokes(LABEL, c, w, 2, x, a.shape[1]) for c, w, x in zip(word, wide, np.cumsum(wide) - wide))
            save(name, np.minimum(al, 1), colour({word: (name, a)}))
    for first in DISPLAY:
        font = letters(first, SEGMENTS)
        rgb = colour(font)
        light = {ch: np.clip(a[..., 1] / rgb[1], 0, 1) * (a[..., 3] == 255) for ch, (_, a) in font.items()}
        h, w = light["8"].shape
        shape = fit("8", light["8"], (0.25 * w, 0.53 * w, 0.14 * h, 0.3 * h, 0.17), (0.5, 0.5, 0.5, 0.5, 0.04))
        for ch, (name, a) in font.items():
            own = place(ch, light[ch], shape)
            save(name, draw_segments(ch, (w, h), own, o.weight), rgb)
        print("font %d: %d letters, %s" % (first, len(font), " ".join("%.2f" % v for v in shape)))


if __name__ == "__main__":
    main()
