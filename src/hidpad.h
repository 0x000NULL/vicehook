// PlayStation pads' HID input reports turned into an XInput pad state (src/hidpad.cpp reads them; tests/hidpadtest.cpp
// checks this). Report layouts as the Linux hid-playstation driver reads them: DualSense (and Edge) over USB (report
// 0x01, 64 bytes) and Bluetooth (0x31 full, or 0x01 short before the full mode is asked for), DualShock 4 over USB
// (0x01) and Bluetooth (0x11 full, or 0x01 short). "declared" is the length of the longest input report the pad says it
// has: 64 over USB, more over Bluetooth, where a short report can come padded to that length. Face buttons by
// position: cross is A, circle B, square X, triangle Y.
#pragma once
#include <windows.h>
#include <xinput.h>

#include <cstddef>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace hidpad {

constexpr uint16_t kSony = 0x054C;
enum Model { kNone, kDualSense, kDualShock4 };
inline Model modelOf(uint16_t vid, uint16_t pid) {
    if (vid != kSony) return kNone;
    if (pid == 0x0CE6 || pid == 0x0DF2) return kDualSense;  // DualSense, DualSense Edge
    if (pid == 0x05C4 || pid == 0x09CC || pid == 0x0BA0) return kDualShock4;  // DS4 v1, v2, wireless adapter
    return kNone;
}

inline SHORT axis(uint8_t v, bool flip) {  // 0..255, 128 centre (down is 255) to XInput's -32768..32767 (up positive)
    const int c = flip ? 127 - static_cast<int>(v) : static_cast<int>(v) - 128;
    const int s = c * 258;
    return static_cast<SHORT>(s > 32767 ? 32767 : s < -32768 ? -32768 : s);
}

// How many bytes to read at a time. Windows only takes a read that has room for the longest report, and a DualShock 4 over
// Bluetooth has one of over 500 bytes. 0 for a length that can't be right.
inline size_t readSize(size_t declared) {
    if (!declared || declared > 4096) return 0;
    return declared < 64 ? 64 : declared;
}

// Where a report's sticks, triggers and three button bytes are, or false for a report that holds no pad state
struct Layout {
    size_t sticks, l2, r2, b0, b1, b2;
};
inline bool layoutOf(Model m, const uint8_t* r, size_t n, size_t declared, Layout* out) {
    if (!n) return false;
    if (m == kDualSense) {
        if (r[0] == 0x01 && declared == 64) {                                    // USB
            if (n < 64) return false;
            return *out = {1, 5, 6, 8, 9, 10}, true;
        }
        if (r[0] == 0x31 && n >= 12) return *out = {2, 6, 7, 9, 10, 11}, true;   // Bluetooth, full
        if (r[0] == 0x01 && n >= 10) return *out = {1, 8, 9, 5, 6, 7}, true;     // Bluetooth, short
        return false;
    }
    if (m == kDualShock4) {
        if (r[0] == 0x01 && n >= 10) return *out = {1, 8, 9, 5, 6, 7}, true;     // USB, and Bluetooth short
        // Bluetooth, full. Byte 1 says with 0x80 if the pad state is in it (SDL's PS4 driver checks that too)
        if (r[0] == 0x11 && n >= 12 && (r[1] & 0x80)) return *out = {3, 10, 11, 7, 8, 9}, true;
        return false;
    }
    return false;
}

inline bool parse(Model m, const uint8_t* r, size_t n, size_t declared, XINPUT_GAMEPAD* out) {
    Layout L;
    if (!layoutOf(m, r, n, declared, &L)) return false;
    XINPUT_GAMEPAD g{};
    g.sThumbLX = axis(r[L.sticks], false), g.sThumbLY = axis(r[L.sticks + 1], true);
    g.sThumbRX = axis(r[L.sticks + 2], false), g.sThumbRY = axis(r[L.sticks + 3], true);
    g.bLeftTrigger = r[L.l2], g.bRightTrigger = r[L.r2];
    const uint8_t b0 = r[L.b0], b1 = r[L.b1];
    static const WORD kHat[8] = {XINPUT_GAMEPAD_DPAD_UP, XINPUT_GAMEPAD_DPAD_UP | XINPUT_GAMEPAD_DPAD_RIGHT,
                                 XINPUT_GAMEPAD_DPAD_RIGHT, XINPUT_GAMEPAD_DPAD_DOWN | XINPUT_GAMEPAD_DPAD_RIGHT,
                                 XINPUT_GAMEPAD_DPAD_DOWN, XINPUT_GAMEPAD_DPAD_DOWN | XINPUT_GAMEPAD_DPAD_LEFT,
                                 XINPUT_GAMEPAD_DPAD_LEFT, XINPUT_GAMEPAD_DPAD_UP | XINPUT_GAMEPAD_DPAD_LEFT};
    WORD w = (b0 & 0x0F) < 8 ? kHat[b0 & 0x0F] : 0;
    if (b0 & 0x10) w |= XINPUT_GAMEPAD_X;  // square
    if (b0 & 0x20) w |= XINPUT_GAMEPAD_A;  // cross
    if (b0 & 0x40) w |= XINPUT_GAMEPAD_B;  // circle
    if (b0 & 0x80) w |= XINPUT_GAMEPAD_Y;  // triangle
    if (b1 & 0x01) w |= XINPUT_GAMEPAD_LEFT_SHOULDER;
    if (b1 & 0x02) w |= XINPUT_GAMEPAD_RIGHT_SHOULDER;
    if (b1 & 0x10) w |= XINPUT_GAMEPAD_BACK;   // create / share
    if (b1 & 0x20) w |= XINPUT_GAMEPAD_START;  // options
    if (b1 & 0x40) w |= XINPUT_GAMEPAD_LEFT_THUMB;
    if (b1 & 0x80) w |= XINPUT_GAMEPAD_RIGHT_THUMB;
    g.wButtons = w;
    *out = g;
    return true;
}

// When the log gets a line about a pad's reads. The scan opens a pad again 2 s after its reads failed, so one that never
// gives a report would fill the log: that is said once, until a report comes.
class ReadLog {
    std::set<std::wstring> failing;

public:
    bool opened(const std::wstring& path) const { return !failing.count(path); }  // say that it is read
    bool firstReport(const std::wstring& path) { return failing.erase(path) > 0; }  // say so now, opened() didn't
    bool ended(const std::wstring& path, bool any) { return any || failing.insert(path).second; }  // say that it stopped
};

// Reads reports from an overlapped handle until a read fails, and returns that error. declared is the length of the longest
// report the pad says it has. took(bytes, count) gets each report. After quietMs without one, there() says if the pad is
// still connected: 0, or the error that says it isn't.
template <class Took, class There>
DWORD readReports(HANDLE h, size_t declared, DWORD quietMs, Took took, There there) {
    const size_t size = readSize(declared);
    if (!size) return ERROR_INVALID_DATA;
    std::vector<uint8_t> buf(size);  // this and ov have to outlive a pending read: none is left behind on any way out
    OVERLAPPED ov{};
    ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!ov.hEvent) return GetLastError();
    DWORD err = 0;
    for (;;) {
        ResetEvent(ov.hEvent);
        DWORD got = 0;
        if (!ReadFile(h, buf.data(), static_cast<DWORD>(buf.size()), nullptr, &ov) && (err = GetLastError()) != ERROR_IO_PENDING) break;
        if (WaitForSingleObject(ov.hEvent, quietMs) != WAIT_OBJECT_0) {
            CancelIoEx(h, &ov);
            if (!GetOverlappedResult(h, &ov, &got, TRUE)) {
                if ((err = there()) != 0) break;  // not the read's own error: that is only the cancel
                continue;
            }  // else a report came just before the cancel
        } else if (!GetOverlappedResult(h, &ov, &got, FALSE)) {
            err = GetLastError();
            break;
        }
        took(buf.data(), static_cast<size_t>(got));
    }
    CloseHandle(ov.hEvent);
    return err;
}

}  // namespace hidpad

// src/hidpad.cpp
void hidPadsStart();                          // the thread that finds and reads Sony pads
int hidPadsRead(XINPUT_GAMEPAD* out, int cap);  // the pads that sent a report in the last half second
