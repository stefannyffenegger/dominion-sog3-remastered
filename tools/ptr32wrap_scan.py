# usage: ptr32wrap_scan.py [DIR...] - step 3c (docs/STEP3C_64BIT.md): lists the pointer
# additions of the 64-bit build whose offset is a 32-bit unsigned value that may stand for a
# negative one (from a subtraction, a negation or a signed value, through + and *). On 32-bit
# such an offset wraps around to the address meant; on 64-bit it is zero-extended and the
# result lands 4 GB too high. Reads build-linux64/compile_commands.json, compiles each
# file of the given source folders (default src/) to GCC's SSA dump, and prints
# FILE:LINE:COL for each such addition, once.
import json
import os
import re
import shlex
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
dirs = [os.path.join(ROOT, d) for d in (sys.argv[1:] or ['src'])]
cmds = json.load(open(os.path.join(ROOT, 'build-linux64/compile_commands.json')))

DECL = re.compile(r'^\s+(.+?)\s+([\w.]+);$')
LOC = r'\[([^\]]+?):(\d+):(\d+)(?: discrim \d+)?\]\s*'
ASSIGN = re.compile(r'^\s*(?:' + LOC + r')?([\w.]+) = (.*);$')
PHI = re.compile(r'^\s*#\s*([\w.]+) = PHI <(.*)>$')
U32 = {'unsigned int', 'uint32_t', 'DWORD', 'UINT', 'U', 'size_t32'}
S32 = {'int', 'int32_t', 'LONG', 'long int'}


def scan(ssa):
    found = set()
    for fn in re.split(r'\n(?=\S.*\(.*\)\n\{)', ssa):
        types, tainted, defs = {}, set(), {}
        lines = fn.split('\n')
        for l in lines:
            m = DECL.match(l)
            if m and '=' not in l:
                types[m.group(2)] = m.group(1).replace('const ', '')

        def ty(v):
            base = re.sub(r'_\d+(\(D\))?$', '', v) if not v.startswith('_') else v
            return types.get(v) or types.get(base) or ''
        changed = True
        while changed:
            changed = False
            for l in lines:
                m = PHI.match(l)
                if m:
                    tgt, args = m.group(1), m.group(2)
                    if tgt not in tainted and any(a.split('(')[0].strip() in tainted for a in args.split(',')):
                        tainted.add(tgt)
                        changed = True
                    continue
                m = ASSIGN.match(l)
                if not m:
                    continue
                tgt, rhs = m.group(4), m.group(5).replace('(D)', '')
                if tgt in tainted or ty(tgt) not in U32:
                    continue
                t = False
                c = re.match(r'^\((unsigned int|uint32_t)\) ([\w.()]+)$', rhs)
                if c:
                    src = c.group(2).replace('(D)', '')
                    t = ty(src) in S32 or ty(c.group(2)) in S32 or src in tainted
                elif re.match(r'^-\s*[\w.]+$', rhs):
                    t = True
                elif ' - ' in rhs and not re.search(r'\(|\[', rhs):
                    a, b = rhs.split(' - ', 1)
                    t = not re.fullmatch(r'\d+', b.strip()) or a.strip() in tainted
                elif re.match(r'^[\w.()]+ [+*] [\w.()]+$', rhs):
                    a, op, b = rhs.split(' ')
                    t = a.replace('(D)', '') in tainted or b.replace('(D)', '') in tainted
                if t:
                    tainted.add(tgt)
                    changed = True
        sizes = {}  # sizetype values holding a widened tainted offset: where it was widened
        changed = True
        while changed:
            changed = False
            for l in lines:
                m = ASSIGN.match(l)
                if not m or m.group(4) in sizes:
                    continue
                rhs = m.group(5)
                c = re.match(r'^\(sizetype\) ([\w.()]+)$', rhs)
                if c and m.group(1) and c.group(1).replace('(D)', '') in tainted:
                    sizes[m.group(4)] = f'{m.group(1)}:{m.group(2)}:{m.group(3)}'
                    changed = True
                    continue
                a = re.match(r'^([\w.]+) [-+*] ([\w.]+)$', rhs)
                if a and ty(m.group(4)) == 'sizetype':
                    for v in a.groups():
                        if v in sizes:
                            sizes[m.group(4)] = sizes[v]
                            changed = True
                            break
        for l in lines:
            m = ASSIGN.match(l)
            if m:
                p = re.match(r'^([\w.]+) \+ ([\w.]+)$', m.group(5))
                if p and p.group(2) in sizes and '*' in ty(p.group(1)):
                    found.add(sizes[p.group(2)])
    return found


out = set()
with tempfile.TemporaryDirectory() as tmp:
    for e in cmds:
        f = e['file']
        if not any(f.startswith(d + '/') or f == d for d in dirs):
            continue
        args = shlex.split(e['command'])
        if '-o' in args:
            i = args.index('-o')
            del args[i:i + 2]
        dump = os.path.join(tmp, 'x.ssa')
        args += ['-o', '/dev/null', f'-fdump-tree-ssa-lineno={dump}']
        r = subprocess.run(args, cwd=e['directory'], capture_output=True, text=True)
        if r.returncode or not os.path.exists(dump):
            print(f'(could not compile {f})', file=sys.stderr)
            continue
        out |= scan(open(dump).read())
        os.remove(dump)
for loc in sorted(out, key=lambda s: (s.rsplit(':', 2)[0], int(s.rsplit(':', 2)[1]))):
    print(os.path.relpath(loc, ROOT))
