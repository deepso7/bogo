#!/usr/bin/env python3
"""Flattens a static PIE for AArch64 Linux into what `survey linux` reads.

usage: elf2module.py ELF OUT

Only what a stripped program would still have goes in: unwind ranges and relocations, no symbols.
All numbers are 64-bit: the start and end of text and of read-only data, the end of the BSS, the
number of functions, of relocations and of bytes; then each function's start and end, each
relocation's place and addend, and the bytes as they lie in memory.
"""
import struct
import sys

PT_LOAD, PT_GNU_EH_FRAME = 1, 0x6474E550
RELATIVE, IRELATIVE = 1027, 1032

elf = open(sys.argv[1], "rb").read()
u = lambda form, at: struct.unpack_from("<" + form, elf, at)
_, _, _, entry, phoff, shoff, _, _, phsize, phnum, shsize, shnum, _ = u("HHIQQQIHHHHHH", 16)
segments = [u("IIQQQQQQ", phoff + i * phsize) for i in range(phnum)]
sections = [u("IIQQQQIIQQ", shoff + i * shsize) for i in range(shnum)]
loads = [s for s in segments if s[0] == PT_LOAD]

image = bytearray(max(s[3] + s[5] for s in loads))
for s in loads: image[s[3]:s[3] + s[5]] = elf[s[2]:s[2] + s[5]]
end = max(s[3] + s[6] for s in loads)
code = [s for s in sections if s[2] & 4]
text = (min(s[3] for s in code), max(s[3] + s[5] for s in code))
names = sections[u("H", 62)[0]]
name = lambda s: elf[names[4] + s[0]:].split(b"\0", 1)[0]
constant = sorted(s[3:6:2] for s in sections if s[2] & 7 == 2 and s[3] >= next(r[3] for r in sections if name(r) == b".rodata"))
limit = min([s[3] for s in sections if s[2] & 5 and s[3] > constant[0][0]], default=end)
ro = (constant[0][0], max(at + size for at, size in constant if at < limit))

m = lambda form, at: struct.unpack_from("<" + form, image, at)
functions = []
for s in segments:
    if s[0] != PT_GNU_EH_FRAME: continue
    index = s[3]
    assert image[index:index + 4] == b"\x01\x1b\x03\x3b"
    for i in range(m("I", index + 8)[0]):
        record = index + m("i", index + 16 + i * 8)[0]
        start = record + 8 + m("i", record + 8)[0]
        size = m("I", record + 12)[0]
        if size: functions.append((start, start + size))
functions.sort()

relocs = []
for s in sections:
    if s[1] != 4 or not s[2] & 2: continue
    for i in range(s[5] // 24):
        at, info, addend = u("QQq", s[4] + i * 24)
        relocs.append((at, addend if info & 0xFFFFFFFF in (RELATIVE, IRELATIVE) else 0))

with open(sys.argv[2], "wb") as out:
    out.write(struct.pack("<8Q", *text, *ro, end, len(functions), len(relocs), len(image)))
    for f in functions: out.write(struct.pack("<QQ", *f))
    for r in relocs: out.write(struct.pack("<Qq", *r))
    out.write(image)
