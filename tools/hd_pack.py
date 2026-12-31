#!/usr/bin/env python3
"""Builds an HD pack from an export (docs/PHASE3_PLAN.md, step 4).

    hd_pack.py EXPORT_DIR PACK_DIR --model NAME [options]

EXPORT_DIR is what hd_export.py wrote; PACK_DIR gets the same names at twice the size, for
DOMINION_HD_PACK. The pack is made from your own copy of the game: don't publish it.

--model NAME       lanczos (plain resampling, needs nothing else), or a model of
                   realesrgan-ncnn-vulkan (github.com/xinntao/Real-ESRGAN, release v0.2.5.0):
                   realesr-animevideov3-x4, realesrgan-x4plus, ... Any other ncnn model of
                   4x put in its models folder works too.
--esrgan DIR       the folder with realesrgan-ncnn-vulkan and models/ (default: $ESRGAN_DIR)
--set FILE         only the assets named by a JSON file: {"group": {"animations": [ids],
                   "ids": [[first, last]], "tiles": ["ARCTIC.TL2"]}, ...}
                   (tools/hd_testset.json); with "tiles", the ids are tile numbers
--only DIR         only the assets a game export (DOMINION_HD_EXPORT) holds; adds to --set
--game DIR         the game's folder: its maps tell which tiles lie next to each other. Without
                   it a tile's edges are scaled without neighbours, and seams show.
--gpu N            the Vulkan device (default 0)
--redo             make again what PACK_DIR already has; without it a stopped run goes on

How: many assets go into one sheet, so the model starts once. A sprite's colours are spread
past its outline first, so that no background bleeds in, and its outline is scaled apart from
them. A tile is scaled in the middle of the eight tiles found most often around it. The result
(4x) is halved, and its colours are pulled back to the original's over a few pixels: models drift.
The palette's dithering is smoothed first: models take it for texture.
Smoke and fire (SOFT) get no outline: how densely the original's dots lie becomes how opaque
the smoke is. So do the edges of the ground under buildings (DIRT).
Shadows are left out: the game draws its own.

Needs numpy and Pillow.
"""
import argparse, collections, glob, json, os, struct, subprocess, sys, tempfile, time
import numpy as np
from PIL import Image

SHEET = 1024          # a sheet's side before scaling
MARGIN = 10           # pixels of spread colour around a sprite
UNDITHER_SPRITE, UNDITHER_TILE = 40, 80  # colour differences (0-255) taken for dithering
MAP_SETS = ("DESERT.TL2", "ARCTIC.TL2", "MOLTEN.TL2", "GRASS.TL2")  # a map's tile set number
# craters, smoke, fire and gas: scattered dots stand for thin smoke. Sprite numbers, first and last
SOFT = ((55, 60), (48097, 48118), (48372, 48378), (49340, 49346), (50353, 50359), (51391, 51397), (51912, 51921),
        (52594, 52640), (53005, 53026), (53091, 53150))
DIRT = ((53570, 54048),)  # the ground under buildings: only its loose edge is made soft
MARKS = range(55, 66)  # of the fog masks' file: craters and blood on the ground
BATCH = 8e6            # pixels scaled at once: some 1.5 GB of memory
CELL_W, CELL_H = 192, 96  # a tile with its neighbours
AROUND = [(du, dv) for dv in (-2, -1, 0, 1, 2) for du in (-2, -1, 0, 1, 2) if (du + dv) % 2 == 0]


def spread(rgb, drawn):
    """the colours of the drawn pixels carried outwards, ring by ring; their mean further out"""
    rgb, known = rgb.astype(np.float32).copy(), drawn.copy()
    if not known.any() or known.all():
        return rgb
    rgb[~known] = rgb[known].mean(0)
    for _ in range(MARGIN + 2):
        if known.all():
            break
        total, n = np.zeros_like(rgb), np.zeros(known.shape, np.float32)
        p = np.pad(rgb * known[..., None], ((1, 1), (1, 1), (0, 0)))
        k = np.pad(known.astype(np.float32), 1)
        for dy in (0, 1, 2):
            for dx in (0, 1, 2):
                total += p[dy:dy + rgb.shape[0], dx:dx + rgb.shape[1]]
                n += k[dy:dy + rgb.shape[0], dx:dx + rgb.shape[1]]
        new = ~known & (n > 0)
        rgb[new] = total[new] / n[new][:, None]
        known |= new
    return rgb


def blur(a, radius):
    """a box blur, twice, over the first two axes"""
    for _ in range(2):
        for axis in (0, 1):
            pad = [(0, 0)] * a.ndim
            pad[axis] = (radius + 1, radius)
            c = np.cumsum(np.pad(a, pad, mode="edge"), axis=axis, dtype=np.float64)
            n = 2 * radius + 1
            hi = np.take(c, range(n, c.shape[axis]), axis=axis)
            lo = np.take(c, range(0, c.shape[axis] - n), axis=axis)
            a = ((hi - lo) / n).astype(np.float32)
    return a


def undither(rgb, drawn, limit):
    """each pixel averaged with its neighbours of a like colour (1 2 1 weights): two colours
    dithered in a checkerboard become the one they stand for, edges stay"""
    h, w = drawn.shape
    src = np.pad(rgb.astype(np.float32), ((1, 1), (1, 1), (0, 0)))
    on = np.pad(drawn.astype(np.float32), 1)
    total, n = np.zeros((h, w, 3), np.float32), np.zeros((h, w), np.float32)
    for dy in (0, 1, 2):
        for dx in (0, 1, 2):
            q = src[dy:dy + h, dx:dx + w]
            near = np.abs(q - rgb).max(-1) / limit
            k = np.clip(2 - 2 * near, 0, 1) * on[dy:dy + h, dx:dx + w] * (2 - abs(dy - 1)) * (2 - abs(dx - 1))
            total += q * k[..., None]
            n += k
    return np.where(drawn[..., None], total / np.maximum(n, 1)[..., None], rgb)


def smooth(a):
    """1 4 6 4 1 weights over the first two axes"""
    for axis in (0, 1):
        pad = [(0, 0)] * a.ndim
        pad[axis] = (2, 2)
        q, n = np.pad(a, pad), a.shape[axis]
        a = sum(k * np.take(q, range(i, i + n), axis=axis) for i, k in enumerate((1, 4, 6, 4, 1))) / 16
    return a.astype(np.float32)


def soft_colour(rgb, drawn):
    """the drawn pixels' colours, each mixed with those around it"""
    on = drawn.astype(np.float32)
    n, c = smooth(on), smooth(rgb * on[..., None])
    wide, far = smooth(smooth(n)), smooth(smooth(c))
    k = dense(wide)[..., None]
    n, c = n[..., None] * k + wide[..., None] * (1 - k), c * k + far * (1 - k)
    return np.where(n > 0.002, c / np.maximum(n, 0.002), spread(rgb, drawn))


def dense(wide):
    """0 where the dots lie scattered, 1 where they are a surface"""
    return np.clip((wide - 0.45) / 0.35, 0, 1)


def ellipse(shape):
    """1 inside the sprite's ellipse, 0 at its corners"""
    y, x = (np.abs(np.arange(q) - (q - 1) / 2) / max(q / 2 - MARGIN, 1) for q in shape)
    return np.clip((1.25 - np.sqrt(y[:, None] ** 2 + x[None, :] ** 2)) / 0.45, 0, 1)


def soft_alpha(drawn, rounded=True):
    """how densely the pixels lie, at twice the size, 0-1; it fades out towards the sprite's
    sides, past which the game draws nothing. drawn has the margin, the result hasn't"""
    m = MARGIN
    n = smooth(drawn.astype(np.float32))
    wide = smooth(smooth(n))
    k = dense(wide)
    # thin smoke that fills its sprite would show the sprite's corners: rounded off
    if rounded:
        wide = wide * ellipse(drawn.shape)
    a = resize(n * k + wide * (1 - k), (2 * drawn.shape[1], 2 * drawn.shape[0]), Image.BICUBIC)
    a = a[2 * m:-2 * m, 2 * m:-2 * m]
    a = np.clip(a * 1.2, 0, 1)
    for axis in (0, 1):
        n = a.shape[axis]
        side = np.minimum(np.arange(n), np.arange(n)[::-1])
        a = a * np.clip((side + 1) / 4, 0, 1).reshape((-1, 1) if axis == 0 else (1, -1))
    return a


def resize(a, size, how):
    """a float array (h, w[, 3]) resampled to size (w, h)"""
    if a.ndim == 2:
        return np.asarray(Image.fromarray(a.astype(np.float32)).resize(size, how))
    return np.stack([np.asarray(Image.fromarray(a[..., i].astype(np.float32)).resize(size, how))
                     for i in range(a.shape[2])], -1)


class Upscaler:
    def __init__(self, model, folder, gpu):
        self.model, self.folder, self.gpu, self.seconds = model, folder, gpu, 0.0

    def run(self, sheets):
        """8-bit RGB sheets -> float sheets at twice the size"""
        start = time.time()
        if self.model == "lanczos":
            out = [resize(s, (2 * s.shape[1], 2 * s.shape[0]), Image.LANCZOS) for s in sheets]
        else:
            exe = os.path.join(self.folder or "", "realesrgan-ncnn-vulkan")
            if not self.folder or not os.path.exists(exe):
                sys.exit("--esrgan: no realesrgan-ncnn-vulkan in %s" % self.folder)
            with tempfile.TemporaryDirectory() as t:
                a, b = os.path.join(t, "in"), os.path.join(t, "out")
                os.mkdir(a), os.mkdir(b)
                for i, s in enumerate(sheets):
                    Image.fromarray(s).save(os.path.join(a, "%04d.png" % i), compress_level=1)
                r = subprocess.run([exe, "-i", a, "-o", b, "-n", self.model, "-s", "4", "-g", str(self.gpu),
                                    "-m", os.path.join(self.folder, "models")], capture_output=True, text=True)
                out = []
                for i, s in enumerate(sheets):
                    p = os.path.join(b, "%04d.png" % i)
                    if not os.path.exists(p):  # its exit code is 0 even when it fails
                        sys.exit("the upscaler wrote nothing:\n" + r.stderr[-2000:])
                    im = np.asarray(Image.open(p).convert("RGB")).astype(np.float32)
                    if im.shape[:2] != (4 * s.shape[0], 4 * s.shape[1]):
                        sys.exit("%s isn't a 4x model" % self.model)
                    out.append(im.reshape(im.shape[0] // 2, 2, im.shape[1] // 2, 2, 3).mean((1, 3)))
        self.seconds += time.time() - start
        return out


def pack_sheets(cells):
    """cells: list of (h, w) -> [(sheet, y, x)], sheet count; shelves by height"""
    order = sorted(range(len(cells)), key=lambda i: -cells[i][0])
    place, sheet, x, y, shelf = [None] * len(cells), 0, 0, 0, 0
    for i in order:
        h, w = cells[i]
        if x + w > SHEET:
            x, y, shelf = 0, y + shelf, 0
        if y + h > SHEET:
            sheet, x, y, shelf = sheet + 1, 0, 0, 0
        place[i] = (sheet, y, x)
        x, shelf = x + w, max(shelf, h)
    return place, sheet + 1


def upscale(up, images):
    """float RGB images -> the same at twice the size, through shared sheets"""
    out = [None] * len(images)
    large = [i for i, im in enumerate(images) if max(im.shape[:2]) > SHEET]
    small = [i for i, im in enumerate(images) if max(im.shape[:2]) <= SHEET]
    place, n = pack_sheets([images[i].shape[:2] for i in small])
    used = [0] * n
    for i, (s, y, x) in zip(small, place):
        used[s] = max(used[s], y + images[i].shape[0])
    sheets = [np.zeros((h, SHEET, 3), np.uint8) for h in used if h]
    for i, (s, y, x) in zip(small, place):
        h, w = images[i].shape[:2]
        sheets[s][y:y + h, x:x + w] = np.clip(images[i] + 0.5, 0, 255)
    first = len(sheets)
    sheets += [np.clip(images[i] + 0.5, 0, 255).astype(np.uint8) for i in large]
    done = up.run(sheets) if sheets else []
    for i, (s, y, x) in zip(small, place):
        h, w = images[i].shape[:2]
        out[i] = done[s][2 * y:2 * (y + h), 2 * x:2 * (x + w)]
    for k, i in enumerate(large):
        out[i] = done[first + k]
    return out


def keep_colours(big, small, radius=3):
    """big (2x) with its blurred difference to small taken off"""
    half = big.reshape(small.shape[0], 2, small.shape[1], 2, 3).mean((1, 3))
    diff = blur(small - half, radius)
    return big + resize(diff, (big.shape[1], big.shape[0]), Image.BILINEAR)


def save(rgba, folder, name):
    """whole or not at all: a run that is stopped leaves no broken file"""
    tmp = os.path.join(folder, name + ".tmp")
    Image.fromarray(rgba, "RGBA").save(tmp, "PNG")
    os.replace(tmp, os.path.join(folder, name + ".png"))


def do_sprites(names, assets, src, dst, up):
    colour, mask, soft = [], [], {}
    for n in names:
        a = np.asarray(Image.open(os.path.join(src, n + ".png")).convert("RGBA"))
        drawn = np.pad(a[..., 3] == 255, MARGIN)
        rgb = np.pad(a[..., :3].astype(np.float32), ((MARGIN,) * 2, (MARGIN,) * 2, (0, 0)))
        if any(x <= assets[n]["id"] <= y for x, y in SOFT):
            soft[n] = soft_alpha(drawn)
            colour.append(soft_colour(rgb, drawn))
        elif any(x <= assets[n]["id"] <= y for x, y in DIRT):
            soft[n] = soft_alpha(drawn, False)
            k = dense(smooth(smooth(smooth(drawn.astype(np.float32)))))[..., None]
            whole = spread(undither(rgb, drawn, UNDITHER_SPRITE), drawn)
            colour.append(whole * k + soft_colour(rgb, drawn) * (1 - k))
        else:
            colour.append(spread(undither(rgb, drawn, UNDITHER_SPRITE), drawn))
        mask.append(np.repeat(drawn[..., None] * np.float32(255), 3, -1))
    big = upscale(up, colour + mask)
    m = 2 * MARGIN
    for i, n in enumerate(names):
        c = keep_colours(big[i], colour[i])[m:-m, m:-m]
        # the outline: a little steeper than the model's
        al = np.clip((big[len(names) + i].mean(-1)[m:-m, m:-m] / 255 - 0.5) * 1.5 + 0.5, 0, 1)
        al[al < 0.06] = 0
        al[al > 0.94] = 1
        al = soft.get(n, al)
        out = np.dstack([np.clip(c + 0.5, 0, 255), al * 255 + 0.5]).astype(np.uint8)
        out[out[..., 3] == 0] = 0
        save(out, dst, n)


def tile_neighbours(game, sets):
    """(tile set, tile) -> {(du, dv): the tile most often there}, from the game's maps. A map's
    cell (x, y) lies at (2x + (y & 1), y), in units of 32 and 16 pixels."""
    count = collections.defaultdict(lambda: collections.defaultdict(collections.Counter))
    for f in sorted(glob.glob(os.path.join(glob.escape(game), "*.[wW][xX][mMpP]"))):
        d = open(f, "rb").read()
        if MAP_SETS[d[0x2e]] not in sets:
            continue
        h, w = struct.unpack_from("<HH", d, 0x38)
        t = np.frombuffer(d, "<u4", w * h, struct.unpack_from("<i", d, 0x42)[0]).reshape(h, w) & 0x7fff
        grid = np.full((h + 4, 2 * w + 5), -1, np.int32)
        for y in range(h):
            grid[y + 2, 2 + (y & 1):2 + (y & 1) + 2 * w:2] = t[y]
        ys, xs = np.nonzero(grid >= 0)
        here = grid[ys, xs]
        for du, dv in AROUND:
            there = grid[ys + dv, xs + du]
            ok = there >= 0
            pairs, n = np.unique(here[ok].astype(np.int64) << 32 | there[ok], return_counts=True)
            for p, k in zip(pairs, n):
                count[MAP_SETS[d[0x2e]], int(p >> 32)][du, dv][int(p & 0xffffffff)] += int(k)
    return {k: {o: c.most_common(1)[0][0] for o, c in v.items()} for k, v in count.items()}


def places(a):
    """where a tile is: [(tile set, number)]"""
    return [(s.upper(), i) for s, i in [(a["source"], a["id"])] + a.get("also", [])]


def in_group(g, a):
    """whether a --set file's group g names the asset"""
    ids = [range(x, y + 1) for x, y in g.get("ids", ())]
    if "tiles" in g:
        sets = {t.upper() for t in g["tiles"]}
        return a["kind"] == "tile" and any(s in sets and (not ids or any(i in r for r in ids)) for s, i in places(a))
    return a["kind"] == "sprite" and (a["animation"] in g.get("animations", ()) or any(a["id"] in r for r in ids))


def do_tiles(names, assets, src, dst, up, around):
    by_id = {k: n for n, a in assets.items() if a["kind"] == "tile" for k in places(a)}
    cache = {}

    def load(n):
        if n not in cache:
            cache[n] = np.asarray(Image.open(os.path.join(src, n + ".png")).convert("RGBA"))
        return cache[n]

    cells, alone = [], 0
    for n in names:
        # a tile of several sets: with the neighbours of the first set whose maps use it
        key = next((k for k in places(assets[n]) if k in around), places(assets[n])[0])
        near = around.get(key, {})
        alone += not near
        rgb, known = np.zeros((CELL_H, CELL_W, 3), np.uint8), np.zeros((CELL_H, CELL_W), bool)
        for o in [o for o in AROUND if o != (0, 0)] + [(0, 0)]:
            other = n if o == (0, 0) else by_id.get((key[0], near.get(o)))
            if not other:
                continue
            t = load(other)
            x, y = 64 + 32 * o[0], 32 + 16 * o[1]
            x0, y0, x1, y1 = max(x, 0), max(y, 0), min(x + 64, CELL_W), min(y + 32, CELL_H)
            if x0 >= x1 or y0 >= y1:
                continue
            part = t[y0 - y:y1 - y, x0 - x:x1 - x]
            on = part[..., 3] == 255
            rgb[y0:y1, x0:x1][on] = part[on][:, :3]
            known[y0:y1, x0:x1] |= on
        rgb = rgb.astype(np.float32)
        for _ in range(2):
            rgb = undither(rgb, known, UNDITHER_TILE)
        cells.append(spread(rgb, known))
    if alone:
        print("  %d tiles without known neighbours" % alone)
    big = upscale(up, cells)
    for n, b, c in zip(names, big, cells):
        out = np.full((64, 128, 4), 255, np.uint8)
        out[..., :3] = np.clip(keep_colours(b, c)[64:128, 128:256] + 0.5, 0, 255)
        save(out, dst, n)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("export"), p.add_argument("pack")
    p.add_argument("--model", required=True)
    p.add_argument("--esrgan", default=os.environ.get("ESRGAN_DIR"))
    p.add_argument("--set", action="append", default=[])
    p.add_argument("--only", action="append", default=[])
    p.add_argument("--game")
    p.add_argument("--gpu", type=int, default=0)
    p.add_argument("--redo", action="store_true")
    o = p.parse_args()
    with open(os.path.join(o.export, "manifest.json")) as f:
        assets = json.load(f)["assets"]
    for a in assets.values():
        if a["kind"] == "mask" and a["id"] in MARKS:
            a["kind"], a["animation"] = "sprite", a["id"]
    chosen = set()
    for s in o.set:
        with open(s) as f:
            for g in json.load(f).values():
                chosen |= {n for n, a in assets.items() if in_group(g, a)}
    for d in o.only:
        chosen |= {f[:-4] for f in os.listdir(d) if f.endswith(".png")} & assets.keys()
    if not o.set and not o.only:
        chosen = set(assets)
    os.makedirs(o.pack, exist_ok=True)
    info = os.path.join(o.pack, "pack.json")
    if os.path.exists(info) and not o.redo:
        with open(info) as f:
            made = json.load(f)["model"]
        if made != o.model:
            sys.exit("%s was made with %s: --redo, or another folder" % (o.pack, made))
    with open(info, "w") as f:
        json.dump({"model": o.model, "scale": 2}, f)
    up, start = Upscaler(o.model, o.esrgan, o.gpu), time.time()
    have = set() if o.redo else {f[:-4] for f in os.listdir(o.pack) if f.endswith(".png")}
    order = sorted(chosen - have, key=lambda n: (assets[n]["source"], assets[n]["id"]))
    sprites = [n for n in order if assets[n]["kind"] == "sprite"]
    tiles = [n for n in order if assets[n]["kind"] == "tile"]  # the fog masks stay the game's
    if chosen & have:
        print("  %d there already" % len(chosen & have))
    # in batches of about as many pixels, tiles first (every map needs them)
    batches, size = [], 0
    for n in tiles + sprites:
        a = assets[n]
        px = CELL_W * CELL_H if a["kind"] == "tile" else 2 * (a["w"] + 2 * MARGIN) * (a["h"] + 2 * MARGIN)
        if not batches or size + px > BATCH or assets[batches[-1][0]]["kind"] != a["kind"]:
            batches.append([])
            size = 0
        batches[-1].append(n)
        size += px
    around = tile_neighbours(o.game, {s for n in tiles for s, _ in places(assets[n])}) if tiles and o.game else {}
    for i, names in enumerate(batches):
        if assets[names[0]]["kind"] == "tile":
            do_tiles(names, assets, o.export, o.pack, up, around)
        else:
            do_sprites(names, assets, o.export, o.pack, up)
        t = time.time() - start
        print("  batch %d of %d, %.0f min, about %.0f to go" %
              (i + 1, len(batches), t / 60, t / 60 / (i + 1) * (len(batches) - i - 1)), flush=True)
    print("%s: %d sprites, %d tiles in %.0f s (the model %.0f s)" %
          (o.pack, len(sprites), len(tiles), time.time() - start, up.seconds))


if __name__ == "__main__":
    main()
