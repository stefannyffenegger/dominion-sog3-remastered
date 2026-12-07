#!/usr/bin/env bash
# usage: coverage_ai.sh [OUTDIR] [SECONDS] - which campaign missions run the computer players'
# code: every mission played for SECONDS (default 300) by the native coverage build (see
# coverage_round.sh) with the local player's units attacking the nearest enemy structure
# every 400 ticks (DOMINION_ISO_STATELOG_ORDERS=3). The counts start from zero for each
# mission; OUTDIR/MISSION/ai.txt has its counts for the AI's files and ai_unreached.txt the
# AI functions it did not run. A stopped run resumes where it was. About 4.5 hours.
cd "$(dirname "$(readlink -f "$0")")/../.."
O=${1:-work/cmp/coverage_ai}; T=${2:-300}; R=$PWD; mkdir -p "$O"
B=$R/build-cov/src/launcher/dominion
[ -x "$B" ] || { echo "build build-cov first"; exit 1; }
export DOMINION_NATIVE=$B SCENARIO_NOTRACE=1 DOMINION_ISO_STATELOG_ORDERS=3
ai() { grep -E 'src/iso/(ai[a-z0-9]*|squad[a-z]*|terrain)\.c' | grep -vE 'src/iso/(aim|aircraft)\.c'; } # the AI's files
for side in Human Darken Scorp Merc; do
    for n in 01 02 03 04 05 06 07 08 09 10 11 12; do
        m=$side$n; [ -f "$O/$m/ai.txt" ] && continue # (played before: resumed)
        echo "$(date +%T) $m"
        find build-cov -name '*.gcda' -delete
        mkdir -p "$O/$m"
        DOMINION_ISO_STATELOG="Z:${R//\//\\}\\${O//\//\\}\\$m\\state.log" tests/game/scenario.sh "$m" "$O/$m" "$T" >/dev/null 2>&1
        python3 tools/coverage_report.py build-cov 2>/dev/null | ai > "$O/$m/ai.txt"
        python3 tools/coverage_report.py build-cov --unreached 2>/dev/null | ai > "$O/$m/ai_unreached.txt"
    done
done
python3 - "$O" <<'P'
import sys, os, re
o = sys.argv[1]; ms = sorted(d for d in os.listdir(o) if os.path.isfile(f'{o}/{d}/ai_unreached.txt'))
un = {m: set(open(f'{o}/{m}/ai_unreached.txt').read().split('\n')) - {''} for m in ms}
alln = set.intersection(*un.values()) if un else set()
for m in ms:
    print(m, 'handlers', ' '.join(re.sub(r'\s+', ' ', l.split('functions')[1]).split()[0] for l in open(f'{o}/{m}/ai.txt') if 'aihandlers' in l))
print('AI functions no mission ran:', len(alln))
open(f'{o}/unreached_all.txt', 'w').write('\n'.join(sorted(alln)) + '\n')
P
