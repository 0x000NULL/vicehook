#!/usr/bin/env python3
"""Checks a plugin in a game that is already running, through ViceHook's control pipe. No reboot between checks.

    python tools/live.py pipe LINE
    python tools/live.py run MODS PART [--plugin ViceHookTest] [--asi FILE ...] [--out DIR] [--minutes 10] [--pid PID]
                             [--specs DIR]
    python tools/live.py selftest

The game runs with ViceHook.ini [pipe] on = 1 and a test plugin (ViceHookTest.asi, or ViceMenu.asi) whose word file
says "hold": it waits in the world and checks nothing. `run` copies each --asi into MODS (plugins load from copies,
so the files are free to overwrite), writes PART to the plugin's word file (MODS/<plugin>.selftest), sends "reload"
through the pipe, and reads the part's lines from MODS/ViceHook.log until "selftest: done". On the way it answers what
the part asks of a run script, as the boot-per-run script does:

    selftest: picture NAME overlay|frame   "overlayshot" or "frameshot" through the pipe, the PNG moved to OUT/shots
    selftest: picture NAME window          PrintWindow of the game's window (--pid, or the larp or victory process)
    selftest: press NAME KEYS              "key KEYS" through the pipe
    selftest: pipeask NAME LINE            LINE through the pipe, the answer in MODS/shots/NAME.txt
    selftest: fixedpic NAME [KIND] [S]     a picture (KIND window, the default, or frame or overlay) from one fixed
                                           camera: the part's first fixedpic makes a scripted camera 3 m behind the
                                           player and 8 m up, looking at where the player stood, and the part's end
                                           takes it away, so "before" and "after" show the same view. Before each
                                           picture a pad press (LB) keeps the HUD up, then it waits S seconds (2
                                           unless given) for the change to show: exposure eases in over 1 to 2 s
    selftest: pausepic NAME                the pause menu opened with the pad (START through the pipe, up to 5 tries,
                                           told open by its list's panel), a window picture, then closed again: the
                                           pause menu holds the scripts, so a part can't do these steps itself

and then writes MODS/shots/NAME.done. Once the part is done, tools/shotcheck.py compares the pictures with their
specs (--specs, default tests/shots) and each "shot PASS|FAIL" line counts as a check of the part: a picture that
fails its spec, never came or has no spec fails the part. With --pid it stops when the game ends ("GAME ENDED"). The part "crash" ends
the game on purpose: it passes when the game ended and a new MODS/ViceHook-crash.txt names vh-crash.asi. Afterwards the word file says "hold" again, so a later reload runs nothing. It
prints the PASS and FAIL lines and one summary line, and exits 0 only when the part said done with no FAIL.

`pipe` sends one console line and prints the JSON answer, {"ok":true,"lines":[...]}.

`selftest` runs `run` against a stand-in for the game (a pipe server and a log written by this script).
"""
import argparse
import contextlib
import ctypes
import io
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import threading
import time
import zlib

PIPE = "ViceHook"
ASK_PICTURE = re.compile(r"selftest: picture (\S+) (overlay|window|frame)\s*$")
ASK_PRESS = re.compile(r"selftest: press (\S+) (.+?)\s*$")
ASK_PIPE = re.compile(r"selftest: pipeask (\S+) (.+?)\s*$")
ASK_PAUSE = re.compile(r"selftest: pausepic (\S+)\s*$")
ASK_FIXED = re.compile(r"selftest: fixedpic (\S+)(?: (window|frame|overlay))?(?: (\d+(?:\.\d+)?))?\s*$")
CHECK = re.compile(r"(?:selftest|live|shot) (PASS|FAIL)\b")
DONE = re.compile(r"selftest: done")
HOLD = re.compile(r"selftest: hold: in the world")
RELOADED = re.compile(r"plugins unloaded|Plugins reloaded")
SPECS = os.path.join(os.path.dirname(os.path.abspath(__file__)), os.pardir, "tests", "shots")


def shot_lines(shots, specs):
    """tools/shotcheck.py's lines for the pictures in SHOTS, one "shot PASS|FAIL" line per region."""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    try:
        import shotcheck
    except ImportError:
        return ["live FAIL [strict]: shot check: tools/shotcheck.py is not beside live.py"]
    if not os.path.isdir(specs):
        return ["live FAIL [strict]: shot check: no specs folder %s" % specs]
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf):
        shotcheck.run(shots, specs)
    return buf.getvalue().splitlines()


def pipe_send(line, timeout=120.0, name=PIPE):
    """One line out, one line back. Waits up to 10 s for the pipe while another client has it."""
    path = r"\\.\pipe" + "\\" + name
    t0 = time.time()
    while True:
        try:
            f = open(path, "r+b", buffering=0)
            break
        except OSError as e:
            if time.time() - t0 > 10:
                return "pipe: %s" % e
            time.sleep(0.1)
    got = {}

    def read():
        buf = b""
        try:
            while not buf.endswith(b"\n"):
                c = f.read(4096)
                if not c:
                    break
                buf += c
        except OSError as e:
            got["err"] = str(e)
        got["line"] = buf.decode("utf-8", "replace").strip()

    try:
        f.write((line + "\n").encode("utf-8"))
        th = threading.Thread(target=read, daemon=True)
        th.start()
        th.join(timeout)
        if th.is_alive():
            return "pipe: no answer within %d s" % timeout
        return got.get("line") or "pipe: %s" % got.get("err", "closed with no answer")
    finally:
        try:
            f.close()
        except OSError:
            pass


class LogTail:
    """Whole new lines of a growing file, from its end at the time this was made."""

    def __init__(self, path):
        self.path = path
        self.pos = os.path.getsize(path) if os.path.exists(path) else 0

    def lines(self):
        if not os.path.exists(self.path):
            return []
        with open(self.path, "rb") as f:
            f.seek(0, 2)
            if f.tell() < self.pos:
                self.pos = 0
            f.seek(self.pos)
            data = f.read()
        cut = data.rfind(b"\n")
        if cut < 0:
            return []
        self.pos += cut + 1
        return data[:cut].decode("utf-8", "replace").splitlines()


def alive(pid):
    """False once process PID has ended (or never was); True when it runs or PID is 0 (not watched)."""
    if not pid:
        return True
    k = ctypes.windll.kernel32
    k.OpenProcess.restype = ctypes.c_void_p
    h = k.OpenProcess(0x00100000, False, pid)  # SYNCHRONIZE
    if not h:
        return False
    # Signalled once it ended. Not GetExitCodeProcess: a process can end with code 259, which reads as STILL_ACTIVE
    ended = k.WaitForSingleObject(ctypes.c_void_p(h), 0) == 0
    k.CloseHandle(ctypes.c_void_p(h))
    return not ended


# ---- window pictures (PrintWindow; never a screen capture)
def write_png(path, w, h, rows):
    """rows: bytes of h rows, each w RGBA pixels."""
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
    raw = b"".join(b"\0" + rows[y * w * 4:(y + 1) * w * 4] for y in range(h))
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


def pause_open(path):
    """Whether a window picture shows the pause menu: its list's panel, #20202D, fills the left of the picture below
    the rows (larp, 1.0.2.1)."""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    from shotcheck import read_png
    w, h, rows = read_png(path)
    n = near = 0
    for y in range(int(0.70 * h), int(0.93 * h), 4):
        for x in range(int(0.05 * w), int(0.25 * w), 4):
            r, g, b = rows[y][x][:3]
            n += 1
            near += abs(r - 0x20) <= 20 and abs(g - 0x20) <= 20 and abs(b - 0x2D) <= 20
    return n > 0 and near / n >= 0.8


def pause_picture(pid, png, pipe=PIPE):
    """The pause menu open, PNG a window picture of it, then closed. Says how it went."""
    probe = png + ".probe.png"
    pipe_send("pad CONNECT", name=pipe)
    for tries in range(1, 6):
        pipe_send("pad START 500", name=pipe)
        time.sleep(3)
        if window_picture(pid, probe) and pause_open(probe):
            time.sleep(1.5)  # the list fades in
            window_picture(pid, png)
            os.remove(probe)
            pipe_send("pad START 500", name=pipe)
            time.sleep(2)
            return "open after %d presses, picture taken, closed" % tries
    if os.path.exists(probe):
        os.remove(probe)
    return "not open after 5 presses"


def game_pid():
    for exe in ("larp.exe", "victory.exe"):
        out = subprocess.run(["tasklist", "/FI", "IMAGENAME eq " + exe, "/FO", "CSV", "/NH"], capture_output=True,
                             text=True).stdout
        m = re.search(r'^"[^"]+","(\d+)"', out, re.M)
        if m:
            return int(m.group(1))
    return 0


def window_picture(pid, path):
    """The process's largest visible window that is not ViceHook's overlay or a console, by PrintWindow. False when
    there is none. Up to 6 tries when the picture comes back nearly all black (PrintWindow got no frame)."""
    from ctypes import wintypes
    u, g = ctypes.windll.user32, ctypes.windll.gdi32
    u.SetProcessDPIAware()
    best = [0, 0]
    proc = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)

    def each(h, _):
        p = wintypes.DWORD()
        u.GetWindowThreadProcessId(h, ctypes.byref(p))
        if p.value != pid or not u.IsWindowVisible(h):
            return True
        cls = ctypes.create_unicode_buffer(256)
        u.GetClassNameW(h, cls, 256)
        if cls.value in ("ViceHookOverlay", "ConsoleWindowClass"):
            return True
        r = wintypes.RECT()
        u.GetClientRect(h, ctypes.byref(r))
        area = (r.right - r.left) * (r.bottom - r.top)
        if area > best[1]:
            best[:] = [h, area]
        return True

    u.EnumWindows(proc(each), 0)
    h = best[0]
    if not h:
        return False
    r = wintypes.RECT()
    u.GetClientRect(h, ctypes.byref(r))
    w, ht = r.right - r.left, r.bottom - r.top
    for _ in range(6):
        wdc = u.GetDC(h)
        dc = g.CreateCompatibleDC(wdc)
        bmp = g.CreateCompatibleBitmap(wdc, w, ht)
        old = g.SelectObject(dc, bmp)
        u.PrintWindow(h, dc, 3)
        bi = struct.pack("<IiiHHIIiiII", 40, w, -ht, 1, 32, 0, 0, 0, 0, 0, 0)
        buf = ctypes.create_string_buffer(w * ht * 4)
        g.GetDIBits(dc, bmp, 0, ht, buf, ctypes.c_char_p(bi), 0)
        g.SelectObject(dc, old)
        g.DeleteObject(bmp)
        g.DeleteDC(dc)
        u.ReleaseDC(h, wdc)
        px = bytearray(buf.raw)
        px[0::4], px[2::4] = px[2::4], px[0::4]  # BGRA to RGBA
        px[3::4] = b"\xff" * (w * ht)
        write_png(path, w, ht, bytes(px))
        samples = [px[((y * ht // 27) * w + x * w // 48) * 4:][:3] for y in range(27) for x in range(48)]
        if sum(1 for s in samples if sum(s) < 20) / len(samples) < 0.9:
            break
        time.sleep(0.5)
    return True


# ---- run a part
class FixedCamera:
    """The one scripted camera of a part's fixedpic pictures, through console lines on the pipe."""
    FIRST_WAIT = 4.0  # the session's first scripted camera still showed black after 1.5 s (T1, 2026-12-17)

    def __init__(self, pipe):
        self.pipe, self.cam = pipe, None

    def line(self, text):
        a = pipe_send(text, name=self.pipe)
        if '"ok":true' not in a:
            raise RuntimeError("%s -> %s" % (text, a))
        m = re.search(r'"\$\d+ = ([^"]*)"', a)
        return m.group(1) if m else ""

    def vector(self, text):
        v = [float(x) for x in re.findall(r"-?\d+(?:\.\d+)?", self.line(text))]
        if len(v) != 3:
            raise RuntimeError("%s gave no vector" % text)
        return v

    def up(self):
        """Makes the camera at the part's first fixedpic; later ones keep it. Says what it did."""
        if self.cam:
            return "the camera kept"
        self.line("pad CONNECT")
        at, fw = self.vector("GET_ENTITY_COORDS me false"), self.vector("GET_ENTITY_FORWARD_VECTOR me")
        # 3 m behind, as ViceMenu's pictures, and above roofs and trees: in a wall or a trunk it shows black or bark
        pos = (at[0] - fw[0] * 3, at[1] - fw[1] * 3, at[2] + 8.2)
        cam = self.line('CREATE_CAMERA_WITH_PARAMS "DEFAULT_SCRIPTED_CAMERA" %.2f %.2f %.2f 0 0 0 50 true 2' % pos)
        if not re.fullmatch(r"\d+|0x[0-9A-Fa-f]+", cam) or cam in ("0", "-1"):
            raise RuntimeError("no camera: CREATE_CAMERA_WITH_PARAMS gave %r" % cam)
        self.cam = cam
        self.line("POINT_CAM_AT_COORD %s %.2f %.2f %.2f" % (cam, at[0], at[1], at[2]))
        self.line("RENDER_SCRIPT_CAMS true false 0 true false 0")
        time.sleep(self.FIRST_WAIT)
        return "camera %s made at %.1f %.1f %.1f" % ((cam,) + pos)

    def down(self):
        if self.cam:
            cam, self.cam = self.cam, None
            self.line("RENDER_SCRIPT_CAMS false false 0 true false 0")
            self.line("DESTROY_CAM %s false" % cam)


def take_picture(kind, png, mods, pid, pipe):
    """A window picture (PrintWindow) or ViceHook's frame or overlay picture moved to PNG. Says how it went."""
    if kind == "window":
        return "taken" if window_picture(pid or game_pid(), png) else "no window"
    src = os.path.join(mods, "ViceFrame.png" if kind == "frame" else "ViceOverlay.png")
    if os.path.exists(src):
        os.remove(src)
    a = pipe_send("frameshot" if kind == "frame" else "overlayshot", name=pipe)
    for _ in range(50):
        if os.path.exists(src):
            break
        time.sleep(0.1)
    time.sleep(0.3)  # written in full
    if os.path.exists(src):
        shutil.move(src, png)
    return a


def run_part(mods, part, plugin="ViceHookTest", asi=(), out=None, minutes=10.0, pid=0, pipe=PIPE, say=print,
             specs=SPECS):
    """Reloads the plugins with PART in the plugin's word file and answers its asks, then checks the pictures against
    SPECS. Returns a dict: verdict (PASS, FAIL, NO DONE LINE or RELOAD FAILED), passes, fails, lines, asks, seconds,
    out."""
    t0 = time.time()
    out = out or os.path.join(mods, "live-results", time.strftime("%Y%m%d-%H%M%S-") + re.sub(r"[^\w-]", "_", part))
    shots = os.path.join(out, "shots")
    os.makedirs(shots, exist_ok=True)
    asks_dir = os.path.join(mods, "shots")
    os.makedirs(asks_dir, exist_ok=True)
    for f in os.listdir(asks_dir):
        if f.endswith(".done") or f.endswith(".txt"):
            os.remove(os.path.join(asks_dir, f))
    for a in asi:
        shutil.copy2(a, mods)
    tail = LogTail(os.path.join(mods, "ViceHook.log"))
    word = os.path.join(mods, plugin + ".selftest")
    res = {"verdict": "", "passes": 0, "fails": 0, "lines": [], "asks": [], "seconds": 0.0, "out": out}
    camera = FixedCamera(pipe)
    with open(word, "w") as f:
        f.write(part)
    try:
        ans = pipe_send("reload", name=pipe)
        if '"ok":true' not in ans:
            res["verdict"] = "RELOAD FAILED"
            res["asks"].append("reload -> " + ans)
            return res
        loaded = done = ended = False
        log = open(os.path.join(out, "log.txt"), "w", encoding="utf-8")
        while not done and not ended and time.time() - t0 < minutes * 60:
            time.sleep(0.1)
            if not alive(pid):
                ended = True  # the lines it wrote last are still read below
            for line in tail.lines():
                log.write(line + "\n")
                if RELOADED.search(line):
                    loaded = True
                if not loaded:  # the last part's unload handler check comes before the reload
                    continue
                if "selftest" in line:
                    res["lines"].append(line)
                m = ASK_PICTURE.search(line)
                if m:
                    name, kind = m.groups()
                    png = os.path.join(shots, name + ".png")
                    res["asks"].append("picture %s %s -> %s" % (name, kind, take_picture(kind, png, mods, pid, pipe)))
                    if os.path.exists(png):  # only a picture that came is answered: the check then fails by itself
                        open(os.path.join(asks_dir, name + ".done"), "w").close()
                    else:
                        open(os.path.join(shots, name + ".missing"), "w").close()
                    continue
                m = ASK_FIXED.search(line)
                if m:
                    name, kind, wait = m.group(1), m.group(2) or "window", float(m.group(3) or 2)
                    png = os.path.join(shots, name + ".png")
                    try:
                        how = camera.up()
                        camera.line("pad LB 100")  # the game's idle camera hides the HUD once the player stands still
                        time.sleep(wait)
                        how += "; " + take_picture(kind, png, mods, pid, pipe)
                    except (RuntimeError, OSError) as e:
                        how = "failed: %s" % e
                    res["asks"].append("fixedpic %s %s -> %s" % (name, kind, how))
                    if os.path.exists(png):
                        open(os.path.join(asks_dir, name + ".done"), "w").close()
                    else:
                        open(os.path.join(shots, name + ".missing"), "w").close()
                    continue
                m = ASK_PAUSE.search(line)
                if m:
                    png = os.path.join(shots, m.group(1) + ".png")
                    a = pause_picture(pid or game_pid(), png, pipe)
                    res["asks"].append("pausepic %s -> %s" % (m.group(1), a))
                    if os.path.exists(png):
                        open(os.path.join(asks_dir, m.group(1) + ".done"), "w").close()
                    else:
                        open(os.path.join(shots, m.group(1) + ".missing"), "w").close()
                    continue
                m = ASK_PRESS.search(line)
                if m:
                    a = pipe_send("key " + m.group(2), name=pipe)
                    res["asks"].append("press %s key %s -> %s" % (m.group(1), m.group(2), a))
                    open(os.path.join(asks_dir, m.group(1) + ".done"), "w").close()
                    continue
                m = ASK_PIPE.search(line)
                if m:
                    a = pipe_send(m.group(2), name=pipe)
                    with open(os.path.join(asks_dir, m.group(1) + ".txt"), "w") as f:
                        f.write(a)
                    res["asks"].append("pipeask %s %s -> %s" % (m.group(1), m.group(2), a))
                    open(os.path.join(asks_dir, m.group(1) + ".done"), "w").close()
                    continue
                # "hold" ends only a run of the part hold: with two test plugins, the other one says it too
                if DONE.search(line) or (part == "hold" and HOLD.search(line)):
                    done = True
        log.close()
        if part.split()[0:1] == ["crash"]:
            # The crash part ends the game on purpose (vh-crash.asi): the check is the crash report it leaves
            report = os.path.join(mods, "ViceHook-crash.txt")
            fresh = os.path.exists(report) and os.path.getmtime(report) >= t0 - 1
            text = open(report, encoding="utf-8", errors="replace").read() if fresh else ""
            ok = ended and "vh-crash.asi" in text
            res["lines"].append("live %s [strict]: crash: the game ended and ViceHook-crash.txt names vh-crash.asi (%s)" % (
                "PASS" if ok else "FAIL", "game ended, report written" if ok else
                "game %s, report %s" % ("ended" if ended else "still running", "written" if fresh else "missing")))
            if fresh:
                shutil.copy2(report, out)
            done = True
        if os.listdir(shots):  # the pictures count as checks: a part whose pictures fail is not a pass
            shot = shot_lines(shots, specs)
            res["lines"] += shot
            with open(os.path.join(out, "shotcheck.txt"), "w", encoding="utf-8") as f:
                f.write("\n".join(shot + [""]))
        res["passes"] = sum(1 for l in res["lines"] if CHECK.search(l) and "PASS" in CHECK.search(l).group(0))
        res["fails"] = sum(1 for l in res["lines"] if CHECK.search(l) and "FAIL" in CHECK.search(l).group(0))
        res["verdict"] = ("GAME ENDED" if ended and not done else "NO DONE LINE" if not done else
                          "FAIL" if res["fails"] else "PASS")
        res["ended"] = ended
        return res
    finally:
        try:
            camera.down()  # the player's own camera back, whatever happened
        except (RuntimeError, OSError) as e:
            res["asks"].append("fixedpic camera not taken away: %s" % e)
        with open(word, "w") as f:  # a later reload runs nothing
            f.write("hold")
        res["seconds"] = time.time() - t0
        with open(os.path.join(out, "lines.txt"), "w", encoding="utf-8") as f:
            f.write("\n".join(res["lines"] + [""]))
        with open(os.path.join(out, "asks.txt"), "w", encoding="utf-8") as f:
            f.write("\n".join(res["asks"] + [""]))
        with open(os.path.join(out, "result.json"), "w", encoding="utf-8") as f:
            json.dump(dict(res, part=part, plugin=plugin), f, indent=1)


def summary(res, part):
    return "live: %s part %s: %d PASS, %d FAIL, %d asks answered; %.1f s from reload to done; results %s" % (
        res["verdict"], part, res["passes"], res["fails"], len(res["asks"]), res["seconds"], res["out"])


# ---- the stand-in for the game, for selftest
class FakeGame:
    """A pipe server and a ViceHook.log. On "reload" it plays SCRIPT: log lines, and "ask" steps that wait for the
    answer (the .done file, and for pictures the shot command first). Records every pipe line it got."""
    GENERIC_READ_WRITE = 3

    def __init__(self, mods, name, script):
        self.mods, self.name, self.script, self.got = mods, name, script, []
        self.log = os.path.join(mods, "ViceHook.log")
        with open(self.log, "a") as f:
            f.write("ViceHook started\nselftest: hold: in the world, no checks\n")
        self.stop = False
        self.ready = threading.Event()
        threading.Thread(target=self.serve, daemon=True).start()
        self.ready.wait(5)

    def write(self, line):
        with open(self.log, "a") as f:
            f.write(line + "\n")

    def play(self):
        self.write("selftest PASS [strict]: the last part's unload check (before the reload: not counted)")
        self.write("plugins unloaded (1), loading them again")
        for step in self.script:
            if isinstance(step, str):
                self.write(step)
                continue
            kind, name = step
            self.write("selftest: %s %s" % (kind, name))
            done = os.path.join(self.mods, "shots", name.split()[0] + ".done")
            for _ in range(100):
                try:  # as the plugins do (DeleteFileW until it works): the run script may still hold it open
                    os.remove(done)
                    break
                except OSError:
                    time.sleep(0.05)

    def answer(self, line):
        self.got.append(line)
        if line == "reload":
            threading.Thread(target=self.play, daemon=True).start()
        elif line == "overlayshot":
            write_png(os.path.join(self.mods, "ViceOverlay.png"), 2, 2, b"\xff\x00\x00\xff" * 4)
        elif line == "GET_ENTITY_COORDS me false":
            return '{"ok":true,"lines":["$1 = (100.00, -200.00, 10.00)"]}'
        elif line == "GET_ENTITY_FORWARD_VECTOR me":
            return '{"ok":true,"lines":["$2 = (0.00, 1.00, 0.00)"]}'
        elif line.startswith("CREATE_CAMERA_WITH_PARAMS"):
            return '{"ok":true,"lines":["$3 = 77"]}'
        return '{"ok":true,"lines":["%s"]}' % line

    def serve(self):
        k = ctypes.windll.kernel32
        k.CreateNamedPipeW.restype = ctypes.c_void_p
        while not self.stop:
            h = k.CreateNamedPipeW(r"\\.\pipe" + "\\" + self.name, 3, 0, 1, 65536, 65536, 0, None)
            self.ready.set()
            if not h or h == ctypes.c_void_p(-1).value:
                return
            k.ConnectNamedPipe(ctypes.c_void_p(h), None)
            buf = b""
            chunk = ctypes.create_string_buffer(4096)
            n = ctypes.c_ulong()
            while k.ReadFile(ctypes.c_void_p(h), chunk, 4096, ctypes.byref(n), None) and n.value:
                buf += chunk.raw[:n.value]
                while b"\n" in buf:
                    line, buf = buf.split(b"\n", 1)
                    reply = (self.answer(line.decode().strip()) + "\n").encode()
                    w = ctypes.c_ulong()
                    k.WriteFile(ctypes.c_void_p(h), reply, len(reply), ctypes.byref(w), None)
            k.DisconnectNamedPipe(ctypes.c_void_p(h))
            k.CloseHandle(ctypes.c_void_p(h))


def selftest():
    if os.name != "nt":
        print("live selftest: skipped (Windows named pipes)")
        return 0
    fails = []

    def expect(what, ok, detail=""):
        print("%s: %s%s" % ("PASS" if ok else "FAIL", what, " (%s)" % detail if detail else ""))
        if not ok:
            fails.append(what)

    with tempfile.TemporaryDirectory() as tmp:
        # pausepic tells the pause menu by its list's panel: a picture with it, and a scene without it
        w, h = 64, 36
        panel = bytes([0x21, 0x21, 0x2E, 255]) * (w * h)
        scene = bytes([150, 120, 90, 255]) * (w * h)
        write_png(os.path.join(tmp, "panel.png"), w, h, panel)
        write_png(os.path.join(tmp, "scene.png"), w, h, scene)
        expect("pausepic: the pause list's panel is told open, a scene is not",
               pause_open(os.path.join(tmp, "panel.png")) and not pause_open(os.path.join(tmp, "scene.png")))
        mods = os.path.join(tmp, "mods")
        os.makedirs(os.path.join(mods, "shots"))
        specs = os.path.join(tmp, "specs")
        os.makedirs(specs)
        for shot, expect_ in (("box", "drawn"), ("dark", "empty"), ("cam-before", "drawn"), ("cam-after", "drawn")):
            with open(os.path.join(specs, shot + ".json"), "w") as f:
                json.dump({"kind": "overlay", "regions": [{"box": [0, 0, 1, 1], "expect": expect_}]}, f)
        name = "ViceHookLiveTest%d" % os.getpid()
        script = [
            "selftest: player ped found, checking in 15 s",
            "selftest: hold: in the world, no checks (another test plugin)",
            ("picture", "box overlay"),
            ("press", "menu F4"),
            ("pipeask", "coords GET_ENTITY_COORDS me false"),
            "selftest PASS [strict]: one",
            "selftest PASS [accepted: a reason]: two",
            "selftest: done (part): 2 PASS (1 accepted), 0 FAIL",
        ]
        game = FakeGame(mods, name, script)
        plugin_file = os.path.join(tmp, "MyTest.asi")
        with open(plugin_file, "wb") as f:
            f.write(b"new build")
        res = run_part(mods, "box", plugin="MyTest", asi=[plugin_file], out=os.path.join(tmp, "r1"), minutes=0.5,
                       pipe=name, specs=specs)
        expect("a part runs to its done line", res["verdict"] == "PASS", summary(res, "box"))
        expect("only the part's own checks count, and its picture's", res["passes"] == 3 and res["fails"] == 0,
               summary(res, "box"))
        expect("the pipe got reload, overlayshot, the key and the asked line",
               game.got == ["reload", "overlayshot", "key F4", "GET_ENTITY_COORDS me false"], repr(game.got))
        expect("the overlay picture is in the results", os.path.exists(os.path.join(tmp, "r1", "shots", "box.png")))
        with open(os.path.join(mods, "shots", "coords.txt")) as f:
            expect("the pipe ask's answer is written for the part", "$1 = (100.00, -200.00, 10.00)" in f.read())
        expect("the plugin under test was copied in", open(os.path.join(mods, "MyTest.asi"), "rb").read() == b"new build")
        expect("the word file says hold afterwards", open(os.path.join(mods, "MyTest.selftest")).read() == "hold")

        # the part's own checks pass but its picture fails the spec (drawn where it should be empty): not a pass
        game.script = [("picture", "dark overlay"), "selftest PASS [strict]: dark",
                       "selftest: done (part): 1 PASS (0 accepted), 0 FAIL"]
        res = run_part(mods, "dark", plugin="MyTest", out=os.path.join(tmp, "r7"), minutes=0.5, pipe=name, specs=specs)
        expect("a picture that fails its spec fails the part", res["verdict"] == "FAIL" and res["fails"] == 1 and
               os.path.exists(os.path.join(tmp, "r7", "shotcheck.txt")), summary(res, "dark"))

        # fixedpic: one camera for before and after, a pad press before each, the camera gone at the end
        FixedCamera.FIRST_WAIT = 0
        game.script = [("fixedpic", "cam-before overlay 0.1"), "selftest PASS [strict]: changed",
                       ("fixedpic", "cam-after overlay 0"), "selftest: done (part): 1 PASS (0 accepted), 0 FAIL"]
        game.got = []
        res = run_part(mods, "cam", plugin="MyTest", out=os.path.join(tmp, "r8"), minutes=0.5, pipe=name, specs=specs)
        want = ["reload", "pad CONNECT", "GET_ENTITY_COORDS me false", "GET_ENTITY_FORWARD_VECTOR me",
                'CREATE_CAMERA_WITH_PARAMS "DEFAULT_SCRIPTED_CAMERA" 100.00 -203.00 18.20 0 0 0 50 true 2',
                "POINT_CAM_AT_COORD 77 100.00 -200.00 10.00", "RENDER_SCRIPT_CAMS true false 0 true false 0",
                "pad LB 100", "overlayshot", "pad LB 100", "overlayshot",
                "RENDER_SCRIPT_CAMS false false 0 true false 0", "DESTROY_CAM 77 false"]
        expect("fixedpic: one camera behind and above the player for both pictures, a pad press before each, taken away "
               "at the end", game.got == want, repr(game.got))
        expect("fixedpic: both pictures checked, the part passes", res["verdict"] == "PASS" and res["passes"] == 3,
               summary(res, "cam"))

        game.script = ["selftest FAIL [strict]: three (it broke)", "selftest: done (part): 0 PASS, 1 FAIL"]
        game.got = []
        res = run_part(mods, "three", plugin="MyTest", out=os.path.join(tmp, "r2"), minutes=0.5, pipe=name)
        expect("a failing check fails the part", res["verdict"] == "FAIL" and res["fails"] == 1, summary(res, "three"))

        game.script = ["selftest PASS [strict]: four"]
        res = run_part(mods, "four", plugin="MyTest", out=os.path.join(tmp, "r3"), minutes=0.05, pipe=name)
        expect("a part with no done line is not a pass", res["verdict"] == "NO DONE LINE", summary(res, "four"))

        # crash: the game (a child process here) ends and leaves a report naming vh-crash.asi
        import subprocess as sp
        child = sp.Popen([sys.executable, "-c", "import time; time.sleep(1.5)"])
        game.script = ["selftest: crash: asking vh-crash.asi to crash the game"]

        def crash_later():
            time.sleep(1)
            with open(os.path.join(mods, "ViceHook-crash.txt"), "w") as f:
                f.write("ViceHook crash report\nfault in vh-crash.asi+0x1000\n")
        threading.Thread(target=crash_later, daemon=True).start()
        res = run_part(mods, "crash", plugin="MyTest", out=os.path.join(tmp, "r5"), minutes=0.5, pid=child.pid, pipe=name)
        expect("crash passes when the game ends and its report names vh-crash.asi",
               res["verdict"] == "PASS" and res["ended"] and res["passes"] == 1, summary(res, "crash"))
        # it ends with 259, the value of STILL_ACTIVE, as a crashed game can: still an end (Popen keeps its handle open)
        child2 = sp.Popen([sys.executable, "-c", "import sys; sys.exit(259)"])
        child2.wait()
        game.script = ["selftest PASS [strict]: five"]
        res = run_part(mods, "five", plugin="MyTest", out=os.path.join(tmp, "r6"), minutes=0.5, pid=child2.pid, pipe=name)
        expect("a game that ends before the done line says so", res["verdict"] == "GAME ENDED", summary(res, "five"))
        child.wait()

        res = run_part(mods, "x", plugin="MyTest", out=os.path.join(tmp, "r4"), minutes=0.05, pipe=name + "none")
        expect("no game on the pipe says so", res["verdict"] == "RELOAD FAILED", "; ".join(res["asks"]))
        game.stop = True
        pipe_send("", timeout=1, name=name)  # lets the server's loop see stop
    print("live selftest: %s" % ("PASS" if not fails else "FAIL: " + ", ".join(fails)))
    return 1 if fails else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("pipe")
    p.add_argument("line", nargs="+")
    r = sub.add_parser("run")
    r.add_argument("mods")
    r.add_argument("part")
    r.add_argument("--plugin", default="ViceHookTest")
    r.add_argument("--asi", nargs="*", default=[])
    r.add_argument("--out")
    r.add_argument("--minutes", type=float, default=10)
    r.add_argument("--pid", type=int, default=0)
    r.add_argument("--specs", default=SPECS)
    sub.add_parser("selftest")
    a = ap.parse_args()
    if a.cmd == "selftest":
        return selftest()
    if a.cmd == "pipe":
        print(pipe_send(" ".join(a.line)))
        return 0
    res = run_part(a.mods, a.part, a.plugin, a.asi, a.out, a.minutes, a.pid, specs=a.specs)
    for line in res["lines"]:
        m = re.search(r"(?:selftest|live|shot) (PASS|FAIL).*|selftest: done.*", line)
        if m and (CHECK.search(line) or "done" in m.group(0)):
            print(m.group(0))
    print(summary(res, a.part))
    return 0 if res["verdict"] == "PASS" else 1


if __name__ == "__main__":
    sys.exit(main())
