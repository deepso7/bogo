#!/usr/bin/env python3
"""Checks what `survey dump` wrote with LLVM's disassembler, which shares no code with ours.

usage: check.py DUMP...        $LLVM_OBJDUMP, $LLVM_OBJCOPY and $CLANG name the tools

- Every instruction LLVM prints with x18, a system call, a thread pointer or the counter is a site,
  and every site is one of those or the load that starts a copied exclusive sequence.
- After rewriting, each site is a branch to its stub, and the only other changes are plain
  load-exclusives (ldxr, ldxrb, ldxrh, ldxp) with a matching store-exclusive becoming acquire
  (ldaxr, ldaxrb, ldaxrh, ldaxp). Every load-exclusive with a matching store-exclusive must have acquire.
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
PLAIN_LDX = re.compile(r"^ldx(r[bh]?|p)\b")
ANY_LDX = re.compile(r"^lda?x(r[bh]?|p)\b")
ANY_STX = re.compile(r"^stl?x(r[bh]?|p)\b")
STOPS = re.compile(r"^(clrex|svc|brk|hlt|udf|ret|reta[ab]|br|bra[ab]z?|bl|blr|blra[ab]z?)\b|unknown")
JUMP = re.compile(r"^b (0x[0-9a-f]+)$")
BRANCH = re.compile(r"^(?:bc?\.\w+|cbn?z|tbn?z)\b.*\b(0x[0-9a-f]+)$")

PIECE = 1 << 22
WINDOW = 128


def disassemble(path, base, lo=0, hi=None):
    """Yields the address, word and text of each instruction, a piece at a time to save memory."""
    end = os.path.getsize(path) if hi is None else min(hi, os.path.getsize(path))
    for start in range(lo, end, PIECE):
        length = min(PIECE, end - start)
        source = f'.text\n.incbin "{path}", {start}, {length}\n'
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
        want = length // 4
        if count != want: sys.exit(f"{path}: {count} words disassembled of {want}")


def strengthened(old, insn, new, now):
    """Whether `old` -> `new` only adds acquire to a plain load-exclusive (byte, halfword, word, doubleword, pair)."""
    return bool(PLAIN_LDX.match(insn)) and new == (old | 0x8000) and now == "lda" + insn[2:]


def preload_ranges(path, text, addrs):
    """Disassembles only the neighbourhoods around `addrs` in `path`, merged to keep tool calls few."""
    size = os.path.getsize(path)
    spans = sorted((max(0, (at - text - 1024) & ~4095), min(size, ((at - text + 1024) | 4095) + 1)) for at in addrs if text <= at < text + size)
    merged = []
    for a, b in spans:
        if merged and a <= merged[-1][1]: merged[-1] = (merged[-1][0], max(merged[-1][1], b))
        else: merged.append((a, b))
    insns = {}
    for a, b in merged:
        for at, _, insn in disassemble(path, text, a, b): insns[at] = insn
    return insns


def reaches_store(start, after_path, text, after_size, after_insns, code_insns):
    """Independently walks forward over LLVM's disassembly to see whether `start` can reach a store-exclusive."""
    def insn_at(at):
        if at in code_insns: return code_insns[at]
        if at in after_insns: return after_insns[at]
        if text <= at < text + after_size and at % 4 == 0:
            page = (at - text) & ~4095
            for a, _, s in disassemble(after_path, text, page, min(after_size, page + 4096)): after_insns[a] = s
            return after_insns.get(at)
        return None

    nodes, seen = [start], {start}
    i = 0
    while i < len(nodes) and len(nodes) < WINDOW:
        at = nodes[i]
        insn = insn_at(at)
        if insn is None:
            i += 1
            continue
        if ANY_STX.match(insn): return True
        if (i > 0 and ANY_LDX.match(insn)) or STOPS.match(insn): nxt = []
        elif m := JUMP.match(insn): nxt = [int(m.group(1), 16)]
        elif m := BRANCH.match(insn): nxt = [at + 4, int(m.group(1), 16)]
        else: nxt = [at + 4]
        for to in nxt:
            if to not in seen:
                seen.add(to)
                nodes.append(to)
        i += 1
    return False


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
    changed_loads, unchanged_loads = [], []
    for (at, old, insn), (_, new, now) in zip(disassemble(dump + ".before", text), disassemble(dump + ".after", text)):
        words += 1
        in_data = any(a <= at < b for a, b in data)
        needs = bool(NEEDS_STUB.search(insn)) and not in_data
        found += needs
        if needs != (at in sites) and not (at in sites and ANY_LDX.match(insn)): wrong.append(f"{at:#x}: {insn}: {'missed' if needs else 'needless'}")
        if at in sites:
            if now != f"b {sites[at]:#x}": wrong.append(f"{at:#x}: {now}: not a branch to {sites[at]:#x}")
        elif old != new:
            if not in_data and strengthened(old, insn, new, now): changed_loads.append((at, insn))
            else: wrong.append(f"{at:#x}: changed")
        elif not in_data and PLAIN_LDX.match(insn):
            unchanged_loads.append((at, insn))
    code_insns, code_plain = {}, []
    for at, _, insn in disassemble(dump + ".code", code):
        generated += 1
        code_insns[at] = insn
        if (NEEDS_STUB.search(insn) and not re.match(r"mrs x\d+, TPIDR_EL0$", insn)) or "unknown" in insn: wrong.append(f"{at:#x}: {insn}: in generated code")
        if PLAIN_LDX.match(insn): code_plain.append((at, insn))
    after_path = dump + ".after"
    after_size = os.path.getsize(after_path)
    after_insns = preload_ranges(after_path, text, [at for at, _ in changed_loads + unchanged_loads])
    for at, insn in changed_loads:
        if not reaches_store(at, after_path, text, after_size, after_insns, code_insns): wrong.append(f"{at:#x}: {insn}: changed without a store-exclusive")
    for at, insn in unchanged_loads:
        if reaches_store(at, after_path, text, after_size, after_insns, code_insns): wrong.append(f"{at:#x}: {insn}: load-exclusive without acquire")
    for at, insn in code_plain:
        if reaches_store(at, after_path, text, after_size, after_insns, code_insns): wrong.append(f"{at:#x}: {insn}: load-exclusive without acquire in generated code")
    for w in wrong[:10]: print("  " + w)
    return f"{words} words, {found} need a stub, {len(sites)} sites, {len(changed_loads)} ordered, {generated} generated: {len(wrong)} wrong"


bad = False
for dump in sys.argv[1:]:
    result = check(dump)
    bad |= not (result.endswith(" 0 wrong") or result.startswith("skipped"))
    print(f"{os.path.basename(dump)}: {result}")
sys.exit(bad)
