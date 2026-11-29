#!/usr/bin/env python3
"""Which not-yet-rewritten ISO.R32 functions does the game still need?

  needed.py            summary, then one line per needed function (address size why)
  needed.py --dead     the unported functions nothing can reach any more

A function is needed when it is exported (src/iso/iso.def), named by our code (an address in
src/iso/ outside comments: ORIG(...) calls, tables of handlers), its address appears as a 32-bit value anywhere in the original file
(handler tables, pushed callbacks, `mov reg, imm32`), the C library's code calls it,
or an unported needed function calls or jumps to it. Rewritten functions don't count as callers: their original bodies never run.
Run from the repository root; it reads work/tmp/iso/by_addr.txt and work/tmp/iso/iso.asm.
"""
import bisect, glob, re, struct, sys

exec(open('tools/iso/fasm.py').read().split('def s(a)')[0])  # d (the file), off()
END = 0x100f46f4  # library stubs start here
ported = {int(m, 16) for m in re.findall(r'PORTED\(0x([0-9a-f]+)', open('src/iso/ported.h').read())}
rows = [l.split() for l in open('work/tmp/iso/by_addr.txt') if l.strip()]
addrs = [int(r[0], 16) for r in rows]
names = {int(r[0], 16): r[1] for r in rows}
size = {a: addrs[i + 1] - a for i, a in enumerate(addrs[:-1])}
funcs = set(a for a in addrs if a < END)
unported = funcs - ported

why = {}
exports = set(re.findall(r'^\s+(\w+)=ISO_orig\.', open('src/iso/iso.def').read(), re.M))
for a in unported:
    if names[a] in exports:
        why[a] = 'export'
def code_uses(text):
    """function addresses in our code with the comments taken out (ORIG(...) calls and
    tables of handler addresses alike; ORIG_PTR data addresses are not functions)"""
    text = re.sub(r'/\*.*?\*/', ' ', text, flags=re.S)
    text = re.sub(r'//[^\n]*', ' ', text)
    for a in re.findall(r'0x(100[0-9a-f]{5})\b', text):
        yield int(a, 16)

for f in glob.glob('src/iso/*.[ch]'):
    if f.endswith('ported.h'):
        continue
    for a in code_uses(open(f, errors='replace').read()):
        if a in unported and a not in why:
            why[a] = 'ours:' + f.split('/')[-1]
# absolute references anywhere in the file (data tables, immediates)
vals = set(unported)
for i in range(0, len(d) - 3):
    v = struct.unpack_from('<I', d, i)[0]
    if v in vals and v not in why:
        why[v] = 'pointer'

# calls and jumps inside unported functions
calls = {}
for l in open('work/tmp/iso/iso.asm'):
    m = re.match(r'([0-9a-f]{8}):\s+(?:call|j\w+)\s+0x([0-9a-f]{8})', l)
    if m:
        src, t = int(m.group(1), 16), int(m.group(2), 16)
        f = addrs[bisect.bisect_right(addrs, src) - 1]
        if t in unported and f != t:
            calls.setdefault(f, set()).add(t)
            if src >= END and t not in why:  # the C library's code (start-up, exit) calls it
                why[t] = 'library'
todo = list(why)
while todo:
    f = todo.pop()
    for t in calls.get(f, ()):
        if t not in why:
            why[t] = f'called by {f:08x}'
            todo.append(t)

need = sorted(why)
dead = sorted(unported - set(why))
print(f'unported {len(unported)} ({sum(size[a] for a in unported)} bytes): needed {len(need)} '
      f'({sum(size[a] for a in need)} bytes), dead {len(dead)} ({sum(size[a] for a in dead)} bytes)')
for a in (dead if '--dead' in sys.argv else need):
    print(f'{a:08x} {size[a]:6d} {names[a]:32} {why.get(a, "")}')
