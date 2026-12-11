#!/usr/bin/env bash
# usage: solo_skirmish.sh OUTDIR [SECONDS] - single-player skirmish: one native game (build-linux)
# hosts a TCP/IP session alone on the default map (2_2Prong, split by water), adds a computer
# player in row 2 of the lobby's player list and starts. The host stays idle; the computer
# should bridge the water, march over and destroy its units, and the statistics screen
# follow. The game clock runs fast (DOMINION_ISO_STATELOG_CLOCK=15: nobody to keep pace with),
# the unit state goes to OUTDIR/solo.log, screenshots to OUTDIR (lobby, end). Needs
# `tools/mp_test.sh setup` (the install in work/dh2) and an otherwise idle machine.
cd "$(dirname "$(readlink -f "$0")")/../.."
[ -n "$1" ] || { echo "usage: $0 OUTDIR [SECONDS]"; exit 1; }
O=$(realpath -m "$1"); T=${2:-360}; mkdir -p "$O"
X=tools/xvfb_session.sh
L="Z:${O//\//\\}\\solo.log"
host() { env DOMINION_NATIVE=$PWD/build-linux/src/launcher/dominion DOMINION_ISO_STATELOG="$L" DOMINION_ISO_STATELOG_UNITS=1 \
    DOMINION_ISO_STATELOG_CLOCK=15 DOMINION_HOME=$PWD/work/dh2 XVFB_DISPLAY=:99 "$X" "$@"; }
type_on() { DISPLAY=:99 xdotool type --delay 100 "$1"; }
clear_field() { for _ in $(seq 20); do DISPLAY=:99 xdotool key BackSpace; done; }
rm -f "$O/solo.log"
host start; sleep 20
for _ in 1 2 3 4; do host key Escape; sleep 3; done; sleep 5
host click 320 136; sleep 4                                  # Multi Player
host click 260 171; sleep 3                                  # TCP/IP
host click 350 326; clear_field; type_on host; host key Return; sleep 6
host click 320 381; sleep 5                                  # Host
host click 400 195; clear_field; type_on solo; host key Return; sleep 8
host click 130 108; sleep 3                                  # a computer player in row 2
host shot "$O/solo_lobby.png"
host click 86 93; sleep 4                                    # Go
host click 330 381                                           # Start
sleep "$T"
host shot "$O/solo_end.png"
host stop >/dev/null 2>&1
python3 - "$O/solo.log" <<'P'
import sys, re, collections
ticks = {}
cur = None
for l in open(sys.argv[1], errors='replace'):
    if l[0].isdigit():
        cur = int(l.split()[0]); ticks[cur] = collections.Counter()
    elif cur is not None and (m := re.match(r'\s+\d+ t\d+ p(\d)', l)):
        ticks[cur][int(m.group(1))] += 1
full = [t for t in sorted(ticks) if ticks[t]]
print(f'{len(ticks)} ticks; units at tick {full[-1]}: ' + ', '.join(f'p{p} {n}' for p, n in sorted(ticks[full[-1]].items())))
P
