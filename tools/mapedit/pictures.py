# usage: pictures.py GAMEDIR TILESET [PALETTE OUT.png]  (TILESET: 0 desert, 1 arctic, 2 molten, 3 grass)
#
# The terrain "pictures" (the original editor's super tiles) of a tile set, recovered from
# how the shipped maps use the tiles. No metadata says which tiles form one picture, but a
# picture's tiles are numbered in rows: tile t+1 lies one cell south-east of t (lattice
# offset (1,1)), and the next row continues one cell south-west, t+k for some k (rows
# differ in length and start, so the pictures are not rectangles). Taking, for every tile,
# the tile most often found south-east and south-west of it in the maps of that tile set,
# the links t -> t+1 and t -> t+k (1 <= k <= 40) join the tiles into pictures, each tile at
# its lattice position (u, v): screen x = 32u, y = 16v. On the four tile sets no link
# contradicts another. Tiles below 100 are ground fills and markers.
#
# A cell (x, y) of a map (staggered rows) is lattice (2x + (y & 1), y). Map files: .wxm/.wxp,
# a 0x80-byte header (+0x2e tile set, +0x38 height, +0x3a width, +0x42 offset of the cells:
# 4 bytes each, the tile in the low 15 bits). Tile library .TL2: an 18-byte header (+6 the
# count), then 0x444 bytes a tile: a 4-byte blocking word and the diamond's rows of
# 4, 8, ..., 64, 64, ..., 4 palette indices (0 transparent).
#
# With PALETTE (256 4-byte RGBx entries, e.g. dumped from the game) and OUT, draws the
# pictures to OUT.
import collections
import glob
import struct
import sys

LIBS = ['DESERT.TL2', 'ARCTIC.TL2', 'MOLTEN.TL2', 'GRASS.TL2']


def load_map(path):
    d = open(path, 'rb').read()
    h, w = struct.unpack_from('<HH', d, 0x38)
    cells = struct.unpack_from('<%dI' % (w * h), d, struct.unpack_from('<i', d, 0x42)[0])
    return d[0x2e], w, h, [c & 0x7fff for c in cells]


def neighbours(game, tileset):
    se, sw = collections.defaultdict(collections.Counter), collections.defaultdict(collections.Counter)
    for f in sorted(glob.glob(game + '/*.wx[mpMP]')):
        ts, w, h, t = load_map(f)
        if ts != tileset:
            continue
        for y in range(h - 1):
            for x in range(w):
                a = t[y * w + x]
                if x + (y & 1) < w:
                    se[a][t[(y + 1) * w + x + (y & 1)]] += 1
                if x - 1 + (y & 1) >= 0:
                    sw[a][t[(y + 1) * w + x - 1 + (y & 1)]] += 1
    return se, sw


def best(c):
    if not c:
        return None
    b, n = c.most_common(1)[0]
    return b if n / sum(c.values()) >= 0.6 else None


def pictures(game, tileset, count):
    se, sw = neighbours(game, tileset)
    adj = collections.defaultdict(list)
    for t in range(100, count):
        if best(se[t]) == t + 1:
            adj[t].append((t + 1, 1, 1))
            adj[t + 1].append((t, -1, -1))
        b = best(sw[t])
        if b is not None and 1 <= b - t <= 40:
            adj[t].append((b, -1, 1))
            adj[b].append((t, 1, -1))
    pos, out, conflicts = {}, [], 0
    for t in range(100, count):
        if t in pos:
            continue
        pos[t], comp, todo = (0, 0), [t], [t]
        while todo:
            a = todo.pop()
            for b, du, dv in adj[a]:
                p = (pos[a][0] + du, pos[a][1] + dv)
                if b in pos:
                    conflicts += pos[b] != p
                    continue
                pos[b] = p
                comp.append(b)
                todo.append(b)
        if len(comp) > 1:
            mu, mv = min(pos[x][0] for x in comp), min(pos[x][1] for x in comp)
            out.append({x: (pos[x][0] - mu, pos[x][1] - mv) for x in sorted(comp)})
    return out, conflicts


def draw(game, tileset, pics, palette, path):
    from PIL import Image, ImageDraw
    pal = open(palette, 'rb').read()
    colours = [tuple(pal[i * 4:i * 4 + 3]) for i in range(256)]
    lib = open(game + '/' + LIBS[tileset], 'rb').read()
    rows = [4 * k for k in range(1, 17)] + [4 * k for k in range(16, 0, -1)]

    def tile(i):
        t, im, o = lib[0x12 + i * 0x444:0x12 + (i + 1) * 0x444], Image.new('RGBA', (64, 32)), 4
        for y, n in enumerate(rows):
            for x in range(n):
                if t[o + x]:
                    im.putpixel((32 - n // 2 + x, y), colours[t[o + x]] + (255,))
            o += n
        return im
    ims = []
    for p in pics:
        u, v = max(a for a, _ in p.values()), max(b for _, b in p.values())
        im = Image.new('RGBA', (u * 32 + 64, v * 16 + 32))
        for t, (a, b) in p.items():
            ti = tile(t)
            im.paste(ti, (a * 32, b * 16), ti)
        ims.append((min(p), len(p), im))
    width, x, y, rowh, place = 1800, 0, 0, 0, []
    for first, n, im in ims:
        if x + im.width > width:
            x, y, rowh = 0, y + rowh + 14, 0
        place.append((x, y, first, n, im))
        x, rowh = x + im.width + 6, max(rowh, im.height)
    sheet = Image.new('RGB', (width, y + rowh + 14), (60, 0, 60))
    d = ImageDraw.Draw(sheet)
    for x, y, first, n, im in place:
        sheet.paste(im, (x, y + 12), im)
        d.text((x, y), '%d (%d tiles)' % (first, n), fill=(255, 255, 0))
    sheet.save(path)


if __name__ == '__main__':
    game, tileset = sys.argv[1], int(sys.argv[2])
    count = struct.unpack_from('<i', open(game + '/' + LIBS[tileset], 'rb').read(), 6)[0]
    pics, conflicts = pictures(game, tileset, count)
    print(f'{LIBS[tileset]}: {count} tiles, {len(pics)} pictures with {sum(map(len, pics))} tiles, {conflicts} conflicts')
    if len(sys.argv) > 4:
        draw(game, tileset, pics, sys.argv[3], sys.argv[4])
