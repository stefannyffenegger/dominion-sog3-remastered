#!/usr/bin/env bash
# usage: ai_duel.sh OUTDIR [SECONDS] [CLICKS2] [CLICKS3] - two computer players against each other:
# one native game (build-linux) hosts a TCP/IP session alone, picks 3_Death Valley (three
# players) in the lobby's map list, adds computer players in rows 2 and 3 and starts. The host
# stays idle. CLICKS2 and CLICKS3 are the clicks on each computer's name, which set its level
# (0 Normal, 1 Hard, 2 Easy). Each computer's economy goes to OUTDIR/ai.log every 500 ticks
# (DOMINION_SKIRMISH_LOG: tick, player, materials, men, power use, army, structures), the
# summary to stdout, screenshots to OUTDIR (lobby, end). The game clock runs fast
# (DOMINION_ISO_STATELOG_CLOCK=15). Needs `tools/mp_test.sh setup` (the install in work/dh2) and
# an otherwise idle machine.
cd "$(dirname "$(readlink -f "$0")")/../.."
[ -n "$1" ] || { echo "usage: $0 OUTDIR [SECONDS] [CLICKS2] [CLICKS3]"; exit 1; }
O=$(realpath -m "$1"); T=${2:-900}; C2=${3:-0}; C3=${4:-0}; mkdir -p "$O"
X=tools/xvfb_session.sh
host() { env DOMINION_NATIVE=$PWD/build-linux/src/launcher/dominion DOMINION_SKIRMISH_LOG="Z:${O//\//\\}\\ai.log" \
    DOMINION_ISO_STATELOG_CLOCK=15 DOMINION_HOME=$PWD/work/dh2 XVFB_DISPLAY=:99 "$X" "$@"; }
type_on() { DISPLAY=:99 xdotool type --delay 100 "$1"; }
clear_field() { for _ in $(seq 20); do DISPLAY=:99 xdotool key BackSpace; done; }
rm -f "$O/ai.log"
host start; sleep 20
for _ in 1 2 3 4; do host key Escape; sleep 3; done; sleep 5
host click 320 136; sleep 4                                  # Multi Player
host click 260 171; sleep 3                                  # TCP/IP
host click 350 326; clear_field; type_on host; host key Return; sleep 6
host click 320 381; sleep 5                                  # Host
host click 400 195; clear_field; type_on duel; host key Return; sleep 8
for _ in $(seq 10); do host click 549 330; sleep 1; done    # the map list down 10 rows
host click 420 328; sleep 4                                  # 3_Death Valley (its 5th row)
host click 130 108; sleep 3                                  # computer players in rows 2, 3
host click 130 123; sleep 3
for _ in $(seq "$C2"); do host click 130 108; sleep 3; done # their levels
for _ in $(seq "$C3"); do host click 130 123; sleep 3; done
host shot "$O/duel_lobby.png"
host click 86 93; sleep 4                                    # Go
host click 330 381                                           # Start
sleep "$T"
host shot "$O/duel_end.png"
host stop >/dev/null 2>&1
python3 - "$O/ai.log" <<'P'
import sys
last = {}
for l in open(sys.argv[1], errors='replace'):
    f = l.split()
    if len(f) > 2 and f[1].startswith('p'):
        last[f[1]] = l.strip()
for p in sorted(last):
    print(last[p])
P
