# usage: ptr32wrap.py LINES - step 3c, after tools/ptr32conv.py: writes through wrapper
# macros (#define AI GP(uint8_t *, 0x1018b604), #define FIRST(l) PP(uint8_t *, l, 4)) don't
# compile on a 64-bit build, where the accessor is not an lvalue. For every wrapper written
# through, this adds a companion setter after its definition (#define AI_SET(v) GP_SET(...),
# #define FIRST_SET(l, v) PP_SET(...)) and rewrites the writes at the FILE:LINE places
# listed in LINES (the compiler's "lvalue required" errors): NAME(args) = v,
# NAME(args) += v, NAME(args)++ and so on.
import re
import sys
sys.path.insert(0, 'tools')

DEF = re.compile(r'^([ \t]*#[ \t]*define[ \t]+)(\w+)(\(([^)]*)\))?[ \t]+\(?((IP|PP|GP|RP|HP|IPA|PPA|RPA|HPA)\((.*)\))\)?[ \t]*(/\*.*\*/)?[ \t]*$', re.M)


def split_args(s):
    out, d, cur = [], 0, ''
    for c in s:
        if c in '([{':
            d += 1
        elif c in ')]}':
            d -= 1
        if c == ',' and d == 0:
            out.append(cur.strip())
            cur = ''
        else:
            cur += c
    out.append(cur.strip())
    return out


def balanced_ok(s):
    d = 0
    for c in s:
        d += c in '([{'
        d -= c in ')]}'
        if d < 0:
            return False
    return d == 0


# all wrappers, by name: (file, params or None, accessor, accessor args)
wrappers = {}
import glob
for f in glob.glob('src/iso/*.[ch]') + glob.glob('src/rtlib/*.[ch]'):
    for m in DEF.finditer(open(f).read()):
        inner = m.group(7)
        if not balanced_ok(inner):
            continue
        params = [p.strip() for p in m.group(4).split(',')] if m.group(3) else None
        wrappers.setdefault(m.group(2), []).append((f, params, m.group(6), split_args(inner)))

sites = {}
for l in open(sys.argv[1]):
    f, n = l.strip().rsplit(':', 1)
    sites.setdefault(f, set()).add(int(n))

ASSIGN = re.compile(r'\s*(\+\+|--|[+\-|&]=|=(?!=))')
needed = set()
for f, lines in sites.items():
    s = open(f).read()
    starts = [0] + [i + 1 for i, c in enumerate(s) if c == '\n']
    edits = []
    for n in sorted(lines):
        a, b = starts[n - 1], starts[n] if n < len(starts) else len(s)
        for m in re.finditer(r'(?<![\w.>])(\w+)', s[a:b]):
            name = m.group(1)
            if name not in wrappers:
                continue
            p = a + m.end()
            params = wrappers[name][0][1]
            args = None
            if params is not None:
                if s[p:p + 1] != '(':
                    continue
                d, q = 0, p
                while True:
                    d += s[q] in '([{'
                    d -= s[q] in ')]}'
                    if d == 0:
                        break
                    q += 1
                args = s[p + 1:q]
                p = q + 1
            mw = ASSIGN.match(s, p)
            if not mw:
                continue
            op = mw.group(1)
            e = mw.end()
            if op in ('++', '--'):
                rhs_end, val = e, None
            else:
                d, k = 0, e
                while k < len(s):
                    c = s[k]
                    if c in '([{':
                        d += 1
                    elif c in ')]}':
                        if d == 0:
                            break
                        d -= 1
                    elif c in ';,' and d == 0:
                        break
                    k += 1
                rhs_end, val = k, s[e:k].strip()
            call = name + (f'({args})' if args is not None else '')
            if op == '=':
                new_val = val
            elif op in ('++', '--'):
                new_val = f'{call} {op[0]} 1'
            else:
                new_val = f'{call} {op[0]} ({val})'
            set_args = (args + ', ' if args else '') + new_val
            edits.append((a + m.start(), rhs_end, f'{name}_SET({set_args})'))
            needed.add(name)
    for x, y, t in sorted(edits, reverse=True):
        s = s[:x] + t + s[y:]
    open(f, 'w').write(s)

# the companion setters, after each definition of a wrapper written through
for name in sorted(needed):
    for f, params, acc, accargs in wrappers[name]:
        s = open(f).read()
        if re.search(rf'#\s*define\s+{name}_SET\b', s):
            continue
        m = next(m for m in DEF.finditer(s) if m.group(2) == name)
        typ, rest = accargs[0], accargs[1:]
        p = ', '.join((params or []) + ['v_'])
        line = f'{m.group(1)}{name}_SET({p}) {acc}_SET({typ}, {", ".join(rest)}, v_)'
        s = s[:m.end()] + '\n' + line + s[m.end():]
        open(f, 'w').write(s)
print(f'{len(needed)} wrappers given setters: ' + ' '.join(sorted(needed)))
