# usage: ptr32cast.py FILE... - step 3c, after ptr32conv.py: the raw reads of a 4-byte
# pointer, *(T **)E and ((T **)E)[N], become PTR32_AT(T *, E, N) (src/common/ptr32.h), and
# a write through one (= v) PTR32_AT_SET. Reported and left alone: other (T **) casts,
# such as a declaration T **x = (T **)E, which need a look by hand.
import re
import sys

CAST = re.compile(r'\(\s*((?:const\s+)?[A-Za-z_][A-Za-z0-9_]*\s*\*)\s*(?:const\s*)?\*\s*\)')  # (T **) and (T *const *)


def balanced(s, i, open_c, close_c):
    d = 0
    for j in range(i, len(s)):
        if s[j] == open_c:
            d += 1
        elif s[j] == close_c:
            d -= 1
            if d == 0:
                return j
    raise ValueError


def operand(s, i):
    """the cast's operand starting at i: a primary expression with its postfix parts"""
    while s[i] in ' \t':
        i += 1
    j = i
    if s[j] == '(':
        j = balanced(s, j, '(', ')') + 1
    else:
        m = re.match(r'[A-Za-z_][A-Za-z0-9_]*', s[j:])
        if not m:
            return None
        j += m.end()
    while True:
        if s[j:j + 1] == '(':
            j = balanced(s, j, '(', ')') + 1
        elif s[j:j + 1] == '[':
            j = balanced(s, j, '[', ']') + 1
        elif s[j:j + 2] == '->' or s[j:j + 1] == '.':
            m = re.match(r'(->|\.)\s*[A-Za-z_][A-Za-z0-9_]*', s[j:])
            j += m.end()
        else:
            return i, j


def rhs_end(s, k):
    d = 0
    while k < len(s):
        c = s[k]
        if c in '([{':
            d += 1
        elif c in ')]}':
            if d == 0:
                return k
            d -= 1
        elif c in ';,' and d == 0:
            return k
        k += 1
    return k


report = []
for f in sys.argv[1:]:
    s = open(f).read()
    out, i = [], 0
    while True:
        m = CAST.search(s, i)
        if not m:
            out.append(s[i:])
            break
        typ = re.sub(r'\s+', ' ', m.group(1)).replace(' *', ' *')
        start, after = m.start(), m.end()
        line = s.count('\n', 0, start) + 1
        op = operand(s, after)
        pre = s[:start].rstrip()
        form = None
        if op and pre.endswith('*') and not re.search(r'[\w)\]]\s*\*$', pre):
            # *(T **)E
            form, base, idx, a, b = 'deref', s[op[0]:op[1]], '0', len(pre) - 1, op[1]
        elif op and pre.endswith('(') and s[op[1]:op[1] + 1] == ')' and s[op[1] + 1:op[1] + 2] == '[':
            # ((T **)E)[N]
            k = balanced(s, op[1] + 1, '[', ']')
            form, base, idx, a, b = 'index', s[op[0]:op[1]], s[op[1] + 2:k], len(pre) - 1, k + 1
        if not form:
            report.append(f'{f}:{line}: {s[start:after + 40].splitlines()[0]}')
            out.append(s[i:after])
            i = after
            continue
        j = b
        while j < len(s) and s[j] in ' \t':
            j += 1
        if re.match(r'=(?!=)', s[j:j + 2]):
            k = rhs_end(s, j + 1)
            out.append(s[i:a] + f'PTR32_AT_SET({typ}, {base}, {idx.strip()}, {s[j + 1:k].strip()})')
            i = k
        else:
            out.append(s[i:a] + f'PTR32_AT({typ}, {base}, {idx.strip()})')
            i = b
    new = ''.join(out)
    if new != s:
        open(f, 'w').write(new)
print('\n'.join(report))
