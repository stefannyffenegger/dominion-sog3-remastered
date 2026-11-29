#!/usr/bin/env python3
"""str.py ADDR...: the C strings at those ISO.R32 addresses (hex), as Python literals"""
import sys
exec(open('tools/iso/fasm.py').read().split('def s(a)')[0])
for a in sys.argv[1:]:
    o = off(int(a, 16))
    print(a, repr(d[o:d.index(b'\0', o)].decode('latin-1')))
