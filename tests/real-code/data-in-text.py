#!/usr/bin/env python3
"""Finds rewritten words that are really data, from what the assembler noted in the ELF.

usage: data-in-text.py ELF DUMP        DUMP as `survey dump` writes it, of the NRO, NSO or flat file

Assemblers mark where data and code start in a section with the symbols $d and $x. A Switch program
has no symbols left, so the rewriter can't see them; this shows what that costs.
"""
import bisect
import struct
import sys

elf = open(sys.argv[1], "rb").read()
shoff, = struct.unpack_from("<Q", elf, 40)
shnum, = struct.unpack_from("<H", elf, 60)
sections = [struct.unpack_from("<IIQQQQIIQQ", elf, shoff + i * 64) for i in range(shnum)]
code = [(s[3], s[3] + s[5]) for s in sections if s[2] & 4]
table = next(s for s in sections if s[1] == 2)
strings = sections[table[6]][4]
marks, names = {}, []
for i in range(table[5] // 24):
    name, info, _, section, value, size = struct.unpack_from("<IBBHQQ", elf, table[4] + i * 24)
    end = elf.index(b"\0", strings + name)
    if section >= shnum or not sections[section][2] & 4: continue
    text = elf[strings + name:end].decode(errors="replace")
    # Where an empty piece of data ends at the start of code, both marks are there.
    if text[:2] in ("$d", "$x"): marks[value] = "x" if marks.get(value) == "x" else text[1]
    elif info & 15 in (0, 1, 2) and text: names.append((value, text))
starts = sorted(marks)
names.sort()

total = 0
for k, at in enumerate(starts):
    if marks[at] != "d": continue
    for a, b in code:
        if a <= at < b: total += min(b, starts[k + 1] if k + 1 < len(starts) else b) - at
wrong = []
for line in open(sys.argv[2] + ".sites"):
    f = line.split()
    if f[0] not in ("site", "refused"): continue
    k = bisect.bisect_right(starts, int(f[1])) - 1
    if k >= 0 and marks[starts[k]] == "d": wrong.append((int(f[1]), f[-1], f[0]))
print(f"{sys.argv[1].split('/')[-1]}: {total} bytes of data in text, {len(wrong)} words of it treated as code")
for at, kind, what in wrong[:12]:
    n = bisect.bisect_right(names, (at, "\x7f")) - 1
    print(f"  {what} {at:#x} {kind} in {names[n][1] if n >= 0 else '?'}")
