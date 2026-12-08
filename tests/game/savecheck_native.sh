#!/usr/bin/env bash
# usage: savecheck_native.sh OUTDIR - savecheck.sh across platforms: the native build
# (build-linux) saves Darken mission 12 at tick 600 as savecheck.sh's runs do; the original
# under Wine loads that save, and the native build loads the original's save (OUTDIR's
# so1.WSP, from savecheck.sh, which must have run first). The state after each load is
# compared with the original loading its own save.
cd "$(dirname "$(readlink -f "$0")")/../.."
O=${1:-work/cmp/save}; R=$PWD; N=${DOMINION_NATIVE_BIN:-$R/build-linux/src/launcher/dominion} # (DOMINION_NATIVE_BIN: another build, e.g. build-linux64)
[ -f "$O/so1.WSP" ] || { echo "run tests/game/savecheck.sh $O first"; exit 1; }
export SCENARIO_NOTRACE=1 DOMINION_ISO_STATELOG_CLOCK=15
log() { echo "Z:${R//\//\\}\\${O//\//\\}\\$1.log"; }
DOMINION_NATIVE=$N DOMINION_ISO_STATELOG_ORDERS=2 DOMINION_ISO_STATELOG_SAVE=fixed.WSP \
    DOMINION_ISO_STATELOG="$(log sn)" tests/game/scenario.sh Darken12 "$O/sn" 25 >/dev/null 2>&1
cp work/dhs/game/fixed.WSP "$O/sn.WSP"
load() { # name, save file, native or not
    env ${3:+DOMINION_NATIVE=$N} $([ -n "$3" ] || echo DOMINION_ISO_ORIGINAL=all) SCENARIO_SAVE="$R/$2" \
        SCENARIO_ACTIONS=$R/tests/game/actions/load.sh DOMINION_ISO_STATELOG="$(log "$1")" \
        tests/game/scenario.sh Darken12 "$O/$1" 40 >/dev/null 2>&1
}
load on "$O/sn.WSP" ""      # the original loads the native save
load no "$O/so1.WSP" native # the native build loads the original's save
load oo "$O/so1.WSP" ""     # the original its own (the reference)
python3 - "$O" <<'P'
import sys
d=sys.argv[1]
def size_diff(a,b):
    x,y=open(f'{d}/{a}.WSP','rb').read(),open(f'{d}/{b}.WSP','rb').read()
    return len(x),len(y),sum(p!=q for p,q in zip(x,y))
print('save sizes and differing bytes: original/native',size_diff('so1','sn'),' original/original',size_diff('so1','so2'))
def after(n):
    rows=[l.split() for l in open(f'{d}/{n}.log',errors='replace') if l[0].isdigit()]
    s=0
    for i in range(1,len(rows)):
        if int(rows[i][0])<int(rows[i-1][0]): s=i
    return {int(r[0]):r[1:3] for r in rows[s:]}, s>0
L={n:after(n) for n in ('oo','on','no')}
print('load happened:',{n:L[n][1] for n in L})
def agree(a,b):
    x,y=L[a][0],L[b][0]; c=sorted(set(x)&set(y)); e=[t for t in c if x[t]!=y[t]]
    return (c[0],e[0] if e else f'none up to {c[-1]}') if c else None
print('the original loading the native save, against its own (from, first split)',agree('oo','on'))
print('the native build loading the original save, against the original',agree('oo','no'))
P
