# an air strike (MP_MAP_ROW=1, DOMINION_ISO_STATELOG_ORDERS=7 and _UNITS=1), on the joiner:
# Main Plant, Power Plant and Hover Pad, a Hover Bomber (unit class 0x30, logged as t48; slot
# 305 of the vehicle tab, the Hover APC is 353) and an Energy Beacon with its automatic repair
# off; then the bomber, boxed on its pad, is sent against the beacon with Ctrl+click (a forced
# attack on an own unit). It takes off, makes its runs, flies back and lands on its pad; the
# beacon (1,000 health) is gone in about 90 seconds. The bomber only flies against a unit: a
# plain move or a forced attack on bare ground leaves it on its pad.
. tests/game/actions/mp_lib.sh
sleep 45
ck :98 128 384; sleep 1; ck :98 590 422; sleep 25; ck :98 590 422; sleep 1; place :98 main
ck :98 128 384; sleep 1; ck :98 162 422; sleep 42; ck :98 162 422; sleep 1; place :98 power
ck :98 158 384; sleep 1; ck :98 542 422; sleep 75; ck :98 542 422; sleep 1; place :98 hoverpad
sleep 30; ck :98 214 384; sleep 1; clean :98 "$O/${C}_tab.png"; ck :98 305 422; sleep 1; park :98  # the bomber, built meanwhile
ck :98 158 384; sleep 1; ck :98 210 422; sleep 40; ck :98 210 422; sleep 1
read -r px py < <(spot :98 128)  # the beacon beside the Power Plant, as in mp_destroy.sh
s=1; [ "$px" -gt 320 ] && s=-1
for d in "100 10" "70 -70" "0 80" "150 60" "0 -90"; do
    set -- $d; set -- $(($1 * s)) $2; ck :98 $((px + $1)) $((py + $2)); sleep 2
    spot :98 64 >/dev/null 2>&1 && { echo "beacon placed at $((px + $1)),$((py + $2))"; break; }
done
sleep 30
# its automatic repair off through its right-click menu (flag bit 1 of +0x3e, checked in the log)
repair_on() { python3 -c 'import sys
cur, last = [], []
for l in open(sys.argv[1], errors="replace"):
    if l.startswith("  "): cur.append(l.split())
    elif l[0].isdigit(): last, cur = cur, []
print(*[int(u[7][1:9], 16) >> 1 & 1 for u in last if u[1] == "t64" and u[2] == "p1"])' "$O/${C}_j.log"; }
read -r x y < <(spot :98 64)
DISPLAY=:98 xdotool mousemove "$x" $((y - 15)) sleep 0.5 mousedown 3 sleep 0.15 mouseup 3; sleep 0.7; clean :98 "$O/${C}_menu.png"
read -r cx cy < <(checkbox "$O/${C}_menu.png"); ck :98 $((cx + 40)) "$cy"; sleep 2; park :98  # Auto Repair off
[ "$(repair_on)" = 0 ] && echo "beacon repair off" || echo "beacon repair still on"
spot :98 48 >/dev/null 2>&1 && echo "bomber built" || echo "no bomber"
read -r x y < <(spot :98 48)  # docked on its pad: a box picks it, a click would pick the pad
DISPLAY=:98 xdotool mousemove $((x - 45)) $((y - 45)) sleep 0.3 mousedown 1 sleep 0.3 mousemove $x $y sleep 0.2 mousemove $((x + 45)) $((y + 25)) sleep 0.4 mouseup 1
sleep 1; park :98; clean :98 "$O/${C}_sel.png"
read -r x y < <(spot :98 64); y=$((y - 20)); echo "beacon at $x,$y"
DISPLAY=:98 xdotool mousemove "$x" "$y" sleep 1 keydown ctrl sleep 0.5; clean :98 "$O/${C}_aim.png"
DISPLAY=:98 xdotool mousedown 1 sleep 0.1 mouseup 1 sleep 0.3 keyup ctrl; sleep 1; park :98
sleep 15; clean :98 "$O/${C}_attack.png"
if spot :98 64 >/dev/null 2>&1; then  # "beacon destroyed" only for a beacon that stood
    for _ in $(seq 30); do sleep 10; spot :98 64 >/dev/null 2>&1 || { echo "beacon destroyed"; break; }; done
else echo "no beacon"; fi
sleep 40; park :98; clean :98 "$O/${C}_landed.png"
