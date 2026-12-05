#!/usr/bin/env bash
# usage: coverage_campaign.sh [OUTDIR] [SECONDS] - every campaign mission left running for
# SECONDS (default 180), played by the native coverage build (build-cov, see
# coverage_round.sh). Adds to the counts already there (run coverage_round.sh first for the
# whole picture). About 4.5 hours for all 48; a stopped run resumes where it was.
cd "$(dirname "$(readlink -f "$0")")/../.."
O=${1:-work/cmp/coverage_campaign}; T=${2:-180}; R=$PWD; mkdir -p "$O"
B=$R/build-cov/src/launcher/dominion
[ -x "$B" ] || { echo "build build-cov first"; exit 1; }
export DOMINION_NATIVE=$B SCENARIO_NOTRACE=1
for side in Human Darken Scorp Merc; do
    for n in 01 02 03 04 05 06 07 08 09 10 11 12; do
        [ -f "$O/$side$n/t$T.png" ] && continue # (played before: resumed)
        echo "$(date +%T) $side$n"
        tests/game/scenario.sh "$side$n" "$O/$side$n" "$T" >/dev/null 2>&1
    done
done
python3 tools/coverage_report.py build-cov > "$O/report.txt" 2>"$O/total.txt"
python3 tools/coverage_report.py build-cov --unreached > "$O/unreached.txt" 2>/dev/null
cat "$O/total.txt"
