#!/bin/sh
# Makes movie.h: two small movies of a moving gradient, and what each picture must be. Needs ffmpeg with libvpx,
# whose versions may give other packets.
#
# usage: tests/fixtures/movie/make-movie.sh
set -eu
cd "$(dirname "$0")"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
picture="gradients=s=322x182:r=30:c0=red:c1=blue:c2=yellow:speed=0.05:seed=7:d=2"
ffmpeg -v error -f lavfi -i "$picture" -pix_fmt yuv420p -frames:v 40 -c:v libvpx-vp9 -b:v 0 -crf 55 -g 16 -keyint_min 16 -auto-alt-ref 1 -lag-in-frames 12 "$work/vp9.ivf"
ffmpeg -v error -f lavfi -i "$picture" -pix_fmt yuv420p -frames:v 12 -c:v libvpx -crf 60 -b:v 60k -g 12 "$work/vp8.ivf"
for kind in vp9 vp8; do ffmpeg -v error -i "$work/$kind.ivf" -fps_mode passthrough -pix_fmt nv12 -f rawvideo "$work/$kind.raw"; done
python3 - "$work" >movie.h <<'PYTHON'
import struct, sys
print('// Made by make-movie.sh. Each packet begins with its size in two bytes. The sums are FNV-1a of 64 bits.')
print('#pragma once\n#include "calls.h"\n\n#define WIDTH 322\n#define HEIGHT 182\n#define PICTURE (WIDTH * (HEIGHT + HEIGHT / 2))')
size = 322 * 273
for kind in 'vp9', 'vp8':
    data, at, packets = open(f'{sys.argv[1]}/{kind}.ivf', 'rb').read(), 32, b''
    while at < len(data):
        n = struct.unpack_from('<I', data, at)[0]
        packets += struct.pack('<H', n) + data[at + 12:at + 12 + n]
        at += 12 + n
    raw, sums = open(f'{sys.argv[1]}/{kind}.raw', 'rb').read(), []
    for i in range(0, len(raw), size):
        h = 0xcbf29ce484222325
        for b in raw[i:i + size]: h = (h ^ b) * 0x100000001b3 & 2**64 - 1
        sums.append(h)
    print(f'\nstatic const u8 {kind}_packets[] = {{')
    for i in range(0, len(packets), 40): print('    ' + ','.join(map(str, packets[i:i + 40])) + ',')
    print(f'}};\nstatic const u64 {kind}_sums[{len(sums)}] = {{')
    for i in range(0, len(sums), 5): print('    ' + ', '.join(f'0x{h:016x}' for h in sums[i:i + 5]) + ',')
    print('};')
PYTHON
