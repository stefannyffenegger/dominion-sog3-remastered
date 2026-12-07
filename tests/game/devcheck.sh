#!/usr/bin/env bash
# usage: devcheck.sh OUTDIR - the developer keys the shipped interface script still reaches
# (tests/game/actions/devdisplays.sh on Darken 12: O and P debug drawing, Print Screen,
# Shift+F follow), played by the original and by ours; the screenshots of each view are
# compared pixel by pixel. The units stand still at the start, so only animations (the
# plant's smoke, top right) may differ. About 4 minutes.
cd "$(dirname "$(readlink -f "$0")")/../.."
[ -n "$1" ] || { echo "usage: $0 OUTDIR"; exit 1; }
O=$1; R=$PWD
for r in o p; do
    rm -rf "$O/$r"; mkdir -p "$O/$r"
    orig=; [ $r = o ] && orig=all
    env ${orig:+DOMINION_ISO_ORIGINAL=$orig} SCENARIO_NOTRACE=1 SCENARIO_ACTIONS=$R/tests/game/actions/devdisplays.sh \
        tests/game/scenario.sh Darken12 "$O/$r" 30 2>&1 | grep faults | sed "s/^/$r: /"
done
for f in d_o d_p d_follow; do
    echo "$f: $(magick compare -metric AE "$O/o/$f.png" "$O/p/$f.png" null: 2>&1 | cut -d' ' -f1) pixels differ"
done
