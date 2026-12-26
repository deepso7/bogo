"""Turns what tests/device.sh collected into answers.

usage: device_report.py shaders LOG FOLDER   whether the driver described in LOG takes the translated shaders in FOLDER
       device_report.py cores SAMPLES        which processors each of our threads ran on
"""
import collections, glob, os, re, struct, sys

NAMES = {
    1: "Shader", 25: "ImageGatherExtended", 35: "SampleRateShading", 43: "Sampled1D", 44: "Image1D", 45: "SampledCubeArray", 46: "SampledBuffer",
    47: "ImageBuffer", 49: "StorageImageExtendedFormats", 50: "ImageQuery", 55: "StorageImageReadWithoutFormat", 56: "StorageImageWriteWithoutFormat",
    61: "GroupNonUniform", 68: "GroupNonUniformQuad", 4427: "DrawParameters", 4464: "DenormPreserve", 4465: "DenormFlushToZero",
    4466: "SignedZeroInfNanPreserve", 5379: "DemoteToHelperInvocation",
}
VULKAN = {0: "1.0", 1: "1.1", 2: "1.1", 3: "1.1", 4: "1.2", 5: "1.2", 6: "1.3"}
MAGIC = struct.pack("<I", 0x07230203)
OP_CAPABILITY, OP_EXTENSION = 17, 10


def modules(data):
    """The minor version and the capabilities of every SPIR-V module in a cached shader."""
    at = data.find(MAGIC)
    while at >= 0:
        minor, found, place = data[at + 5], set(), at + 20
        while place + 8 <= len(data):
            word, operand = struct.unpack_from("<II", data, place)
            if word & 0xFFFF == OP_CAPABILITY:
                found.add(operand)
            elif word & 0xFFFF != OP_EXTENSION:
                break
            place += (word >> 16) * 4
        yield minor, found
        at = data.find(MAGIC, at + 4)


def check_shaders(log, folder):
    offer = re.search(r"^shaders: SPIR-V up to 1\.(\d+), without (.*)$", open(log).read(), re.M)
    if not offer:
        print("the device didn't say which shaders its driver takes")
        return 1
    highest, lacking = int(offer[1]), {int(n) for n in re.findall(r"\((\d+)\)", offer[2])}
    # Those of other versions may still be there.
    translator = os.path.join(os.path.dirname(__file__), "..", "systems", "switch", "graphics", "translate.blood")
    version = re.search(r"^priv const VERSION: u32 = (\d+)$", open(translator).read(), re.M)[1]
    everything = [m for f in glob.glob(os.path.join(folder, f"shaders-{version}", "*.shader")) for m in modules(open(f, "rb").read())]
    if not everything:
        print(f"no translated shaders in {folder}")
        return 1
    minor, uses = max(m for m, _ in everything), collections.Counter(c for _, found in everything for c in found)
    needs = ", ".join(NAMES.get(c, f"capability {c}") for c in sorted(uses))
    print(f"the demo's {len(everything)} shaders are SPIR-V 1.{minor}, which needs Vulkan {VULKAN.get(minor, '1.3')}, and use {needs}")
    problems = []
    if minor > highest:
        problems.append(f"the driver takes SPIR-V up to 1.{highest}, not 1.{minor}: it needs Vulkan {VULKAN.get(minor, '1.3')}")
    for c in sorted(uses):
        if c in lacking:
            problems.append(f"the driver lacks {NAMES.get(c, c)}, which {uses[c]} of the {len(everything)} shaders use")
        elif c not in NAMES:
            problems.append(f"{uses[c]} shaders use capability {c}, which this script doesn't know")
    print("\n".join(problems) if problems else "the driver has all of it")
    return 1 if problems else 0


def ranges(numbers):
    out = []
    for n in sorted(numbers):
        if out and out[-1][1] == n - 1:
            out[-1][1] = n
        else:
            out.append([n, n])
    return ",".join(str(a) if a == b else f"{a}-{b}" for a, b in out)


def report_cores(path):
    """Counts processor time by where a thread was at the end of each step. Threads move in between, so
    this is an estimate. SAMPLES has a line `speed N KHZ` for each processor, a line `allowed LIST`,
    and lines of /proc/PID/task/*/stat."""
    speeds, last, spent, allowed = {}, {}, collections.defaultdict(collections.Counter), "?"
    for line in open(path, errors="replace"):
        words = line.split()
        if line.startswith("speed "):
            speeds[int(words[1])] = int(words[2]) if len(words) > 2 else 0
        elif line.startswith("allowed "):
            allowed = words[1]
        elif m := re.match(r"(\d+) \((.*)\) \S (.*)", line):
            # From field 4 of proc(5) on: 14 and 15 are the time, 39 is the processor.
            fields = m[3].split()
            time, processor = int(fields[10]) + int(fields[11]), int(fields[35])
            spent[m[2]][processor] += time - last.get(m[1], time)
            last[m[1]] = time
    if not last:
        print("no samples of the app's threads")
        return 1
    print(f"the app may use processors {allowed}")
    groups = collections.defaultdict(list)
    for n, khz in speeds.items():
        groups[khz].append(n)
    for name, places in sorted(spent.items(), key=lambda s: -s[1].total()):
        if not name.startswith("bogo ") or not places.total():
            continue
        parts = []
        for khz, numbers in sorted(groups.items(), reverse=True):
            share = 100 * sum(places[n] for n in numbers) / places.total()
            speed = f"{khz / 1e6:.1f} GHz" if khz > 100_000 else "unknown speed"
            if share:
                parts.append(f"{share:.0f}% on {ranges(numbers)} ({speed})")
        print(f"thread '{name}': {places.total() * 10} ms, {', '.join(parts)}")
    return 0


if __name__ == "__main__":
    if len(sys.argv) == 4 and sys.argv[1] == "shaders":
        sys.exit(check_shaders(*sys.argv[2:]))
    if len(sys.argv) == 3 and sys.argv[1] == "cores":
        sys.exit(report_cores(sys.argv[2]))
    print(__doc__, file=sys.stderr)
    sys.exit(2)
