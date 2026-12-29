"""Tests the plugin simulator's ViceHook.dll with calls from several threads at once, as a plugin with a thread of its own makes.

  python tests/simthreads.py build/Release build/vhsim

Every line has to be in the transcript once, whole, and every page has to have its own item. No plugin and no game.
"""
import collections
import ctypes
import os
import subprocess
import sys
import threading

THREADS, ROUNDS = 6, 500


class Item(ctypes.Structure):  # VhMenuItem
    _fields_ = [("size", ctypes.c_uint32), ("kind", ctypes.c_int), ("label", ctypes.c_char_p), ("options", ctypes.c_char_p),
                ("value", ctypes.c_int), ("min", ctypes.c_int), ("max", ctypes.c_int), ("step", ctypes.c_int), ("link", ctypes.c_int),
                ("callback", ctypes.c_void_p), ("ctx", ctypes.c_void_p)]


def work(sim):
    dll = ctypes.CDLL(os.path.abspath(os.path.join(sim, "ViceHook.dll")))
    dll.menuPageAdd.argtypes = [ctypes.c_void_p, ctypes.c_char_p]
    dll.sim_line.restype = ctypes.c_char_p
    wrong = []

    def caller(t):
        out, label = Item(), ctypes.create_string_buffer(80)
        for i in range(ROUNDS):
            name = b"thread %d round %d, long enough to need memory of its own" % (t, i)
            dll.logLine(name)
            page = dll.menuPageAdd(None, name)
            item = dll.menuItemAdd(page, ctypes.byref(Item(size=ctypes.sizeof(Item), label=name)))
            dll.menuPageList(None, 0)
            if dll.menuItemInfo(page, item, ctypes.byref(out), label, 80, None, 0) or label.value != name:
                wrong.append("page %d has %r, not %r" % (page, label.value, name))
            if i % 2:
                dll.menuPageRemove(page)
            dll.sim_line(dll.sim_lines() - 1)

    all_threads = [threading.Thread(target=caller, args=(t,)) for t in range(THREADS)]
    for t in all_threads:
        t.start()
    for t in all_threads:
        t.join()
    lines = collections.Counter(dll.sim_line(i) for i in range(dll.sim_lines()))
    for t in range(THREADS):
        for i in range(ROUNDS):
            name = b"thread %d round %d, long enough to need memory of its own" % (t, i)
            if lines[b"log: " + name] != 1:
                wrong.append("%r is there %d times" % (name, lines[b"log: " + name]))
    left = dll.menuPageList(None, 0)
    if left != THREADS * ROUNDS // 2:
        wrong.append("%d pages are left, not %d" % (left, THREADS * ROUNDS // 2))
    for w in wrong[:5]:
        print("simthreads: " + w)
    return 1 if wrong else 0


def main():
    if len(sys.argv) == 3 and sys.argv[1] == "--work":
        code = work(sys.argv[2])
        sys.stdout.flush()
        os._exit(code)
    # in a process of its own: a crash there is a result here
    p = subprocess.run([sys.executable, "-B", os.path.abspath(__file__), "--work", sys.argv[2]], capture_output=True, text=True, timeout=60)
    if p.returncode:
        raise SystemExit("simthreads: FAIL: the simulator gave 0x%08X %s" % (p.returncode & 0xFFFFFFFF, (p.stdout + p.stderr)[-600:]))
    print("simthreads: PASS: %d threads, %d rounds each" % (THREADS, ROUNDS))


if __name__ == "__main__":
    main()
