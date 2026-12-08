# usage: ptr32conv.py [--dry] FILE... - step 3c (docs/STEP3C_64BIT.md): rewrites the
# pointer-typed accesses I(T *, off), P(T *, p, off), G(T *, addr), R(T *, off) and
# H(T *, off) (and the engine files' S, F, C, HS(T *, p, off): to SP) to the 4-byte
# accessors of src/common/ptr32.h: IP/PP/GP for reads, IP_SET/PP_SET/GP_SET for writes
# (=, +=, -=, ++, --), IPA/PPA (and _SET) for an element of an array of pointers
# (I(T **, off)[i]). Inner calls first. Left alone and reported: an address taken
# (&I(T *, off)), and a T ** access not indexed. Pointer typedefs (HWND, function pointer
# types, ...) are found in the sources.
import re
import sys

dry = '--dry' in sys.argv
files = [f for f in sys.argv[1:] if f != '--dry']

# typedefs that are pointers: "typedef ... *Name;" and "typedef ... (*Name)(...)"
PTR_TYPEDEFS = {'HWND', 'HANDLE', 'HMODULE', 'HINSTANCE', 'HPSTR', 'LPVOID', 'FARPROC', 'HDC', 'HBITMAP',
                'HPALETTE', 'HFONT', 'HMENU', 'HICON', 'HCURSOR', 'HGDIOBJ', 'HBRUSH', 'HMMIO', 'LPSTR', 'LPCSTR'}
TD = re.compile(r'typedef\s+[^;{}]*?(?:\(\s*(?:__\w+\s+)?\*\s*(\w+)\s*\)\s*\(|\*\s*(\w+)\s*;)')
import glob
SIMPLE = re.compile(r'typedef\s+(?:const\s+)?(\w+)\s+([^;(){}]+);')  # typedef BASE A, *B;
simple = []
for f in glob.glob('src/**/*.[ch]', recursive=True):
    text = open(f, errors='replace').read()
    for m in TD.finditer(text):
        PTR_TYPEDEFS.add(m.group(1) or m.group(2))
    simple += SIMPLE.findall(text)
grown = True
while grown:  # chains: typedef HANDLE HLOCAL, HGLOBAL;
    grown = False
    for base, names in simple:
        for n in names.split(','):
            name = n.replace('*', ' ').split()[-1] if n.strip() else ''
            if name and ('*' in n or base in PTR_TYPEDEFS) and name not in PTR_TYPEDEFS:
                PTR_TYPEDEFS.add(name)
                grown = True


def depth(t):
    """pointer depth of a type text: trailing *, plus 1 for a pointer typedef"""
    t = re.sub(r'\bconst\b', ' ', t).strip()
    n = t.count('*')
    base = t.replace('*', ' ').split()
    if n == 0 and base and base[-1] in PTR_TYPEDEFS:
        return 1
    if '(' in t:  # a function pointer type written out
        return 1
    return n


def args_end(s, i):
    """s[i] is '(' : index of the matching ')', and the top-level comma positions"""
    d, commas, j = 0, [], i
    while j < len(s):
        c = s[j]
        if c in '([{':
            d += 1
        elif c in ')]}':
            d -= 1
            if d == 0:
                return j, commas
        elif c == ',' and d == 1:
            commas.append(j)
        elif c in '"\'':
            q = c
            j += 1
            while s[j] != q:
                j += 2 if s[j] == '\\' else 1
        j += 1
    raise ValueError('unbalanced')


CALL = re.compile(r'(?<![\w.>])(HS|[IPGRHSFC])\(')
report = []


def convert(s, fname):
    out, i = [], 0
    while True:
        m = CALL.search(s, i)
        if not m:
            out.append(s[i:])
            return ''.join(out)
        kind, start, op = m.group(1), m.start(), m.end() - 1
        end, commas = args_end(s, op)
        parts = []
        prev = op
        for c in commas + [end]:
            parts.append(s[prev + 1:c])
            prev = c
        want = {'I': 2, 'P': 3, 'G': 2, 'R': 2, 'H': 2, 'S': 3, 'F': 3, 'C': 3, 'HS': 3}[kind]
        if len(parts) != want or depth(parts[0]) == 0 or re.match(r'\s*#\s*define\s+(HS|[IPGRHSFC])\(', s[s.rfind('\n', 0, start) + 1:start + 2]):
            out.append(s[i:op + 1])
            i = op + 1
            continue
        typ = parts[0].strip()
        rest = [convert(p, fname) for p in parts[1:]]
        line = s.count('\n', 0, start) + 1
        before = s[:start].rstrip()
        nxt = s[end + 1:].lstrip(' \t')[:1]
        if before.endswith('&') and not before.endswith('&&') and not (nxt == '[' and depth(typ) == 1):
            # (&I(T *, off)[i] is the address of an element: the field is only read)
            report.append(f'{fname}:{line}: address taken: {s[start:end + 1]}')
            out.append(s[i:start] + f'{kind}(' + parts[0] + ',' + ','.join(rest) + ')')
            i = end + 1
            continue
        if before.endswith('++') or before.endswith('--'):
            report.append(f'{fname}:{line}: prefix ++/--: {s[start:end + 1]}')
            out.append(s[i:start] + f'{kind}(' + parts[0] + ',' + ','.join(rest) + ')')
            i = end + 1
            continue
        args = ', '.join(r.strip() for r in rest)
        j = end + 1
        while j < len(s) and s[j] in ' \t':
            j += 1
        idx = None
        if depth(typ) >= 2 and j < len(s) and s[j] == '[':
            dd, k = 0, j
            while True:
                if s[k] == '[':
                    dd += 1
                elif s[k] == ']':
                    dd -= 1
                    if dd == 0:
                        break
                k += 1
            idx = convert(s[j + 1:k], fname).strip()
            elem = re.sub(r'\*\s*$', '', typ).strip()
            after = k + 1
            j = after
            while j < len(s) and s[j] in ' \t':
                j += 1
        elif depth(typ) >= 2:
            report.append(f'{fname}:{line}: T ** not indexed: {s[start:end + 1]}')
        A = {'I': 'IP', 'P': 'PP', 'G': 'GP', 'R': 'RP', 'H': 'HP', 'S': 'SP', 'F': 'SP', 'C': 'SP', 'HS': 'SP'}[kind] + ('A' if idx is not None else '')
        tgt_args = args + (f', {idx}' if idx is not None else '')
        rtype = elem if idx is not None else typ
        if idx is None and depth(typ) >= 2:
            out.append(s[i:start] + f'{kind}(' + parts[0] + ',' + ','.join(rest) + ')')
            i = end + 1
            continue
        # what follows: a write? (not after a unary *: then the field is only read, and the
        # write goes through the pointer)
        tail = s[j:j + 3]
        mw = None if before.endswith('*') else re.match(r'(\+\+|--|[+\-]=|=(?!=))', tail)
        if mw:
            opx = mw.group(1)
            # the right side: up to the end of the expression statement (; or , or ) at depth 0)
            k, dd = j + len(opx), 0
            if opx in ('++', '--'):
                val = f'{A}({rtype}, {tgt_args}) {opx[0]} 1'
                out.append(s[i:start] + f'{A}_SET({rtype}, {tgt_args}, {val})')
                i = j + 2
                continue
            while k < len(s):
                c = s[k]
                if c in '([{':
                    dd += 1
                elif c in ')]}':
                    if dd == 0:
                        break
                    dd -= 1
                elif c in ';,' and dd == 0:
                    break
                elif c == '?' and dd == 0:
                    pass
                k += 1
            rhs = convert(s[j + len(opx):k], fname).strip()
            if opx == '=':
                val = rhs
            else:
                val = f'{A}({rtype}, {tgt_args}) {opx[0]} ({rhs})'
            out.append(s[i:start] + f'{A}_SET({rtype}, {tgt_args}, {val})')
            i = k
            continue
        out.append(s[i:start] + f'{A}({rtype}, {tgt_args})')
        i = after if idx is not None else end + 1


changed = 0
for f in files:
    src = open(f).read()
    new = convert(src, f)
    if new != src:
        changed += 1
        if not dry:
            open(f, 'w').write(new)
print(f'{changed} files changed', file=sys.stderr)
print('\n'.join(report))
