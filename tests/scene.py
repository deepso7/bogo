"""Plays the `scene` fixture in the installed app: pictures, input, sound, and everything Android
does to an app. tests/run.sh starts this, with ADB set and the app and its packs in place.

usage: scene.py TIMES [SCREENSHOT]    TIMES to go home and back, rotate, and leave and reopen
"""
import os, re, struct, subprocess, sys, time

ADB, APP, ACTIVITY = os.environ["ADB"], "dev.bogo.app", "dev.bogo.app/android.app.NativeActivity"
FILES = f"/sdcard/Android/data/{APP}/files"
WIDTH, HEIGHT = 640, 360
RED, GREEN, BLUE, WHITE, MAGENTA, BLACK = (255, 0, 0), (0, 255, 0), (0, 0, 255), (255, 255, 255), (255, 0, 255), (0, 0, 0)
PATIENCE = 60


class Failure(Exception):
    pass


def adb(*args, raw=False):
    out = subprocess.run([ADB, *args], stdin=subprocess.DEVNULL, capture_output=True).stdout
    return out if raw else out.decode(errors="replace")


def shell(command):
    return adb("shell", command)


def log():
    lines = adb("logcat", "-d", "-v", "raw", "-T", since, "-s", "bogo:V").splitlines()
    return [l for l in lines if not l.startswith("---------")]


def wait(what, check):
    end = time.time() + PATIENCE
    while time.time() < end:
        found = check()
        if found:
            return found
        time.sleep(0.2)
    raise Failure(f"no {what} after {PATIENCE} seconds. The log:\n" + "\n".join(log()[-12:]))


def wait_line(pattern, count=1):
    """The numbers in the `count`th line that matches."""
    def check():
        lines = log()
        for l in lines:
            if l.startswith("failed at line") or l.startswith("crash:"):
                raise Failure("\n".join(lines[-40:]))
        matches = [m for m in (re.search(pattern, l) for l in lines) if m]
        return len(matches) >= count and matches[count - 1]
    m = wait(f"line {count} like '{pattern}'", check)
    return [int(g) for g in m.groups()]


class Screen:
    def __init__(self):
        data = adb("exec-out", "screencap", raw=True)
        self.width, self.height = struct.unpack("<II", data[:8])
        self.pixels = data[len(data) - self.width * self.height * 4:]
        # How the app places the picture.
        self.scale = min(self.width / WIDTH, self.height / HEIGHT)
        self.left = (self.width - WIDTH * self.scale) / 2
        self.top = (self.height - HEIGHT * self.scale) / 2

    def at(self, x, y):
        """The middle of the picture's pixel (x, y), on the screen."""
        return int(self.left + (x + 0.5) * self.scale), int(self.top + (y + 0.5) * self.scale)

    def color(self, x, y):
        x, y = self.at(x, y)
        i = (y * self.width + x) * 4
        return tuple(self.pixels[i:i + 3]) if 0 <= x < self.width and 0 <= y < self.height else None

    def shows(self, x, y, color):
        got = self.color(x, y)
        return got is not None and all(abs(a - b) <= 6 for a, b in zip(got, color))

    def is_marked(self, x, y):
        """The four corners, black on both sides, and the lantern's dot at (x, y)."""
        bars = self.left < 8 or self.shows(-4, 180, BLACK) and self.shows(WIDTH + 3, 180, BLACK)
        return (bars and self.width > self.height and self.shows(10, 10, RED) and self.shows(629, 10, GREEN)
                and self.shows(10, 349, BLUE) and self.shows(629, 349, WHITE) and self.shows(x, y, MAGENTA))


def wait_picture(x, y):
    return wait(f"picture with the lantern at {x}, {y}", lambda: (s := Screen()).is_marked(x, y) and s)


def pid():
    return shell(f"pidof {APP}").strip()


def open_app():
    shell(f"am start -W -n {ACTIVITY}")


def is_focused():
    return ACTIVITY in shell("dumpsys window | grep mCurrentFocus")


def start(argument):
    global since
    shell(f"am force-stop {APP}; rm -rf {FILES}/pack; cp -r {FILES}/packs/scene {FILES}/pack; echo {argument} >{FILES}/argument")
    since = shell("date +'%m-%d %H:%M:%S.%3N'").strip()
    open_app()
    wait("focus", is_focused)


def orientation():
    return re.search(r"mCurrentOrientation=(\d)", shell("dumpsys display")).group(1)


def turn_display():
    """Turns an emulator until the app has to turn too, which it does for every other quarter."""
    before = orientation()
    for _ in range(4):
        adb("emu", "rotate")
        end = time.time() + 15
        while time.time() < end:
            if orientation() != before:
                return True
            time.sleep(0.3)
    return False


def test_input(gamepad):
    wait_line("scene: ready 220 180")
    s = wait_picture(220, 180)
    shell("input keyevent KEYCODE_DPAD_RIGHT")
    wait_line("scene: right 420 180")
    s = wait_picture(420, 180)
    if s.shows(220, 180, MAGENTA):
        raise Failure("the lantern is still where it was")
    shell("input gamepad keyevent KEYCODE_BUTTON_A")
    wait_line("scene: a 420 100")
    s = wait_picture(420, 100)
    x, y = s.at(150, 60)
    shell(f"input swipe {x} {y} {x} {y} 300")
    seen = wait_line(r"scene: touch (-?\d+) (-?\d+)")
    if abs(seen[0] - 150) > 1 or abs(seen[1] - 60) > 1:
        raise Failure(f"a touch at 150, 60 arrived at {seen}")
    wait_picture(*seen)
    if gamepad:
        subprocess.Popen([ADB, "shell", "uinput", "/data/local/tmp/bogo-gamepad.json"], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        wait_line(r"scene: triggers (\d+) (\d+)")
    return seen


def test_life(times, place):
    wait_line("scene: ready to pause", 1)
    process = pid()
    for i in range(times):
        shell("input keyevent KEYCODE_HOME")
        wait("home screen", lambda: not is_focused())
        time.sleep(1.5)
        open_app()
        wait_line(r"scene: paused, and saw (\d+) (\d+)", i + 1)
        wait("focus", is_focused)
    wait_picture(*place)
    print(f"scene: went home and back {times} times")

    if turn_display():
        for _ in range(times - 1):
            if not turn_display():
                raise Failure("the display stopped turning")
            wait_picture(*place)
        print(f"scene: rotated {times} times")
    else:
        print("scene: this device can't be rotated by a script")

    size = re.search(r"Physical size: (\d+)x(\d+)", shell("wm size")).groups()
    try:
        for width, height in [(1080, 1440), (1080, 1920)]:
            shell(f"wm size {width}x{height}")
            wait("new size", lambda: Screen().width == height)
            s = wait_picture(*place)
    finally:
        shell("wm size reset")
    wait("old size", lambda: Screen().width == max(map(int, size)))
    wait_picture(*place)
    shell("cmd statusbar expand-notifications")
    wait("loss of focus", lambda: not is_focused())
    shell("cmd statusbar collapse")
    wait("focus", is_focused)
    shell(f"am send-trim-memory {APP} RUNNING_CRITICAL")
    if pid() != process:
        raise Failure("the process was replaced")
    shell("input keyevent KEYCODE_BUTTON_START")
    wait_line("result: returned 0")
    wait("end of the process", lambda: pid() != process)


def test_leaving(times):
    start(0)
    for i in range(times):
        wait("sound", lambda: sum("sound: opened" in l for l in log()) > i)
        wait("focus", is_focused)
        old = pid()
        # Reopened while the old activity is still going away.
        shell(f"input keyevent KEYCODE_BACK; sleep 0.{i % 9 + 1}; am start -n {ACTIVITY}")
        wait("new process", lambda: pid() not in ("", old))
        wait_line("result: closed", i + 1)
    print(f"scene: left and reopened {times} times")


def crashes():
    """How often Android saw the app crash, die of a signal or hang."""
    return len(re.findall(r"reason=(?:2|4|5|6) \(", shell(f"dumpsys activity exit-info {APP}")))


def main():
    times = int(sys.argv[1])
    # Android's notice about full screen covers the first app that uses it.
    notice = shell("settings get secure immersive_mode_confirmations").strip()
    shell("settings put secure immersive_mode_confirmations confirmed")
    turning = shell("settings get system accelerometer_rotation").strip()
    shell("settings put system accelerometer_rotation 1")
    adb("push", os.path.join(os.path.dirname(__file__), "gamepad.json"), "/data/local/tmp/bogo-gamepad.json")
    gamepad = "uinput" in shell("ls /system/bin/uinput") and "Permission" not in shell("ls -l /dev/uinput")
    if not gamepad:
        print("scene: no virtual gamepad on this device, so sticks and triggers aren't tested")
    before = crashes()
    try:
        start(2 if gamepad else 1)
        place = test_input(gamepad)
        test_life(times, place)
        for l in log():
            if "frames" in l or "gaps" in l:
                print(l)
        test_leaving(times)
        if len(sys.argv) > 2:
            wait("sound", lambda: sum("sound: opened" in l for l in log()) > times)
            wait("focus", is_focused)
            # Gathers a few lights first.
            s = Screen()
            for x, y in [(120, 60), (520, 60), (520, 150), (120, 150), (330, 90)]:
                (ax, ay) = s.at(x, y)
                shell(f"input swipe {ax} {ay} {ax} {ay} 1500")
            with open(sys.argv[2], "wb") as f:
                f.write(adb("exec-out", "screencap", "-p", raw=True))
        if crashes() != before:
            raise Failure("Android recorded a crash:\n" + shell(f"dumpsys activity exit-info {APP} | grep reason=")[:600])
    finally:
        shell(f"am force-stop {APP}; rm /data/local/tmp/bogo-gamepad.json; wm user-rotation free; settings put system accelerometer_rotation {turning}")
        shell("settings delete secure immersive_mode_confirmations" if notice == "null" else f"settings put secure immersive_mode_confirmations {notice}")


since = ""
try:
    main()
except Failure as f:
    print(f"scene: {f}")
    sys.exit(1)
