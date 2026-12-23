"""Checks sound that `bogo run` recorded: 48 kHz, two signed 16-bit samples a frame.

usage: sound.py tone FILE HERTZ     one tone and nothing else
       sound.py loud FILE           several seconds that aren't silent
"""
import array
import sys

samples = array.array("h", open(sys.argv[2], "rb").read())[::2]
peak = max(map(abs, samples), default=0)
if sys.argv[1] == "loud":
    print(f"{len(samples) / 48000:.1f} seconds of sound, loudest sample {peak}")
    sys.exit(len(samples) < 5 * 48000 or peak < 3000)
rising = [i for i in range(1, len(samples)) if samples[i - 1] < 0 <= samples[i]]
hertz = 48000 * (len(rising) - 1) / (rising[-1] - rising[0]) if len(rising) > 1 else 0
print(f"a tone of {hertz:.1f} Hz, loudest sample {peak}")
sys.exit(abs(hertz - float(sys.argv[3])) > 2 or peak < 3000)
