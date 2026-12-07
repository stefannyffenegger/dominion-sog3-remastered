# usage: keymap.py [DOMINION.bin] (from the top folder) - the game's keys, read from the interface script: which
# key (with Shift, Ctrl or Alt) runs which script handler and which exported functions of
# the game that handler calls; then the handlers that call exported functions but that
# nothing in the script names (dead code: no key or button can reach them).
#
# The script file (rtlib's Res format, res.h): an index of 10-byte entries (type, file,
# offset, size), script handlers (type 0x13) in the script buffers, and the names of the
# extern functions (key table 11). An extern function i is called as function number
# 273 + i (the 272 built-ins come first). In a game, keys go to handler 55108
# (IsoKeyboardHook), which reads IsoGetKeyModifiers (1 Shift, 2 Ctrl, 4 Alt) and passes
# the key to 55109 (no modifier), 55110 (Shift), 55111 (Ctrl) or 55112 (Alt); each is a
# switch on the Windows virtual-key code.
import re
import struct
import sys

d = open(sys.argv[1] if len(sys.argv) > 1 else 'work/dh/game/DOMINION.bin', 'rb').read()
keys = [struct.unpack_from('<II', d, 0x164 + 8 * i) for i in range(15)]
o, s = keys[11]
EXT = [n.decode() for n in d[o:o + s].split(b'\0')]
BUILTINS = 272
o, s = keys[0]
H = {}
for i in range(s // 10):
    t, _, off, size = struct.unpack_from('<BBII', d, o + 10 * i)
    if t == 0x13:
        H[i] = (keys[5][0] + off, size)

src = open('src/rtlib/rt_interp.c').read()
body = re.sub(r'\s+', ' ', src[src.index('U __stdcall script_cmd_size'):src.index('U __stdcall handler_count')])
SIZE = {}
for m in re.finditer(r'((?:case (?:0x[0-9a-f]+|\d+): )+)return (0x[0-9a-f]+|\d+);', body):
    for c in re.findall(r'case (0x[0-9a-f]+|\d+):', m.group(1)):
        SIZE[int(c, 0)] = int(m.group(2), 0)
SIZE[0xdc] = 12  # a case of a switch: value, offset from the switch


def size(at):
    op = struct.unpack_from('<H', d, at)[0]
    if op == 1:
        return d[at + 9] * 4 + 10
    if op in (0xaf, 0xa1, 0xdb):
        return struct.unpack_from('<I', d, at + 2)[0]
    if op == 0x5b:
        return struct.unpack_from('<I', d, at + 6)[0]
    return SIZE.get(op, 0)


def commands(h):
    at, n = H[h]
    end = at + n
    while at < end:
        n = size(at)
        if not n:
            return
        yield at, n
        at += n


# expression opcodes (rt_script.c): how many values each takes off the stack
ex = open('src/rtlib/rt_script.c').read()
ex = ex[ex.index('int32_t __stdcall script_eval'):]
ex = ex[:ex.index('\n}\n')]
POPS = {}
SKIP = {0x26: 4, 0x27: 4}  # || and &&: a jump over the right side
for m in re.finditer(r'case (0x[0-9a-f]+|\d+):(.*?)(?=case (?:0x[0-9a-f]+|\d+):|\Z)', ex, re.S):
    POPS[int(m.group(1), 0)] = m.group(2).count('SP--') - m.group(2).count('SP++')
POPS[0x26] = POPS[0x27] = 0


def expr_calls(at, end):
    """the extern functions and handlers an expression calls: the function number is the
    value below the arguments"""
    out, stack, i = [], [], at
    while i < end and d[i]:
        op = d[i]
        if op in (1, 2, 4):
            stack.append(struct.unpack_from('<i', d, i + 1)[0] if op == 1 else None)
            i += 5
        elif op in (0xd, 0xe):
            argc = struct.unpack_from('<i', d, i + 5)[0]
            fn = stack[-argc - 1] if 0 <= argc < len(stack) else None
            del stack[len(stack) - argc:]
            if fn is not None and op == 0xd and 0 <= fn - BUILTINS - 1 < len(EXT):
                out.append(EXT[fn - BUILTINS - 1])
            elif fn is not None and op == 0xe and fn in H:
                out.append(f'handler {fn}')
            if stack:
                stack[-1] = None
            i += 9
        else:
            k = POPS.get(op, 0)
            if k > 0:
                del stack[len(stack) - k:]
            if stack:
                stack[-1] = None
            i += 1 + SKIP.get(op, 0)
    return out


def calls(at, n):
    """the extern functions and handlers a command calls"""
    op = struct.unpack_from('<H', d, at)[0]
    if op == 0xaf:
        return expr_calls(at + 6, at + n)
    if op in (0xa1, 0xdb):
        return expr_calls(at + 14, at + n)
    if op == 1:
        return [f'handler {struct.unpack_from("<I", d, at + 2)[0]}']
    return []


def keyname(k):
    names = {8: 'Backspace', 9: 'Tab', 0xd: 'Return', 0x13: 'Pause', 0x1b: 'Escape', 0x20: 'Space',
             0x21: 'PageUp', 0x22: 'PageDown', 0x23: 'End', 0x24: 'Home', 0x25: 'Left', 0x26: 'Up',
             0x27: 'Right', 0x28: 'Down', 0x2c: 'PrintScreen', 0x2e: 'Delete', 0x6b: 'Num+', 0x6d: 'Num-'}
    if 0x30 <= k <= 0x39 or 0x41 <= k <= 0x5a:
        return chr(k)
    if 0x70 <= k <= 0x7b:
        return f'F{k - 0x6f}'
    return names.get(k, hex(k))


def switch(h):
    """key -> what its case calls, for a handler that is a switch on the key"""
    cmds = list(commands(h))
    sw, out = None, {}
    for a, _ in cmds:
        if struct.unpack_from('<H', d, a)[0] == 0xdb:
            sw = a
        if struct.unpack_from('<H', d, a)[0] == 0xdc and sw is not None:
            k, rel = struct.unpack_from('<iI', d, a + 2)
            body = [c for c in cmds if c[0] >= sw + rel]
            out[k] = calls(*body[0]) if body else []
            if out[k] == [] and len(body) > 1 and struct.unpack_from('<H', d, body[0][0])[0] == 0x5b:
                out[k] = calls(*body[1])  # a condition first
    return out


def deep(names, depth=2):
    """a handler's calls, with those of the handlers it runs (two levels)"""
    out = []
    for n in names:
        if n.startswith('handler ') and depth:
            h = int(n.split()[1])
            sub = [c for a, s in commands(h) for c in calls(a, s)]
            out.append(f'{h}(' + ', '.join(dict.fromkeys(deep(sub, depth - 1))) + ')')
        else:
            out.append(n)
    return out


for h, mod in ((55109, ''), (55110, 'Shift+'), (55111, 'Ctrl+'), (55112, 'Alt+')):
    for k, c in sorted(switch(h).items()):
        print(f'{mod}{keyname(k):12s} ' + ', '.join(deep(c)))

# a handler is named when its number appears anywhere else in the file: as a constant in an
# expression, a key binding, a sprite's or a button's record, an argument (IsoKeyboardHook)
def named(h):
    at, n = H[h]
    k = struct.pack('<I', h)
    return any(not at <= m.start() < at + n for m in re.finditer(re.escape(k), d))


print('\nhandlers that call the game but whose number appears nowhere else in the file:')
for h in sorted(H):
    if named(h):
        continue
    ext = [c for a, s in commands(h) for c in calls(a, s) if not c.startswith('handler ')]
    if ext:
        print(f'  {h}: ' + ', '.join(dict.fromkeys(ext)))

# handler 55106 binds keys with the engine's own key table (command 0x6b: +2 key, +6 handler,
# +0xc Ctrl, +0xd Shift) to the handlers the switches above also use, plus some developer
# handlers; nothing names 55106, so these bindings are never made
print('\nthe key table of handler 55106, never run (only the keys the switches do not have):')
live = {(m, k) for h, m in ((55109, ''), (55110, 'Shift+'), (55111, 'Ctrl+'), (55112, 'Alt+')) for k in switch(h)}
for a, n in commands(55106):
    if struct.unpack_from('<H', d, a)[0] != 0x6b:
        continue
    k, h = struct.unpack_from('<II', d, a + 2)
    mod = 'Ctrl+' if d[a + 0xc] else 'Shift+' if d[a + 0xd] else ''
    if h and (mod, k) not in live:
        print(f'  {mod}{keyname(k):12s} ' + ', '.join(deep([f'handler {h}'])))
