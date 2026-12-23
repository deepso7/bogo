#!/usr/bin/env python3
"""Checks what `survey dump` wrote with LLVM's disassembler, which shares no code with ours.

usage: check.py DUMP...        $LLVM_OBJDUMP, $LLVM_OBJCOPY and $CLANG name the tools

- Every instruction LLVM prints with x18, a system call, a thread pointer or the counter is a site,
  and every site is one of those or the load that starts a copied exclusive sequence.
- After rewriting, each site is a branch to its stub and no other word changed.
- Generated code has none of those instructions, other than reads of the real thread pointer.
"""
import os
import re
import subprocess
import sys

OBJDUMP = os.environ.get("LLVM_OBJDUMP", "llvm-objdump")
OBJCOPY = os.environ.get("LLVM_OBJCOPY", "llvm-objcopy")
CLANG = os.environ.get("CLANG", "clang")
NEEDS_STUB = re.compile(r"\b[wx]18\b|^svc\b|\b(TPIDR_EL0|TPIDRRO_EL0|CNTPCT_EL0|CNTVCT_EL0|CNTFRQ_EL0)\b", re.I)


PIECE = 1 << 22


def disassemble(path, base):
    """Yields the address, word and text of each instruction, a piece at a time to save memory."""
    for start in range(0, os.path.getsize(path), PIECE):
        source = f'.text\n.incbin "{path}", {start}, {PIECE}\n'
        subprocess.run([CLANG, "--target=aarch64-linux-gnu", "-c", "-x", "assembler", "-", "-o", path + ".o"], input=source.encode(), check=True)
        # Without the assembler's note that these bytes are data.
        subprocess.run([OBJCOPY, "--strip-all", path + ".o"], check=True)
        listing = subprocess.run([OBJDUMP, "-d", "-z", "--mattr=+all", f"--adjust-vma={base + start:#x}", path + ".o"], stdout=subprocess.PIPE, check=True, text=True).stdout
        os.unlink(path + ".o")
        count = 0
        for line in listing.splitlines():
            parts = line.split("\t")
            head = parts[0].split()
            if len(head) == 2 and head[0].endswith(":") and len(head[1]) == 8:
                count += 1
                yield int(head[0][:-1], 16), int(head[1], 16), re.sub(r"//.*|<.*", "", " ".join(p.strip() for p in parts[1:])).strip()
        want = min(PIECE, os.path.getsize(path) - start) // 4
        if count != want: sys.exit(f"{path}: {count} words disassembled of {want}")


def check(dump):
    data, sites, refused, text, code = [], {}, 0, 0, 0
    for line in open(dump + ".sites"):
        f = line.split()
        if f[0] == "data": data.append((int(f[1]) // 4 * 4, int(f[2])))
        elif f[0] == "site": sites[int(f[1])] = int(f[2])
        elif f[0] == "refused": refused += 1
        elif f[0] == "text": text = int(f[1])
        elif f[0] == "code": code = int(f[1])
    if refused: return f"skipped, {refused} refused"
    wrong = []
    words = found = generated = 0
    for (at, old, insn), (_, new, now) in zip(disassemble(dump + ".before", text), disassemble(dump + ".after", text)):
        words += 1
        needs = bool(NEEDS_STUB.search(insn)) and not any(a <= at < b for a, b in data)
        found += needs
        if needs != (at in sites) and not (at in sites and re.match(r"ld(a?)x", insn)): wrong.append(f"{at:#x}: {insn}: {'missed' if needs else 'needless'}")
        if at in sites:
            if now != f"b {sites[at]:#x}": wrong.append(f"{at:#x}: {now}: not a branch to {sites[at]:#x}")
        elif old != new: wrong.append(f"{at:#x}: changed")
    for at, _, insn in disassemble(dump + ".code", code):
        generated += 1
        if (NEEDS_STUB.search(insn) and not re.match(r"mrs x\d+, TPIDR_EL0$", insn)) or "unknown" in insn: wrong.append(f"{at:#x}: {insn}: in generated code")
    for w in wrong[:10]: print("  " + w)
    return f"{words} words, {found} need a stub, {len(sites)} sites, {generated} generated: {len(wrong)} wrong"


bad = False
for dump in sys.argv[1:]:
    result = check(dump)
    bad |= not (result.endswith(" 0 wrong") or result.startswith("skipped"))
    print(f"{os.path.basename(dump)}: {result}")
sys.exit(bad)
