#!/usr/bin/env bash
# usage: coverage_round.sh [OUTDIR] - which of our code the tests run: every scenario of the
# test round and of TESTING.md section 4, played by the native coverage build (build-cov:
# cmake -B build-cov -DCMAKE_TOOLCHAIN_FILE=cmake/linux32.cmake -DDOM_COVERAGE=ON), both
# players native in the matches. The counts start from zero; tools/coverage_report.py
# build-cov sums them up afterwards. About 2 hours.
cd "$(dirname "$(readlink -f "$0")")/../.."
O=${1:-work/cmp/coverage}; R=$PWD; mkdir -p "$O"
B=$R/build-cov/src/launcher/dominion
[ -x "$B" ] || { echo "build build-cov first"; exit 1; }
find build-cov -name '*.gcda' -delete
export DOMINION_NATIVE=$B DOMINION_NATIVE_BIN=$B
say() { echo "$(date +%T) $*"; }

say "single player: Human 1 with scripted orders"
DOMINION_ISO_STATELOG_ORDERS=1 DOMINION_ISO_STATELOG_CLOCK=15 tests/game/statelog.sh "$O/h1.log" 90 >/dev/null 2>&1
tools/xvfb_session.sh stop >/dev/null 2>&1
say "campaign missions, left running"
for s in Human07:60 Human12:240 Scorp12:240 Merc12:240 Darken12:240; do
    SCENARIO_NOTRACE=1 tests/game/scenario.sh "${s%:*}" "$O/scn_${s%:*}" "${s#*:}" >/dev/null 2>&1
done
say "Darken 12: the interface session, the base test, saving and loading"
SCENARIO_NOTRACE=1 SCENARIO_ACTIONS=$R/tests/game/actions/base.sh tests/game/scenario.sh Darken12 "$O/scn_base" 240 >/dev/null 2>&1
SCENARIO_NOTRACE=1 DOMINION_ISO_STATELOG_CLOCK=15 DOMINION_ISO_STATELOG_ORDERS=2 DOMINION_ISO_STATELOG_SAVE=fixed.WSP \
    DOMINION_ISO_STATELOG="Z:${R//\//\\}\\${O//\//\\}\\save.log" tests/game/scenario.sh Darken12 "$O/scn_save" 25 >/dev/null 2>&1
cp work/dhs/game/fixed.WSP "$O/cov.WSP" 2>/dev/null
SCENARIO_NOTRACE=1 SCENARIO_SAVE="$R/$O/cov.WSP" SCENARIO_ACTIONS=$R/tests/game/actions/load.sh \
    tests/game/scenario.sh Darken12 "$O/scn_load" 40 >/dev/null 2>&1
say "computer players: four missions with attack orders; the developer keys"
for m in Human04 Scorp07 Merc02 Darken12; do
    SCENARIO_NOTRACE=1 DOMINION_ISO_STATELOG_ORDERS=3 DOMINION_ISO_STATELOG="Z:${R//\//\\}\\${O//\//\\}\\ai_$m.log" \
        tests/game/scenario.sh $m "$O/ai_$m" 180 >/dev/null 2>&1
done
SCENARIO_NOTRACE=1 SCENARIO_ACTIONS=$R/tests/game/actions/devdisplays.sh tests/game/scenario.sh Darken12 "$O/scn_dev" 30 >/dev/null 2>&1
say "two players, native on both sides"
MP_ACTIONS=tests/game/actions/mp_chain.sh tests/game/mpstate.sh "$O/mp" nn 240 >/dev/null 2>&1
DOMINION_ISO_STATELOG_ORDERS=5 MP_ACTIONS=tests/game/actions/mp_structures.sh tests/game/mpstate.sh "$O/mp_structures" nn 120 >/dev/null 2>&1
for a in fight:330 recon:180 board:520 destroy:780 air:600 extras:900 leave:120; do
    MP_TASKSWITCH=1 MP_MAP_ROW=1 DOMINION_ISO_STATELOG_ORDERS=7 DOMINION_ISO_STATELOG_UNITS=1 MP_ACTIONS=tests/game/actions/mp_${a%:*}.sh \
        tests/game/mpstate.sh "$O/mp_${a%:*}" nn "${a#*:}" >/dev/null 2>&1
done
say "done"
python3 tools/coverage_report.py build-cov > "$O/report.txt" 2>"$O/total.txt"
python3 tools/coverage_report.py build-cov --unreached > "$O/unreached.txt" 2>/dev/null
cat "$O/total.txt"
