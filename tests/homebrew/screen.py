"""Compares a device's screen with a picture from qemu that fills it with bars at two sides.

usage: screen.py SCREENCAP PICTURE.ppm     SCREENCAP is what `adb shell screencap` writes without -p
"""
import struct
import sys

screen = open(sys.argv[1], "rb").read()
width, height, _ = struct.unpack_from("<III", screen)
screen = screen[len(screen) - width * height * 4:]
header, picture = open(sys.argv[2], "rb").read().split(b"\n", 1)
across, down = map(int, header.split()[1:3])
scale = min(width / across, height / down)
left, top = (width - across * scale) / 2, (height - down * scale) / 2
total = count = 0
# The middle of every fifth pixel. Scaling smooths edges, so only the average counts.
for y in range(2, down, 5):
    for x in range(2, across, 5):
        at = (int(top + (y + 0.5) * scale) * width + int(left + (x + 0.5) * scale)) * 4
        here = (y * across + x) * 3
        total += sum(abs(screen[at + i] - picture[here + i]) for i in range(3))
        count += 3
print(f"{width} by {height} screen, on average {total / count:.1f} of 255 off")
sys.exit(total / count > 4)
