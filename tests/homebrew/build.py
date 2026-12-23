"""Builds each program. Runs inside the container: sources in /c/src, programs to /c/nro.

Next to NAME.nro goes NAME.romfs, the files the program carries, if it has any: bogo's pack holds
only code, and a program started without a homebrew loader asks the system for them.
"""
import importlib.util
import shutil
import struct
import subprocess
import sys
from pathlib import Path

DEVKITPRO = Path("/opt/devkitpro")
SOURCES = Path("/c/src")
OUT = Path("/c/nro")
EXAMPLES = {
    "hello-world": "graphics/printing/hello-world",
    "simplegfx": "graphics/simplegfx",
    "read-controls": "hid/read-controls",
    "playtone": "audio/playtone",
    "touch-screen": "hid/touch-screen",
    "barrier": "misc/barrier",
}


def run(*args):
    subprocess.run([str(a) for a in args], check=True)


def romfs_of(nro):
    """The files at the end of an NRO, or nothing. switchbrew.org/wiki/NRO describes them."""
    size, = struct.unpack_from("<I", nro, 0x18)
    if nro[size:size + 4] != b"ASET":
        return b""
    at, length = struct.unpack_from("<QQ", nro, size + 0x28)
    return nro[size + at:size + at + length]


def keep(name, nro):
    shutil.copyfile(nro, OUT / f"{name}.nro")
    files = romfs_of(nro.read_bytes())
    if files:
        (OUT / f"{name}.romfs").write_bytes(files)
    print(name, "built", flush=True)


def build_izdoom():
    """The project's own script builds for libounce, a library for the Switch 2. This uses its
    preparation of the game data and the same sources and options, but libnx and the first Switch's
    processor."""
    root, work = SOURCES / "izdoom", Path("/c/izdoom")
    sys.path.insert(0, str(root / "tools"))
    spec = importlib.util.spec_from_file_location("build_native", root / "tools/build-native.py")
    script = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(script)
    folder, romfs = script.prepare(work), work / "izdoom.romfs"
    run(DEVKITPRO / "tools/bin/build_romfs", folder, romfs)
    # The game closes its RomFS with the WAD file in it still open. When the C library then closes all
    # files at the end, it calls through a null pointer, on a Switch too. The system closes both anyway.
    source = (root / "native/switch.c").read_text()
    close = "    if (mounted_romfs) romfsExit();\n"
    assert source.count(close) == 1
    (work / "switch.c").write_text(source.replace(close, ""))
    libnx = DEVKITPRO / "libnx"
    elf, nro = work / "izdoom.elf", work / "izdoom.nro"
    run(DEVKITPRO / "devkitA64/bin/aarch64-none-elf-gcc", *script.COMMON_FLAGS, "-march=armv8-a+crc+crypto",
        "-mtune=cortex-a57", "-mtp=soft", "-fPIE", "-ffunction-sections", "-fdata-sections", "-D__SWITCH__", "-I", work, "-I", root / "native",
        "-isystem", libnx / "include", f"-specs={libnx / 'switch.specs'}", f"-L{libnx / 'lib'}", *script.CORE,
        work / "switch.c", "-lnx", "-lm", "-o", elf)
    run(DEVKITPRO / "tools/bin/elf2nro", elf, nro, f"--romfs={romfs}")
    keep("izdoom", nro)


OUT.mkdir(exist_ok=True)
for name, folder in EXAMPLES.items():
    run("make", "-s", "-C", SOURCES / "switch-examples" / folder)
    keep(name, next((SOURCES / "switch-examples" / folder).glob("*.nro")))
build_izdoom()
