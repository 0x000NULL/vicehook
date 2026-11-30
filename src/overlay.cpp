// The 2D overlay plugins draw with (drawRect / drawText).
//
// GTA VI's scripts have no drawing natives (its UI is data-bound), so ViceHook
// draws on its own: a click-through, layered, topmost window owned by the
// game window, painted with Direct2D/DirectWrite into a premultiplied DIB and
// shown with UpdateLayeredWindow. VIctory runs borderless (never exclusive
// full screen), so the window shows above the game. It is hidden whenever the
// draw list is empty, so it costs nothing while no menu is open.
#define VICEHOOK_BUILDING
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>

#include <algorithm>
#include <mutex>
#include <string>
#include <vector>

#include "core.h"
#include "../sdk/inc/main.h"

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")

namespace {

struct Item {
    bool text;
    float x, y, w, h;  // text: x, y, size
    uint32_t rgba;
    int align;
    std::wstring str;
};

std::mutex g_lock;
std::vector<Item> g_building;   // script thread
std::vector<Item> g_published;  // read by the overlay thread
bool g_dirty;
HANDLE g_wake;

HWND findGameWindow() {
    struct Best { HWND hwnd; long area; } best{nullptr, 0};
    EnumWindows([](HWND h, LPARAM p) -> BOOL {
        DWORD pid = 0;
        GetWindowThreadProcessId(h, &pid);
        if (pid != GetCurrentProcessId() || !IsWindowVisible(h)) return TRUE;
        wchar_t cls[64];
        GetClassNameW(h, cls, 64);
        if (wcscmp(cls, L"ConsoleWindowClass") == 0 || wcscmp(cls, L"ViceHookOverlay") == 0) return TRUE;
        RECT r;
        GetClientRect(h, &r);
        long area = (r.right - r.left) * (r.bottom - r.top);
        auto b = reinterpret_cast<Best*>(p);
        if (area > b->area) *b = {h, area};
        return TRUE;
    }, reinterpret_cast<LPARAM>(&best));
    return best.hwnd;
}

D2D1_COLOR_F colour(uint32_t rgba) {
    return D2D1::ColorF(((rgba >> 24) & 0xFF) / 255.f, ((rgba >> 16) & 0xFF) / 255.f, ((rgba >> 8) & 0xFF) / 255.f,
                        (rgba & 0xFF) / 255.f);
}

DWORD WINAPI overlayThread(void*) {
    WNDCLASSW wc{};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"ViceHookOverlay";
    RegisterClassW(&wc);

    ID2D1Factory* d2d = nullptr;
    IDWriteFactory* dw = nullptr;
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &d2d)) ||
        FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(&dw)))) {
        vhLog("overlay: Direct2D unavailable, drawing is off");
        return 0;
    }
    auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
                                              D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    ID2D1DCRenderTarget* rt = nullptr;
    if (FAILED(d2d->CreateDCRenderTarget(&props, &rt))) {
        vhLog("overlay: no Direct2D DC target, drawing is off");
        return 0;
    }
    rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);

    HWND overlay = nullptr, owner = nullptr;
    HDC mem = CreateCompatibleDC(nullptr);
    HBITMAP dib = nullptr;
    int dibW = 0, dibH = 0;
    bool shown = false;
    std::vector<Item> items;

    for (;;) {
        WaitForSingleObject(g_wake, 250);
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
        bool dirty;
        {
            std::lock_guard<std::mutex> lock(g_lock);
            dirty = g_dirty;
            g_dirty = false;
            if (dirty) items = g_published;
        }
        if (!owner || !IsWindow(owner)) {
            owner = findGameWindow();
            if (overlay) DestroyWindow(overlay);
            overlay = nullptr;
            if (!owner) continue;
            overlay = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW |
                                          WS_EX_TOPMOST,
                                      L"ViceHookOverlay", L"ViceHook", WS_POPUP, 0, 0, 1, 1, owner, nullptr,
                                      wc.hInstance, nullptr);
            shown = false;
            vhLog("overlay: on window %p", owner);
        }
        if (items.empty() || IsIconic(owner) || GetForegroundWindow() != owner) {
            if (shown) ShowWindow(overlay, SW_HIDE);
            shown = false;
            continue;
        }
        RECT cr;
        GetClientRect(owner, &cr);
        POINT org{0, 0};
        ClientToScreen(owner, &org);
        int w = cr.right, h = cr.bottom;
        if (w <= 0 || h <= 0) continue;
        // Repaint on a new list, on coming back into view, or when the window moved or resized.
        static POINT lastOrg;
        bool moved = org.x != lastOrg.x || org.y != lastOrg.y || w != dibW || h != dibH;
        lastOrg = org;
        if (!dirty && shown && !moved) continue;
        if (w != dibW || h != dibH) {
            if (dib) DeleteObject(dib);
            BITMAPINFO bi{};
            bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
            void* bits = nullptr;
            dib = CreateDIBSection(mem, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
            SelectObject(mem, dib);
            dibW = w;
            dibH = h;
        }
        RECT all{0, 0, w, h};
        rt->BindDC(mem, &all);
        rt->BeginDraw();
        rt->Clear(D2D1::ColorF(0, 0, 0, 0));
        ID2D1SolidColorBrush* brush = nullptr;
        rt->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 1), &brush);
        for (auto& it : items) {
            if (!brush) break;
            brush->SetColor(colour(it.rgba));
            if (!it.text) {
                rt->FillRectangle(D2D1::RectF(it.x * w, it.y * h, (it.x + it.w) * w, (it.y + it.h) * h), brush);
                continue;
            }
            IDWriteTextFormat* fmt = nullptr;
            float px = std::max(6.f, it.h * h);
            if (FAILED(dw->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
                                            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, px, L"en-us", &fmt)))
                continue;
            fmt->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            fmt->SetTextAlignment(it.align == 1   ? DWRITE_TEXT_ALIGNMENT_CENTER
                                  : it.align == 2 ? DWRITE_TEXT_ALIGNMENT_TRAILING
                                                  : DWRITE_TEXT_ALIGNMENT_LEADING);
            float x = it.x * w, y = it.y * h, span = static_cast<float>(w);
            D2D1_RECT_F box = it.align == 1   ? D2D1::RectF(x - span, y, x + span, y + px * 2)
                              : it.align == 2 ? D2D1::RectF(x - span, y, x, y + px * 2)
                                              : D2D1::RectF(x, y, x + span, y + px * 2);
            rt->DrawText(it.str.c_str(), static_cast<UINT32>(it.str.size()), fmt, box, brush);
            fmt->Release();
        }
        if (brush) brush->Release();
        rt->EndDraw();

        POINT src{0, 0};
        SIZE size{w, h};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        UpdateLayeredWindow(overlay, nullptr, &org, &size, mem, &src, 0, &blend, ULW_ALPHA);
        if (!shown) ShowWindow(overlay, SW_SHOWNOACTIVATE);
        shown = true;
    }
}

}  // namespace

void overlayStart() {
    g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (HANDLE t = CreateThread(nullptr, 0, overlayThread, nullptr, 0, nullptr)) CloseHandle(t);
}

void overlayBeginFrame() { g_building.clear(); }

void overlayEndFrame() {
    std::lock_guard<std::mutex> lock(g_lock);
    bool same = g_building.size() == g_published.size();
    for (size_t i = 0; same && i < g_building.size(); i++) {
        auto &a = g_building[i], &b = g_published[i];
        same = a.text == b.text && a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h && a.rgba == b.rgba &&
               a.align == b.align && a.str == b.str;
    }
    if (same) return;  // nothing changed: no repaint
    g_published.swap(g_building);
    g_dirty = true;
    SetEvent(g_wake);
}

VH_API void drawRect(float x, float y, float w, float h, uint32_t rgba) {
    if ((rgba & 0xFF) == 0) return;
    g_building.push_back({false, x, y, w, h, rgba, 0, {}});
}

VH_API void drawText(const char* utf8, float x, float y, float size, uint32_t rgba, int align) {
    if (!utf8 || (rgba & 0xFF) == 0) return;
    int n = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, nullptr, 0);
    std::wstring s(n > 0 ? n - 1 : 0, L'\0');
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, utf8, -1, s.data(), n);
    g_building.push_back({true, x, y, 0, size, rgba, align, std::move(s)});
}
