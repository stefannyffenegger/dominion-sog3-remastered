#!/usr/bin/env bash
# usage: aicheck.sh OUTDIR [SECONDS] - the computer players: four campaign missions (Human04,
# Scorp07, Merc02, Darken12; together they run 118 of the 128 AI functions any mission runs,
# see coverage_ai.sh) played with the local player's units sent against the nearest enemy
# structure every 400 ticks (DOMINION_ISO_STATELOG_ORDERS=3, from tick 100), and the unit
# state compared tick by tick with the original's runs of the same missions
# (work/cmp/ai_o/MISSION_N.log). As in statecheck.sh, the engine's timers run on real time,
# so two original runs agree only up to about tick 900; ours must agree with them about as
# far. Past that the game must keep running without faults.
# AICHECK_ORIGINAL=N records N original runs per mission instead (DOMINION_ISO_ORIGINAL=all).
# About 4 minutes a mission; needs an otherwise idle machine.
cd "$(dirname "$(readlink -f "$0")")/../.."
[ -n "$1" ] || { echo "usage: $0 OUTDIR [SECONDS]"; exit 1; }
O=$1; T=${2:-180}; R=$PWD; A=work/cmp/ai_o; mkdir -p "$O" "$A"
export SCENARIO_NOTRACE=1 DOMINION_ISO_STATELOG_ORDERS=3 DOMINION_ISO_STATELOG_CLOCK=15
win() { local p; p=$(realpath -m "$1"); echo "Z:${p//\//\\}"; }
for m in Human04 Scorp07 Merc02 Darken12; do
    if [ -n "$AICHECK_ORIGINAL" ]; then
        for ((n = 1; n <= AICHECK_ORIGINAL; n++)); do
            DOMINION_ISO_ORIGINAL=all DOMINION_ISO_STATELOG=$(win "$A/${m}_$n.log") \
                tests/game/scenario.sh "$m" "$O/${m}_o$n" "$T" 2>&1 | grep faults | sed "s/^/$m original $n: /"
        done
        continue
    fi
    f=$(DOMINION_ISO_STATELOG=$(win "$O/$m.log") tests/game/scenario.sh "$m" "$O/$m" "$T" 2>&1 | grep faults)
    python3 - "$m" "$f" "$O/$m.log" "$A/${m}"_*.log <<'P'
import sys, itertools; sys.path.insert(0, 'tools/iso'); from statecmp import rd, first_diff
def agree(a, b):
    c, d = first_diff(a, b); return d[0] if d else (max(c) + 1 if c else 0)
p = rd(sys.argv[3]); origs = [rd(f) for f in sys.argv[4:]]
o = min((agree(a, b) for a, b in itertools.combinations(origs, 2)), default='-')
print(f'{sys.argv[1]}: {len(p)} ticks, {sys.argv[2]}; ours equal to the original runs up to ticks',
      [agree(x, p) for x in origs], f'(they agree with each other up to tick {o})')
P
done
