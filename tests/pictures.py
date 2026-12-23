"""Compares the pictures that `scene3d` prints with those in pictures.txt.

usage: pictures.py <OUTPUT            checks them
       pictures.py --save <OUTPUT     makes them the expected ones, after looking at the scene

A picture is the average colours of a grid of 16 by 9 cells. GPUs round differently, so each may be a
little off.
"""
import os, re, sys

EXPECTED = os.path.join(os.path.dirname(__file__), "pictures.txt")
COLUMNS, TOLERANCE = 16, 5


def pictures(text):
    return {int(t): bytes.fromhex(p) for t, p in re.findall(r"scene3d: picture (\d+) ([0-9a-f]+)", text)}


def main():
    text = sys.stdin.read()
    if "--save" in sys.argv:
        with open(EXPECTED, "w") as f:
            f.write("".join(l + "\n" for l in re.findall(r"scene3d: picture .*", text)))
        return 0
    got, wanted = pictures(text), pictures(open(EXPECTED).read())
    if got.keys() != wanted.keys():
        print(f"pictures at {sorted(got)}, not {sorted(wanted)}")
        return 1
    worst = 0
    for time, picture in wanted.items():
        for i, (a, b) in enumerate(zip(got[time], picture, strict=True)):
            worst = max(worst, abs(a - b))
            if abs(a - b) > TOLERANCE:
                cell = i // 3
                start = cell * 3
                print(f"time {time}, column {cell % COLUMNS}, row {cell // COLUMNS}: {tuple(got[time][start:start + 3])}, not {tuple(picture[start:start + 3])}")
                return 1
    print(f"{len(wanted)} pictures match, at most {worst} of 255 off")
    return 0


sys.exit(main())
