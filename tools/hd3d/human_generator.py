"""The Human power generator (DOMINION.bin 47873, 127 x 81), modelled after its sprite.
blender -b --python human_generator.py -- OUT.png [SCALE] [SAMPLES]"""
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from isoscene import *

args = sys.argv[sys.argv.index("--") + 1:]
out, scale, samples = args[0], int(args[1]) if len(args) > 1 else 2, int(args[2]) if len(args) > 2 else 64
clear()
H = 11.0  # the axis above the ground
A = along(0, 0, H)
white = material("white", (226, 222, 214), 0.15, 0.4, 0.38)
grey = material("grey", (112, 114, 104), 0.5, 0.42, 0.6)
dark = material("dark", (52, 40, 32), 0.4, 0.5, 0.5)
black = material("black", (20, 20, 18), 0.3, 0.6, 0.3)
red = material("red", (228, 14, 10), 0.0, 0.4, 0.4)
rust = material("rust", (124, 54, 50), 0.2, 0.55, 0.6, 0.5)
glass = material("glass", (92, 196, 214), 0.2, 0.15, 0.1, emit=0.25)


def ring(s0, s1, r, mat, inner=0.0):
    lathe([(s0, inner), (s0, r - 0.35), (s0 + 0.35, r), (s1 - 0.35, r), (s1, r - 0.35), (s1, inner)], mat, A)


def cone(s0, r0, s1, r1, mat):
    lathe([(s0, 0), (s0, r0), (s1, r1), (s1, 0)], mat, A)


# the front pipe, from the block to the small cone
cone(-64, 6.6, -40, 6.6, grey)
for s in (-58.5, -49.5):
    for a in range(-20, 361, 60):
        lathe([(s, 6), (s, 7.0), (s + 4.2, 7.0), (s + 4.2, 6)], red, A, a, a + 28)
ring(-54.4, -50.8, 7.2, dark)
ring(-45, -42, 8.6, red), ring(-42, -40.5, 8.2, black)
# the small cone: ribs
for i in range(5):
    s = -40.5 + 2.6 * i
    ring(s, s + 1.7, 8.3 + 0.45 * i, white if i % 2 == 0 else grey)
    ring(s + 1.7, s + 2.6, 7.7 + 0.45 * i, black)
ring(-27.5, -23, 12.2, red), ring(-23, -21.8, 11.8, black)
# the big cone and its windows
# (a bell: steep at first)
S0, S1 = -21.8, -5.5
BELL = [(0, 13.0), (0.15, 16.0), (0.35, 18.6), (0.6, 20.8), (0.8, 21.9), (1, 22.6)]
lathe([(S0, 0)] + [(S0 + (S1 - S0) * t, r) for t, r in BELL] + [(S1, 0)], white, A, seg=160)


def radius(t):
    for (t0, r0), (t1, r1) in zip(BELL, BELL[1:]):
        if t <= t1:
            return r0 + (r1 - r0) * (t - t0) / (t1 - t0)


def on_cone(t0, t1, a0, a1, mat, lift):
    ts = [t0] + [t for t, _ in BELL if t0 < t < t1] + [t1]
    top = [(S0 + (S1 - S0) * t, radius(t) + lift) for t in ts]
    lathe([(top[0][0], top[0][1] - 1.5)] + top + [(top[-1][0], top[-1][1] - 1.5)], mat, A, a0, a1, seg=240)


for c in range(-90, 271, 30):
    on_cone(0.30, 0.80, c - 9, c + 9, dark, 0.12)
    for k in range(3):
        on_cone(0.34, 0.76, c - 8 + 6 * k, c - 4 + 6 * k, glass, 0.3)
    for k in range(2):
        on_cone(0.34, 0.76, c - 3.6 + 6 * k, c - 2.4 + 6 * k, red, 0.45)
    on_cone(0.02, 0.98, c + 14.6, c + 15.4, grey, 0.06)
on_cone(0.0, 0.08, 0, 360, grey, 0.2)
# the rim
ring(-5.5, -1.2, 23.7, dark), ring(-1.2, 1.2, 23.6, red), ring(1.2, 4.2, 22.8, black)
# the back: down in steps to the pipe
cone(4.2, 21.5, 12, 14.5, grey)
for a in range(0, 360, 30):
    lathe([(4.2, 20), (4.2, 22.3), (12, 15.2), (12, 13)], dark, A, a, a + 6)
ring(12, 14, 14.2, black), ring(14, 17, 13.2, grey), ring(17, 18, 12.2, black), ring(18, 21, 11.6, white)
ring(21, 22, 10.6, black), ring(22, 25.4, 10.6, red), ring(25.4, 26.4, 9.6, black)
cone(26.4, 6.8, 49, 6.8, grey)
for s in (29.5, 38.5):
    for a in range(-20, 361, 60):
        lathe([(s, 6), (s, 7.2), (s + 4.2, 7.2), (s + 4.2, 6)], red, A, a, a + 28)
ring(34.6, 37.6, 7.4, dark)
# its supports
for s in (-52, 36):
    box((s - 2.5, -5, -H), (s + 2.5, 5, -3), dark, A)
# the far end: a collar with the mast, the bend to the front
ring(45, 49, 8.0, dark)
box((46, -6.5, -H), (57, 6.5, 6), grey, A, 1.2)
box((47.5, -5, 5.5), (55.5, 5, 7.6), rust, A, 0.6)
ball((51, 0, 9.8), 3.3, grey, A)
lathe([(0, 0), (0, 0.42), (12.5, 0.28), (12.5, 0)], black, A @ Matrix.Translation((51, 0, 12.4)) @ Matrix.Rotation(-math.pi / 2, 4, "Y"), seg=12)
n, rb, rp = 14, 6.0, 5.0
vs, fs = [], []
for i in range(n + 1):  # a quarter of a torus
    a = math.pi / 2 * i / n
    cx, cy, dz = 55.5 + rb * math.sin(a), -rb + rb * math.cos(a), -3.5 * i / n
    for j in range(32):
        b = 2 * math.pi * j / 32
        rr = rp * (1.13 if i % 5 in (1, 2) else 1.0)
        vs.append((cx + rr * math.cos(b) * math.sin(a), cy + rr * math.cos(b) * math.cos(a), dz + rr * math.sin(b)))
for i in range(n):
    for j in range(32):
        k = (j + 1) % 32
        fs.append((i * 32 + j, i * 32 + k, (i + 1) * 32 + k, (i + 1) * 32 + j))
finish(mesh("bend", vs, fs), red, A, smooth=35)
E1 = A @ Matrix.Translation((55.5 + rb, -rb, -3.5)) @ Matrix.Rotation(-math.pi / 2, 4, "Z")
for s0, s1, r, m in ((0, 1.5, 5.6, black), (1.5, 4, 5.2, rust), (4, 5.2, 5.7, red), (5.2, 8, 4.9, grey), (8, 10.5, 3.8, white)):
    lathe([(s0, 0), (s0, r - .4), (s0 + .4, r), (s1 - .4, r), (s1, r - .4), (s1, 0)], m, E1)
box((57, -12, -H), (66, -6, -6), rust, A, 0.8)
# the near end: a block with a roof plate, two arms and the end cylinder
C = -70.0
box((C - 8, -8, -H), (C + 8, 8, 4.2), dark, A, 1)
box((C - 9.5, -9.5, 4.2), (C + 9.5, 9.5, 6.0), rust, A, 0.5)
box((C - 6, -6, 6.0), (C + 6, 6, 6.9), rust, A, 0.4)
for x in (-7.6, 7.6):
    for y in (-7.6, 7.6):
        lathe([(0, 0), (0, 0.8), (0.7, 0.8), (0.7, 0)], grey, A @ Matrix.Translation((C + x, y, 6)) @ Matrix.Rotation(-math.pi / 2, 4, "Y"), seg=12)
lathe([(0, 0), (0, 0.75), (15.5, 0.6), (15.5, 0)], black, A @ Matrix.Translation((C + 6.8, 5.2, 6)) @ Matrix.Rotation(-math.pi / 2, 4, "Y"), seg=12)
for turn in (-1, 1):  # the arms: a neck, and a clamp of three jaws round a pale core
    D = A @ Matrix.Translation((C, 0, -3.5)) @ Matrix.Rotation(turn * math.pi / 2, 4, "Z")
    lathe([(7, 0), (7, 5.4), (11, 5.4), (11, 0)], black, D)
    lathe([(10, 0), (10, 4.6), (16.5, 4.0), (17.5, 3.0), (17.5, 0)], white, D)
    for a in (0, 120, 240):
        J = D @ Matrix.Rotation(math.radians(a), 4, "X")
        box((9, -3.4, 4.2), (15.5, 3.4, 7.2), rust, J, 0.7)
        box((15.2, -2.6, 3.6), (19, 2.6, 6.6), grey, J, 0.7)
        box((11.2, -3.6, 6.8), (12.8, 3.6, 7.6), red, J, 0.3)
for s0, s1, r, m in ((-81, -78, 7.4, dark), (-82.8, -81, 7.8, red), (-84.6, -82.8, 7.3, white), (-86.6, -84.6, 7.7, red), (-88.4, -86.6, 7.2, black), (-90.4, -88.4, 6.4, rust), (-91.2, -90.4, 5.2, grey)):
    ring(s0, s1, r, m)
light(power=4.3, sky=0.32)
# the ground cuts everything off
for ob in list(bpy.data.objects):
    if ob.type == "MESH":
        zs = [(ob.matrix_world @ Vector(c)).z for c in ob.bound_box]
        if min(zs) < -0.01:
            m = ob.modifiers.new("cut", "BOOLEAN")
            if "cutter" not in bpy.data.objects:
                cut = box((-300, -300, -200), (300, 300, 0), black, Matrix(), 0)
                cut.name, cut.hide_render = "cutter", True
            m.object, m.operation = bpy.data.objects["cutter"], "DIFFERENCE"
view(127, 81, 69, 40.7, H, scale, samples, os.path.abspath(out))
