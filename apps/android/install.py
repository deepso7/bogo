"""Copies a game to the installed app, keeps other programs aside, starts it, and fetches reports. install.sh
starts this, with ADB and ANDROID_SERIAL set, passing --check, --make-way, --install or --report first."""
import hashlib, json, os, re, struct, subprocess, sys, tarfile, time

ADB, APP = os.environ.get("ADB", "adb"), os.environ.get("APP") or "dev.bogo.app"
ACTIVITY = f"{APP}/android.app.NativeActivity"
FILES = f"/sdcard/Android/data/{APP}/files"
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
BMOD_MAGIC = 0x444F4D42
BMOD_HEADER = 0xA0
# Larger files are copied on their own, and go on where they stopped.
LARGE = 32 << 20
TRIES = 5
# Free space that must be left on the device, in bytes.
SPARE = 256 << 20
# Seconds that a running game gets to finish its save.
SAVE_TIME = 10


def stop(why):
    sys.exit(f"stopped: {why}")


def quote(text):
    return "'" + text.replace("'", "'\\''") + "'"


def shell(command, data=None):
    """What a command on the device prints. `data` is its input."""
    done = subprocess.run([ADB, "shell", "-T", command], input=data if data is not None else b"", capture_output=True)
    if done.returncode:
        raise OSError((done.stderr or done.stdout).decode(errors="replace").strip() or f"adb ended with {done.returncode}")
    return done.stdout.decode(errors="replace")


# Pack check (runs locally before anything on the device is touched)

def read_pack_const(rel_path, name):
    path = os.path.join(ROOT, rel_path)
    try:
        text = open(path).read()
    except OSError as e:
        stop(f"can't read {path}: {e}")
    m = re.search(rf"\bconst\s+{name}\s*:\s*u32\s*=\s*(\d+)\b", text)
    if not m:
        stop(f"can't find {name} in {path}")
    return int(m.group(1))


def other_version(what, found, ours):
    if found < ours:
        return f"this pack was made by an older bogo ({what} has version {found}, not {ours}): run `bogo pack` again"
    return f"this pack was made by a newer bogo ({what} has version {found}, not {ours}): update bogo"


def check_pack(game, bogo="", announce=False):
    """Checks the local pack before touching the device. When `bogo` is given, that binary judges format,
    version and hashes; otherwise pack.json and every module's 160-byte header are checked against this repo."""
    pack_dir = os.path.join(game, "pack")
    manifest_path = os.path.join(pack_dir, "pack.json")
    if not (os.path.isfile(manifest_path) and os.path.isdir(os.path.join(game, "rom"))):
        stop(f"{game} isn't what 'bogo pack EXEFS ROMFS -o {game}' writes: it needs the folders pack and rom")
    try:
        with open(manifest_path) as f:
            manifest = json.load(f)
    except (OSError, ValueError):
        stop(f"{manifest_path} isn't valid")
    if not isinstance(manifest, dict):
        stop(f"{manifest_path} isn't valid")
    target = manifest.get("target")
    if target != "android":
        stop(f"{manifest_path}: this pack is for '{target}', not android: run `bogo pack` again")
    if not (isinstance(manifest.get("details"), dict) and manifest["details"].get("title_id")):
        stop(f"{pack_dir} doesn't say which program it is")
    modules = manifest.get("modules")
    if not isinstance(modules, list) or not modules:
        stop(f"{manifest_path}: the pack has no modules")
    pack_real = os.path.realpath(pack_dir)
    paths = []
    for entry in modules:
        rel = entry.get("file") if isinstance(entry, dict) else None
        if not isinstance(rel, str) or not rel or os.path.isabs(rel):
            stop(f"{manifest_path} isn't valid")
        path = os.path.join(pack_dir, rel)
        if os.path.commonpath([pack_real, os.path.realpath(path)]) != pack_real or os.path.realpath(path) == pack_real:
            stop(f"{manifest_path}: '{rel}' leaves the pack")
        paths.append(path)
    if bogo:
        done = subprocess.run([bogo, "verify", pack_dir], capture_output=True, text=True)
        if done.returncode:
            stop((done.stderr or done.stdout).strip() or f"{bogo} verify failed")
        return
    if announce:
        print("note: APK was given without BOGO, so only pack.json and the module headers were checked against this repo's pack version", file=sys.stderr)
    expected_format = read_pack_const("pkg/pack/manifest.blood", "FORMAT")
    expected_version = read_pack_const("pkg/pack/pack.blood", "VERSION")
    fmt = manifest.get("format")
    if not isinstance(fmt, int):
        stop(f"{manifest_path} isn't valid")
    if fmt != expected_format:
        stop(f"{manifest_path}: {other_version('pack.json', fmt, expected_format)}")
    for path in paths:
        if not os.path.isfile(path):
            stop(f"{path} is missing: run `bogo pack` again")
        with open(path, "rb") as f:
            head = f.read(BMOD_HEADER)
        if len(head) < BMOD_HEADER:
            stop(f"{path} is cut off: run `bogo pack` again")
        magic, version, target_byte = struct.unpack_from("<IIB", head, 0)
        file_size, = struct.unpack_from("<Q", head, 0x10)
        if magic != BMOD_MAGIC:
            stop(f"{path} isn't a bogo module")
        if version != expected_version:
            stop(f"{path}: {other_version('a module', version, expected_version)}")
        if target_byte != 0:
            stop(f"{path}: this module isn't for android: run `bogo pack` again")
        actual = os.path.getsize(path)
        if file_size != actual:
            stop(f"{path} is cut off or damaged ({actual} bytes, header says {file_size}): run `bogo pack` again")


# Copying

def local_files(folder):
    """The size of each file, by its path below the folder."""
    out = {}
    for at, _, names in os.walk(folder):
        for name in names:
            path = os.path.join(at, name)
            out[os.path.relpath(path, folder)] = os.path.getsize(path)
    return out


def device_files(folder):
    # Not `-exec stat {} +`: Android's find gives it more names than fit, if a folder has tens of thousands.
    # Nor a pipe between the two, which would hide that find failed.
    found = shell(f"mkdir -p {quote(folder)} && cd {quote(folder)} && find . -type f -print0")
    lines = shell(f"cd {quote(folder)} && xargs -0 -r stat -c '%s %n'", found.encode()).splitlines()
    return {path[2:]: int(size) for size, path in (l.split(" ", 1) for l in lines)}


def sum_file(path):
    with open(path, "rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def names(paths):
    return b"".join(p.encode() + b"\0" for p in paths)


def device_sums(folder, paths):
    if not paths:
        return {}
    lines = shell(f"cd {quote(folder)} && xargs -0 sha256sum", names("./" + p for p in paths)).splitlines()
    return {path.strip()[2:]: digest for digest, path in (l.split(" ", 1) for l in lines)}


def find_missing(source, target, paths, there):
    """Those of `paths` that aren't the same on the device."""
    same_size = [p for p in paths if there.get(p) == os.path.getsize(os.path.join(source, p))]
    sums = device_sums(target, same_size)
    return [p for p in paths if p not in sums or sums[p] != sum_file(os.path.join(source, p))]


class Progress:
    def __init__(self, whole):
        self.whole, self.done, self.told = whole, 0, time.time()

    def add(self, count):
        self.done += count
        if time.time() - self.told >= 5:
            self.told = time.time()
            print(f"  {self.done >> 20} of {self.whole >> 20} MB", flush=True)


class Pipe:
    """A command on the device that reads what is written here."""

    def __init__(self, command, progress):
        self.process = subprocess.Popen([ADB, "shell", "-T", command], stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        self.progress = progress

    def write(self, data):
        self.process.stdin.write(data)
        self.progress.add(len(data))
        return len(data)

    def close(self):
        try:
            self.process.stdin.close()
        except BrokenPipeError:
            pass
        said = self.process.stderr.read().decode(errors="replace").strip()
        if self.process.wait():
            raise OSError(said or "the connection broke")


def copy_small(source, target, paths, progress):
    pipe = Pipe(f"tar -x -o -C {quote(target)}", progress)
    try:
        with tarfile.open(fileobj=pipe, mode="w|", format=tarfile.GNU_FORMAT) as tar:
            for path in paths:
                tar.add(os.path.join(source, path), path, recursive=False)
    finally:
        pipe.close()


def copy_large(source, target, path, there, progress):
    """Adds to what is there of `path`.part, and gives it its name once all of it is right."""
    part, size = path + ".part", os.path.getsize(os.path.join(source, path))
    done = there.get(part, 0)
    if done > size:
        shell(f"rm {quote(f'{target}/{part}')}")
        done = 0
    progress.add(done)
    if done:
        print(f"  {path}: going on after {done >> 20} MB", flush=True)
    pipe = Pipe(f"mkdir -p {quote(os.path.dirname(f'{target}/{path}'))} && cat >>{quote(f'{target}/{part}')}", progress)
    try:
        with open(os.path.join(source, path), "rb") as f:
            f.seek(done)
            while data := f.read(1 << 20):
                pipe.write(data)
    finally:
        pipe.close()
    if device_sums(target, [part])[part] != sum_file(os.path.join(source, path)):
        shell(f"rm {quote(f'{target}/{part}')}")
        raise OSError(f"{path} arrived damaged, so it is copied again")
    shell(f"mv {quote(f'{target}/{part}')} {quote(f'{target}/{path}')}")


def copy_once(source, target):
    files, there = local_files(source), device_files(target)
    wanted = set(files) | {p + ".part" for p in files if files[p] >= LARGE}
    extra = [p for p in there if p not in wanted]
    if extra:
        shell(f"cd {quote(target)} && xargs -0 rm", names("./" + p for p in extra))
    missing = find_missing(source, target, sorted(files), there)
    if not missing:
        return
    whole = sum(files[p] for p in missing)
    here = sum(there.get(p, 0) + there.get(p + ".part", 0) for p in missing)
    free = int(shell(f"df -k {quote(target)}").splitlines()[-1].split()[3]) * 1024
    if whole - here + SPARE > free:
        stop(f"the device needs {whole - here + SPARE >> 20} MB of free space, and has {free >> 20}")
    print(f"copying {len(missing)} of {len(files)} files, {whole >> 20} MB", flush=True)
    progress = Progress(whole)
    small = [p for p in missing if files[p] < LARGE]
    if small:
        copy_small(source, target, small, progress)
    for path in missing:
        if files[path] >= LARGE:
            copy_large(source, target, path, there, progress)
    if find_missing(source, target, small, device_files(target)):
        raise OSError("some files didn't arrive whole")


def copy(source, target):
    for left in reversed(range(TRIES)):
        try:
            return copy_once(source, target)
        except OSError as e:
            if not left:
                stop(f"{e}\nWhat has arrived stays. Start the same again to go on")
            print(f"  {e}. Trying again", flush=True)
            time.sleep(3)
            serial = os.environ["ANDROID_SERIAL"]
            if ":" in serial:
                subprocess.run([ADB, "connect", serial], capture_output=True)


# Which program is in the app

# What belongs to one program, beside its saves.
OWN = "pack pack.partial rom argument"


def title_in(manifest):
    try:
        return json.loads(manifest)["details"]["title_id"]
    except (ValueError, KeyError, TypeError):
        return ""


def make_place(title):
    """Leaves room for the program `title`: with its own files, if it was here before."""
    unfinished = shell(f"cat {FILES}/installing 2>/dev/null || true").strip()
    now = unfinished or title_in(shell(f"cat {FILES}/pack/pack.json 2>/dev/null || true"))
    if now == title:
        return
    if shell(f"cd {FILES} && ls -d pack rom save 2>/dev/null || true").strip():
        kept = f"others/{now or time.strftime('unnamed-%Y%m%d-%H%M%S')}"
        print(f"keeping the program that was here in {FILES}/{kept}")
        shell(f"cd {FILES} && mkdir -p {quote(kept)} && for f in {OWN} save save.*; do [ ! -e $f ] || mv $f {quote(kept)}/ || exit 1; done && rm -f installing")
    shell(f"cd {FILES} && [ ! -d others/{title} ] || {{ mv others/{title}/* . && rmdir others/{title}; }}")


def allow_incomplete():
    text = shell(f"cat {FILES}/settings.json 2>/dev/null || true")
    try:
        settings = json.loads(text or "{}")
    except ValueError:
        stop(f"{FILES}/settings.json isn't valid, so it stays as it is")
    settings["start_incomplete"] = True
    shell(f"cat >{FILES}/settings.json", json.dumps(settings).encode())


def install(game, incomplete, told_to):
    with open(f"{game}/pack/pack.json") as f:
        title = title_in(f.read())
    if not title:
        stop(f"{game}/pack doesn't say which program it is")
    if "yes" not in shell(f"[ -d {FILES} ] && echo yes || true"):
        # The app makes its own folder, the first time it starts.
        if why := reason_to_wait(told_to):
            stop(f"the app has to start once before the copy, but {why}")
        shell(f"am start -W -n {ACTIVITY}")
        time.sleep(2)
    shell(f"am force-stop {APP}")
    make_place(title)
    # The pack goes away first and comes last, so that the app never runs a program without its files.
    shell(f"cd {FILES} && echo {title} >installing && rm -rf pack && mkdir -p save")
    copy(f"{game}/rom", f"{FILES}/rom")
    copy(f"{game}/pack", f"{FILES}/pack.partial")
    shell(f"cd {FILES} && mv pack.partial pack && rm -f installing argument faults")
    if incomplete:
        allow_incomplete()
    print("installed")


# Running

def packages(text):
    return set(re.findall(r"([\w.]+)/[\w.$]+", text))


def in_front():
    """The packages of what is on the screen, or was when the device went to sleep."""
    for _ in range(6):
        # Between two apps there may be none.
        if front := packages(shell("dumpsys activity activities | grep -E '[rR]esumedActivity[=:] *ActivityRecord' || true")):
            return front
        time.sleep(0.5)
    return set()


def make_way(told_to):
    """Ends a running game. What it has saved so far reaches the disk first."""
    if not shell(f"pidof {APP} || true").strip():
        return
    if APP in in_front() and not told_to:
        stop("a game is running in bogo. Save and leave it first, or add --start to end it and lose what isn't saved")
    print("ending the game that runs in bogo", flush=True)
    # In the background the game stands still, but a save that it has asked for goes on.
    shell("input keyevent KEYCODE_HOME")
    time.sleep(1)
    saving = f"cd {FILES} 2>/dev/null && ls -d save.part save.new.* save.next save.old 2>/dev/null || true"
    for _ in range(SAVE_TIME * 5):
        left = shell(saving).split()
        if not left:
            break
        time.sleep(0.2)
    # Any other of them holds a whole save, which the next start finds.
    if "save.part" in left:
        stop(f"the game is still saving after {SAVE_TIME} seconds. Is the device's storage full?")
    shell(f"am force-stop {APP}")


def reason_to_wait(told_to):
    """Why nothing may take the device's screen now, or None. Home screens and the settings may lose it."""
    if "Awake" not in shell("dumpsys power | grep mWakefulness="):
        return "the device is asleep. Wake it and open 'bogo'"
    if told_to:
        return None
    front = in_front()
    free = packages(shell("cmd package query-activities --brief -a android.intent.action.MAIN -c android.intent.category.HOME; "
                          "cmd package query-activities --brief -a android.settings.SETTINGS"))
    others = front - free
    if front and not others:
        return None
    return f"{', '.join(sorted(others)) or 'something unknown'} is in front. Open 'bogo' when that is done, or add --start"


def report():
    return shell(f"cat {FILES}/report.txt 2>/dev/null || true")


def whole_report():
    """The report, once nothing more comes. After a crash the threads' places follow the result, until the process ends."""
    text = report()
    for _ in range(20):
        if " result: crashed" not in text:
            break
        ended = not shell(f"pidof {APP} || true").strip()
        text = report()
        if ended:
            break
        time.sleep(0.5)
    return text


def start(told_to):
    if why := reason_to_wait(told_to):
        print(f"not started: {why}")
        return
    shell(f"cd {FILES} && [ ! -f report.txt ] || mv report.txt report.old.txt")
    shell(f"am start -n {ACTIVITY}")
    told = 0
    for _ in range(40):
        time.sleep(0.5)
        lines = report().splitlines()
        ended = any(" result: " in l or " bogo: " in l for l in lines)
        if ended:
            lines = whole_report().splitlines()
        for line in lines[told:]:
            print(f"  {line}", flush=True)
        told = len(lines)
        if ended:
            break
    else:
        print("it runs. This was its first 20 seconds")
    print(f"for the whole report: apps/android/install.sh {os.environ['ANDROID_SERIAL']} --report")


def fetch_report(to):
    text = whole_report()
    if not text:
        stop("there is no report: the app hasn't run yet")
    with open(to, "w") as f:
        f.write(text)
    print(f"wrote {to}, {len(text.splitlines())} lines")


try:
    mode = sys.argv[1]
    if mode == "--report":
        if len(sys.argv) > 3 or (len(sys.argv) == 3 and sys.argv[2].startswith("-")):
            stop("--report takes at most one file name, and no other options")
        fetch_report(sys.argv[2] if len(sys.argv) == 3 else "report.txt")
    elif mode in ("--check", "--make-way", "--install"):
        if len(sys.argv) < 3:
            stop(f"{mode} needs a game folder")
        options = sys.argv[3:]
        if unknown := set(options) - {"--incomplete", "--start"}:
            stop(f"unknown option {' '.join(sorted(unknown))}")
        game = sys.argv[2].rstrip("/")
        bogo = os.environ.get("BOGO", "")
        check_pack(game, bogo, announce=(mode == "--check"))
        if mode == "--check":
            sys.exit(0)
        make_way("--start" in options)
        if mode == "--install":
            install(game, "--incomplete" in options, "--start" in options)
            start("--start" in options)
    else:
        stop(f"unknown mode {mode}")
except OSError as e:
    stop(e)
