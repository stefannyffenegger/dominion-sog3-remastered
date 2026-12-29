#!/usr/bin/env python3
"""Exports every sprite, terrain tile and fog mask of the game for HD packs
(docs/PHASE3_PLAN.md, step 3).

    hd_export.py GAME_DIR OUT_DIR [--game-export DIR]... [--check DIR]

GAME_DIR is the game's folder (DOMINION.bin, DOMINION.000, the .TL2 tile sets,
fogmask.tlx). OUT_DIR gets <name>.png for each one, named as the game names it
(DOMINION_HD_EXPORT, sdl/plat_hd.c), at its original size: drawn pixels opaque,
shadow pixels half-transparent black, the rest transparent. A pack holds the
same names at exactly twice the size, without the shadows. OUT_DIR/manifest.json lists them: where
each comes from (a tile's other places under "also"), its size, its palette and its
animation (a run of consecutive resource ids).

The colours: an asset is stored as palette indices, and the game shows it with
the palette of its screen. Three palettes are in DOMINION.bin: the game's (the
missions, all four terrain sets), the menus' and a third. Which one a sprite
gets isn't stored with it; the exporter takes, for each animation, the palette
under which its neighbouring pixels differ least (art shown under the wrong
palette turns to noise); that misjudges sprites of a few scattered pixels and
grainy ones, so the battle's own (BATTLE_IDS) always get the game's. --game-export DIR takes the game's
own export (DOMINION_HD_EXPORT) where it has the asset: its colours are the
ones the game showed. --check DIR compares what was exported with a game export.

Plain (not run-length coded) bitmaps are exported too, but the empty ones (the
text layers). --game-export DIR also adds what the game made itself (menu labels
of ours) and drew, which is in none of its files.

Needs numpy and Pillow.
"""
import json, os, shutil, struct, sys
import numpy as np
from PIL import Image

MASK64 = (1 << 64) - 1
TILE_W, TILE_H, TILE_BYTES, TILE_REC = 64, 32, 1086, 0x444
TILE_ROWS = [4 * r + 2 if r < 15 else 64 if r < 17 else 4 * (31 - r) + 2 for r in range(32)]
TILE_SETS = ("GRASS", "ARCTIC", "DESERT", "MOLTEN")
PALETTE_TYPE = 17
# the resource ids of the battle's sprites (units, structures, effects, scenery, markers); the
# mouse pointer (54625-54634) is the menus' too
BATTLE_IDS = (range(5200, 54625), range(54635, 55000))
# Windows' system colours, at indices 0-9 and 246-255 (the palettes hold 10-245)
SYSTEM = {0: (0, 0, 0), 1: (128, 0, 0), 2: (0, 128, 0), 3: (128, 128, 0), 4: (0, 0, 128), 5: (128, 0, 128),
          6: (0, 128, 128), 7: (192, 192, 192), 8: (192, 220, 192), 9: (166, 202, 240), 246: (255, 251, 240),
          247: (160, 160, 164), 248: (128, 128, 128), 249: (255, 0, 0), 250: (0, 255, 0), 251: (255, 255, 0),
          252: (0, 0, 255), 253: (255, 0, 255), 254: (0, 255, 255), 255: (255, 255, 255)}


def key_of(data, w, h):
    """the name: FNV-1a 64 over the width, the height and the coded rows (hd_replay.c, sprite_key)"""
    k = 0xcbf29ce484222325
    for b in struct.pack("<II", w, h) + data:
        k = ((k ^ b) * 0x100000001b3) & MASK64
    return "%016x" % k


def rle_size(d, h):
    """the coded rows' size: h rows of a 16-bit segment count, then 16-bit segments, a literal
    one (type 3) followed by its pixels padded to even"""
    s = 0
    for _ in range(h):
        n = d[s]
        s += 2
        for _ in range(n):
            v = d[s] | d[s + 1] << 8
            s += 2
            if v >> 11 == 3:
                s += ((v & 0x7ff) + 1) & ~1
    return s


def unpack(d, size):
    """a plain bitmap's stored bytes unpacked (rtlib/codec.c, bitmap_unpack); None if damaged"""
    out, at = bytearray(), 0
    while True:
        head, = struct.unpack_from("<H", d, at)
        at += 2
        method, n = head & 0xe000, head & 0x1fff
        if method == 0xe000:
            return bytes(out) if len(out) == size else None
        if method == 0:
            out += d[at:at + n]
        elif method in (0x4000, 0x6000, 0x8000):
            width, p = {0x4000: 10, 0x6000: 11, 0x8000: 12}[method], at
            while p < at + n:
                size_in, = struct.unpack_from("<H", d, p)
                codes, bit, p = d[p + 2:p + 2 + size_in] + bytes(4), 0, p + 2 + size_in
                table, stop, old = [bytes([i]) for i in range(256)], (1 << width) - 1, None
                while True:
                    word = int.from_bytes(codes[bit >> 3:(bit >> 3) + 4], "big")
                    code = word >> (32 - width - (bit & 7)) & stop
                    bit += width
                    if code == stop or bit > 8 * len(codes):
                        break
                    s = table[code] if code < len(table) else old + old[:1]
                    if old is not None and len(table) < stop:
                        table.append(old + s[:1])
                    out += s
                    old = s
        else:
            return None
        at += n


def decode_rle(d, w, h):
    """indices (-1 transparent, -2 shadow), rows top down (stored bottom first)"""
    out = np.full((h, w), -1, np.int16)
    s = 0
    for r in range(h):
        row = out[h - 1 - r]
        n = d[s]
        s += 2
        x = 0
        for _ in range(n):
            v = d[s] | d[s + 1] << 8
            s += 2
            t, n_px = v >> 11, v & 0x7ff
            k = max(0, min(n_px, w - x))
            if t == 3:
                row[x:x + k] = np.frombuffer(d, np.uint8, k, s)
                s += (n_px + 1) & ~1
            elif t == 1:
                row[x:x + k] = -2
            x += n_px
    return out


def decode_tile(rec):
    out = np.full((TILE_H, TILE_W), -1, np.int16)
    off = 4
    for r, n in enumerate(TILE_ROWS):
        x0 = (TILE_W - n) // 2
        out[r, x0:x0 + n] = np.frombuffer(rec, np.uint8, n, off)
        off += n + (0 if n == 64 else 2)
    return out


def lut_of(entries):
    """a 256-colour table from a palette resource (236 entries of r, g, b, flags)"""
    lut = np.zeros((256, 3), np.uint8)
    for i, c in SYSTEM.items():
        lut[i] = c
    lut[10:246] = np.frombuffer(entries, np.uint8).reshape(236, 4)[:, :3]
    return lut


def rgba(idx, lut):
    out = np.zeros(idx.shape + (4,), np.uint8)
    drawn = idx >= 0
    out[drawn, :3] = lut[idx[drawn]]
    out[drawn, 3] = 255
    out[idx == -2, 3] = 128
    return out


def roughness(idx, lut):
    """the colour difference between neighbouring drawn pixels: (sum, count)"""
    c = lut[np.clip(idx, 0, 255)].astype(np.int32)
    m = idx >= 0
    total = n = 0
    for a, b, ma, mb in ((c[:, 1:], c[:, :-1], m[:, 1:], m[:, :-1]), (c[1:], c[:-1], m[1:], m[:-1])):
        both = ma & mb
        total += int(np.abs(a - b).sum(-1)[both].sum())
        n += int(both.sum())
    return total, n


def find(folder, name):
    """a file of the game's folder, by name in any case; None if missing"""
    return next((os.path.join(folder, f) for f in os.listdir(folder) if f.lower() == name.lower()), None)


class ResFile:
    """DOMINION.bin and its data files (rtlib/res.h)"""

    def __init__(self, path):
        self.main = open(path, "rb").read()
        if struct.unpack_from("<H", self.main, 0)[0] != 0x4c37:
            raise ValueError(path + ": not a resource file")
        self.keys = [struct.unpack_from("<II", self.main, 0x164 + 8 * i) for i in range(15)]
        io, isz = self.keys[0]
        self.index = [struct.unpack_from("<BBII", self.main, io + 10 * i) for i in range(isz // 10)]
        self.folder, self.stem = os.path.dirname(path), os.path.basename(path).rsplit(".", 1)[0]
        self.data = {}

    def stored(self, rid):
        t, fn, off, size = self.index[rid]
        if fn not in self.data:
            p = find(self.folder, "%s.%03d" % (self.stem, fn))
            self.data[fn] = open(p, "rb").read() if p else None
        d = self.data[fn]
        return d[off:off + size] if d is not None else None

    def in_memory(self, rid):
        """an in-memory type's bytes: an offset into the script buffers"""
        t, fn, off, size = self.index[rid]
        so = self.keys[5][0]
        return self.main[so + off:so + off + size]


def main(argv):
    args, game_exports, check = [], [], None
    it = iter(argv[1:])
    for a in it:
        if a == "--game-export":
            game_exports.append(next(it))
        elif a == "--check":
            check = next(it)
        else:
            args.append(a)
    if len(args) != 2:
        sys.exit(__doc__)
    game, out = args
    os.makedirs(out, exist_ok=True)
    bin_path = find(game, "DOMINION.bin")
    if not bin_path:
        sys.exit(game + ": no DOMINION.bin")
    res = ResFile(bin_path)

    palettes = {rid: lut_of(res.in_memory(rid)) for rid, e in enumerate(res.index) if e[0] == PALETTE_TYPE}
    # identical palettes are one
    unique = {}
    for rid, lut in palettes.items():
        unique.setdefault(lut.tobytes(), rid)
    palettes = {rid: palettes[rid] for rid in sorted(unique.values())}
    key_pal = res.keys[6]
    game_lut = lut_of(res.main[key_pal[0]:key_pal[0] + key_pal[1]])
    game_pal = next((rid for rid, lut in palettes.items() if np.array_equal(lut, game_lut)), None)
    print("palettes:", ", ".join("%d%s" % (rid, " (the game's)" if rid == game_pal else "") for rid in palettes))

    assets = {}  # name -> manifest entry, with "idx" until written
    # sprites
    sprites, plain = [], []
    for rid, (t, fn, off, size) in enumerate(res.index):
        if t != 1:
            continue
        rec = res.stored(rid)
        if not rec or len(rec) < 0x18:
            continue
        w, h, flags = struct.unpack_from("<III", rec, 0)
        if not w or not h or w > 0x1000 or h > 0x1000:
            continue
        body = rec[0x18:]
        if not (flags & 0x80):
            pitch = (w + 3) & ~3
            px = unpack(body, pitch * h)
            if px is None:
                continue
            px = np.frombuffer(px, np.uint8).reshape(h, pitch)[:, :w]  # bottom row first
            if px.min() == px.max():
                continue
            idx = px[::-1].astype(np.int16)
            idx[idx == 0], idx[idx == 1] = -1, -2
            plain.append((rid, key_of(px.tobytes(), w, h), w, h, idx))
            continue
        try:
            n = rle_size(body, h)
            idx = decode_rle(body, w, h)
        except (IndexError, ValueError):
            continue
        sprites.append((rid, key_of(body[:n], w, h), w, h, idx))
    print("sprites:", len(sprites), "plain bitmaps:", len(plain))
    # the palette of each animation: runs of consecutive ids
    runs = []
    for kind in (sprites, plain):
        cur = []
        for s in kind:
            if cur and s[0] - cur[-1][0] > 1:
                runs.append(cur)
                cur = []
            cur.append(s)
        if cur:
            runs.append(cur)
    plain_ids = {s[0] for s in plain}
    for run in runs:
        best = None
        battle = game_pal is not None and run[0][0] not in plain_ids and any(run[0][0] in r for r in BATTLE_IDS)
        for rid, lut in palettes.items():
            if battle and rid != game_pal:
                continue
            total = n = 0
            for s in run:
                a, b = roughness(s[4], lut)
                total += a
                n += b
            score = total / max(n, 1)
            if best is None or score < best[0]:
                best = (score, rid)
        for rid, name, w, h, idx in run:
            if name not in assets:
                assets[name] = {"kind": "sprite", "source": "DOMINION.bin", "id": rid, "w": w, "h": h,
                                "palette": best[1], "animation": run[0][0], "idx": idx}
    # tiles: the game's palette
    for ts in TILE_SETS:
        p = find(game, ts + ".TL2")
        if not p:
            continue
        d = open(p, "rb").read()
        for i in range((len(d) - 18) // TILE_REC):
            rec = d[18 + i * TILE_REC:18 + (i + 1) * TILE_REC]
            name = key_of(rec[4:4 + TILE_BYTES], TILE_W, TILE_H)
            if name not in assets:
                assets[name] = {"kind": "tile", "source": os.path.basename(p), "id": i, "w": TILE_W, "h": TILE_H,
                                "palette": game_pal, "idx": decode_tile(rec)}
            else:  # the same tile in another set, or twice
                assets[name].setdefault("also", []).append([os.path.basename(p), i])
    # fog masks: bitmap headers with their coded rows (iso/tilelib.c, IsoLoadMaskLibrary)
    p = find(game, "fogmask.tlx")
    if p:
        d = open(p, "rb").read()
        count = struct.unpack_from("<i", d, 6)[0]
        at = 18
        for i in range(count):
            bits, w, h, flags, size = (struct.unpack_from("<i", d, at)[0], struct.unpack_from("<I", d, at + 4)[0],
                                       struct.unpack_from("<I", d, at + 0xc)[0], d[at + 0x10],
                                       struct.unpack_from("<I", d, at + 0x18)[0])
            if flags & 0x80 and w and h:
                body = d[at + bits:]
                name = key_of(body[:rle_size(body, h)], w, h)
                if name not in assets:
                    assets[name] = {"kind": "mask", "source": os.path.basename(p), "id": i, "w": w, "h": h,
                                    "palette": game_pal, "idx": decode_rle(body, w, h)}
            at += size
    print("tiles and masks:", sum(1 for a in assets.values() if a["kind"] != "sprite"))

    # the game's own colours where it exported the asset
    from_game = 0
    for gdir in game_exports:
        for f in os.listdir(gdir):
            name = f[:-4]
            if f.endswith(".png") and name in assets and "game" not in assets[name]:
                assets[name]["game"] = os.path.join(gdir, f)
                from_game += 1
            elif f.endswith(".png") and name not in assets:
                with Image.open(os.path.join(gdir, f)) as im:
                    w, h = im.size
                assets[name] = {"kind": "sprite", "source": "game", "id": 0, "w": w, "h": h, "animation": 0,
                                "game": os.path.join(gdir, f), "idx": None}
                from_game += 1
    luts = dict(palettes)
    for name, a in assets.items():
        dst = os.path.join(out, name + ".png")
        if "game" in a:
            shutil.copyfile(a.pop("game"), dst)
            a["palette"] = "game"
        else:
            Image.fromarray(rgba(a["idx"], luts[a["palette"]]), "RGBA").save(dst)
        del a["idx"]
    with open(os.path.join(out, "manifest.json"), "w") as f:
        json.dump({"palettes": {str(rid): ("game" if rid == game_pal else "other") for rid in palettes},
                   "assets": assets}, f, indent=0, sort_keys=True)
    print("written: %d (%d with the game's colours) to %s" % (len(assets), from_game, out))

    if check:
        same = differ = 0
        for f in sorted(os.listdir(check)):
            if f.endswith(".png") and os.path.exists(os.path.join(out, f)) and f[:-4] in assets:
                a = np.array(Image.open(os.path.join(check, f)).convert("RGBA"))
                b = np.array(Image.open(os.path.join(out, f)).convert("RGBA"))
                if a.shape == b.shape and np.array_equal(a, b):
                    same += 1
                else:
                    differ += 1
                    print("differs:", f, assets[f[:-4]]["kind"], assets[f[:-4]]["source"], assets[f[:-4]]["id"])
        missing = [f for f in os.listdir(check) if f.endswith(".png") and f[:-4] not in assets]
        print("check: %d the same, %d differ, %d of the game's not found" % (same, differ, len(missing)))


if __name__ == "__main__":
    main(sys.argv)
