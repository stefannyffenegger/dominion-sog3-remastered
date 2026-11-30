#!/usr/bin/env python3
"""Calling-convention check: every ORIG(...) macro in src/iso/*.c and every PORTED function
must use __stdcall exactly when the original function ends with `ret N` (it pops its
arguments). Prints the mismatches. Jump tables inside a function can show up as odd `ret`
values; check those by hand (tools/iso/fasm.py)."""
import glob, re, subprocess

def rets(addr):
    out = subprocess.run(['python3', 'tools/iso/fasm.py', addr[2:]], capture_output=True, text=True).stdout
    return [l for l in out.split('\n') if re.search(r'\sret', l)]

decl = {}
for f in glob.glob('src/iso/*.h') + glob.glob('src/iso/*.c'):
    for m in re.finditer(r'\b(__cdecl|__stdcall)\s+\**\s*(\w+)\s*\(', open(f).read()):
        decl.setdefault(m.group(2), set()).add(m.group(1))
macros = {}
for f in glob.glob('src/iso/*.c'):
    for m in re.finditer(r'ORIG\(\s*[^,]*?\(\s*(__cdecl|__stdcall)\s*\*\)\s*\([^)]*\)\s*,\s*(0x[0-9a-fA-F]+)\)', open(f).read()):
        macros.setdefault((m.group(2).lower(), m.group(1)), set()).add(f.split('/')[-1])
for (a, conv), files in sorted(macros.items()):
    r = rets(a)
    if r and (conv == '__stdcall') != bool(re.search(r'\sret\s+0x', r[-1])):
        print('ORIG', a, conv, r[-1].strip(), sorted(files))
for line in open('src/iso/ported.h'):
    m = re.match(r'PORTED\((0x[0-9a-f]+),\s*(\w+)\)', line)
    if not m or m.group(2) not in decl:
        continue
    r = rets(m.group(1))
    conv = decl[m.group(2)]
    if r and (len(conv) > 1 or ('__stdcall' in conv) != bool(re.search(r'\sret\s+0x', r[-1]))):
        print('PORTED', m.group(1), m.group(2), sorted(conv), r[-1].strip())
