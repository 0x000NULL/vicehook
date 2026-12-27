#!/usr/bin/env python3
"""Checks a plugin in a game that is already running, through ViceHook's control pipe. No reboot between checks.

    python tools/live.py pipe LINE [--pipe NAME]
    python tools/live.py run MODS PART [--plugin ViceHookTest] [--asi FILE ...] [--out DIR] [--minutes 10] [--pid PID]
                             [--specs DIR] [--pipe NAME] [--any-folder]
    python tools/live.py selftest

The game runs with ViceHook.ini [pipe] on = 1 and a test plugin (ViceHookTest.asi, or ViceMenu.asi) whose word file
says "hold": it waits in the world and checks nothing. `run` copies each --asi into MODS (plugins load from copies,
so the files are free to overwrite), writes PART to the plugin's word file (MODS/<plugin>.selftest), with "settle 1" in
front for most parts (word_text), sends "reload"
through the pipe, and reads the part's lines from MODS/ViceHook.log until "selftest: done". On the way it answers what
the part asks of a run script, as the boot-per-run script does:

    selftest: picture NAME overlay|frame   "overlayshot" or "frameshot" through the pipe, the PNG moved to OUT/shots
    selftest: picture NAME window          PrintWindow of the game's window (--pid, or the one on the pipe)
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
    selftest: fixture NAME [PLACE]         a ready state set up through the pipe and checked before the part goes on:
                                           onfoot (let go of any seat, stool or scenario and out of any vehicle;
                                           at PLACE when given), penthouse and keys (onfoot at those places), car
                                           (onfoot, then in a spawned car's driver seat), pausemap (the pause map
                                           open: the part's own script waits until it closes at the part's end),
                                           checking (the save has a checking account: the console's money line;
                                           boot with live.ps1 start -Backup on a save that has one).
                                           PLACE is a name in PLACES or x,y,z. Writes MODS/shots/NAME.done, or
                                           NAME.none with what didn't take
    selftest: pausemappic NAME             the map's index (its filter list) opened with the pad: BACK opens the map
                                           (picture NAME-map), LEFT then RIGHT open the index on its first tab
                                           (NAME-01), DOWN goes through the other tabs (NAME-02, ...) until the first
                                           comes round again, then B until the game is back. The scripts tell
                                           whether a menu is open, as a menu holds them, and the picture (map_screen)
                                           which one it is. BACK can open another tab of the pause menu (JASON &
                                           LUCIA in a new game): RB goes to the map. BACK and RIGHT are tried up to
                                           3 times. No picture: the reason in MODS/shots/NAME.none instead of
                                           NAME.done. A screen that isn't known is kept as OUT/NAME-unknown.png, or
                                           OUT/fixture-unknown.png for the fixture pausemap
    selftest: legendpic NAME [tab=K]       the map's index lists, to read (not checked): with no tab, each tab's own
                                           list opened (RIGHT) and pictured, NAME-tab1 on, then LEFT, DOWN, RIGHT to
                                           the next, up to 8 or until the first comes round. With tab=K, tab K's list
                                           a page at a time: NAME-tabK-p1, DOWN x10, p2, ... up to 4 pages or until a
                                           page doesn't change. Then B back to the game. NAME.done, or NAME.none why
    selftest: legendpic NAME walk          each tab's list walked past its end: DOWN x15 with a picture after every
                                           3rd press, then LEFT, DOWN, RIGHT to the next tab, until the first comes
                                           round (up to 8). Then B to the map and LB, RB, LT, RT one at a time with a
                                           picture after each, and B back to the game. NAME-walk-01 on, in that order

and then writes MODS/shots/NAME.done. Once the part is done, tools/shotcheck.py compares the pictures with their
specs (--specs, default tests/shots) and each "shot PASS|FAIL" line counts as a check of the part: a picture that
fails its spec, never came or has no spec fails the part. With --pid it stops when the game ends ("GAME ENDED"). A part
that logs nothing for 3 minutes while no script runs (an open pause menu holds them all, and the part with them) can't
come to its done line: it ends there, as "NO DONE LINE" with the reason, not at --minutes. The part "crash" ends
the game on purpose: it passes when the game ended and a new MODS/ViceHook-crash.txt names vh-crash.asi. Afterwards the word file says "hold" again, so a later reload runs nothing. It
prints the PASS, FAIL and SETUP lines and one summary line, and exits 0 only when the part said done with no FAIL and
no SETUP. A part logs "selftest SETUP: <what> (<why>)" for a thing it could not test, such as no car or no road there. A
part with such a line and no FAIL ends as SETUP: it didn't fail, but it didn't pass either.

Before it writes anything, `run` asks the game on the pipe for its mods folder ("where"). Unless that folder is MODS it
stops with "SETUP" and the reason, and makes no OUT: no answer, a ViceHook older than 0.16.0 (it doesn't know "where"), a
folder that can't be seen from here, or another folder. --any-folder goes on, unchecked, in the second and third case only.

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
import sys
import tempfile
import threading
import time
import zlib

PIPE = os.environ.get("VICEHOOK_PIPE") or "ViceHook"  # the game's [pipe] name in ViceHook.ini
ASK_PICTURE = re.compile(r"selftest: picture (\S+) (overlay|window|frame)\s*$")
ASK_PRESS = re.compile(r"selftest: press (\S+) (.+?)\s*$")
ASK_PIPE = re.compile(r"selftest: pipeask (\S+) (.+?)\s*$")
ASK_PAUSE = re.compile(r"selftest: pausepic (\S+)\s*$")
ASK_PAUSEMAP = re.compile(r"selftest: pausemappic (\S+)\s*$")
# ViceHook's line when the game gets covered: 0.26.0's wording and the one after it
COVERED = re.compile(r"pads wait until it's in view|own pad waits until the game is in view")
ASK_LEGEND = re.compile(r"selftest: legendpic (\S+)(?: tab=(\d+)| (walk))?\s*$")
ASK_FIXTURE = re.compile(r"selftest: fixture (\S+)(?: (\S+))?\s*$")
# Named places for fixtures: x, y, z of the ground. penthouse is where the test save starts (on a stool); keys is the
# Keys billboard's old spot, W10's road.
PLACES = {"penthouse": (-5.9, -937.3, 194.0), "keys": (-2328.35, -5819.51, 1.24)}
CAR = "0x4892BE1F9E76DE37"  # banshee
CHECKING_SAVE = r"H:\GTA6\save-backups\b18-recal-20261218"  # a test copy of a save with BuckMe checking open
ASK_FIXED = re.compile(r"selftest: fixedpic (\S+)(?: (window|frame|overlay))?(?: (\d+(?:\.\d+)?))?\s*$")
CHECK = re.compile(r"(?:selftest|live|shot) (PASS|FAIL)\b")
# a thing the part could not test: "selftest SETUP: ...", or the older INFO line whose name ends in SETUP
SETUPS = re.compile(r"selftest (?:SETUP\b|INFO: [^(]*\bSETUP \()")
DONE = re.compile(r"selftest: done")
HOLD = re.compile(r"selftest: hold: in the world")
RELOADED = re.compile(r"plugins unloaded|Plugins reloaded")
# ViceHook's answer when no script ran a line within 10 s: an open pause menu holds them all
NOT_RUN = re.compile(r"not run: no script ran it")
HUNG = (180.0, 15.0, 3)  # a part that says nothing for this long is asked about, this far apart, and ends after so many such answers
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


def stop_io(th):
    """Ends the file or pipe call that thread TH waits in: the call fails there, and the thread goes on."""
    k = ctypes.windll.kernel32
    k.OpenThread.restype = ctypes.c_void_p
    h = k.OpenThread(1, False, th.native_id)  # THREAD_TERMINATE: CancelSynchronousIo asks for this right
    if not h:
        return
    for _ in range(10):  # again when the thread was between two calls
        k.CancelSynchronousIo(ctypes.c_void_p(h))
        th.join(0.2)
        if not th.is_alive():
            break
    k.CloseHandle(ctypes.c_void_p(h))


def pipe_send(line, timeout=120.0, name=PIPE):
    """One line out, one line back, or "pipe: ..." and why not. Waits up to 10 s for the pipe while another client has it,
    and TIMEOUT s for the answer, also when the game is frozen."""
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
    data, got = (line + "\n").encode("utf-8", "replace"), {}

    def talk():  # only this thread uses f: a close in another one would wait for the read, so for as long as the game is frozen
        buf = b""
        try:
            with f:
                f.write(data)
                while not buf.endswith(b"\n"):
                    c = f.read(4096)
                    if not c:
                        break
                    buf += c
        except OSError as e:
            got["err"] = str(e)
        got["line"], got["whole"] = buf.decode("utf-8", "replace").strip(), buf.endswith(b"\n")

    th = threading.Thread(target=talk, daemon=True)
    th.start()
    th.join(timeout)
    if th.is_alive():
        stop_io(th)
        if not got.get("whole"):  # it can come in the last moment
            return "pipe: no answer within %d s" % timeout
    return got.get("line") or "pipe: %s" % got.get("err", "closed with no answer")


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


# The tabs along the top of the pause menu, and where each name is, as shares of the picture's width (English, larp, 1.0.2.1)
MAP_TABS = (("jason & lucia", .36, .46), ("map", .47, .505), ("brief", .515, .56), ("progress", .565, .64))


def lit_tab(w, h, rows):
    """The tab whose name is lit in the bar along the top of a window picture, or "": its letters are pink, the bar is dark."""
    pink = [x / w for y in range(int(.02 * h), int(.075 * h)) for x in range(int(.3 * w), int(.7 * w))
            if rows[y][x][0] > 200 and 70 < rows[y][x][1] < 150 and 100 < rows[y][x][2] < 200]
    if not pink or len(pink) < 7e-5 * w * h or any(max(rows[int(.012 * h)][int(x * w)][:3]) >= 80 for x in (.3, .5, .7)):
        return ""
    return next((name for name, lo, hi in MAP_TABS if sum(lo <= x <= hi for x in pink) >= .9 * len(pink)), "")


# The arrow, the first icon of the pause map's column on the left, in a picture 681 pixels high: its top left corner is at (53, 81)
ARROW = """\
........##.......
.......###.......
.......####......
......#####......
......######.....
.....#######.....
.....########....
.....########....
....##########...
....##########...
...###########...
...############..
..#############..
..##############.
.######...######.
.#####......#####
.###..........###"""


def index_list(w, h, rows):
    """Whether a window picture shows the pause map with its index list open: a title in white capitals at the top left,
    the arrow under it, and the panel dark beside them. The panel's own colour can't tell, as the map shines through it."""
    s = h / 681
    left = (w - h * 16 / 9) / 2 - 27 * s  # the picture is 16:9 in the middle, and starts at 27 where these were measured

    def at(x, y):
        return rows[min(int((y + .5) * s), h - 1)][max(0, min(int(left + (x + .5) * s), w - 1))][:3]

    def white(y0, y1):
        return sum(min(at(x, y)) > 150 for y in range(y0, y1) for x in range(47, 350, 2))
    edges = [max(at(x, y)) < 90 for x in (30, 34, 38, 352, 358, 364) for y in range(112, 670, 6)]
    if sum(edges) < .97 * len(edges):
        return False
    if white(28, 36) < 20 or white(43, 48) < 12 or white(12, 25) or white(52, 70):  # the map's clock ends above 43
        return False
    on, off = [], []
    for y, line in enumerate(ARROW.split("\n")):
        for x, c in enumerate(line):
            (on if c == "#" else off).append(min(at(53 + x, 81 + y)) > 120)
    return abs(sum(on) / len(on) - sum(off) / len(off)) > .8  # abs: dark on white when the arrow is the chosen icon


def draw_index(path, w, h, tile=False, behind=20, title=21, arrow=True, wide=370):
    """A picture like the pause map's index list, for the selftest: the map BEHIND shines through the panel, which is WIDE
    wide, the title is TITLE high, and the arrow is light on dark, or dark on a white TILE."""
    s, px, white = h / 681, bytearray(), (250, 250, 250)
    left, drawn = (w - h * 16 / 9) / 2 - 27 * s, ARROW.split("\n")
    for j in range(h):
        y = int((j + .5) / s)
        for i in range(w):
            x = int((i + .5 - left) / s)
            c = (int(24 + .15 * behind),) * 3 if 27 <= x < wide else (behind,) * 3
            if 47 <= x < 200 and 28 <= y < 28 + title and x % 12 < 6 or tile and 47 <= x < 77 and 74 <= y < 104:
                c = white
            if arrow and 53 <= x < 70 and 81 <= y < 98 and drawn[y - 81][x - 53] == "#":
                c = (20, 20, 20) if tile else white
            px += bytes(c) + b"\xff"
    write_png(path, w, h, bytes(px))


def map_screen(path):
    """What a window picture of the game shows: "index" (the map's index list on the left), "map", "tab" (another tab of
    the pause menu, such as JASON & LUCIA), "pause" (the pause menu's own list) or "game", which is also what it says of a
    screen it doesn't know (larp, 1.0.2.1, the colours read off pictures at 1264x681)."""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    from shotcheck import read_png
    w, h, rows = read_png(path)

    def share(x0, x1, y0, y1, col, tol):
        n = near = 0
        for y in range(int(y0 * h), int(y1 * h), 2):
            for x in range(int(x0 * w), int(x1 * w), 4):
                n += 1
                near += all(abs(rows[y][x][i] - col[i]) <= tol for i in range(3))
        return near / max(n, 1)
    if w and h and index_list(w, h, rows):
        return "index"
    lit = lit_tab(w, h, rows)
    if lit:
        return "map" if lit == "map" else "tab"
    return "pause" if share(.05, .25, .70, .93, (0x20, 0x20, 0x2D), 20) > .8 else "game"


PAD_SETTLE = 1.0  # times each wait for a screen after a pad press (the selftest makes it short)


class PauseMap:
    """The pause map by pad. Whether a menu is open is told by the game's scripts, which a menu holds; which one it is, by
    a window picture (PROBE, taken away at the end). A pipe that doesn't answer ends the work with a RuntimeError, as every
    later press would wait as long. run() closes what is open after any error."""

    def __init__(self, pid, probe, pipe=PIPE, shoot=None, keep=None, opened=False):
        self.pid, self.probe, self.pipe, self.keep = pid, probe, pipe, keep  # KEEP: where a screen that isn't known goes
        self.shoot, self.opened = shoot or window_picture, opened  # OPENED: a menu may be open
        self.dead = self.stuck = False  # the pipe gave no answer; B didn't bring the game back
        self.bad = ""  # why the last picture couldn't be read

    def send(self, line):
        a = pipe_send(line, timeout=20, name=self.pipe)
        if a.startswith("pipe:"):
            self.dead = True
            raise RuntimeError(a)
        return a

    def pad(self, button, settle=1.5):
        a = self.send("pad %s 200" % button)
        time.sleep(settle * PAD_SETTLE)
        return a

    def screen(self):
        """map_screen's word for what the window shows now, "" without a picture."""
        self.bad = ""
        self.drop()  # an older picture must not pass for this one
        try:
            return map_screen(self.probe) if self.shoot(self.pid, self.probe) else ""
        except Exception as e:  # a file that is held, or half a picture: no reason to leave a menu open
            self.bad = "picture: %s" % (e or type(e).__name__)
            return ""

    def told(self, said):
        """SAID, and why the last picture couldn't be read, if it couldn't."""
        return said + (" (%s)" % self.bad if self.bad else "")

    def press(self, button, want, tries=3):
        for _ in range(tries):
            self.pad(button, 2.5)
            if self.screen() == want:
                return True
        return False

    def running(self):
        """Whether the game's scripts run. A menu holds them, and then the answer takes 10 s and says that none ran it."""
        return '"ok":true' in self.send("GET_GAME_TIMER")

    def open(self):
        """The map opened from the game. Returns "", or why not."""
        self.send("pad CONNECT")
        n = others = 0
        while n < 3 and others < 2 and not self.stuck:  # a menu without the map in it comes again: twice is enough
            self.opened, n = True, n + 1
            self.pad("BACK", 2.5)
            if self.running():  # nothing opened, whatever the picture looks like. Or it comes late: ask once more
                time.sleep(2 * PAD_SETTLE)
                if self.running():
                    continue
            others, unknown = others + 1, False
            for _ in range(6):  # BACK opens the tab the game chooses. There are 4, and RB goes round
                now = self.screen()
                if now == "map":
                    return ""
                if now in ("tab", "index"):
                    self.pad("RB" if now == "tab" else "B", 2.5)
                elif unknown:
                    break
                else:
                    unknown = True  # it may still fade in, so look once more
                    time.sleep(2 * PAD_SETTLE)
            if now not in ("tab", "index") and self.keep and os.path.exists(self.probe):
                try:
                    shutil.copyfile(self.probe, self.keep)
                except OSError as e:
                    self.bad = "picture not kept: %s" % e
            bad = self.bad
            self.back(True)  # a menu left open would be closed by the next BACK
            self.bad = bad
        return self.told("the map didn't open after %d BACK press%s" % (n, "" if n == 1 else "es"))

    def back(self, held=False, tries=4):
        """B until the scripts run again: the picture can't tell, as a screen that isn't known looks like the game, and
        a scene can look like a menu. HELD: they are known not to run now."""
        for _ in range(tries):
            if not held and self.running():
                return True
            held = self.screen() == "index"  # B goes from the index to the map, which holds them too: no need to ask
            self.pad("B", 2)
        self.stuck = not self.running()
        return not self.stuck

    def end(self):
        """Back to the game, the last picture taken away. Says how that went, and never raises over a pipe or a picture."""
        said = ""
        if self.opened and self.stuck:
            said = "; still not back in the game after 4 B presses"
        elif self.opened:
            for _ in range(1 if self.dead else 2):  # one bad answer, as when another client had the pipe, is no reason to stop
                try:
                    said = ", back in the game" if self.back() else "; still not back in the game after 4 B presses"
                    break
                except RuntimeError as e:
                    said = "; still not back in the game, a menu may be open: %s" % e
        self.drop()
        return said

    def drop(self):
        try:
            os.remove(self.probe)
        except OSError:
            pass

    def run(self, work, stay=False):
        """What WORK() says and how the close after it went. An error in WORK is told in the text, and the menu is closed
        after it. STAY: when WORK says "" the map stays open."""
        try:
            said = work()
        except Exception as e:
            said = "failed: %s" % (e or type(e).__name__)
        except BaseException:  # Ctrl-C: no text, but no menu left open
            self.end()
            raise
        if stay and not said:
            self.drop()
            return ""
        return said + self.end()


def pausemap_pictures(pid, shots, name, pipe=PIPE, shoot=None):
    """The map's index opened by pad, a picture of the map and of each of its tabs, then back to the game. Says how
    it went; the pictures are SHOTS/NAME-map.png and NAME-01.png on."""
    probe = os.path.join(shots, name + ".probe.png")
    pm = PauseMap(pid, probe, pipe, shoot, os.path.join(os.path.dirname(shots), name + "-unknown.png"))

    def pictures():
        why = pm.open()
        if why:
            return why
        os.replace(probe, os.path.join(shots, name + "-map.png"))
        pm.pad("LEFT", 1)  # the index's column of tabs
        if not pm.press("RIGHT", "index"):
            return pm.told("the map's index didn't open after 3 RIGHT presses")
        os.replace(probe, os.path.join(shots, name + "-01.png"))
        # The index opens in its first tab's list: LEFT goes to the column of tabs, where DOWN goes to the next tab
        pm.pad("LEFT")
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        from shotcheck import read_png, region
        panel = [0, 0, .3, 1]
        start = region(read_png(probe), panel) if pm.shoot(pid, probe) else []
        n = 1
        for n in range(2, 16):  # a tab of each kind of marker: DOWN until the first tab comes round again
            pm.pad("DOWN")
            png = os.path.join(shots, "%s-%02d.png" % (name, n))
            if not pm.shoot(pid, png):
                break
            now = region(read_png(png), panel)
            if sum(1 for a, b in zip(start, now) if max(abs(a[i] - b[i]) for i in range(3)) > 30) / len(now) < .01:
                os.remove(png)  # round again
                n -= 1
                break
        return "map and %d index tab%s pictured" % (n, "" if n == 1 else "s")
    return pm.run(pictures)


def legend_pictures(pid, shots, name, tab=0, pipe=PIPE, shoot=None, walk=False):
    """The map's index lists, pictured to be read: every tab's list (NAME-tab1.png on), tab TAB's list a page at a
    time (NAME-tabK-p1.png on), or with WALK each tab's list past its end and then the map's shoulder buttons
    (NAME-walk-01.png on). Then back to the game. Says how it went."""
    probe = os.path.join(shots, name + ".probe.png")
    pm = PauseMap(pid, probe, pipe, shoot, os.path.join(os.path.dirname(shots), name + "-unknown.png"))
    shoot, pad = pm.shoot, pm.pad
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    from shotcheck import read_png, region
    panel = [0, 0, .3, 1]

    def same(a, b):  # the index panel within 1% of its pixels
        return sum(1 for x, y in zip(a, b) if max(abs(x[i] - y[i]) for i in range(3)) > 30) / max(len(b), 1) < .01

    def picture(png):
        return region(read_png(png), panel) if shoot(pid, png) else None

    def pictures():
        said = []
        why = pm.open()
        if why:
            return why
        pad("LEFT", 1)  # the index's column of tabs
        if not pm.press("RIGHT", "index"):
            return pm.told("the map's index didn't open after 3 RIGHT presses")
        if walk:  # each list past its end, then the shoulder buttons on the map: what's further down or behind them
            pics = []

            def snap():
                pics.append(os.path.join(shots, "%s-walk-%02d.png" % (name, len(pics) + 1)))
                return shoot(pid, pics[-1])
            first, n = None, 0
            for k in range(1, 9):
                top = picture(probe)  # the list as it opens, to tell when the first tab comes round
                if top is None or (first is not None and same(first, top)):
                    break
                first, n = first or top, k
                for d in range(1, 16):
                    pad("DOWN", 1 if d % 3 == 0 else .3)
                    if d % 3 == 0:
                        snap()
                pad("LEFT"), pad("DOWN"), pad("RIGHT")
            said.append("%d tab%s walked" % (n, "" if n == 1 else "s"))
            pad("B", 2)  # out of the index, onto the map
            if pm.screen() != "map":
                said.append("not on the map after B")
            for b in ("LB", "RB", "LT", "RT"):
                if "what is" in pad(b, 2):
                    said.append("%s: this ViceHook has no such pad button" % b)
                    continue
                snap()
            said[0] += ", %d pictures" % len(pics)
        elif not tab:  # each tab's list: LEFT to the tabs, DOWN to the next, RIGHT into its list
            first, n = None, 0
            for k in range(1, 9):
                png = os.path.join(shots, "%s-tab%d.png" % (name, k))
                now = picture(png)
                if now is None:
                    break
                if first is not None and same(first, now):
                    os.remove(png)  # round again
                    break
                first, n = first or now, k
                if k < 8:
                    pad("LEFT"), pad("DOWN"), pad("RIGHT")
            said.append("%d index tab%s pictured" % (n, "" if n == 1 else "s"))
        else:
            pad("LEFT")
            for _ in range(tab - 1):
                pad("DOWN")
            pad("RIGHT")
            last, n = None, 0
            for page in range(1, 5):
                png = os.path.join(shots, "%s-tab%d-p%d.png" % (name, tab, page))
                now = picture(png)
                if now is None:
                    break
                if last is not None and same(last, now):
                    os.remove(png)  # the list's end
                    break
                last, n = now, page
                if page < 4:
                    for _ in range(10):
                        pad("DOWN", .3)
                    time.sleep(PAD_SETTLE)
            said.append("tab %d: %d page%s pictured" % (tab, n, "" if n == 1 else "s"))
        return "; ".join(said)
    return pm.run(pictures)


def game_pid(pipe=PIPE):
    """The process that answers on the pipe, so the right one of two games. The pipe is away for a moment after each
    client, so it's tried for 3 s. 0 when nothing answers: a game picked by its program's name could be another one."""
    t0 = time.time()
    while True:
        try:
            import msvcrt
            with open(r"\\.\pipe" + "\\" + pipe, "r+b", buffering=0) as f:
                pid = ctypes.c_ulong()
                if ctypes.windll.kernel32.GetNamedPipeServerProcessId(ctypes.c_void_p(msvcrt.get_osfhandle(f.fileno())), ctypes.byref(pid)):
                    return pid.value
        except ImportError:
            break
        except OSError:
            pass
        if time.time() - t0 > 3:
            break
        time.sleep(0.02)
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
    # A window that isn't DPI aware (the game under larp) draws at its own size into the top left of the bitmap of a
    # DPI-aware caller: with Windows at 125 %, 1264x681 of 1580x851, the rest black. Only its part is kept.
    cw, ch = w, ht
    try:
        u.GetWindowDpiAwarenessContext.restype = ctypes.c_void_p
        u.GetAwarenessFromDpiAwarenessContext.argtypes = [ctypes.c_void_p]
        dpi = u.GetDpiForSystem()
        if u.GetAwarenessFromDpiAwarenessContext(u.GetWindowDpiAwarenessContext(h)) == 0 and dpi > 96:
            cw, ch = round(w * 96 / dpi), round(ht * 96 / dpi)
    except AttributeError:  # before Windows 10 1607
        pass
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
        px = bytearray(b"".join(buf.raw[y * w * 4:(y * w + cw) * 4] for y in range(ch)))
        px[0::4], px[2::4] = px[2::4], px[0::4]  # BGRA to RGBA
        px[3::4] = b"\xff" * (cw * ch)
        write_png(path, cw, ch, bytes(px))
        samples = [px[((y * ch // 27) * cw + x * cw // 48) * 4:][:3] for y in range(27) for x in range(48)]
        if sum(1 for s in samples if sum(s) < 20) / len(samples) < 0.9:
            break
        time.sleep(0.5)
    return True


# ---- run a part
class Game:
    """Console lines to the game through the pipe, with their answers read."""
    def __init__(self, pipe):
        self.pipe = pipe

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

    def truth(self, text):
        return self.line(text).strip().lower() in ("true", "1")

    def ref(self, text):
        """The $n the console gave the line's result, for a later line to use (an entity prints as two cells)."""
        a = pipe_send(text, name=self.pipe)
        m = re.search(r'"(\$\d+) = ', a)
        if '"ok":true' not in a or not m:
            raise RuntimeError("%s -> %s" % (text, a))
        return m.group(1)


class FixedCamera(Game):
    """The one scripted camera of a part's fixedpic pictures, through console lines on the pipe."""
    FIRST_WAIT = 4.0  # the session's first scripted camera still showed black after 1.5 s (T1, 2026-12-17)

    def __init__(self, pipe):
        Game.__init__(self, pipe)
        self.cam = None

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


FIXTURE_WAIT = 1.0  # times each wait in a fixture (the selftest makes it short)


def fixture(name, place=None, pipe=PIPE, pid=0, shots=None, keep=None):
    """Sets up a named ready state through the pipe and checks it took. Returns (ok, what it did or what failed). KEEP: the
    picture file for a screen pausemap doesn't know."""
    g, did = Game(pipe), []
    wait = lambda s: time.sleep(s * FIXTURE_WAIT)  # noqa: E731
    if name == "pausemap":
        shots = shots or tempfile.gettempdir()
        probe = os.path.join(shots, "fixture-pausemap.png")
        pm = PauseMap(pid or game_pid(pipe), probe, pipe, keep=keep)
        why = pm.run(pm.open, stay=True)
        return not why, why or "the pause map is open"
    if name == "checking":  # set at boot (the save), so only checked here: ViceHook's console line money
        a = pipe_send("money", name=pipe)
        said = ", ".join(json.loads(a).get("lines", [])) if a.startswith("{") else a
        if '"ok":true' in a and re.search(r"checking \$-?\d", said):
            return True, said
        if "not open" in said:
            return False, "%s: this save has no checking account; boot with live.ps1 start -Backup %s" % (said, CHECKING_SAVE)
        return False, "money -> %s (a ViceHook.dll from 64a37d6 on has the money line)" % said
    if name not in ("onfoot", "penthouse", "keys", "car"):
        return False, "no fixture %r (onfoot, penthouse, keys, car, pausemap, checking)" % name
    spot = place or (name if name in PLACES else None)
    if spot:
        try:
            spot = PLACES[spot] if spot in PLACES else tuple(float(v) for v in spot.split(","))[:3]
        except ValueError:
            return False, "the place %r is neither a name (%s) nor x,y,z" % (place, ", ".join(PLACES))
    def let_go():  # each line is tried, a missing one noted once
        for ln in ("CLEAR_PED_TASKS_IMMEDIATELY me false false", "DETACH_ENTITY me true true", "NEW_LOAD_SCENE_STOP",
                   "CLEAR_FOCUS", "CLEAR_ROOM_FOR_ENTITY me", "FREEZE_ENTITY_POSITION me false"):
            try:
                g.line(ln)
            except RuntimeError as e:
                if "(%s)" % e not in did:
                    did.append("(%s)" % e)
    # Out of a vehicle the game's own way before any clear-tasks: clearing a seated driver's tasks was followed once by a
    # GPU wait that never ended and the title's 30 s watchdog (2026-12-19 09:44). Get out, else warp out (flag 16).
    if g.truth("IS_PED_IN_ANY_VEHICLE me false false false"):
        for flags in (0, 16):
            g.line("TASK_LEAVE_ANY_VEHICLE me 0 %d" % flags)
            for _ in range(12):
                wait(0.5)
                if not g.truth("IS_PED_IN_ANY_VEHICLE me false false false"):
                    break
            else:
                continue
            did.append("out of the vehicle" + (" (warped)" if flags else ""))
            break
    let_go()
    if not spot and g.truth("IS_PED_IN_ANY_VEHICLE me false false false"):
        spot = tuple(g.vector("GET_ENTITY_COORDS me false"))  # a teleport takes the player out of a vehicle
    if spot:
        # Let go and move, up to 5 times: right after a load the penthouse stool can hold the player through the first
        # move or two (G14 on the second PC: "5409 m from the place" after one; its own code needed 2 of 5)
        x, y, z = spot
        for n in range(1, 6):
            if n > 1:
                wait(1.5)
                let_go()
            g.line("SET_ENTITY_COORDS me %.2f %.2f %.2f false false false false -1.0" % (x, y, z + 1.5))
            for _ in range(20):  # the world around the spot loaded, up to 10 s
                g.line("REQUEST_COLLISION_AT_COORD %.2f %.2f %.2f" % (x, y, z))
                if g.truth("HAS_COLLISION_LOADED_AROUND_ENTITY me"):
                    break
                wait(0.5)
            else:
                did.append("collision not loaded after 10 s")
            at = g.vector("GET_ENTITY_COORDS me false")
            if sum((a - b) ** 2 for a, b in zip(at, spot)) ** 0.5 <= 50:
                break
        if n > 1:
            did.append("there on move %d" % n)
    wait(1)
    if name == "car":
        g.line("SET_PED_INTO_VEHICLE me %s -1" % g.ref("spawn vehicle " + CAR))
        wait(1)
    fails = []
    inside = g.truth("IS_PED_IN_ANY_VEHICLE me false false false")
    if inside != (name == "car"):
        fails.append("in a vehicle" if inside else "not in the car")
    if name != "car" and g.truth("IS_PED_USING_ANY_SCENARIO me false"):
        fails.append("still in a scenario")
    at = g.vector("GET_ENTITY_COORDS me false")
    if spot:
        far = ((at[0] - spot[0]) ** 2 + (at[1] - spot[1]) ** 2 + (at[2] - spot[2]) ** 2) ** 0.5
        if far > 50:
            fails.append("%.0f m from the place" % far)
    did.append("at %.1f %.1f %.1f" % tuple(at))
    return not fails, "; ".join(fails + did)


IDLE_WAIT = 1.5  # seconds for the HUD to come back after the pad press (the selftest makes it short)


def hud_up(pipe):
    """The game's idle camera hides the HUD, minimap and all, once the player has stood still a while, and
    IS_CINEMATIC_IDLE_CAM_RENDERING says false while it does (seen 2026-12-19, letterboxed and not): a pad press through
    the pipe ends it before every window or frame picture, as fixedpic does. ViceMenu has no use for LB. Says so."""
    pipe_send("pad LB 100", timeout=5, name=pipe)
    time.sleep(IDLE_WAIT)
    return "LB pressed; "


def take_picture(kind, png, mods, pid, pipe):
    """A window picture (PrintWindow) or ViceHook's frame or overlay picture moved to PNG. Says how it went."""
    if kind == "window":
        return "taken" if window_picture(pid or game_pid(pipe), png) else "no window"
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


def game_folder(pipe=PIPE):
    """The mods folder of the game that answers on the pipe, and why not when there is no answer: (folder, ""), ("", why),
    or ("", "") when it answers without a folder, as a ViceHook older than its where line (0.16.0) does."""
    ans = pipe_send("where", timeout=20, name=pipe)
    try:
        lines = json.loads(ans)["lines"]
        folder = next((t[len("mods folder: "):].strip() for t in lines if t.startswith("mods folder: ")), "")
    except (ValueError, KeyError, TypeError, AttributeError):
        return "", ans
    if not folder and any(t.startswith("not run: ") for t in lines):  # the pause menu holds the scripts
        return "", "; ".join(lines)
    return folder, ""


def other_folder(mods, folder):
    """True when MODS isn't FOLDER, the game's own. Asks Windows whether they are one folder, so case, slashes, short names
    and links don't matter. FOLDER has to be one that can be seen from here."""
    if not os.path.isdir(mods):
        return True
    try:
        return not os.path.samefile(mods, folder)
    except OSError:
        return os.path.normcase(os.path.realpath(mods)) != os.path.normcase(os.path.realpath(folder))


def folder_check(mods, pipe=PIPE, any_folder=False):
    """Whether the game on the pipe uses the mods folder MODS: (why a part can't run there or "", what to say when it
    can). ANY_FOLDER lets a game that doesn't know its folder and a folder that can't be seen from here through, never
    one known to be another."""
    folder, why = game_folder(pipe)
    if why:
        return "no answer from a game on the pipe %s (%s)" % (pipe, why), ""
    if folder and os.path.isdir(folder):
        if other_folder(mods, folder):
            return "the game on the pipe %s uses another mods folder: %s, not %s" % (pipe, folder, os.path.abspath(mods)), ""
        return "", ""
    if not os.path.isdir(mods):
        return "there is no folder %s" % os.path.abspath(mods), ""
    if folder:
        cant = "the game's mods folder %s can't be seen from here" % folder
    else:
        cant = "the game on the pipe %s doesn't say its mods folder (a ViceHook older than 0.16.0)" % pipe
    if any_folder:
        return "", cant + ": the folder wasn't checked (--any-folder)"
    return cant + ", so it can't be compared with %s (--any-folder goes on without the check)" % os.path.abspath(mods), ""


# Parts that keep the 15 s wait after a reload too: hud's toast and phone's open failed after 1 s in a game that had run
# other parts, Garage may bring the last car back in that time, and guard and edge watch the game's own autosave
KEEP_WAIT = {"ViceHookTest": {"hud", "phone"}, "ViceMenu": {"garage", "guard", "edge"}}


def word_text(plugin, part):
    """What goes in the plugin's word file for PART: "settle 1" and the part, as the world is running already. The plugin
    can't tell a reload from a game start, so without it the wait is 15 s. The part alone when it says "settle N" itself,
    is in KEEP_WAIT, runs the whole self-test or no checks, or when the plugin isn't one of ViceHook's two. "settle 1"
    comes first, as "drive" and "others" read the words after them as their own."""
    words = set(part.split())
    if plugin not in KEEP_WAIT or not words or words & ({"settle", "default", "hold"} | KEEP_WAIT[plugin]):
        return part
    return "settle 1 " + part


def run_part(mods, part, plugin="ViceHookTest", asi=(), out=None, minutes=10.0, pid=0, pipe=PIPE, say=print,
             specs=SPECS, any_folder=False, hung=HUNG):
    """Reloads the plugins with PART in the plugin's word file and answers its asks, then checks the pictures against
    SPECS. Returns a dict: verdict (PASS, FAIL, NO DONE LINE, GAME ENDED, RELOAD FAILED or SETUP), passes, fails, lines,
    asks, seconds, out, view. SETUP: the part didn't run and nothing was written, OUT neither, as the game on the pipe
    isn't known to use MODS (folder_check, which takes ANY_FOLDER); "setup" says why. Or the part ran with no FAIL, but
    said it could not test something: "setups" counts those lines, and "setup" is empty. "held" says why a part that hung
    behind an open pause menu was ended early (HUNG: seconds of silence, seconds between the questions, how many)."""
    t0 = time.time()
    out = out or os.path.join(mods, "live-results", time.strftime("%Y%m%d-%H%M%S-") + re.sub(r"[^\w-]", "_", part))
    res = {"verdict": "", "passes": 0, "fails": 0, "setups": 0, "lines": [], "asks": [], "seconds": 0.0, "out": out, "view": "", "held": ""}
    res["setup"], note = folder_check(mods, pipe, any_folder)
    if res["setup"]:
        res["verdict"] = "SETUP"
        return res
    if note:
        say("part %s: %s" % (part, note))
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
    camera, paused = FixedCamera(pipe), False
    with open(word, "w") as f:
        f.write(word_text(plugin, part))
    try:
        # Whether a player's pad reaches the game, said at each part's start (and if it changes during the part). Only
        # said: the pad presses of this script reach the game whatever covers it (2026-12-19: a terminal in front of the
        # game failed a whole release pass when this was a fail). A ViceHook older than the view line: "not known".
        m = re.search(r'"lines":\["([^"]*)"', pipe_send("view", name=pipe))
        res["view"] = m.group(1) if m else ""
        say("part %s: %s" % (part, res["view"] or "view: not known (a ViceHook without the view line)"))
        # Slot 0 a connected pad before the part's first press: larp polls an empty slot only now and then, so a part's
        # first short press could go unread (b13b-24d6187, 2026-12-19: the first A read 0 times, the next 15 times)
        pipe_send("pad CONNECT", name=pipe)
        ans = pipe_send("reload", name=pipe)
        if '"ok":true' not in ans:
            res["verdict"] = "RELOAD FAILED"
            res["asks"].append("reload -> " + ans)
            return res
        loaded = done = ended = False
        heard = asked = time.time()  # the last line that isn't our own question's, and that question
        not_run = 0
        log = open(os.path.join(out, "log.txt"), "w", encoding="utf-8")
        while not done and not ended and not res["held"] and time.time() - t0 < minutes * 60:
            time.sleep(0.1)
            if not alive(pid):
                ended = True  # the lines it wrote last are still read below
            for line in tail.lines():
                log.write(line + "\n")
                if "pipe: where: " not in line:
                    heard, not_run = time.time(), 0
                if RELOADED.search(line):
                    loaded = True
                if not loaded:  # the last part's unload handler check comes before the reload
                    continue
                if "the layer read XInput slot 0 0 times and SDL buttons 0 times" in line:  # a press the game never read
                    res["unread"] = res.get("unread", 0) + 1
                if COVERED.search(line):  # covered during the part: what by, said and kept
                    m = re.search(r'"lines":\["([^"]*)"', pipe_send("view", name=pipe))
                    res["view"] = m.group(1) if m else "view: held"
                    res["asks"].append("during the part: " + res["view"])
                    say("part %s: during the part: %s" % (part, res["view"]))
                if "selftest" in line:
                    res["lines"].append(line)
                m = ASK_PICTURE.search(line)
                if m:
                    name, kind = m.groups()
                    png = os.path.join(shots, name + ".png")
                    first = hud_up(pipe) if kind != "overlay" else ""
                    res["asks"].append("picture %s %s -> %s%s" % (name, kind, first, take_picture(kind, png, mods, pid, pipe)))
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
                    a = pause_picture(pid or game_pid(pipe), png, pipe)
                    res["asks"].append("pausepic %s -> %s" % (m.group(1), a))
                    if os.path.exists(png):
                        open(os.path.join(asks_dir, m.group(1) + ".done"), "w").close()
                    else:
                        open(os.path.join(shots, m.group(1) + ".missing"), "w").close()
                    continue
                m = ASK_FIXTURE.search(line)
                if m:
                    try:
                        ok, how = fixture(m.group(1), m.group(2), pipe, pid, shots, os.path.join(out, "fixture-unknown.png"))
                    except (RuntimeError, OSError) as e:
                        ok, how = False, "failed: %s" % e
                    if m.group(1) == "pausemap":  # one that may still be open is tried again at the end
                        paused = ok or "still not back" in how
                    res["asks"].append("fixture %s%s -> %s" % (m.group(1), " " + m.group(2) if m.group(2) else "", how))
                    if ok:
                        open(os.path.join(asks_dir, m.group(1) + ".done"), "w").close()
                    else:
                        with open(os.path.join(asks_dir, m.group(1) + ".none"), "w") as f:
                            f.write(how)
                    continue
                m = ASK_PAUSEMAP.search(line)
                if m:
                    name = m.group(1)
                    try:
                        a = pausemap_pictures(pid or game_pid(pipe), shots, name, pipe)
                    except (RuntimeError, OSError) as e:
                        a = "failed: %s" % e
                    paused = paused or "still not back" in a
                    res["asks"].append("pausemappic %s -> %s" % (name, a))
                    if os.path.exists(os.path.join(shots, name + "-01.png")):
                        open(os.path.join(asks_dir, name + ".done"), "w").close()
                    else:  # the part reads why, as from a picture the run script couldn't take
                        with open(os.path.join(asks_dir, name + ".none"), "w") as f:
                            f.write(a)
                    continue
                m = ASK_LEGEND.search(line)
                if m:
                    name, tab, walk = m.group(1), int(m.group(2) or 0), bool(m.group(3))
                    try:
                        a = legend_pictures(pid or game_pid(pipe), shots, name, tab, pipe, walk=walk)
                    except (RuntimeError, OSError) as e:
                        a = "failed: %s" % e
                    paused = paused or "still not back" in a
                    res["asks"].append("legendpic %s%s -> %s" % (name, " tab=%d" % tab if tab else " walk" if walk else "", a))
                    first = name + "-walk-01.png" if walk else "%s-tab%d%s.png" % (name, tab or 1, "-p1" if tab else "")
                    if os.path.exists(os.path.join(shots, first)):
                        open(os.path.join(asks_dir, name + ".done"), "w").close()
                    else:
                        with open(os.path.join(asks_dir, name + ".none"), "w") as f:
                            f.write(a)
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
            # Nothing said for long: does any script still run? (2026-12-27: the menu stayed open and the part waited
            # behind it for 12 minutes.) One that does, or no answer at all, proves nothing: the part goes on.
            if not done and not ended and time.time() - heard > hung[0] and time.time() - asked > hung[1]:
                not_run = not_run + 1 if NOT_RUN.search(pipe_send("where", timeout=30, name=pipe)) else 0
                asked = time.time()
                if not_run >= hung[2]:
                    res["held"] = "nothing logged for %d s and no script ran (%d questions): a pause menu that stayed open" % (
                        time.time() - heard, not_run)
                    res["asks"].append("ended early: " + res["held"])
                    say("part %s: ended early: %s" % (part, res["held"]))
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
        res["setups"] = sum(1 for l in res["lines"] if SETUPS.search(l))
        res["verdict"] = ("GAME ENDED" if ended and not done else "NO DONE LINE" if not done else
                          "FAIL" if res["fails"] else "SETUP" if res["setups"] else "PASS")
        res["ended"] = ended
        return res
    finally:
        with open(word, "w") as f:  # a later reload runs nothing. First, as the rest talks to the game
            f.write("hold")
        try:
            if paused:  # a pausemap fixture, or a menu that didn't close: B closes the index and the map. Before the camera, whose lines need the scripts
                pm = PauseMap(pid or game_pid(pipe), os.path.join(shots, "fixture-pausemap.png"), pipe, opened=True)
                res["asks"].append("the pause map at the end" + pm.end())
            camera.down()  # the player's own camera back, whatever happened
        except Exception as e:  # the results below are written whatever this was
            res["asks"].append("not put back at the end: %s" % (e or type(e).__name__))
        res["seconds"] = time.time() - t0
        with open(os.path.join(out, "lines.txt"), "w", encoding="utf-8") as f:
            f.write("\n".join(res["lines"] + [""]))
        with open(os.path.join(out, "asks.txt"), "w", encoding="utf-8") as f:
            f.write("\n".join(res["asks"] + [""]))
        with open(os.path.join(out, "result.json"), "w", encoding="utf-8") as f:
            json.dump(dict(res, part=part, plugin=plugin), f, indent=1)


def summary(res, part):
    """The part's one line. When it didn't pass, the likely causes ViceHook logged: pad presses the layer never read
    (larp polls an empty pad slot only now and then: a ViceHook older than pad CONNECT, 2026-12-17), and the game
    covered during the part (a player's pad waits then; the script's own presses don't)."""
    if res.get("setup"):
        return "live: SETUP part %s: not run, nothing was written: %s" % (part, res["setup"])
    why = []
    if res["verdict"] != "PASS":
        if res.get("unread"):
            why.append("%d pad press%s the game never read" % (res["unread"], "" if res["unread"] == 1 else "es"))
        covered = [a[len("during the part: "):] for a in res["asks"] if a.startswith("during the part: ")]
        if res.get("held"):
            why.append("ended early, " + res["held"])
        if covered:
            why.append("covered during the part (%s)" % covered[-1])
    setups = ", %d SETUP" % res["setups"] if res.get("setups") else ""
    return "live: %s part %s: %d PASS, %d FAIL%s, %d asks answered; %.1f s from reload to done; results %s%s" % (
        res["verdict"], part, res["passes"], res["fails"], setups, len(res["asks"]), res["seconds"], res["out"],
        "; likely: " + ", ".join(why) if why else "")


# ---- the stand-in for the game, for selftest
class FakeGame:
    """A pipe server and a ViceHook.log. On "reload" it plays SCRIPT: log lines, and "ask" steps that wait for the
    answer (the .done file, and for pictures the shot command first). Records every pipe line it got."""
    GENERIC_READ_WRITE = 3

    def __init__(self, mods, name, script):
        self.mods, self.name, self.script, self.got = mods, name, script, []
        self.view = "view: the game is in front (pads reach it)"
        self.folder = mods  # what "where" says; "" as a ViceHook without that line, which says LOST
        self.lost = "no native or command where (help lists the commands)"
        self.at, self.seated, self.stubborn, self.driving = (100.0, -200.0, 10.0), False, False, False
        self.checking, self.sticky, self.stuck_in = "not open", 0, False
        self.held = lambda: False  # whether a menu holds the scripts
        self.no_tick, self.asked = [], 0  # what "where" says once the part plays: True for "not run", the last one stays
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
        if line == "view":  # asked at every part's start: kept out of got, which tests compare whole
            v = self.view if isinstance(self.view, str) else self.view.pop(0) if len(self.view) > 1 else self.view[0]
            return '{"ok":true,"lines":["%s"]}' % v
        if line == "where" and self.no_tick and "reload" in self.got:
            self.asked += 1
            if self.no_tick.pop(0) if len(self.no_tick) > 1 else self.no_tick[0]:
                self.write("pipe: where: not run, no script tick within 10 s")
                return '{"ok":false,"lines":["not run: no script ran it within 10 s (the pause menu holds them)"]}'
        if line == "where":  # the same
            return json.dumps({"ok": True, "lines": ["mods folder: " + self.folder, "log: x"]} if self.folder else
                              {"ok": False, "lines": [self.lost]})
        self.got.append(line)
        if line == "reload":
            threading.Thread(target=self.play, daemon=True).start()
        elif line == "overlayshot":
            write_png(os.path.join(self.mods, "ViceOverlay.png"), 2, 2, b"\xff\x00\x00\xff" * 4)
        elif line == "GET_ENTITY_COORDS me false":
            return '{"ok":true,"lines":["$1 = (%.2f, %.2f, %.2f)"]}' % self.at
        elif line.startswith("SET_ENTITY_COORDS me "):
            if self.sticky:  # the stool holds the player through a move
                self.sticky -= 1
            else:
                self.at, self.driving = tuple(float(v) for v in line.split()[2:5]), False
        elif line == "CLEAR_PED_TASKS_IMMEDIATELY me false false" and not self.stubborn:
            self.seated = False
        elif line == "IS_PED_USING_ANY_SCENARIO me false":
            return '{"ok":true,"lines":["$4 = %s"]}' % ("true" if self.seated else "false")
        elif line == "IS_PED_IN_ANY_VEHICLE me false false false":
            return '{"ok":true,"lines":["$5 = %s"]}' % ("true" if self.driving else "false")
        elif line == "GET_GAME_TIMER" and self.held():
            return '{"ok":false,"lines":["not run: no script ran it within 10 s (the pause menu holds them)"]}'
        elif line == "money":
            return '{"ok":true,"lines":["wallet $50, stash $0, checking %s, savings $0"]}' % self.checking
        elif line.startswith("TASK_LEAVE_ANY_VEHICLE me 0 ") and (line.endswith(" 16") or not self.stuck_in):
            self.driving = False  # a warp (16) always takes the player out
        elif line == "HAS_COLLISION_LOADED_AROUND_ENTITY me":
            return '{"ok":true,"lines":["$6 = true"]}'
        elif line.startswith("spawn vehicle "):
            return '{"ok":true,"lines":["$7 = entity 4242:1"]}'
        elif line == "SET_PED_INTO_VEHICLE me $7 -1":
            self.driving = True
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


def frozen_game(line, room):
    """pipe_send of LINE to a pipe nobody reads or answers, with ROOM bytes of space: its answer (None when it wasn't back
    after 15 s), the seconds it took, and whether it let go of the pipe."""
    k = ctypes.windll.kernel32
    k.CreateNamedPipeW.restype = ctypes.c_void_p
    name = "vh-live-frozen-%d" % os.getpid()
    h = ctypes.c_void_p(k.CreateNamedPipeW(r"\\.\pipe" + "\\" + name, 3, 0, 1, room, room, 0, None))
    got, t0 = [], time.time()
    th = threading.Thread(target=lambda: got.append(pipe_send(line, timeout=1, name=name)), daemon=True)
    th.start()
    th.join(15)
    took, n = time.time() - t0, ctypes.c_ulong(1)
    chunk = ctypes.create_string_buffer(4096)
    while k.PeekNamedPipe(h, None, 0, None, ctypes.byref(n), None) and n.value:  # what was sent is still in there
        k.ReadFile(h, chunk, 4096, ctypes.byref(n), None)
    gone = not k.PeekNamedPipe(h, None, 0, None, ctypes.byref(n), None)  # fails once the other end is closed
    k.CloseHandle(h)  # frees a pipe_send that still waits
    th.join(5)
    return (got[0] if took < 15 and got else None), took, gone


def selftest():
    if os.name != "nt":
        print("live selftest: skipped (Windows named pipes)")
        return 0
    fails = []

    def expect(what, ok, detail=""):
        print("%s: %s%s" % ("PASS" if ok else "FAIL", what, " (%s)" % detail if detail else ""))
        if not ok:
            fails.append(what)

    for plugin, part, want in (("ViceHookTest", "drive", "settle 1 drive"), ("ViceMenu", "weather1", "settle 1 weather1"),
                               ("ViceHookTest", "others F4", "settle 1 others F4"), ("ViceMenu", "garage", "garage"),
                               ("ViceHookTest", "raycast hud", "raycast hud"), ("ViceMenu", "settle 5 peds", "settle 5 peds"),
                               ("ViceHookTest", "", ""), ("ViceHookTest", "hold", "hold"), ("ViceMenu", "default", "default"),
                               ("MyTest", "box", "box")):
        got = word_text(plugin, part)
        expect("the word file of %s for part %r says %r" % (plugin, part, want), got == want, repr(got))

    for what, line, room in (("never answers", "where", 65536), ("never reads, and the line doesn't fit", "x" * 100000, 512)):
        got, took, gone = frozen_game(line, room)
        expect("a game that %s: pipe_send comes back in time and lets go of the pipe" % what,
               got == "pipe: no answer within 1 s" and took < 6 and gone, "%s after %.1f s, let go: %s" % (got, took, gone))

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
               game.got == ["pad CONNECT", "reload", "overlayshot", "key F4", "GET_ENTITY_COORDS me false"], repr(game.got))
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

        # a window or frame picture: a pad press first, as the game's idle camera may be hiding the HUD
        globals()["IDLE_WAIT"] = 0
        game.script = [("picture", "idle1 frame"), "selftest: done (part): 0 PASS, 0 FAIL"]
        game.got = []
        res = run_part(mods, "idle", plugin="MyTest", out=os.path.join(tmp, "r7b"), minutes=0.2, pipe=name, specs="")
        expect("picture: a pad press before a frame picture (the idle camera), none before an overlay one",
               game.got == ["pad CONNECT", "reload", "pad LB 100", "frameshot"], repr(game.got))

        # fixedpic: one camera for before and after, a pad press before each, the camera gone at the end
        FixedCamera.FIRST_WAIT = 0
        game.script = [("fixedpic", "cam-before overlay 0.1"), "selftest PASS [strict]: changed",
                       ("fixedpic", "cam-after overlay 0"), "selftest: done (part): 1 PASS (0 accepted), 0 FAIL"]
        game.got = []
        res = run_part(mods, "cam", plugin="MyTest", out=os.path.join(tmp, "r8"), minutes=0.5, pipe=name, specs=specs)
        want = ["pad CONNECT", "reload", "pad CONNECT", "GET_ENTITY_COORDS me false", "GET_ENTITY_FORWARD_VECTOR me",
                'CREATE_CAMERA_WITH_PARAMS "DEFAULT_SCRIPTED_CAMERA" 100.00 -203.00 18.20 0 0 0 50 true 2',
                "POINT_CAM_AT_COORD 77 100.00 -200.00 10.00", "RENDER_SCRIPT_CAMS true false 0 true false 0",
                "pad LB 100", "overlayshot", "pad LB 100", "overlayshot",
                "RENDER_SCRIPT_CAMS false false 0 true false 0", "DESTROY_CAM 77 false"]
        expect("fixedpic: one camera behind and above the player for both pictures, a pad press before each, taken away "
               "at the end", game.got == want, repr(game.got))
        expect("fixedpic: both pictures checked, the part passes", res["verdict"] == "PASS" and res["passes"] == 3,
               summary(res, "cam"))

        # map_screen on drawn tab screens, at the two window sizes seen: the bar, one lit name and three white ones, over
        # a page that is not the map's colour. A sunset with the same pink is no tab screen
        for w, h in ((1264, 681), (1008, 537)):
            said = {}
            for lit in ("jason & lucia", "map", "brief", "progress", "pink sky", "pink bar", "bright bar"):
                rows = []
                for y in range(h):
                    bar = y < .085 * h and lit not in ("pink sky", "bright bar")
                    row = bytearray(bytes((41, 37, 53, 255) if bar else (150, 80, 150, 255)) * w)
                    if .035 * h <= y < .06 * h:
                        for tab, a, b in (("jason & lucia", .372, .451), ("map", .476, .496), ("brief", .521, .549), ("progress", .574, .627)):
                            for x in range(int(a * w), int(b * w)):  # as measured in the game
                                if x % 6 < 3:
                                    pink = tab == lit or lit in ("pink sky", "pink bar") or (lit == "bright bar" and tab == "map")
                                    row[x * 4:x * 4 + 3] = bytes((255, 120, 170) if pink else (240, 240, 240))
                    rows.append(bytes(row))
                write_png(os.path.join(tmp, "tabs.png"), w, h, b"".join(rows))
                said[lit] = map_screen(os.path.join(tmp, "tabs.png"))
            expect("map_screen: the map tab and the three others told at %dx%d, pink in another way is the game" % (w, h),
                   said == {"jason & lucia": "tab", "map": "map", "brief": "tab", "progress": "tab", "pink sky": "game",
                            "pink bar": "game", "bright bar": "game"}, repr(said))
        # the index list over a dark and a white map, with the arrow light and as the chosen icon. With only a part of it, or
        # with the clock where the title is, it isn't one
        cases = (("a dark map", {}, True), ("a white map", {"behind": 255}, True),
                 ("the arrow chosen", {"behind": 255, "tile": True}, True), ("no title", {"title": 0}, False),
                 ("the clock", {"title": 13}, False), ("no arrow", {"arrow": False}, False),
                 ("only the column of icons", {"behind": 255, "wide": 90}, False))
        for w, h in ((1264, 681), (1008, 537), (1580, 851)):
            said = {}
            for what, drawn, _ in cases:
                draw_index(os.path.join(tmp, "index.png"), w, h, **drawn)
                said[what] = map_screen(os.path.join(tmp, "index.png")) == "index"
            expect("map_screen: the index list over any map at %dx%d, and nothing that has only a part of it" % (w, h),
                   said == {what: want for what, _, want in cases}, repr(said))
        write_png(os.path.join(tmp, "none.png"), 0, 0, b"")
        expect("map_screen: an empty picture is the game", map_screen(os.path.join(tmp, "none.png")) == "game")

        # pausemappic: a stand-in screen that follows the pad presses the pipe got (game, map, the index on tab 0 or 1,
        # in the column of tabs or in the tab's list, which is 3 pages of 10 rows and scrolls with DOWN). BACK opens the
        # screen in OPENS and closes the pause menu, as in the game. From another tab ("tabN") RB goes round the four
        opens, stays, looks_like = ["map"], [False], [""]  # STAYS: B closes nothing. LOOKS_LIKE: what the game itself looks like

        def screen_now(got, scrolled=False):
            st, tab, column, row = "game", 0, False, 0
            for l in got:
                b = l.split()[1] if l.startswith("pad ") else ""
                if b == "B" and stays[0]:
                    continue
                if st == "game" and b == "BACK":
                    st = opens[0]
                elif st != "index" and b in ("BACK", "B"):
                    st = "game"
                elif st.startswith("tab") and b == "RB":
                    st = {"tab0": "map", "tab2": "tab3", "tab3": "tab0"}[st]
                elif st == "map" and b == "RIGHT":
                    st, tab, column, row = "index", 0, False, 0
                elif st == "index" and b == "LEFT":
                    column = True
                elif st == "index" and b == "RIGHT" and column:
                    column = False
                elif st == "index" and b == "DOWN" and column:
                    tab, row = (tab + 1) % 2, 0
                elif st == "index" and b == "DOWN":
                    row = min(row + 1, 29)
                elif b == "B":
                    st = {"index": "map", "map": "game"}.get(st, st)
            return (st, tab, row // 10) if scrolled else (st, tab)

        def fake_shoot(pid, png):
            st, tab, page = screen_now(game.got, True)
            st = looks_like[0] or st if st == "game" else st
            w, h = 64, 36
            px = bytearray()
            for y in range(h):
                for x in range(w):
                    c = (120, 120, 120)
                    if st.startswith("tab"):  # the page, the dark bar and the lit name in it
                        lo, hi = MAP_TABS[int(st[3])][1:]
                        c = (150, 80, 150) if y >= 4 else (255, 120, 170) if y == 1 and lo + .02 < x / w < hi - .01 else (41, 37, 53)
                    if st in ("map", "index"):
                        c = (0x14, 0x1C, 0x34)
                        if y < 3 and st == "map":  # the dark bar with MAP lit in it
                            c = (255, 120, 170) if y == 1 and .47 < x / w < .5 else (41, 37, 53)
                        if st == "index" and x < 20:
                            c = (0x1C, 0x20, 0x2C) if not (y < 10 and x < 8 + 8 * tab) else (250, 250, 250)
                            if 12 + 4 * page <= y < 14 + 4 * page:
                                c = (250, 250, 250)
                    px += bytes(c) + b"\xff"
            write_png(png, w, h, bytes(px))
            return True
        was_shoot, was_index = window_picture, index_list
        # these screens are too small for a title and an arrow, which have their own cases above: the panel's colour tells here
        globals()["index_list"] = lambda w, h, rows: rows[h - 1][0][:3] == (0x1C, 0x20, 0x2C)
        globals()["PAD_SETTLE"], globals()["window_picture"] = 0.01, fake_shoot
        game.held = lambda: screen_now(game.got)[0] != "game"
        try:
            game.script = [("pausemappic", "pm"), "selftest: done (part): 0 PASS (0 accepted), 0 FAIL"]
            game.got = []
            res = run_part(mods, "pm", plugin="MyTest", out=os.path.join(tmp, "r9"), minutes=0.5, pipe=name, specs="")
            pics = sorted(f for f in os.listdir(os.path.join(tmp, "r9", "shots")) if f.endswith(".png"))
            expect("pausemappic: the map and each tab of its index pictured, then back in the game, and the part told",
                   pics == ["pm-01.png", "pm-02.png", "pm-map.png"] and screen_now(game.got)[0] == "game" and
                   any(a.startswith("pausemappic pm -> map and 2 index tabs pictured, back in the game") for a in res["asks"]),
                   "%s; %s; %r" % (pics, res["asks"], game.got))
            for first, presses in (("tab0", 1), ("tab2", 3)):
                opens[0], game.got = first, []
                res = run_part(mods, "pm", plugin="MyTest", out=os.path.join(tmp, "r9-" + first), minutes=0.5, pipe=name, specs="")
                expect("pausemappic: BACK opens tab %s, RB x%d goes to the map, then as before" % (first[3], presses),
                       any(a.startswith("pausemappic pm -> map and 2 index tabs pictured, back in the game") for a in res["asks"]) and
                       screen_now(game.got)[0] == "game" and game.got.count("pad RB 200") == presses and
                       game.got.count("pad BACK 200") == 1, "%s; %r" % (res["asks"], game.got))
            opens[0], game.got = "odd", []  # a menu that looks like the game: only the held scripts give it away
            out = os.path.join(tmp, "r9-odd")
            res = run_part(mods, "pm", plugin="MyTest", out=out, minutes=0.5, pipe=name, specs="")
            expect("pausemappic: a screen that isn't known is kept, and closed before a second BACK and at the end",
                   any("didn't open after 2 BACK presses, back in the game" in a for a in res["asks"]) and
                   screen_now(game.got)[0] == "game" and game.got.count("pad BACK 200") == 2 and
                   os.path.exists(os.path.join(out, "pm-unknown.png")) and not os.listdir(os.path.join(out, "shots")),
                   "%s; %r; %s" % (res["asks"], game.got, os.listdir(out)))
            opens[0], game.got = "tab0", []
            game.script = [("fixture", "pausemap"), "selftest: done (part): 0 PASS (0 accepted), 0 FAIL"]
            out = os.path.join(tmp, "r9-fix")
            res = run_part(mods, "fixmap", plugin="MyTest", out=out, minutes=0.5, pipe=name, specs="")
            expect("fixture pausemap: the map from another tab, closed after the part, no picture left to fail it",
                   "fixture pausemap -> the pause map is open" in res["asks"] and res["verdict"] == "PASS" and
                   "the pause map at the end, back in the game" in res["asks"] and screen_now(game.got)[0] == "game" and
                   not os.listdir(os.path.join(out, "shots")), "%s; %s; %r" % (res["verdict"], res["asks"], game.got))
            opens[0], stays[0], game.got = "odd", True, []
            game.script = [("pausemappic", "pm"), "selftest: done (part): 0 PASS (0 accepted), 0 FAIL"]
            res = run_part(mods, "pm", plugin="MyTest", out=os.path.join(tmp, "r9-stays"), minutes=0.5, pipe=name, specs="")
            expect("pausemappic: a menu that B doesn't close ends it after one BACK and 4 B, and it says so",
                   any(a.endswith("didn't open after 1 BACK press; still not back in the game after 4 B presses") for a in res["asks"]) and
                   game.got.count("pad BACK 200") == 1, "%s; %r" % (res["asks"], game.got))
            was_first, FixedCamera.FIRST_WAIT = FixedCamera.FIRST_WAIT, 0
            for ask in (("pausemappic", "pm"), ("legendpic", "pm"), ("fixture", "pausemap")):
                game.script, game.got = [("fixedpic", "cam overlay 0"), ask, "selftest: done (part): 0 PASS (0 accepted), 0 FAIL"], []
                res = run_part(mods, "pm", plugin="MyTest", out=os.path.join(tmp, "r9-again-" + ask[0]), minutes=0.5, pipe=name, specs="")
                last = max(i for i, l in enumerate(game.got) if l == "pad B 200")
                expect("%s: a menu that is still open gets 4 more B at the part's end, before the camera goes" % ask[0],
                       game.got.count("pad B 200") == 8 and "DESTROY_CAM 77 false" in game.got[last:] and
                       "the pause map at the end; still not back in the game after 4 B presses" in res["asks"],
                       "%s; %r" % (res["asks"], game.got))
            FixedCamera.FIRST_WAIT = was_first
            opens[0], stays[0], looks_like[0], game.got = "game", False, "map", []
            said = pausemap_pictures(0, tmp, "neon", name)
            expect("pausemappic: a scene that looks like the map isn't taken for it while the scripts run, and gets no B",
                   said == "the map didn't open after 3 BACK presses, back in the game" and "pad B 200" not in game.got and
                   "pad LEFT 200" not in game.got, "%s; %r" % (said, game.got))
            opens[0], looks_like[0] = "map", ""

            # the pipe with a fault: FAULT(line) gives a bad answer, or None for the game's own
            sent, was_send = [], pipe_send

            def faulty(fault, work):
                del sent[:]
                game.got = []
                globals()["pipe_send"] = lambda line, timeout=0, name="": sent.append(line) or fault(line) or was_send(line, timeout, name)
                try:
                    return work()
                finally:
                    globals()["pipe_send"] = was_send
            no = "pipe: no answer within 20 s"
            said = faulty(lambda l: no, lambda: pausemap_pictures(0, tmp, "dead", name))
            expect("pausemappic: a pipe that gives no answer ends it at the first line, not after a row of presses",
                   said == "failed: " + no and len(sent) == 1, "%s; %r" % (said, sent))
            opens[0] = "tab0"
            busy = lambda l: "pipe: busy" if l.startswith("pad RB") else None  # noqa: E731
            said = faulty(busy, lambda: pausemap_pictures(0, tmp, "busy", name))
            expect("pausemappic: a bad answer with a menu open: the menu is closed",
                   said == "failed: pipe: busy, back in the game" and screen_now(game.got)[0] == "game", "%s; %r" % (said, sent))
            said = faulty(busy, lambda: fixture("pausemap", None, name, 1, tmp))
            expect("fixture pausemap: the same", said == (False, "failed: pipe: busy, back in the game") and
                   screen_now(game.got)[0] == "game", "%s; %r" % (said, sent))
            said = faulty(lambda l: no if "pad BACK 200" in sent[:-1] else None, lambda: pausemap_pictures(0, tmp, "gone", name))
            expect("pausemappic: a pipe that stops with a menu open: one more try, and it says that a menu may be open",
                   said == "failed: %s; still not back in the game, a menu may be open: %s" % (no, no) and len(sent) == 4, "%s; %r" % (said, sent))
            opens[0] = "map"
            late = lambda l: '{"ok":true,"lines":["1"]}' if l == "GET_GAME_TIMER" and sent.count(l) == 1 else None  # noqa: E731
            said = faulty(late, lambda: pausemap_pictures(0, tmp, "late", name))
            expect("pausemappic: a menu that comes late is seen, and gets no second BACK",
                   said == "map and 2 index tabs pictured, back in the game" and sent.count("pad BACK 200") == 1, "%s; %r" % (said, sent))
            once = lambda l: "pipe: busy" if l == "pad B 200" and sent.count(l) == 1 else None  # noqa: E731
            said = faulty(once, lambda: pausemap_pictures(0, tmp, "once", name))
            expect("pausemappic: one bad answer in the close: it is tried again",
                   said == "map and 2 index tabs pictured, back in the game" and screen_now(game.got)[0] == "game", "%s; %r" % (said, sent))
            game.got = []

            def no_index(pid, png):  # the index's pictures can't be written
                if screen_now(game.got)[0] == "index":
                    raise PermissionError("the file is held")
                return fake_shoot(pid, png)
            for what, work in (("pausemappic", pausemap_pictures), ("legendpic", legend_pictures)):
                game.got = []
                said = work(0, tmp, "noindex", pipe=name, shoot=no_index)
                expect("%s: no picture of the index: it says why" % what, said ==
                       "the map's index didn't open after 3 RIGHT presses (picture: the file is held), back in the game", said)
            game.got, was_opens, opens[0] = [], opens[0], "tab0"
            keep, shots_taken = os.path.join(tmp, "old-unknown.png"), []

            def gone(pid, png):  # one picture, of another tab, then the window gives none
                shots_taken.append(png)
                return len(shots_taken) == 1 and fake_shoot(pid, png)
            pm = PauseMap(0, os.path.join(tmp, "old.probe.png"), name, gone, keep)
            said = pm.run(pm.open)
            expect("pausemappic: a picture from before isn't kept as the screen that isn't known", not os.path.exists(keep) and
                   said == "the map didn't open after 2 BACK presses, back in the game", said)
            opens[0], game.got = was_opens, []

            def held_file(pid, png):
                raise PermissionError("the file is held")
            globals()["window_picture"] = held_file
            said = fixture("pausemap", None, name, 1, tmp)
            globals()["window_picture"] = fake_shoot
            expect("fixture pausemap: a picture that can't be taken: the menu is closed, and it says why",
                   said == (False, "the map didn't open after 2 BACK presses (picture: the file is held), back in the game") and
                   screen_now(game.got)[0] == "game", "%s; %r" % (said, game.got))
            game.got, stays[0] = [], True

            def half(pid, png):  # the index's pictures break off
                if screen_now(game.got)[0] == "index" and not png.endswith(".probe.png"):
                    raise ValueError("half a picture")
                return fake_shoot(pid, png)
            said = pausemap_pictures(0, tmp, "half", name, half)
            expect("pausemappic: an error in its pictures and a menu that stays open are both told",
                   said == "failed: half a picture; still not back in the game after 4 B presses", said)
            stays[0], game.got, was_end, word_then = False, [], PauseMap.end, []

            def broken(self):
                word_then.append(open(os.path.join(mods, "MyTest.selftest")).read())
                raise ValueError("the close broke")
            game.script = [("fixture", "pausemap"), "selftest: done (part): 0 PASS (0 accepted), 0 FAIL"]
            out, PauseMap.end = os.path.join(tmp, "r9-broken"), broken
            try:
                res = run_part(mods, "fixmap", plugin="MyTest", out=out, minutes=0.5, pipe=name, specs="")
            finally:
                PauseMap.end = was_end
            expect("an error in the close at a part's end: the word file says hold and the results are written",
                   word_then == ["hold"] and "not put back at the end: the close broke" in res["asks"] and
                   all(os.path.exists(os.path.join(out, f)) for f in ("lines.txt", "asks.txt", "result.json")), repr(res["asks"]))
            opens[0] = "map"
            game.script = [("legendpic", "lg"), "selftest: done (part): 0 PASS (0 accepted), 0 FAIL"]
            game.got = []
            res = run_part(mods, "lg", plugin="MyTest", out=os.path.join(tmp, "r9b"), minutes=0.5, pipe=name, specs="")
            pics = sorted(f for f in os.listdir(os.path.join(tmp, "r9b", "shots")) if f.endswith(".png"))
            expect("legendpic: each tab's list pictured until the first comes round, then back in the game",
                   pics == ["lg-tab1.png", "lg-tab2.png"] and screen_now(game.got)[0] == "game" and
                   any(a.startswith("legendpic lg -> 2 index tabs pictured, back in the game") for a in res["asks"]),
                   "%s; %s" % (pics, res["asks"]))
            game.script = [("legendpic", "lg tab=2"), "selftest: done (part): 0 PASS (0 accepted), 0 FAIL"]
            game.got = []
            res = run_part(mods, "lgt", plugin="MyTest", out=os.path.join(tmp, "r9c"), minutes=0.5, pipe=name, specs="")
            pics = sorted(f for f in os.listdir(os.path.join(tmp, "r9c", "shots")) if f.endswith(".png"))
            expect("legendpic tab=2: tab 2's list a page at a time until it stops changing, then back in the game",
                   pics == ["lg-tab2-p1.png", "lg-tab2-p2.png", "lg-tab2-p3.png"] and screen_now(game.got)[0] == "game" and
                   any(a.startswith("legendpic lg tab=2 -> tab 2: 3 pages pictured, back in the game") for a in res["asks"]),
                   "%s; %s" % (pics, res["asks"]))
            game.script = [("legendpic", "lw walk"), "selftest: done (part): 0 PASS (0 accepted), 0 FAIL"]
            game.got = []
            res = run_part(mods, "lw", plugin="MyTest", out=os.path.join(tmp, "r9d"), minutes=0.5, pipe=name, specs="")
            pics = sorted(f for f in os.listdir(os.path.join(tmp, "r9d", "shots")) if f.endswith(".png"))
            shoulders = [l.split()[1] for l in game.got if l.split()[1:2] in (["LB"], ["RB"], ["LT"], ["RT"])]
            expect("legendpic walk: 5 pictures down each of 2 tabs, then LB, RB, LT, RT on the map, then back in the game",
                   pics == ["lw-walk-%02d.png" % i for i in range(1, 15)] and shoulders == ["LB", "RB", "LT", "RT"] and
                   screen_now(game.got)[0] == "game" and
                   any(a.startswith("legendpic lw walk -> 2 tabs walked, 14 pictures, back in the game") for a in res["asks"]),
                   "%s; %s; %s" % (pics, shoulders, res["asks"]))
            game.script = [("pausemappic", "stuck"), "selftest: done (part): 0 PASS (0 accepted), 0 FAIL"]
            game.got = []
            globals()["window_picture"] = lambda pid, png: False  # no window to picture
            res = run_part(mods, "stuck", plugin="MyTest", out=os.path.join(tmp, "r10"), minutes=0.5, pipe=name, specs="")
            none = os.path.join(mods, "shots", "stuck.none")
            expect("pausemappic: no map, the reason in NAME.none for the part",
                   os.path.exists(none) and "didn't open" in open(none).read(), "; ".join(res["asks"]))
            expect("pausemappic: without a picture the menu is closed all the same", screen_now(game.got)[0] == "game" and
                   any("back in the game" in a for a in res["asks"]), "%s; %r" % (res["asks"], game.got))
        finally:
            globals()["PAD_SETTLE"], globals()["window_picture"] = 1.0, was_shoot
            globals()["index_list"] = was_index
            game.held = lambda: False

        # fixtures: a player seated on a stool lets go and stands at the place; a car; a scenario that won't let go
        globals()["FIXTURE_WAIT"] = 0.0
        try:
            game.seated, game.got, game.sticky = True, [], 2
            game.script = [("fixture", "onfoot keys"), ("fixture", "car"), "selftest: done (part): 0 PASS (0 accepted), 0 FAIL"]
            res = run_part(mods, "fx", plugin="MyTest", out=os.path.join(tmp, "r11"), minutes=0.5, pipe=name, specs="")
            first = [l for l in game.got if l.startswith(("CLEAR_PED_TASKS_IMMEDIATELY", "SET_ENTITY_COORDS"))]
            expect("fixture onfoot keys: let go of the stool first, then stood 1.5 m over the keys spot, checked",
                   first[:2] == ["CLEAR_PED_TASKS_IMMEDIATELY me false false", "SET_ENTITY_COORDS me -2328.35 -5819.51 2.74 false false false false -1.0"]
                   and any(a.startswith("fixture onfoot keys -> there on move 3; at -2328.") for a in res["asks"]),
                   "%r; %s" % (first, res["asks"]))
            expect("fixture car: a spawned car's driver seat, checked",
                   "SET_PED_INTO_VEHICLE me $7 -1" in game.got and any(a.startswith("fixture car -> at") for a in res["asks"]),
                   "; ".join(res["asks"]))
            game.script = [("fixture", "onfoot"), "selftest: done (part): 0 PASS (0 accepted), 0 FAIL"]  # out of that car
            game.got = []
            res = run_part(mods, "fx3", plugin="MyTest", out=os.path.join(tmp, "r13"), minutes=0.5, pipe=name, specs="")
            order = [l for l in game.got if l.startswith(("TASK_LEAVE_ANY_VEHICLE", "CLEAR_PED_TASKS_IMMEDIATELY"))]
            expect("fixture onfoot after car: out of the car the game's way first, before any clear-tasks",
                   not game.driving and order[:2] == ["TASK_LEAVE_ANY_VEHICLE me 0 0", "CLEAR_PED_TASKS_IMMEDIATELY me false false"]
                   and any("out of the vehicle" in a for a in res["asks"]), "%r; %s" % (order[:3], res["asks"]))
            game.driving, game.stuck_in, game.got = True, True, []
            res = run_part(mods, "fx4", plugin="MyTest", out=os.path.join(tmp, "r14"), minutes=0.5, pipe=name, specs="")
            expect("fixture onfoot from a car that won't let the player out: warped out (flag 16)", not game.driving and
                   "TASK_LEAVE_ANY_VEHICLE me 0 16" in game.got and any("(warped)" in a for a in res["asks"]),
                   "; ".join(res["asks"]))
            game.stuck_in = False
            ok1, said1 = fixture("checking", pipe=name)
            game.checking = "$2300"
            ok2, said2 = fixture("checking", pipe=name)
            expect("fixture checking: not open says which save to boot, open passes with the balance",
                   not ok1 and "-Backup" in said1 and ok2 and "checking $2300" in said2, "%s | %s" % (said1, said2))
            game.seated, game.stubborn, game.driving = True, True, False
            game.script = [("fixture", "onfoot"), ("fixture", "onfoot nowhere"), "selftest: done (part): 0 PASS (0 accepted), 0 FAIL"]
            res = run_part(mods, "fx2", plugin="MyTest", out=os.path.join(tmp, "r12"), minutes=0.5, pipe=name, specs="")
            none = os.path.join(mods, "shots", "onfoot.none")
            expect("fixture onfoot: a scenario that won't let go, and a place that isn't one, go to NAME.none",
                   os.path.exists(none) and "neither a name" in open(none).read() and
                   any("still in a scenario" in a for a in res["asks"]), "; ".join(res["asks"]))
        finally:
            globals()["FIXTURE_WAIT"], game.stubborn, game.seated, game.at = 1.0, False, False, (100.0, -200.0, 10.0)

        game.script = ["selftest FAIL [strict]: three (it broke)", "selftest: done (part): 0 PASS, 1 FAIL"]
        game.got = []
        res = run_part(mods, "three", plugin="MyTest", out=os.path.join(tmp, "r2"), minutes=0.5, pipe=name)
        expect("a failing check fails the part", res["verdict"] == "FAIL" and res["fails"] == 1, summary(res, "three"))

        ok, done1 = "selftest PASS [strict]: one", "selftest: done (part): 1 PASS (0 accepted), 0 FAIL"
        for what, script, verdict, n in (
                ("a SETUP line makes a part with no FAIL end as SETUP", [ok, "selftest SETUP: brake bias (no road there)", done1], "SETUP", 1),
                ("so does an INFO line whose name ends in SETUP", [ok, "selftest INFO: B54 S3c SETUP (no item with slots)", done1], "SETUP", 1),
                ("an INFO line that only has the word in it doesn't", [ok, "selftest INFO: the pair (after SETUP (once))", done1], "PASS", 0),
                ("a FAIL beside a SETUP line is still a FAIL", ["selftest SETUP: two (no car)", "selftest FAIL [strict]: one (it broke)",
                                                                "selftest: done (part): 0 PASS, 1 FAIL"], "FAIL", 1)):
            game.script = script
            res = run_part(mods, "setup", plugin="MyTest", out=os.path.join(tmp, "r2s"), minutes=0.5, pipe=name)
            line = summary(res, "setup")
            expect(what, res["verdict"] == verdict and res["setups"] == n and line.startswith("live: %s part setup: " % verdict) and
                   ("%d SETUP" % n in line) == bool(n) and "not run" not in line, line)

        game.script = ["selftest PASS [strict]: four"]
        res = run_part(mods, "four", plugin="MyTest", out=os.path.join(tmp, "r3"), minutes=0.05, pipe=name)
        expect("a part with no done line is not a pass", res["verdict"] == "NO DONE LINE", summary(res, "four"))

        # a part behind a pause menu that stays open says nothing more: it ends early, and is never a pass or a SETUP
        fast = (0.4, 0.1, 3)
        bad, setup1 = "selftest FAIL [strict]: one (it broke)", "selftest SETUP: two (no car)"
        for what, script, ticks, want, asked in (
                ("a silent part with no script running ends early", ["selftest PASS [strict]: one"], [True], (True, 1, 0, 0), 3),
                ("its FAIL is still counted", ["selftest PASS [strict]: one", bad], [True], (True, 1, 1, 0), 3),
                ("its SETUP line doesn't make it a SETUP", [setup1], [True], (True, 0, 0, 1), 3),
                ("a silent part whose scripts run goes on", ["selftest PASS [strict]: one"], [False], (False, 1, 0, 0), 4),
                ("one answer in between starts the count again", ["selftest PASS [strict]: one"],
                 [True, True, False, True, True, False], (False, 1, 0, 0), 6)):
            game.script, game.no_tick, game.asked, game.got = script, list(ticks), 0, []
            t1 = time.time()
            res = run_part(mods, "hung", plugin="MyTest", out=os.path.join(tmp, "r3h"), minutes=0.05, pipe=name, hung=fast)
            took, line = time.time() - t1, summary(res, "hung")
            expect(what, res["verdict"] == "NO DONE LINE" and line.startswith("live: NO DONE LINE ") and
                   (bool(res["held"]), res["passes"], res["fails"], res["setups"]) == want and (took < 2.5) == want[0] and
                   ("ended early, nothing logged" in line) == want[0] and
                   (game.asked == asked if want[0] else game.asked >= asked), "%d asked, %.1f s; %s" % (game.asked, took, line))
        game.script, game.no_tick, game.asked, game.got = ["selftest PASS [strict]: one", done1], [True], 0, []
        res = run_part(mods, "hung", plugin="MyTest", out=os.path.join(tmp, "r3i"), minutes=0.5, pipe=name, hung=fast)
        expect("a part that comes to its done line isn't asked about", res["verdict"] == "PASS" and not game.asked and
               not res["held"], summary(res, "hung"))
        game.no_tick, game.got = [], []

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

        game.view, game.got = "view: held: WindowsTerminal.exe covers the game (pads wait until it's in view)", []
        game.script = ["selftest: done (part): 0 PASS (0 accepted), 0 FAIL"]
        res = run_part(mods, "held", plugin="MyTest", out=os.path.join(tmp, "r11"), minutes=0.5, pipe=name)
        expect("covered at the start: said with what covers the game, and the part runs as usual",
               res["verdict"] == "PASS" and "WindowsTerminal.exe" in res["view"] and "reload" in game.got,
               summary(res, "held") + "; " + res["view"])
        game.view = "view: the game is in front (pads reach it)"
        game.script = ["focus: another program covers the game or it's minimized: pads wait until it's in view",
                       "selftest: done (part): 0 PASS (0 accepted), 0 FAIL"]
        game.got = []
        game.view = ["view: the game is in front (pads reach it)",
                     "view: held: Teams.exe covers the game (pads wait until it's in view)"]
        res = run_part(mods, "midway", plugin="MyTest", out=os.path.join(tmp, "r12"), minutes=0.5, pipe=name)
        expect("ViceHook's covered line is known in both wordings (0.26.0's and the one after)",
               all(COVERED.search(t) for t in ("focus: another program covers the game or it's minimized: pads wait until it's in view",
                                                "focus: another program covers the game or it's minimized: a player's own pad waits until "
                                                "the game is in view; pipe presses still pass")), "")
        expect("covered during a part: said with what covers the game, and the part still ends on its done line",
               res["verdict"] == "PASS" and any("during the part: view: held: Teams.exe" in a for a in res["asks"]),
               summary(res, "midway") + "; " + "; ".join(res["asks"]))
        game.view = "view: the game is in front (pads reach it)"
        game.script = ["pad press over: the layer read XInput slot 0 0 times and SDL buttons 0 times while it was down",
                       "selftest FAIL [strict]: the pause menu opened", "selftest: done (part): 0 PASS (0 accepted), 1 FAIL"]
        res = run_part(mods, "unread", plugin="MyTest", out=os.path.join(tmp, "r13"), minutes=0.5, pipe=name)
        expect("a failed part names pad presses the game never read as the likely cause",
               res["verdict"] == "FAIL" and "likely: 1 pad press the game never read" in summary(res, "unread"),
               summary(res, "unread"))
        # The game's own mods folder against the one the part is run in
        game.script = ["selftest: done (part): 0 PASS (0 accepted), 0 FAIL"]
        new_asi = os.path.join(tmp, "New.asi")
        with open(new_asi, "w") as f:
            f.write("new")
        elsewhere = os.path.join(tmp, "a longer folder name")
        os.makedirs(os.path.join(elsewhere, "shots"))
        kept = os.path.join(elsewhere, "shots", "old.txt")
        with open(kept, "w") as f:
            f.write("kept")

        def stops(what, says, pipe=name, any_folder=False):
            """A run in ELSEWHERE has to stop with SAYS in its line, and leave the folder, the game and OUT alone"""
            game.got = []
            res = run_part(elsewhere, "x", plugin="MyTest", asi=[new_asi], out=os.path.join(tmp, "other"), minutes=0.5,
                           pipe=pipe, any_folder=any_folder)
            left = sorted(os.path.relpath(os.path.join(d, f), elsewhere) for d, ds, fs in os.walk(elsewhere) for f in fs + ds)
            line = summary(res, "x")
            expect(what + ": stops before it writes, removes or sends anything",
                   res["verdict"] == "SETUP" and all(t in line for t in says) and "FAIL" not in line
                   and left == ["shots", os.path.join("shots", "old.txt")] and game.got == []
                   and not os.path.exists(os.path.join(tmp, "other")), "%s; %s; %s" % (line, left, game.got))

        unseen = os.path.join(tmp, "unseen")
        for flag in (False, True):
            f = ", --any-folder" if flag else ""
            stops("another folder than the game's" + f, ("another mods folder", mods, elsewhere), any_folder=flag)
            stops("no game on the pipe" + f, ("no answer", "pipe: [Errno"), pipe=name + "none", any_folder=flag)
            game.folder, was = "", game.lost
            game.lost = "not run: no script ran it within 10 s (the pause menu holds them)"
            stops("a game whose scripts are held" + f, ("no answer", "the pause menu holds them"), any_folder=flag)
            game.lost = was
            for folder in ("", unseen, mods):
                game.folder = folder
                res = run_part(os.path.join(tmp, "not there"), "x", plugin="MyTest", out=os.path.join(tmp, "other"),
                               minutes=0.5, pipe=name, any_folder=flag)
                expect("a folder that isn't there is not made (the game says %s%s)" % (folder and os.path.basename(folder) or "none", f),
                       res["verdict"] == "SETUP" and not os.path.exists(os.path.join(tmp, "not there"))
                       and not os.path.exists(os.path.join(tmp, "other")), summary(res, "x"))
        res = run_part(mods.upper().replace("\\", "/") + "/", "x", plugin="MyTest", asi=[new_asi], out=os.path.join(tmp, "case"),
                       minutes=0.5, pipe=name)
        expect("the game's folder in other case and slashes runs", res["verdict"] == "PASS"
               and os.path.exists(os.path.join(mods, "New.asi")), summary(res, "x"))
        short = ctypes.create_unicode_buffer(1024)
        ctypes.windll.kernel32.GetShortPathNameW(elsewhere, short, 1024)
        if short.value and short.value.lower() != elsewhere.lower():  # a drive may have short names off
            expect("a short name is the same folder", not other_folder(short.value, elsewhere), short.value)
        else:
            print("no short names on this drive: that check is left out")
        import _winapi
        link = os.path.join(tmp, "link")
        _winapi.CreateJunction(mods, link)
        try:
            expect("a link to the game's folder is the same folder", not other_folder(link, mods) and not other_folder(mods, link), "")
        finally:
            os.rmdir(link)  # the link only
        for n, (folder, what, says) in enumerate((("", "a ViceHook that doesn't know where", "older than 0.16.0"),
                                                  (unseen, "a folder that can't be seen from here", unseen))):
            game.folder, said = folder, []
            stops(what, (says, "--any-folder"))
            res = run_part(mods, "x", plugin="MyTest", out=os.path.join(tmp, "unknown%d" % n), minutes=0.5, pipe=name,
                           say=said.append, any_folder=True)
            expect(what + ", --any-folder: runs and says the folder wasn't checked",
                   res["verdict"] == "PASS" and any(says in t and "wasn't checked" in t for t in said), summary(res, "x"))
        game.folder = mods
        found = [(pipe_send("where", timeout=5, name=name), game_pid(name))[1] for _ in range(50)]
        expect("the game's process is the one that answers on the pipe, also right after another client",
               found == [os.getpid()] * 50, "%d of 50" % found.count(os.getpid()))
        expect("no process for a pipe name nothing answers on", game_pid(name + "none") == 0, "")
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
    r.add_argument("--any-folder", action="store_true", help="go on when the game doesn't say its mods folder (a ViceHook "
                   "older than 0.16.0) or it can't be seen from here; a folder known to be another still stops")
    for q in (p, r):
        q.add_argument("--pipe", default=PIPE, help="the game's [pipe] name in ViceHook.ini (else VICEHOOK_PIPE, else ViceHook)")
    sub.add_parser("selftest")
    a = ap.parse_args()
    if a.cmd == "selftest":
        return selftest()
    if a.cmd == "pipe":
        print(pipe_send(" ".join(a.line), name=a.pipe))
        return 0
    res = run_part(a.mods, a.part, a.plugin, a.asi, a.out, a.minutes, a.pid, pipe=a.pipe, specs=a.specs,
                   any_folder=a.any_folder)
    for line in res["lines"]:
        m = re.search(r"(?:selftest|live|shot) (PASS|FAIL).*|selftest (?:SETUP|INFO).*|selftest: done.*", line)
        if m and (CHECK.search(line) or SETUPS.search(line) or "selftest: done" in m.group(0)):
            print(m.group(0))
    print(summary(res, a.part))
    return 0 if res["verdict"] == "PASS" else 1


if __name__ == "__main__":
    sys.exit(main())
