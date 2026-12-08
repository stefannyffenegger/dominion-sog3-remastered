#!/usr/bin/env bash
# usage: round.sh NAME - the full regression round (docs/TESTING.md section 1): installs the
# current build, then runs every whole-game check of ours against the original and prints one
# line per check. Output in work/cmp/round_NAME/. About 4.5 hours; needs an otherwise idle
# machine (the engine's timers run on real time).
#   single player: three state checks of ours and one all-original, against the four saved
#     original runs (work/cmp/state_o1-4.log);
#   two players, ours against the original both ways: the build chain, structures, a fight,
#     the Recon, destroying a structure, boarding, an air strike, the network extras (chat,
#     game speed, player window, focus, an alliance as best effort), a player leaving;
#   the base test (structures on Darken 12), saved games, the computer players and the
#   developer keys.
# ROUND_NATIVE=<a native build's program> (e.g. build-linux64/src/launcher/dominion): ours is that
#   build instead of the Windows build under Wine; the matches pair it ("n") with the original.
cd "$(dirname "$(readlink -f "$0")")/../.."
[ -n "$1" ] || { echo "usage: $0 NAME"; exit 1; }
O=work/cmp/round_$1
mkdir -p "$O"
P=p
if [ -n "${ROUND_NATIVE:-}" ]; then
    P=n; export DOMINION_NATIVE=$(realpath "$ROUND_NATIVE") DOMINION_NATIVE_BIN=$(realpath "$ROUND_NATIVE")
fi
tools/install_modules.sh work/dh/game >/dev/null 2>&1
for r in 1 2 3; do echo "single player: $(tests/game/statecheck.sh $O/state_$r.log 2>&1 | head -2 | tr "\n" " ")"; done
echo "single player all-original: $(DOMINION_ISO_ORIGINAL=all tests/game/statecheck.sh $O/state_orig.log 2>&1 | head -1)"
m() { echo "$1 $2: $(python3 tools/iso/mpcheck.py $O/$1/${2}_h.log $O/$1/${2}_j.log | head -1)"; }
# the ticks where host and joiner differ, in windows (a pass: the same windows as the original's, and the end agrees)
w() { python3 - $1_h.log $1_j.log <<'P'
import sys; sys.path.insert(0,'tools/iso'); from statecmp import rd, first_diff
a,b=rd(sys.argv[1]),rd(sys.argv[2]); c,d=first_diff(a,b); w=[]
for t in d:
    if w and t-w[-1][1]<=6: w[-1][1]=t; w[-1][2]+=1
    else: w.append([t,t,1])
print([f'{x}-{y}:{n}' for x,y,n in w], 'end agrees' if c and c[-1]==min(len(a),len(b))-1 else 'END DIFFERS')
P
}
for c in ${P}o o${P}; do
  MP_ACTIONS=tests/game/actions/mp_chain.sh tests/game/mpstate.sh $O/chain $c 240 2>&1 | grep faults; echo -n "chain $c: "; w $O/chain/$c
  DOMINION_ISO_STATELOG_ORDERS=5 DOMINION_ISO_STATELOG_UNITS=1 MP_ACTIONS=tests/game/actions/mp_structures.sh tests/game/mpstate.sh $O/structures $c 120 2>&1 | grep faults; m structures $c
  MP_MAP_ROW=1 DOMINION_ISO_STATELOG_ORDERS=6 DOMINION_ISO_STATELOG_UNITS=1 MP_ACTIONS=tests/game/actions/mp_fight.sh tests/game/mpstate.sh $O/fight $c 330 2>&1 | grep faults; m fight $c
done
MP_MAP_ROW=1 DOMINION_ISO_STATELOG_ORDERS=6 DOMINION_ISO_STATELOG_UNITS=1 MP_ACTIONS=tests/game/actions/mp_recon.sh tests/game/mpstate.sh $O/recon o$P 180 2>&1 | grep faults; m recon o$P
for c in ${P}o o${P} ${P}o; do MP_MAP_ROW=1 DOMINION_ISO_STATELOG_ORDERS=7 DOMINION_ISO_STATELOG_UNITS=1 MP_ACTIONS=tests/game/actions/mp_destroy.sh tests/game/mpstate.sh $O/destroy $c 780 2>&1 | grep -E "faults|beacon destroyed|beacon repair|no beacon|no free spot"; m destroy $c; done
for c in ${P}o o${P}; do MP_MAP_ROW=1 DOMINION_ISO_STATELOG_ORDERS=7 DOMINION_ISO_STATELOG_UNITS=1 MP_ACTIONS=tests/game/actions/mp_board.sh tests/game/mpstate.sh $O/board $c 520 2>&1 | grep -E "faults|no free spot"; m board $c; done
for c in ${P}o o${P}; do MP_MAP_ROW=1 DOMINION_ISO_STATELOG_ORDERS=7 DOMINION_ISO_STATELOG_UNITS=1 MP_ACTIONS=tests/game/actions/mp_air.sh tests/game/mpstate.sh $O/air $c 600 2>&1 | grep -E "faults|beacon destroyed|beacon repair|no beacon|no bomber|no free spot"; m air $c; done
for c in ${P}o o${P}; do MP_TASKSWITCH=1 MP_MAP_ROW=1 DOMINION_ISO_STATELOG_ORDERS=6 DOMINION_ISO_STATELOG_UNITS=1 MP_ACTIONS=tests/game/actions/mp_extras.sh tests/game/mpstate.sh $O/extras $c 900 2>&1 | grep -E "faults|alliance made|without an alliance|no host unit" | sed "/faults/!s/^/alliance (best effort, see docs\/MANUAL_TESTS.md): /"; m extras $c; done
for c in ${P}o o${P}; do MP_MAP_ROW=1 DOMINION_ISO_STATELOG_ORDERS=6 DOMINION_ISO_STATELOG_UNITS=1 MP_ACTIONS=tests/game/actions/mp_leave.sh tests/game/mpstate.sh $O/leave $c 120 2>&1 | grep -E "faults|left"; m leave $c; done
echo "base: $(tests/game/basecheck.sh $O/base 2>&1 | tr "\n" " ")"
echo "savecheck: $(tests/game/savecheck.sh $O/save 2>&1 | tail -9 | tr "\n" " ")"
tests/game/aicheck.sh $O/ai 2>&1
echo "devcheck: $(tests/game/devcheck.sh $O/dev 2>&1 | tr "\n" " ")"
