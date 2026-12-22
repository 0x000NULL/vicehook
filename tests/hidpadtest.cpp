// PlayStation pads' HID reports to XInput (src/hidpad.h), all made up here: every report form of a DualShock 4 and a
// DualSense, with each button, stick and trigger. Then lengths and reports that have to be refused, and the read loop on
// a pipe that stands in for the pad. build/Release/hidpadtest.exe
#include "../src/hidpad.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace hidpad;
using Bytes = std::vector<uint8_t>;

static int fails;
static void expect(bool ok, const std::string& what) {
    printf("%s %s\n", ok ? "pass" : "FAIL", what.c_str());
    fails += !ok;
}

// One form of report: its ID, where things are in it, how long it is, and the longest report such a pad declares
struct Form {
    const char* name;
    Model model;
    uint8_t id;
    size_t sticks, buttons, triggers, length, declared;
    bool padded;  // comes filled up with zeros to the declared length
};
static const Form kForms[] = {
    {"DualShock 4 USB", kDualShock4, 0x01, 1, 5, 8, 64, 64, false},
    {"DualShock 4 Bluetooth full", kDualShock4, 0x11, 3, 7, 10, 78, 547, false},
    {"DualShock 4 Bluetooth full, padded", kDualShock4, 0x11, 3, 7, 10, 78, 547, true},
    {"DualShock 4 Bluetooth short", kDualShock4, 0x01, 1, 5, 8, 10, 547, false},
    {"DualShock 4 Bluetooth short, padded", kDualShock4, 0x01, 1, 5, 8, 10, 547, true},
    {"DualSense USB", kDualSense, 0x01, 1, 8, 5, 64, 64, false},
    {"DualSense Bluetooth full", kDualSense, 0x31, 2, 9, 6, 78, 78, false},
    {"DualSense Bluetooth short", kDualSense, 0x01, 1, 5, 8, 10, 78, false},
    {"DualSense Bluetooth short, padded", kDualSense, 0x01, 1, 5, 8, 10, 78, true},
};

struct Held {
    uint8_t lx = 128, ly = 128, rx = 128, ry = 128, l2 = 0, r2 = 0, b0 = 8, b1 = 0;  // b0's low half: 8 is no d-pad
};

static Bytes report(const Form& f, const Held& p) {
    Bytes r(f.length, 0x5A);  // the rest (counter, motion, touch, battery) isn't zero in a real one
    r[0] = f.id;
    if (f.id == 0x11) r[1] = 0xC0;  // 0x80: the pad state is in it
    r[f.sticks] = p.lx, r[f.sticks + 1] = p.ly, r[f.sticks + 2] = p.rx, r[f.sticks + 3] = p.ry;
    r[f.buttons] = p.b0, r[f.buttons + 1] = p.b1, r[f.buttons + 2] = 0;
    r[f.triggers] = p.l2, r[f.triggers + 1] = p.r2;
    if (f.padded) r.resize(f.declared, 0);
    return r;
}

// As a read from Windows goes: it fails without room for the longest report the pad declares
static bool readOne(const Form& f, const Held& p, XINPUT_GAMEPAD* g) {
    const size_t size = readSize(f.declared);
    if (size < f.declared) return false;
    Bytes r = report(f, p), buf(size, 0xEE);
    memcpy(buf.data(), r.data(), r.size());
    return parse(f.model, buf.data(), r.size(), f.declared, g);
}

static bool same(const XINPUT_GAMEPAD& g, WORD buttons, int l2, int r2, int lx, int ly, int rx, int ry) {
    return g.wButtons == buttons && g.bLeftTrigger == l2 && g.bRightTrigger == r2 && g.sThumbLX == lx && g.sThumbLY == ly &&
           g.sThumbRX == rx && g.sThumbRY == ry;
}

static void formTests(const Form& f) {
    const std::string name = std::string(f.name) + ": ";
    constexpr int kMid = -258;  // a stick at 128 with up as positive
    XINPUT_GAMEPAD g{};
    Held none;
    expect(readOne(f, none, &g) && same(g, 0, 0, 0, 0, kMid, 0, kMid), name + "nothing held");

    static const WORD U = XINPUT_GAMEPAD_DPAD_UP, D = XINPUT_GAMEPAD_DPAD_DOWN, L = XINPUT_GAMEPAD_DPAD_LEFT, R = XINPUT_GAMEPAD_DPAD_RIGHT;
    static const struct { const char* what; uint8_t b0, b1; WORD want; } kButtons[] = {
        {"d-pad up", 0, 0, U}, {"d-pad up right", 1, 0, WORD(U | R)}, {"d-pad right", 2, 0, R}, {"d-pad down right", 3, 0, WORD(D | R)},
        {"d-pad down", 4, 0, D}, {"d-pad down left", 5, 0, WORD(D | L)}, {"d-pad left", 6, 0, L}, {"d-pad up left", 7, 0, WORD(U | L)},
        {"square is X", 0x18, 0, XINPUT_GAMEPAD_X}, {"cross is A", 0x28, 0, XINPUT_GAMEPAD_A},
        {"circle is B", 0x48, 0, XINPUT_GAMEPAD_B}, {"triangle is Y", 0x88, 0, XINPUT_GAMEPAD_Y},
        {"L1", 8, 0x01, XINPUT_GAMEPAD_LEFT_SHOULDER}, {"R1", 8, 0x02, XINPUT_GAMEPAD_RIGHT_SHOULDER},
        {"share is Back", 8, 0x10, XINPUT_GAMEPAD_BACK}, {"options is Start", 8, 0x20, XINPUT_GAMEPAD_START},
        {"L3", 8, 0x40, XINPUT_GAMEPAD_LEFT_THUMB}, {"R3", 8, 0x80, XINPUT_GAMEPAD_RIGHT_THUMB},
        {"L2 and R2 as buttons are no XInput button", 8, 0x0C, 0},
        {"all at once", 0xF1, 0xFF, WORD(0xF000 | U | R | XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_RIGHT_SHOULDER |
                                         XINPUT_GAMEPAD_BACK | XINPUT_GAMEPAD_START | XINPUT_GAMEPAD_LEFT_THUMB | XINPUT_GAMEPAD_RIGHT_THUMB)}};
    for (auto& b : kButtons) {
        Held p;
        p.b0 = b.b0, p.b1 = b.b1;
        expect(readOne(f, p, &g) && same(g, b.want, 0, 0, 0, kMid, 0, kMid), name + b.what);
    }

    static const struct { const char* what; uint8_t Held::*at; uint8_t v; int l2, r2, lx, ly, rx, ry; } kAxes[] = {
        {"L2 half", &Held::l2, 128, 128, 0, 0, kMid, 0, kMid}, {"L2 full", &Held::l2, 255, 255, 0, 0, kMid, 0, kMid},
        {"R2 half", &Held::r2, 128, 0, 128, 0, kMid, 0, kMid}, {"R2 full", &Held::r2, 255, 0, 255, 0, kMid, 0, kMid},
        {"left stick left", &Held::lx, 0, 0, 0, -32768, kMid, 0, kMid}, {"left stick right", &Held::lx, 255, 0, 0, 32766, kMid, 0, kMid},
        {"left stick up", &Held::ly, 0, 0, 0, 0, 32766, 0, kMid}, {"left stick down", &Held::ly, 255, 0, 0, 0, -32768, 0, kMid},
        {"right stick left", &Held::rx, 0, 0, 0, 0, kMid, -32768, kMid}, {"right stick right", &Held::rx, 255, 0, 0, 0, kMid, 32766, kMid},
        {"right stick up", &Held::ry, 0, 0, 0, 0, kMid, 0, 32766}, {"right stick down", &Held::ry, 255, 0, 0, 0, kMid, 0, -32768}};
    for (auto& a : kAxes) {
        Held p;
        p.*a.at = a.v;
        expect(readOne(f, p, &g) && same(g, 0, a.l2, a.r2, a.lx, a.ly, a.rx, a.ry), name + a.what);
    }
}

// Refused, and what the pad last did stays as it was
static bool refused(Model m, const Bytes& r, size_t n, size_t declared) {
    XINPUT_GAMEPAD g, was;
    memset(&g, 0x77, sizeof(g)), was = g;
    return !parse(m, r.data(), n, declared, &g) && !memcmp(&g, &was, sizeof(g));
}

static void refusedTests() {
    expect(!readSize(0), "a declared length of 0 is refused");
    expect(!readSize(4097) && !readSize(65535), "a declared length over 4096 is refused");
    expect(readSize(1) == 64 && readSize(10) == 64 && readSize(64) == 64, "a read has room for 64 bytes at least");
    expect(readSize(78) == 78 && readSize(547) == 547 && readSize(4096) == 4096, "a read has room for the longest report");

    Bytes r(600, 0);
    for (const Form& f : kForms) {
        const Bytes whole = report(f, Held{});
        const size_t need = f.id == 0x01 ? (f.model == kDualSense && f.declared == 64 ? 64 : 10) : 12;
        bool ok = true;
        for (size_t n = 0; n < need; n++) ok &= refused(f.model, whole, n, f.declared);
        expect(ok, std::string(f.name) + ": cut off before its last button or trigger is refused");
    }
    for (Model m : {kDualSense, kDualShock4})
        for (int id : {0x00, 0x02, 0x05, 0x12, 0x19, 0xFF}) {
            r[0] = static_cast<uint8_t>(id);
            char what[80];
            snprintf(what, sizeof(what), "%s: report 0x%02X is refused", m == kDualSense ? "DualSense" : "DualShock 4", id);
            expect(refused(m, r, 64, 64) && refused(m, r, 78, 78) && refused(m, r, 547, 547), what);
        }
    for (int flags : {0x00, 0x40, 0x7F}) {
        Bytes bt = report(kForms[1], Held{});
        bt[1] = static_cast<uint8_t>(flags);
        expect(refused(kDualShock4, bt, 78, 547), "a DualShock 4 Bluetooth report that says it has no pad state is refused, flags " + std::to_string(flags));
    }
    r[0] = 0x31;
    expect(refused(kDualShock4, r, 78, 547), "a DualSense's Bluetooth report from a DualShock 4 is refused");
    r[0] = 0x11, r[1] = 0xC0;
    expect(refused(kDualSense, r, 78, 78), "a DualShock 4's Bluetooth report from a DualSense is refused");
    r[0] = 0x01;
    expect(refused(kNone, r, 64, 64), "a pad that isn't known is refused");
}

// A pipe that gives whole messages stands in for the pad: a read without room for one fails there too. Reads it as
// src/hidpad.cpp does, with one report sent, then a quiet time, then another, then the pad unplugged.
struct Pipe {
    HANDLE pad, h;
    bool ok;
};
static Pipe openPipe() {
    static int count;
    const std::string name = "\\\\.\\pipe\\vh-hidpadtest-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(count++);
    HANDLE pad = CreateNamedPipeA(name.c_str(), PIPE_ACCESS_DUPLEX, PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE, 1, 8192, 8192, 0, nullptr);
    HANDLE h = CreateFileA(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    DWORD mode = PIPE_READMODE_MESSAGE;
    const bool ok = pad != INVALID_HANDLE_VALUE && h != INVALID_HANDLE_VALUE && SetNamedPipeHandleState(h, &mode, nullptr, nullptr);
    return {pad, h, ok};
}
static void closePipe(const Pipe& p) {
    if (p.h != INVALID_HANDLE_VALUE) CloseHandle(p.h);
    if (p.pad != INVALID_HANDLE_VALUE) CloseHandle(p.pad);
}

static void plugTest(const Form& f, const char* what) {
    Pipe pipe = openPipe();
    if (!pipe.ok) {
        expect(false, std::string(what) + ": the pipe opens");
        return closePipe(pipe);
    }
    HANDLE& pad = pipe.pad;
    auto send = [&](uint8_t b0) {
        Held p;
        p.b0 = b0;
        const Bytes r = report(f, p);
        DWORD put = 0;
        WriteFile(pad, r.data(), static_cast<DWORD>(r.size()), &put, nullptr);
    };
    std::vector<WORD> seen;
    int quiet = 0;
    send(0x28);  // cross
    const DWORD err = readReports(
        pipe.h, f.declared, 50,
        [&](const uint8_t* r, size_t n) {
            XINPUT_GAMEPAD g;
            if (parse(f.model, r, n, f.declared, &g)) seen.push_back(g.wButtons);
            if (seen.size() == 2) CloseHandle(pad), pad = INVALID_HANDLE_VALUE;
        },
        [&]() -> DWORD {
            if (++quiet == 2) send(0x48);  // circle
            return quiet < 100 ? 0 : ERROR_TIMEOUT;
        });
    closePipe(pipe);
    expect(seen == std::vector<WORD>{XINPUT_GAMEPAD_A, XINPUT_GAMEPAD_B} && quiet >= 2, std::string(what) + ": read before and after a quiet time");
    expect(err == ERROR_BROKEN_PIPE, std::string(what) + ": unplugged ends the read, error " + std::to_string(err));
}

// The ways out of the read loop that don't come from a failed read
static void stopTests() {
    Pipe pipe = openPipe();
    expect(pipe.ok, "a quiet pad: the pipe opens");
    if (pipe.ok) {
        int took = 0;
        const DWORD gone = readReports(pipe.h, 547, 20, [&](const uint8_t*, size_t) { took++; }, []() -> DWORD { return ERROR_DEVICE_NOT_CONNECTED; });
        expect(gone == ERROR_DEVICE_NOT_CONNECTED && !took, "a quiet pad that is gone gives the error that says so, " + std::to_string(gone));
        const DWORD bad = readReports(pipe.h, 0, 20, [&](const uint8_t*, size_t) { took++; }, []() -> DWORD { return ERROR_TIMEOUT; });
        expect(bad == ERROR_INVALID_DATA && !took, "a declared length of 0 is never read, error " + std::to_string(bad));
    }
    closePipe(pipe);
}

// What the log says of a pad the scan opens again and again
static void logTests() {
    ReadLog log;
    const std::wstring a = L"a", b = L"b";
    expect(log.opened(a) && log.ended(a, false), "a pad that never gives a report is logged");
    bool again = false;
    for (int i = 0; i < 5; i++) again |= log.opened(a) || log.ended(a, false);
    expect(!again, "it isn't logged again each time it is tried");
    expect(log.opened(b) && !log.firstReport(b) && log.ended(b, true), "another pad still is");
    expect(!log.opened(a) && log.firstReport(a) && log.ended(a, true), "once a report comes it is logged again");
    expect(log.opened(a) && !log.firstReport(a) && log.ended(a, true), "and each time after that, once");
}

int main() {
    expect(modelOf(0x054C, 0x0CE6) == kDualSense && modelOf(0x054C, 0x0DF2) == kDualSense, "DualSense and Edge are DualSense");
    expect(modelOf(0x054C, 0x05C4) == kDualShock4 && modelOf(0x054C, 0x09CC) == kDualShock4 && modelOf(0x054C, 0x0BA0) == kDualShock4,
           "both DualShock 4 models and the wireless adapter are DualShock 4");
    expect(modelOf(0x045E, 0x0B12) == kNone, "an Xbox pad is none");
    for (const Form& f : kForms) formTests(f);
    refusedTests();
    plugTest(kForms[0], "DualShock 4 on USB");
    plugTest(kForms[2], "the same pad changed to Bluetooth");
    plugTest(kForms[4], "plugged in again, short reports");
    plugTest(kForms[0], "back on USB");
    stopTests();
    logTests();
    puts(fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
