"""Makes every `br` in clang's assembly go through x18.

The input is compiled with -ffixed-x18, so x18 is free everywhere and using it changes nothing the
program computes. Usage: to_x18.py MODE < in.s > out.s, where MODE says what else x18 holds:
  whole   the branch register becomes x18 in the whole function, whatever else it was used for;
          when jumps use different registers, only the first one's does
  offset  x18 also receives the table entry
  base    x18 also holds the label that entries are relative to
  index   x18 also holds the index, then the table entry
"""
import re, sys

mode = sys.argv[1]
lines = sys.stdin.read().split("\n")


def rename(line, n):
    code, mark, comment = line.partition("//")
    return re.sub(r"\b([xw])%s\b" % n, r"\g<1>18", code) + mark + comment


def previous(at, pattern):
    for k in range(at - 1, max(at - 12, -1), -1):
        if re.match(r"\S+:", lines[k]):
            return None, None
        found = re.match(pattern, lines[k])
        if found:
            return k, found
    return None, None


starts = [k for k, l in enumerate(lines) if re.match(r"[a-z_]\w*:", l)] + [len(lines)]
for first, last in zip(starts, starts[1:]):
    used = [m[1] for m in (re.match(r"\s+br\s+x(\d+)", l) for l in lines[first:last]) if m]
    chosen = next((n for n in used if 8 <= int(n) <= 17), None) if mode == "whole" else None
    if chosen:
        for k in range(first, last):
            lines[k] = rename(lines[k], chosen)
        continue  # x18 is no longer free for the other jumps
    for at in range(first, last):
        jump = re.match(r"\s+br\s+x(\d+)", lines[at])
        if not jump or jump[1] == "18":
            continue
        n = jump[1]
        add, a = previous(at, r"\s+add\s+x%s, (x\d+), (x\d+)(.*)" % n)
        load, l = previous(add, r"\s+(ldr\w*)\s+([wx])%s, \[(x\d+), (x\d+)(.*)" % a[2][1:]) if add else (None, None)
        if mode != "whole" and load:
            lines[at] = "\tbr x18"
            if mode == "base":
                lines[add] = f"\tmov x18, {a[1]}\n\tadd x18, x18, {a[2]}{a[3]}"
                continue
            lines[add] = f"\tadd x18, {a[1]}, x18{a[3]}"
            index = "x18" if mode == "index" else l[4]
            lines[load] = ("\tmov x18, %s\n" % l[4] if mode == "index" else "") + f"\t{l[1]} {l[2]}18, [{l[3]}, {index}{l[5]}"
        else:
            lines[at] = f"\tmov x18, x{n}\n\tbr x18"
print("\n".join(lines))
