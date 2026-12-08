# the network extras (MP_MAP_ROW=1, DOMINION_ISO_STATELOG_ORDERS=6 and _UNITS=1; MP_TASKSWITCH=1
# for the focus wait), keys from tools/iso/keymap.py: the joiner sends a chat line (T, text,
# Return) and the host answers; the host changes the game speed up and down (Num+, Num-; the
# script lets only the host) and presses Pause twice (nothing happens: IsoPauseGame ignores a
# network game, and nothing sends the network pause request 0xc60); the joiner opens the
# network player window (F1); the joiner's window loses the focus and gets it back
# (IsoTaskSwitch: the host waits for it). Then the joiner's first soldier walks over to the
# host's units (several minutes), the joiner selects one of the host's units and offers an alliance
# (A), and the host accepts (Y). With two players that alliance ends the match: everyone left
# is allied, and the game shows "MISSION ACCOMPLISHED" (breaking an alliance needs a third
# player). A player leaving is mp_leave.sh.
. tests/game/actions/mp_lib.sh
press() { DISPLAY=$1 xdotool keydown "$2" sleep 0.15 keyup "$2"; sleep "${3:-1}"; }
chat() { press "$1" t 1; DISPLAY=$1 xdotool type --delay 120 "$2"; sleep 0.5; press "$1" Return 2; }
sleep 30
chat :98 "hello from the joiner"; clean :98 "$O/${C}_chat_j.png"; clean :99 "$O/${C}_chat_h.png"
chat :99 "hello back"
press :99 KP_Add 3; press :99 KP_Subtract 3
press :99 Pause 4; clean :98 "$O/${C}_pause_j.png"; clean :99 "$O/${C}_pause_h.png"; press :99 Pause 3
press :98 F1 2; clean :98 "$O/${C}_f1.png"; press :98 F1 2
# the joiner's window loses the focus and gets it back (IsoTaskSwitch): the others wait for it
w=$(DISPLAY=:98 xdotool search --onlyvisible --name . | head -1); echo "joiner window $w"
DISPLAY=:98 xdotool windowunmap "$w"; sleep 6; clean :99 "$O/${C}_away_h.png"
DISPLAY=:98 xdotool windowmap "$w" sleep 1 windowfocus "$w"; sleep 6; clean :99 "$O/${C}_back_h.png"
# enemy: the screen position of the host's unit nearest to the joiner's units (the log has
# every unit, seen or not: the nearest is the likeliest in sight; nearest to the joiner's
# lead, below), when it is in the view and within 260 of the lead (in sight).
# "enemy toward" gives, when it is outside the view, a click that walks toward it: a path
# over the walkable cells the log's "# row" lines give (the map is a staggered grid: cell
# col, row at x = col*64 + (row odd)*32 - 4096, y = row*16 - 1028), from the lead to that
# unit; the click is the path's farthest point still in the view, so the game's
# own path finding always gets ground it can reach.
enemy() { python3 - "$O/${C}_j.log" "$@" <<'Q'
import sys, math
from collections import deque
cur, last, view, rows = [], [], None, []
for l in open(sys.argv[1], errors='replace'):
    if l.startswith('# view'): view = list(map(int, l.split()[2:4]))
    elif l.startswith('# row '): rows.append(l[6:].rstrip('\r\n'))
    elif l.startswith('  '): cur.append(l.split())
    elif l[0].isdigit(): last, cur = cur, []
pos = lambda u: tuple(map(int, u[3].strip('()').split(',')))
scr = lambda x, y: (x - view[0] - 128, y - view[1] - 128)
inside = lambda sx, sy: 20 < sx < 620 and 20 < sy < 350  # the playfield, above the panel
# the joiner's lead: its first soldier, the one the view follows (statelog.c, mode 6); only
# it walks, so a fight can't defeat the joiner
lead = [pos(u) for u in last if u[2] == 'p1' and int(u[1][1:]) < 0x10][:1]
if len(sys.argv) > 2 and sys.argv[2] == 'lead':
    if lead: print(*scr(*lead[0]))
    sys.exit()
mine = lead
best = None
for u in last:
    if u[2] == 'p0' and int(u[1][1:]) < 0x40 and mine:
        x, y = pos(u); d = min(math.hypot(x - a, y - b) for a, b in mine)
        if best is None or d < best[0]: best = (d, x, y)
if not best: sys.exit()
sx, sy = scr(best[1], best[2])
if inside(sx, sy) and best[0] < 260:  # in sight of one of the joiner's units, not in the fog
    print(sx, sy - 10); sys.exit()
if len(sys.argv) < 3 or not rows: sys.exit()
def cell(x, y):  # tilepos.c cell_at
    a, b = x - 32 + 4096, y - 16 + 1028; d = a - 2 * b
    p = int((d - 32) / 64) if d < -32 else int((d + 32) / 64)
    q = -int((a + 2 * b + 32) / 64)
    return (p - q) // 2, -(q + p)
centre = lambda c, r: (c * 64 + (r & 1) * 32 - 4096, r * 16 - 1028)
ok = lambda c, r: 0 <= r < len(rows) and 0 <= c < len(rows[r]) and rows[r][c] == '.'
def near(c, r):
    o = 0 if r & 1 else -1  # diagonal neighbours: odd rows sit half a cell right
    return [(c - 1, r), (c + 1, r), (c, r - 2), (c, r + 2), (c + o, r - 1), (c + o + 1, r - 1), (c + o, r + 1), (c + o + 1, r + 1)]
cx = sum(a for a, b in mine) / len(mine); cy = sum(b for a, b in mine) / len(mine)
start, goal = cell(cx, cy), cell(best[1], best[2])
came, todo, end = {start: None}, deque([start]), start
gd = lambda c: math.hypot(*(a - b for a, b in zip(centre(*c), centre(*goal))))
while todo:
    c = todo.popleft()
    if gd(c) < gd(end): end = c
    if c == goal: break
    for n in near(*c):
        if n not in came and ok(*n):
            came[n] = c; todo.append(n)
path = []
while end: path.append(end); end = came[end]
path.reverse()
for c in reversed(path):
    sx, sy = scr(*centre(*c))
    if inside(sx, sy) and math.hypot(*(a - b for a, b in zip(centre(*c), (cx, cy)))) < 400:
        print(int(sx), int(sy)); break
Q
}
# the joiner's lead walks toward the nearest of the host's units, a click ahead of it at a
# time (the view follows it, not centred), looking for one in view after each
# mine: select the joiner's lead by clicking it (before every walking click: the selection
# gets lost on the way, and a failed alliance offer leaves a host unit selected)
mine() { local x y; read -r x y < <(enemy lead) && { press :98 9 0.3; ck :98 "$x" $((y - 8)); sleep 0.4; }; }
go() {
    for hop in $(seq 1 75); do
        read -r tx ty < <(enemy toward) || { sleep 8; continue; }
        mine; ck :98 "$tx" "$ty"; sleep 0.3; park :98
        look && return
    done
    echo "no host unit in the joiner's view"
}
# look: for 8 seconds, every second, the joiner looks for a host unit in its view and, once
# one is there, makes the alliance (true once it is made). Early, before the units fight.
look() {
    for _ in 1 2 3 4 5 6 7 8; do
        sleep 1
        read -r ex ey < <(enemy) || continue
        ally "$ex" "$ey" && return 0
    done
    return 1
}
# banner: the joiner's end-of-match banner: "won" (green MISSION ACCOMPLISHED), "lost" (red
# MISSION FAILED) or nothing
banner() {
    clean :98 "$O/${C}_end.png" || return
    local box=(-crop 380x40+130+220 +repage) g r
    g=$(magick "$O/${C}_end.png" "${box[@]}" -fx 'g>0.55&&r<0.4&&b<0.4' -format '%[fx:int(mean*w*h)]' info:)
    r=$(magick "$O/${C}_end.png" "${box[@]}" -fx 'r>0.6&&g<0.3&&b<0.3' -format '%[fx:int(mean*w*h)]' info:)
    if [ "$g" -gt 1000 ]; then echo won; elif [ "$r" -gt 1000 ]; then echo lost; fi
}
# aim X Y: the host's colour (red) near X,Y on the joiner's screen: the centre of the red
# pixels within 45 of it (the log's position can be a little off), or X,Y itself
aim() {
    clean :98 "$O/${C}_aim.png" || { echo "$1 $2"; return; }
    python3 - "$O/${C}_aim.png" "$1" "$2" <<'Q'
import sys
from PIL import Image
im = Image.open(sys.argv[1]).convert('RGB'); px = im.load(); x0, y0 = int(sys.argv[2]), int(sys.argv[3])
red = [(x, y) for x in range(max(x0 - 45, 0), min(x0 + 46, 640)) for y in range(max(y0 - 45, 0), min(y0 + 46, 360))
       if px[x, y][0] > 140 and px[x, y][1] < 60 and px[x, y][2] < 60]
if len(red) >= 6: print(sum(x for x, y in red) // len(red), sum(y for x, y in red) // len(red))
else: print(x0, y0)
Q
}
# ally X Y: the joiner selects the host's unit there (after selecting the empty group 9),
# offers an alliance, the host accepts. Made when the joiner's screen shows the green
# "MISSION ACCOMPLISHED" banner (red "MISSION FAILED": the fight ended the match first). Up
# to four tries, the unit found again each time.
ally() {
    local x=$1 y=$2 n
    for try in 1 2 3 4; do
        read -r x y < <(aim "$x" "$y"); echo "offer try $try at $x,$y"
        press :98 9 0.5; ck :98 "$x" "$y"; sleep 0.5; park :98; clean :98 "$O/${C}_enemy.png"
        press :98 a 2; clean :99 "$O/${C}_offer_h.png"; press :99 y 3; clean :98 "$O/${C}_allied_j.png"
        for _ in $(seq 8); do
            case "$(banner)" in
                won) echo "alliance made at $x,$y (try $try)"; sleep 5; clean :99 "$O/${C}_won_h.png"; return 0 ;;
                lost) echo "the match ended without an alliance: the joiner was defeated"; return 0 ;;
            esac
            sleep 1.5
        done
        read -r x y < <(enemy) || return 1
    done
    return 1
}
go
echo "extras done"
