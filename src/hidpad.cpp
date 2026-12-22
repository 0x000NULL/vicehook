// PlayStation pads read from their HID reports, for layers that read them that way themselves (LarpCity's larp: no
// SDL3.dll, it opens the DualSense through hid.dll), so plugins get them there too. Windows gives every open handle of a
// HID device its own copy of each input report: reading here takes nothing from the layer. A thread of its own looks
// for Sony pads every 2 s and reads each one; input.cpp merges what it last read. These presses can't be kept from the
// game: the layer reads the same device.
#define VICEHOOK_BUILDING
#include "hidpad.h"

#include <hidsdi.h>
#include <hidpi.h>
#include <setupapi.h>

#include <atomic>
#include <algorithm>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "core.h"

#pragma comment(lib, "hid.lib")
#pragma comment(lib, "setupapi.lib")

namespace {
constexpr int kMax = 4;
struct Pad {
    std::wstring path;
    XINPUT_GAMEPAD state{};
    ULONGLONG at = 0;  // when a report last came
    bool open = false;
};
std::mutex g_lock;
Pad g_pads[kMax];
hidpad::ReadLog g_readLog;  // under g_lock

const char* nameOf(hidpad::Model model) { return model == hidpad::kDualSense ? "DualSense" : "DualShock 4"; }

// True the first time for this pad and problem: the scan tries the pad again every 2 s, the log says it once
bool firstTime(const wchar_t* problem, const std::wstring& path) {
    static std::mutex lock;
    static std::vector<std::wstring> said;
    std::lock_guard<std::mutex> l(lock);
    const std::wstring key = problem + path;
    if (std::find(said.begin(), said.end(), key) != said.end()) return false;
    said.push_back(key);
    return true;
}

void freeSlot(int slot) {
    std::lock_guard<std::mutex> lock(g_lock);
    g_pads[slot] = Pad{};
}

// The length of the longest input report the pad says it has, its ID included. 0 when Windows can't say.
size_t reportLength(HANDLE h) {
    PHIDP_PREPARSED_DATA data = nullptr;
    if (!HidD_GetPreparsedData(h, &data)) return 0;
    HIDP_CAPS caps{};
    const bool ok = HidP_GetCaps(data, &caps) == HIDP_STATUS_SUCCESS;
    HidD_FreePreparsedData(data);
    return ok ? caps.InputReportByteLength : 0;
}

// Reads one pad until it goes (unplugged, or its handle fails); its slot is free again after
void readPad(int slot, std::wstring path, hidpad::Model model) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                           FILE_FLAG_OVERLAPPED, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        const DWORD err = GetLastError();
        if (firstTime(L"open ", path))
            vhLog("input: a PlayStation pad (%s) was found but couldn't be opened for reading (error %lu%s): ViceHook can't "
                  "see its buttons", nameOf(model), static_cast<unsigned long>(err),
                  err == ERROR_SHARING_VIOLATION ? ", another program holds it alone" : "");
        freeSlot(slot);
        return;
    }
    // Asked on every open: the same pad has other reports over USB than over Bluetooth
    const size_t declared = reportLength(h);
    if (!hidpad::readSize(declared)) {
        CloseHandle(h);
        if (firstTime(L"length ", path))
            vhLog("input: a PlayStation pad (%s) was found but its report length can't be right (%zu bytes): ViceHook can't "
                  "see its buttons", nameOf(model), declared);
        freeSlot(slot);
        return;
    }
    const auto sayRead = [&] {
        vhLog("input: PlayStation pad %d read from its HID reports (%s, up to %zu bytes each)", slot + 1, nameOf(model), declared);
    };
    const auto ask = [](auto what) {
        std::lock_guard<std::mutex> lock(g_lock);
        return what();
    };
    if (ask([&] { return g_readLog.opened(path); })) sayRead();
    bool any = false, refused = false;
    const DWORD err = hidpad::readReports(
        h, declared, 2000,
        [&](const uint8_t* r, size_t n) {
            if (!any && ask([&] { return g_readLog.firstReport(path); })) sayRead();
            any = true;
            XINPUT_GAMEPAD g;
            if (!hidpad::parse(model, r, n, declared, &g)) {
                if (!refused && firstTime(L"report ", path))
                    vhLog("input: PlayStation pad %d (%s) sent a report ViceHook doesn't take (ID 0x%02X, next byte 0x%02X, %zu "
                          "bytes). Only the first one is logged", slot + 1, nameOf(model), n ? r[0] : 0, n > 1 ? r[1] : 0, n);
                refused = true;
                return;
            }
            std::lock_guard<std::mutex> lock(g_lock);
            g_pads[slot].state = g, g_pads[slot].at = GetTickCount64();
        },
        [&]() -> DWORD {
            HIDD_ATTRIBUTES a{sizeof(a)};
            if (HidD_GetAttributes(h, &a)) return 0;
            const DWORD gone = GetLastError();
            return gone ? gone : ERROR_DEVICE_NOT_CONNECTED;
        });
    CloseHandle(h);
    if (ask([&] { return g_readLog.ended(path, any); }))
        vhLog("input: PlayStation pad %d: its HID reports stopped (error %lu%s)", slot + 1, static_cast<unsigned long>(err),
              any ? "" : ", not one came: ViceHook keeps trying, and logs it when one does");
    freeSlot(slot);
}

// Every Sony pad Windows has as a HID device, not read yet, gets a reader
void findPads() {
    GUID hid;
    HidD_GetHidGuid(&hid);
    HDEVINFO set = SetupDiGetClassDevsW(&hid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE) return;
    SP_DEVICE_INTERFACE_DATA d{sizeof(d)};
    for (DWORD i = 0; SetupDiEnumDeviceInterfaces(set, nullptr, &hid, i, &d); i++) {
        DWORD need = 0;
        SetupDiGetDeviceInterfaceDetailW(set, &d, nullptr, 0, &need, nullptr);
        if (!need) continue;
        std::vector<uint8_t> mem(need);
        auto* det = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(mem.data());
        det->cbSize = sizeof(*det);
        if (!SetupDiGetDeviceInterfaceDetailW(set, &d, det, need, nullptr, nullptr)) continue;
        const std::wstring path = det->DevicePath;
        {
            std::lock_guard<std::mutex> lock(g_lock);
            bool have = false;
            for (auto& p : g_pads) have |= p.open && p.path == path;
            if (have) continue;
        }
        // Opened for no access only to ask what it is: that works even for devices others hold exclusively
        HANDLE h = CreateFileW(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) continue;
        HIDD_ATTRIBUTES a{sizeof(a)};
        const bool ok = HidD_GetAttributes(h, &a) != FALSE;
        CloseHandle(h);
        const hidpad::Model model = ok ? hidpad::modelOf(a.VendorID, a.ProductID) : hidpad::kNone;
        if (model == hidpad::kNone) continue;
        std::lock_guard<std::mutex> lock(g_lock);
        for (int s = 0; s < kMax; s++) {
            if (g_pads[s].open) continue;
            g_pads[s] = Pad{path, {}, 0, true};
            std::thread(readPad, s, path, model).detach();
            break;
        }
    }
    SetupDiDestroyDeviceInfoList(set);
}
}  // namespace

void hidPadsStart() {
    std::thread([] {
        for (;;) {
            findPads();
            Sleep(2000);
        }
    }).detach();
}

// The pads that sent a report in the last half second; the count
int hidPadsRead(XINPUT_GAMEPAD* out, int cap) {
    const ULONGLONG now = GetTickCount64();
    std::lock_guard<std::mutex> lock(g_lock);
    int n = 0;
    for (auto& p : g_pads)
        if (p.open && p.at && now - p.at < 500 && n < cap) out[n++] = p.state;
    return n;
}
