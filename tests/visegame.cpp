// A VISE plugin for the game itself: the draw calls of ABI 1.10 on ViceHook's VISE host, seen in pictures. visetest does
// the same without a game. Never in a release. It does nothing until its word file, visegame.selftest beside it, says
// visedraw (live.py writes it). What it draws stays on after the part, so the next reload happens with canvases on screen.
// Positions are parts of the window, all between 0.25 and 0.75, and tests/shots/vise-*.json know them.
#include <windows.h>

#include <atomic>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../sdk/compat/vise/vise.h"

namespace {
const vise_host_api_v1* H;
int g_pass, g_fail;

vise_str_view_t sv(const char* s) { return {s, strlen(s)}; }
void logLine(const std::string& s) { H->log(H->ctx, VISE_LOG_INFO, {s.c_str(), s.size()}); }
void check(const char* what, bool ok, const std::string& detail) {
    (ok ? g_pass : g_fail)++;
    logLine(std::string("selftest ") + (ok ? "PASS" : "FAIL") + " [strict]: " + what + " (" + detail + ")");
}
void done() {
    logLine("selftest: done visedraw: " + std::to_string(g_pass) + " PASS (0 accepted), " + std::to_string(g_fail) + " FAIL");
}
std::wstring besideMe(const std::wstring& name) {
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&besideMe), &self);
    wchar_t path[MAX_PATH];
    const DWORD n = GetModuleFileNameW(self, path, MAX_PATH);
    const std::wstring dir(path, n);
    return dir.substr(0, dir.find_last_of(L"\\/") + 1) + name;
}
std::string word() {
    HANDLE f = CreateFileW(besideMe(L"visegame.selftest").c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return "";
    char b[64];
    DWORD n = 0;
    if (!ReadFile(f, b, sizeof(b), &n, nullptr)) n = 0;
    CloseHandle(f);
    std::string s(b, n);
    while (!s.empty() && strchr(" \r\n\t", s.back())) s.pop_back();
    return s;
}

// The script moves the stage on. The HUD does the drawing and the calls, as the draw table is only valid in there, and
// writes down what came back. The script reads that once g_frames says the HUD has drawn the stage.
enum Stage { kNothing, kFirst, kAll, kFull };
std::atomic<int> g_stage{kNothing}, g_frames{0};
struct {
    bool tableHasCalls, sizes, lengths, unknown, destroyed, waitRefused, drawn;
    int made, liveUpdates, liveFailed;
    bool oneMoreRefused, againAfterDestroy;
    double updateMs;  // all the updates of the live canvas together
} g_r;
uint32_t g_quarters, g_white, g_half, g_live;
std::vector<uint32_t> g_filler;
constexpr uint32_t kLiveSide = 256, kMost = 64;  // kMost: visedraw.h's kMaxCanvases

using Draw = const vise_draw_api_v1*;
// x, y, w and h are parts of the window
void rect(Draw d, float x, float y, float w, float h, float r, float g, float b) {
    d->draw_rect(d->ctx, x * d->viewport_width, y * d->viewport_height, w * d->viewport_width, h * d->viewport_height, r, g, b, 1, 0);
}
void gradient(Draw d, float x, float y, float w, float h, int32_t direction) {  // red to blue
    d->draw_rect_gradient(d->ctx, x * d->viewport_width, y * d->viewport_height, w * d->viewport_width, h * d->viewport_height,
                          1, 0, 0, 1, 0, 0, 1, 1, direction);
}
void clip(Draw d, float x, float y, float w, float h) {
    d->push_clip_rect(d->ctx, x * d->viewport_width, y * d->viewport_height, w * d->viewport_width, h * d->viewport_height);
}
void canvas(Draw d, uint32_t id, float x, float y, float w, float h, float r = 1, float g = 1, float b = 1, float a = 1) {
    if (!d->draw_canvas(d->ctx, id, x * d->viewport_width, y * d->viewport_height, w * d->viewport_width, h * d->viewport_height, r, g, b, a))
        g_r.drawn = false;
}
void put(std::vector<uint8_t>& px, size_t i, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    px[i * 4] = r, px[i * 4 + 1] = g, px[i * 4 + 2] = b, px[i * 4 + 3] = a;
}

void makeCanvases(Draw d) {
    constexpr uint32_t n = 64;
    g_quarters = d->create_canvas(d->ctx, n, n), g_white = d->create_canvas(d->ctx, n, n), g_half = d->create_canvas(d->ctx, n, n);
    g_live = d->create_canvas(d->ctx, kLiveSide, kLiveSide);
    std::vector<uint8_t> quarters(n * n * 4), white(n * n * 4, 255), half(n * n * 4);
    for (uint32_t y = 0; y < n; y++)
        for (uint32_t x = 0; x < n; x++) {
            const bool right = x >= n / 2, low = y >= n / 2;  // red, green / blue, white
            put(quarters, y * n + x, right == low ? 255 : 0, right ? 255 : 0, low ? 255 : 0, 255);
            put(half, y * n + x, 255, 255, 0, right ? 128 : 0);  // yellow: not there at all, then half see-through
        }
    g_r.made = (g_quarters && d->update_canvas(d->ctx, g_quarters, quarters.data(), quarters.size(), 0)) +
               (g_white && d->update_canvas(d->ctx, g_white, white.data(), white.size(), n * 4)) +
               (g_half && d->update_canvas(d->ctx, g_half, half.data(), half.size(), 0)) + (g_live != 0);
}
void wrongCalls(Draw d) {
    std::vector<uint8_t> px(16 * 16 * 4, 255);
    g_r.sizes = !d->create_canvas(d->ctx, 0, 16) && !d->create_canvas(d->ctx, 16, 0) && !d->create_canvas(d->ctx, 16, 5000) &&
                !d->create_canvas(d->ctx, 0xFFFFFFFF, 0xFFFFFFFF);
    const uint32_t id = d->create_canvas(d->ctx, 16, 16);
    g_r.lengths = id && !d->update_canvas(d->ctx, id, px.data(), px.size() - 1, 0) && !d->update_canvas(d->ctx, id, px.data(), 0, 0) &&
                  !d->update_canvas(d->ctx, id, px.data(), px.size(), 16 * 4 + 4) && d->update_canvas(d->ctx, id, px.data(), px.size(), 0);
    const uint32_t none = id + 100000;
    g_r.unknown = !d->update_canvas(d->ctx, none, px.data(), px.size(), 0) && !d->draw_canvas(d->ctx, none, 0, 0, 16, 16, 1, 1, 1, 1);
    d->destroy_canvas(d->ctx, none);
    d->destroy_canvas(d->ctx, id);
    g_r.destroyed = !d->update_canvas(d->ctx, id, px.data(), px.size(), 0) && !d->draw_canvas(d->ctx, id, 0, 0, 16, 16, 1, 1, 1, 1);
    g_r.waitRefused = H->script_wait(H->ctx, 0) == VISE_ERR_UNAVAILABLE;
}
// 64 canvases open, one more, and a place that is free again once one is destroyed. They stay open.
void fill(Draw d) {
    for (uint32_t n = 4; n < kMost; n++)
        if (const uint32_t id = d->create_canvas(d->ctx, 32, 32)) g_filler.push_back(id);
    g_r.oneMoreRefused = !d->create_canvas(d->ctx, 32, 32);
    if (g_filler.empty()) return;
    d->destroy_canvas(d->ctx, g_filler.back());
    g_filler.back() = d->create_canvas(d->ctx, 32, 32);
    g_r.againAfterDestroy = g_filler.back() != 0;
}
// New pixels each frame: blue in the first picture and magenta after it, with a corner pixel that changes every time
void live(Draw d, int stage) {
    static std::vector<uint8_t> px(kLiveSide * kLiveSide * 4);
    for (size_t i = 0; i < size_t(kLiveSide) * kLiveSide; i++) put(px, i, stage == kFirst ? 0 : 255, 0, 255, 255);
    px[1] = static_cast<uint8_t>(g_r.liveUpdates);
    LARGE_INTEGER a, b, hz;
    QueryPerformanceFrequency(&hz);
    QueryPerformanceCounter(&a);
    const bool ok = d->update_canvas(d->ctx, g_live, px.data(), px.size(), 0) != 0;
    QueryPerformanceCounter(&b);
    g_r.updateMs += (b.QuadPart - a.QuadPart) * 1000.0 / hz.QuadPart;
    g_r.liveUpdates++;
    if (!ok) g_r.liveFailed++;
    canvas(d, g_live, 0.68f, 0.60f, 0.07f, 0.10f);
}
void all(Draw d) {
    // Row 1: the old call to compare with, then both gradients
    rect(d, 0.25f, 0.25f, 0.10f, 0.08f, 0, 200 / 255.0f, 0);
    gradient(d, 0.40f, 0.25f, 0.20f, 0.08f, VISE_GRADIENT_HORIZONTAL);
    gradient(d, 0.65f, 0.25f, 0.10f, 0.16f, VISE_GRADIENT_VERTICAL);
    // Row 2: canvases. Four colours, a tint, a tint that is half see-through and pixels that are, over black
    canvas(d, g_quarters, 0.25f, 0.45f, 0.10f, 0.10f);
    canvas(d, g_white, 0.40f, 0.45f, 0.10f, 0.10f, 1, 128 / 255.0f, 0);
    rect(d, 0.53f, 0.45f, 0.07f, 0.10f, 0, 0, 0);
    canvas(d, g_white, 0.53f, 0.45f, 0.07f, 0.10f, 1, 1, 1, 0.5f);
    rect(d, 0.70f, 0.45f, 0.05f, 0.10f, 0, 0, 0);
    canvas(d, g_half, 0.65f, 0.45f, 0.10f, 0.10f);
    // Row 3: a clip cuts a rectangle, two clips cut a canvas (the inner one is wider, the outer one still counts), and
    // nothing is cut after the pops
    clip(d, 0.25f, 0.60f, 0.05f, 0.05f);
    rect(d, 0.25f, 0.60f, 0.11f, 0.10f, 0, 200 / 255.0f, 200 / 255.0f);
    d->pop_clip_rect(d->ctx);
    clip(d, 0.40f, 0.60f, 0.05f, 0.10f);
    clip(d, 0.42f, 0.60f, 0.18f, 0.05f);
    canvas(d, g_white, 0.40f, 0.60f, 0.10f, 0.10f, 0, 128 / 255.0f, 1);
    d->pop_clip_rect(d->ctx);
    d->pop_clip_rect(d->ctx);
    rect(d, 0.55f, 0.60f, 0.10f, 0.10f, 200 / 255.0f, 200 / 255.0f, 0);
}
void VISE_CALL hud(void*, Draw d) {
    static int last = kNothing;
    const int stage = g_stage;
    if (stage != last) {
        if (stage == kFirst) {
            g_r.tableHasCalls = d->size >= offsetof(vise_draw_api_v1, destroy_canvas) + sizeof(void*);
            if (g_r.tableHasCalls) g_r.drawn = true, makeCanvases(d), wrongCalls(d);
        } else if (stage == kFull && g_r.tableHasCalls) {
            fill(d);
        }
        last = stage;
        g_frames = 0;
    }
    if (stage >= kFirst && g_r.tableHasCalls) live(d, stage);
    if (stage >= kAll && g_r.tableHasCalls) all(d);
    g_frames++;
}

void sleepMs(double ms) { H->script_wait(H->ctx, ms); }
// STAGE on, and FRAMES of it drawn. False: the HUD didn't get there in 10 seconds.
bool goTo(int stage, int frames) {
    g_frames = 0;
    g_stage = stage;
    for (const ULONGLONG end = GetTickCount64() + 10000; GetTickCount64() < end; sleepMs(0))
        if (g_frames >= frames) return true;
    return false;
}
// A picture asked of live.py. When none comes the run fails by itself: live.py leaves a .missing file.
void shot(const char* name, const char* kind) {
    logLine(std::string("selftest: picture ") + name + " " + kind);
    const std::wstring file = besideMe(L"shots\\") + std::wstring(name, name + strlen(name)) + L".done";
    for (const ULONGLONG end = GetTickCount64() + 15000; GetTickCount64() < end; sleepMs(100))
        if (DeleteFileW(file.c_str())) return;
    logLine(std::string("selftest: picture ") + name + ": none came within 15 s");
}
std::string counted(const char* what, int n) { return std::string(what) + " " + std::to_string(n); }

void VISE_CALL script(void*) {
    const std::string part = word();
    if (part != "visedraw") return logLine("selftest: hold: in the world");
    if (!goTo(kNothing, 3)) {
        logLine("selftest SETUP: the draw calls of VISE 1.10 (the HUD callback didn't run within 10 s)");
        return done();
    }
    shot("vise-empty", "overlay");
    bool ran = goTo(kFirst, 5);
    check("the HUD's draw table has the calls of 1.10", ran && g_r.tableHasCalls, ran ? "by its size" : "the HUD stopped");
    if (!ran || !g_r.tableHasCalls) return done();
    check("four canvases are made and take their pixels", g_r.made == 4, counted("made", g_r.made));
    check("a canvas with no width, no height or too big a side is refused", g_r.sizes, "0 x 16, 16 x 0, 16 x 5000, the largest");
    check("an update with too few bytes is refused, the right count is taken", g_r.lengths, "1023, 0, 1024 with a gap, then 1024");
    check("an id nobody has is refused", g_r.unknown, "update and draw");
    check("a destroyed canvas is refused", g_r.destroyed, "update and draw");
    check("script_wait in the HUD is unavailable", g_r.waitRefused, "asked in the HUD callback");
    shot("vise-first", "overlay");
    ran = goTo(kAll, 5);
    check("everything is drawn", ran && g_r.drawn, ran ? "each draw_canvas answered 1" : "the HUD stopped");
    if (!ran) return done();
    shot("vise-draw", "overlay");
    shot("vise-frame", "frame");
    ran = goTo(kFull, 60);
    check("60 more canvases fit and the one after 64 is refused", ran && g_filler.size() == kMost - 4 && g_r.oneMoreRefused,
          counted("more", static_cast<int>(g_filler.size())));
    check("a destroyed canvas makes room for a new one", g_r.againAfterDestroy, "one destroyed, one made");
    check("a canvas takes new pixels every frame", ran && g_r.drawn && g_r.liveUpdates >= 60 && !g_r.liveFailed,
          counted("updates", g_r.liveUpdates) + ", " + counted("refused", g_r.liveFailed));
    char b[160];
    snprintf(b, sizeof(b), "selftest INFO: update_canvas took %.3f ms on average for 256 x 256 pixels, over %d frames",
             g_r.updateMs / (g_r.liveUpdates ? g_r.liveUpdates : 1), g_r.liveUpdates);
    logLine(b);
    done();
}
}  // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info) {
    if (!vise_host_compatible(host)) return VISE_ERR_ABI_MISMATCH;
    H = host;
    info->abi_major = VISE_ABI_MAJOR, info->abi_minor = VISE_ABI_MINOR;
    info->name = sv("visegame"), info->version = sv("1.0"), info->author = sv("ViceHook tests");
    vise_handle_t h{};
    const vise_status_t s = host->register_hud(host->ctx, hud, nullptr, &h);
    return s == VISE_OK ? host->register_script(host->ctx, script, nullptr, &h) : s;
}
VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1*) {}
