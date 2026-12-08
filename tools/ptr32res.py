# usage: ptr32res.py FILE... - step 3c: a resource handle (RtGetResource) is an array of
# 4-byte pointers: RtGetResource(...)[N] and *RtGetResource(...) become
# PTR32_AT(void *, RtGetResource(...), N) (src/common/ptr32.h). Reported: a handle kept in
# a variable, whose uses need a look by hand.
import re
import sys


def close(s, i):
    d = 0
    for j in range(i, len(s)):
        if s[j] in '([':
            d += 1
        elif s[j] in ')]':
            d -= 1
            if d == 0:
                return j
    raise ValueError


report = []
for f in sys.argv[1:]:
    s = open(f).read()
    out, i = [], 0
    for m in re.finditer(r'(?<![\w.>])RtGetResource\(', s):
        if m.start() < i:
            continue
        e = close(s, m.end() - 1) + 1
        call = s[m.start():e]
        pre = s[i:m.start()]
        k = e
        while k < len(s) and s[k] in ' \t':
            k += 1
        line = s.count('\n', 0, m.start()) + 1
        if s[k:k + 1] == '[':
            j = close(s, k)
            out.append(pre + f'PTR32_AT(void *, {call}, {s[k + 1:j].strip()})')
            i = j + 1
        elif pre.rstrip().endswith('*') and not re.search(r'[\w)\]]\s*\*$', pre.rstrip()):
            star = len(pre.rstrip()) - 1
            out.append(pre[:star] + f'PTR32_AT(void *, {call}, 0)')
            i = e
        else:
            ctx = s[s.rfind('\n', 0, m.start()) + 1:s.find('\n', e)].strip()
            if not ctx.startswith('PTR32_AT') and 'PTR32_AT(' not in s[m.start() - 30:m.start()]:
                report.append(f'{f}:{line}: {ctx[:120]}')
            out.append(pre + call)
            i = e
    out.append(s[i:])
    new = ''.join(out)
    if new != s:
        open(f, 'w').write(new)
print('\n'.join(report))
