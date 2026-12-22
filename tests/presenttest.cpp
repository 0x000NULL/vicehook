// Offline check of the game's frame (src/present.cpp), no game: a D3D12 swap chain on WARP stands in for the game's.
// A presentRegister callback clears the back buffer red, the overlay's picture (a green square) is drawn over it, and
// the presented buffer is read back; then a resize, a callback that faults, and unregister.
//   presenttest.exe [FILE]   FILE: also writes the pixels of the SDR chains there, to compare two builds of present.cpp
#define VICEHOOK_BUILDING
#include <windows.h>
#include <d2d1_1.h>
#include <d3d11on12.h>
#include <d3d12.h>
#include <DirectXPackedVector.h>
#include <cmath>
#include <dxgi1_6.h>
#include <wincodec.h>

#include <cstdarg>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "../sdk/inc/main.h"
#include "../src/core.h"
#include "tmpdir.h"
#include <MinHook.h>

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")

void vhLog(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    printf("  log: ");
    vprintf(fmt, a);
    printf("\n");
    va_end(a);
}
void pluginFaultLater(HMODULE) {}
std::vector<OverlayBlur> g_testBlurs;  // overlay.cpp's drawBlur list, which this test doesn't build
void overlayBlurRects(std::vector<OverlayBlur>* out) { *out = g_testBlurs; }
bool phoneScreenLayer(int) { return false; }  // overlay.cpp's (B14)
const std::wstring& vhDir() {
    static std::wstring d = ownTemp(L"vh-presenttest");
    return d;
}

namespace {
int g_failed, g_skipped;
void expect(bool ok, const char* what) {
    printf("%s %s\n", ok ? "pass" : "FAIL", what);
    if (!ok) g_failed++;
}

int g_calls;
void red(const VhPresent* p, void*) {
    g_calls++;
    const float c[4] = {1, 0, 0, 1};
    D3D12_CPU_DESCRIPTOR_HANDLE rtv{static_cast<SIZE_T>(p->rtv)};
    static_cast<ID3D12GraphicsCommandList*>(p->commandList)->ClearRenderTargetView(rtv, c, 0, nullptr);
}
void faults(const VhPresent*, void*) { *static_cast<volatile int*>(nullptr) = 1; }
// one-pixel vertical stripes, black and white, over the whole back buffer; alpha 0, as a game's back buffer often has
void stripes(const VhPresent* p, void*) {
    const float black[4] = {0, 0, 0, 0}, white[4] = {1, 1, 1, 0};
    D3D12_CPU_DESCRIPTOR_HANDLE rtv{static_cast<SIZE_T>(p->rtv)};
    auto* l = static_cast<ID3D12GraphicsCommandList*>(p->commandList);
    l->ClearRenderTargetView(rtv, black, 0, nullptr);
    std::vector<D3D12_RECT> cols;
    for (LONG x = 0; x < static_cast<LONG>(p->width); x += 2) cols.push_back({x, 0, x + 1, static_cast<LONG>(p->height)});
    l->ClearRenderTargetView(rtv, white, static_cast<UINT>(cols.size()), cols.data());
}

ID3D12Device* g_dev;
ID3D12CommandQueue* g_queue;
ID3D12Fence* g_fence;
UINT64 g_fenceValue;

void finish() {
    g_queue->Signal(g_fence, ++g_fenceValue);
    while (g_fence->GetCompletedValue() < g_fenceValue) Sleep(1);
}

// ViceFrame.png's pixels (BGRA as uint32) once it is written, within 3 s; empty if it never is
std::vector<uint32_t> readFrameShot(UINT* w, UINT* h) {
    const std::wstring path = vhDir() + L"\\ViceFrame.png";
    std::vector<uint32_t> px;
    IWICImagingFactory* wic = nullptr;
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic));
    for (int i = 0; i < 60 && px.empty(); i++, Sleep(50)) {
        IWICBitmapDecoder* dec = nullptr;
        IWICBitmapFrameDecode* fr = nullptr;
        if (SUCCEEDED(wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec)) &&
            SUCCEEDED(dec->GetFrame(0, &fr)) && SUCCEEDED(fr->GetSize(w, h))) {
            px.resize(static_cast<size_t>(*w) * *h);
            if (FAILED(fr->CopyPixels(nullptr, *w * 4, static_cast<UINT>(px.size() * 4), reinterpret_cast<BYTE*>(px.data()))))
                px.clear();
        }
        if (fr) fr->Release();
        if (dec) dec->Release();
    }
    wic->Release();
    return px;
}

// The pixels of back buffer I, W x H, BPP bytes each
std::vector<uint8_t> readBytes(IDXGISwapChain3* sc, UINT i, UINT w, UINT h, UINT bpp) {
    ID3D12Resource* bb = nullptr;
    sc->GetBuffer(i, IID_PPV_ARGS(&bb));
    D3D12_RESOURCE_DESC d = bb->GetDesc();
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};
    UINT64 total = 0;
    g_dev->GetCopyableFootprints(&d, 0, 1, 0, &fp, nullptr, nullptr, &total);
    D3D12_HEAP_PROPERTIES hp{D3D12_HEAP_TYPE_READBACK};
    D3D12_RESOURCE_DESC bd{D3D12_RESOURCE_DIMENSION_BUFFER, 0, total, 1, 1, 1, DXGI_FORMAT_UNKNOWN, {1, 0},
                           D3D12_TEXTURE_LAYOUT_ROW_MAJOR};
    ID3D12Resource* rb = nullptr;
    g_dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                   IID_PPV_ARGS(&rb));
    ID3D12CommandAllocator* a = nullptr;
    ID3D12GraphicsCommandList* l = nullptr;
    g_dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&a));
    g_dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, a, nullptr, IID_PPV_ARGS(&l));
    D3D12_RESOURCE_BARRIER b{};
    b.Transition = {bb, 0, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_SOURCE};
    l->ResourceBarrier(1, &b);
    D3D12_TEXTURE_COPY_LOCATION dst{rb, D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT};
    dst.PlacedFootprint = fp;
    D3D12_TEXTURE_COPY_LOCATION src{bb, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX};
    src.SubresourceIndex = 0;
    l->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
    std::swap(b.Transition.StateBefore, b.Transition.StateAfter);
    l->ResourceBarrier(1, &b);
    l->Close();
    ID3D12CommandList* ls = l;
    g_queue->ExecuteCommandLists(1, &ls);
    finish();
    std::vector<uint8_t> px(static_cast<size_t>(w) * h * bpp);
    uint8_t* m = nullptr;
    rb->Map(0, nullptr, reinterpret_cast<void**>(&m));
    for (UINT y = 0; y < h; y++) memcpy(&px[static_cast<size_t>(y) * w * bpp], m + fp.Offset + y * fp.Footprint.RowPitch, w * bpp);
    rb->Unmap(0, nullptr);
    l->Release(), a->Release(), rb->Release(), bb->Release();
    return px;
}
// The same for a 4-byte format (BGRA as uint32)
std::vector<uint32_t> readBack(IDXGISwapChain3* sc, UINT i, UINT w, UINT h) {
    const auto b = readBytes(sc, i, w, h, 4);
    std::vector<uint32_t> px(static_cast<size_t>(w) * h);
    memcpy(px.data(), b.data(), b.size());
    return px;
}

// ---- the formats and colour spaces of a game's swap chain
IDXGIFactory4* g_factory;
IDXGIAdapter* g_warp;
FILE* g_dump;
const UINT kW = 100, kH = 70;  // the chains below

UINT bytesOf(DXGI_FORMAT f) { return f == DXGI_FORMAT_R16G16B16A16_FLOAT ? 8 : 4; }

struct TestChain {
    HWND w = nullptr;
    IDXGISwapChain3* sc = nullptr;
    DXGI_FORMAT format;
    explicit TestChain(DXGI_FORMAT f) : format(f) {
        w = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, kW, kH, nullptr, nullptr, nullptr, nullptr);
        DXGI_SWAP_CHAIN_DESC1 sd{};
        sd.Width = kW, sd.Height = kH, sd.Format = f, sd.SampleDesc.Count = 1;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT, sd.BufferCount = 2, sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        IDXGISwapChain1* one = nullptr;
        if (SUCCEEDED(g_factory->CreateSwapChainForHwnd(g_queue, w, &sd, nullptr, nullptr, &one))) {
            one->QueryInterface(IID_PPV_ARGS(&sc));
            one->Release();
        }
    }
    ~TestChain() {
        turn(format);  // ViceHook lets go of the back buffers
        if (sc) sc->Release();
        DestroyWindow(w);
    }
    bool turn(DXGI_FORMAT f) {
        format = f;
        return sc && SUCCEEDED(sc->ResizeBuffers(0, kW, kH, f, 0));
    }
    std::vector<uint8_t> frame() {  // presents one frame and reads it
        const UINT i = sc->GetCurrentBackBufferIndex();
        sc->Present(0, 0);
        finish();
        return readBytes(sc, i, kW, kH, bytesOf(format));
    }
};

// The game's frame: a colour with darker and lighter bars, opaque
void bars(const VhPresent* p, void*) {
    D3D12_CPU_DESCRIPTOR_HANDLE rtv{static_cast<SIZE_T>(p->rtv)};
    auto* l = static_cast<ID3D12GraphicsCommandList*>(p->commandList);
    const float c[3][4] = {{0.25f, 0.5f, 0.375f, 1}, {0.05f, 0.1f, 0.2f, 1}, {0.9f, 0.8f, 0.7f, 1}};
    l->ClearRenderTargetView(rtv, c[0], 0, nullptr);
    for (LONG x = 5; x < static_cast<LONG>(p->width); x += 10) {
        const D3D12_RECT r{x, 0, x + 3, static_cast<LONG>(p->height)};
        l->ClearRenderTargetView(rtv, c[1 + (x / 10) % 2], 1, &r);
    }
}

// A picture with every kind of pixel the overlay has: colours from clear to opaque, premultiplied BGRA
const int kPicW = 48, kPicH = 40;
std::vector<uint32_t> mixedPicture() {
    std::vector<uint32_t> px;
    for (int y = 0; y < kPicH; y++)
        for (int x = 0; x < kPicW; x++) {
            const uint32_t a = y < 8 ? 255 : y > 35 ? 0 : 255 - (y - 8) * 9;
            const uint32_t r = x * 255 / (kPicW - 1), g = (x * 37 + y * 11) % 256, b = 255 - r;
            px.push_back(a << 24 | (r * a / 255) << 16 | (g * a / 255) << 8 | b * a / 255);
        }
    return px;
}

// What ViceHook drew before it knew HDR: the picture over BACK with one Direct2D DrawBitmap and no conversion, done
// here on a texture of the test's own. Empty when it can't be made.
std::vector<uint8_t> plainDraw(const std::vector<uint8_t>& back, DXGI_FORMAT f, const std::vector<uint32_t>& pic, RECT box, int cw, int ch) {
    const UINT bpp = bytesOf(f);
    ID3D11Device* d = nullptr;
    ID3D11DeviceContext* c = nullptr;
    ID3D11Texture2D *t = nullptr, *st = nullptr;
    IDXGISurface* s = nullptr;
    IDXGIDevice* dx = nullptr;
    ID2D1Factory1* fac = nullptr;
    ID2D1Device* dd = nullptr;
    ID2D1DeviceContext* dc = nullptr;
    ID2D1Bitmap1* target = nullptr;
    ID2D1Bitmap* b = nullptr;
    std::vector<uint8_t> out;
    D3D11_TEXTURE2D_DESC td{kW, kH, 1, 1, f, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET, 0, 0};
    D3D11_TEXTURE2D_DESC sd{kW, kH, 1, 1, f, {1, 0}, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ, 0};
    const D3D11_SUBRESOURCE_DATA init{back.data(), kW * bpp, 0};
    const auto tp = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
                                            D2D1::PixelFormat(DXGI_FORMAT_UNKNOWN, D2D1_ALPHA_MODE_PREMULTIPLIED));
    const auto bp = D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    const UINT bw = box.right - box.left, bh = box.bottom - box.top;
    D3D11_MAPPED_SUBRESOURCE m{};
    IUnknown* q = g_queue;
    if (SUCCEEDED(D3D11On12CreateDevice(g_dev, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, &q, 1, 0, &d, &c, nullptr)) &&
        SUCCEEDED(d->CreateTexture2D(&td, &init, &t)) && SUCCEEDED(d->CreateTexture2D(&sd, nullptr, &st)) &&
        SUCCEEDED(t->QueryInterface(IID_PPV_ARGS(&s))) && SUCCEEDED(d->QueryInterface(IID_PPV_ARGS(&dx))) &&
        SUCCEEDED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &fac)) && SUCCEEDED(fac->CreateDevice(dx, &dd)) &&
        SUCCEEDED(dd->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc)) &&
        SUCCEEDED(dc->CreateBitmapFromDxgiSurface(s, &tp, &target)) &&
        SUCCEEDED(dc->CreateBitmap(D2D1::SizeU(bw, bh), pic.data(), bw * 4, bp, &b))) {
        const float sx = static_cast<float>(kW) / cw, sy = static_cast<float>(kH) / ch;
        dc->SetTarget(target);
        dc->BeginDraw();
        dc->DrawBitmap(b, D2D1::RectF(box.left * sx, box.top * sy, box.right * sx, box.bottom * sy), 1.0f,
                       D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        dc->EndDraw();
        c->CopyResource(st, t);
        if (SUCCEEDED(c->Map(st, 0, D3D11_MAP_READ, 0, &m))) {
            out.resize(static_cast<size_t>(kW) * kH * bpp);
            for (UINT y = 0; y < kH; y++)
                memcpy(&out[static_cast<size_t>(y) * kW * bpp], static_cast<uint8_t*>(m.pData) + y * m.RowPitch, kW * bpp);
            c->Unmap(st, 0);
        }
    }
    IUnknown* all[] = {b, target, dc, dd, fac, dx, s, st, t, c, d};
    for (IUnknown* u : all)
        if (u) u->Release();
    return out;
}

// Pixels that differ, or -1 when one is missing
int differs(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, UINT bpp) {
    if (a.empty() || a.size() != b.size()) return -1;
    int n = 0;
    for (size_t i = 0; i < a.size(); i += bpp) n += memcmp(&a[i], &b[i], bpp) != 0;
    return n;
}

// The mixed picture on T, at its own size and stretched, has to be what plainDraw draws, in every pixel
const RECT kBox{9, 6, 9 + kPicW, 6 + kPicH};
void expectPlain(TestChain& t, const char* what) {
    const auto pic = mixedPicture();
    const UINT bpp = bytesOf(t.format);
    framePicture(nullptr, 0, 0, RECT{}, 0, 0);
    const auto back = t.frame();
    int diff[3], drawn[3];
    const int client[2][2] = {{static_cast<int>(kW), static_cast<int>(kH)}, {83, 61}};
    for (int k = 0; k < 2; k++) {
        framePicture(pic.data(), kPicW, kPicH, kBox, client[k][0], client[k][1]);
        const auto got = t.frame();
        diff[k] = differs(got, plainDraw(back, t.format, pic, kBox, client[k][0], client[k][1]), bpp);
        drawn[k] = differs(got, back, bpp);
        if (g_dump) fwrite(got.data(), 1, got.size(), g_dump);
    }
    // with a blur under it too: the frame with the blur alone, and the picture over that
    g_testBlurs = {{0.1f, 0.1f, 0.6f, 0.7f, 0.08f}};
    framePicture(nullptr, 0, 0, RECT{}, 0, 0);
    const auto blurred = t.frame();
    framePicture(pic.data(), kPicW, kPicH, kBox, kW, kH);
    const auto both = t.frame();
    g_testBlurs.clear();
    framePicture(nullptr, 0, 0, RECT{}, 0, 0);
    diff[2] = differs(both, plainDraw(blurred, t.format, pic, kBox, kW, kH), bpp);
    drawn[2] = differs(blurred, back, bpp);
    if (g_dump) fwrite(blurred.data(), 1, blurred.size(), g_dump), fwrite(both.data(), 1, both.size(), g_dump);
    char d[300];
    snprintf(d, sizeof(d), "%s: drawn as before HDR, %d, %d and %d of %u pixels differ (own size, stretched, over a blur; the picture "
             "covers %d and %d, the blur %d)", what, diff[0], diff[1], diff[2], kW * kH, drawn[0], drawn[1], drawn[2]);
    expect(diff[0] == 0 && diff[1] == 0 && diff[2] == 0 && drawn[0] > 1500 && drawn[1] > 1500 && drawn[2] > 1500, d);
}

// A 10-bit chain that isn't known to be HDR10: Direct2D can't draw on it, so the frame stays the game's and the
// overlay's window is used, also after a chain that never was HDR turns to 8 bits
void expectLeft(TestChain& t, const char* what) {
    framePicture(nullptr, 0, 0, RECT{}, 0, 0);
    const auto back = t.frame();
    const auto pic = mixedPicture();
    framePicture(pic.data(), kPicW, kPicH, kBox, kW, kH);
    const auto got = t.frame();
    const bool window = !frameInFrameNow();
    if (g_dump) fwrite(got.data(), 1, got.size(), g_dump);
    framePicture(nullptr, 0, 0, RECT{}, 0, 0);
    char d[200];
    snprintf(d, sizeof(d), "%s: as before HDR, %d pixels of the frame differ, the overlay is in %s", what, differs(got, back, 4),
             window ? "its window" : "the frame");
    expect(got == back && window, d);
}

const auto kSrgb = DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709;
const auto kScRgb = DXGI_COLOR_SPACE_RGB_FULL_G10_NONE_P709;
const auto kPq = DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020;

struct Rgb { double v[3]; };
Rgb pixel(const std::vector<uint8_t>& b, DXGI_FORMAT f, UINT x, UINT y) {  // scRGB values, or 0..1 of the 10 bits
    const uint8_t* p = &b[(static_cast<size_t>(y) * kW + x) * bytesOf(f)];
    if (f == DXGI_FORMAT_R16G16B16A16_FLOAT) {
        uint16_t h[3];
        memcpy(h, p, 6);
        using DirectX::PackedVector::XMConvertHalfToFloat;
        return {{XMConvertHalfToFloat(h[0]), XMConvertHalfToFloat(h[1]), XMConvertHalfToFloat(h[2])}};
    }
    uint32_t v;
    memcpy(&v, p, 4);
    return {{(v & 1023) / 1023., (v >> 10 & 1023) / 1023., (v >> 20 & 1023) / 1023.}};
}

// What a premultiplied BGRA pixel of the overlay should be over BACK, worked out here in doubles
double pq(double nits) {
    const double m1 = 2610. / 16384, m2 = 2523. / 4096 * 128, c1 = 3424. / 4096, c2 = 2413. / 4096 * 32, c3 = 2392. / 4096 * 32;
    const double p = pow(nits / 10000, m1);
    return pow((c1 + c2 * p) / (1 + c3 * p), m2);
}
Rgb converted(uint32_t bgra, const Rgb& back, bool hdr10, double white) {
    const double a = (bgra >> 24) / 255.;
    if (a == 0) return back;
    double l[3], o[3];
    for (int i = 0; i < 3; i++) l[i] = white * pow(fmin(1, (bgra >> (16 - 8 * i) & 255) / 255. / a), 2.2);
    const double m[3][3] = {{0.6274039, 0.3292830, 0.0433131}, {0.0690973, 0.9195404, 0.0113623}, {0.0163914, 0.0880133, 0.8955953}};
    for (int i = 0; i < 3; i++) o[i] = hdr10 ? pq(m[i][0] * l[0] + m[i][1] * l[1] + m[i][2] * l[2]) : l[i] / 80;
    Rgb r;
    for (int i = 0; i < 3; i++) r.v[i] = o[i] * a + back.v[i] * (1 - a);
    return r;
}

void black(const VhPresent* p, void*) {
    const float c[4] = {0, 0, 0, 1};
    static_cast<ID3D12GraphicsCommandList*>(p->commandList)->ClearRenderTargetView({static_cast<SIZE_T>(p->rtv)}, c, 0, nullptr);
}

// T is HDR: the mixed picture has to be converted in every pixel, and white has to be the value WANT (a 10-bit code or
// an scRGB number). Up to 2 of the 1023 codes, or 0.5% of white, may be missing.
void expectHdr(TestChain& t, int white, double want, const char* what) {
    const bool hdr10 = t.format == DXGI_FORMAT_R10G10B10A2_UNORM;
    const double unit = hdr10 ? 1023 : 1, allowed = hdr10 ? 2 : 0.005 * white / 80;
    const auto pic = mixedPicture();
    framePicture(nullptr, 0, 0, RECT{}, 0, 0);
    const auto back = t.frame();
    framePicture(pic.data(), kPicW, kPicH, kBox, kW, kH);
    const auto got = t.frame();
    double most = 0;
    int outside = 0, bad = 0;  // bad: not a number
    for (UINT y = 0; y < kH; y++)
        for (UINT x = 0; x < kW; x++) {
            const Rgb b = pixel(back, t.format, x, y), g = pixel(got, t.format, x, y);
            const int px = static_cast<int>(x) - kBox.left, py = static_cast<int>(y) - kBox.top;
            const bool in = px >= 0 && py >= 0 && px < kPicW && py < kPicH;
            const Rgb e = in ? converted(pic[py * kPicW + px], b, hdr10, white) : b;
            for (int i = 0; i < 3; i++) {
                const double off = fabs(g.v[i] - e.v[i]) * unit;
                if (!in) outside += off != 0;
                else if (!isfinite(off)) bad++;
                else if (off > most) most = off;
            }
        }
    // white, half transparent white and red, each a third of a panel, stretched over a black frame
    const int id = presentRegister(black, nullptr);
    std::vector<uint32_t> panel;
    for (int k = 0; k < 30 * 10; k++) panel.push_back(k % 30 < 10 ? 0xffffffff : k % 30 < 20 ? 0x80808080 : 0xffff0000);
    framePicture(panel.data(), 30, 10, RECT{5, 5, 35, 15}, 50, 35);
    const auto two = t.frame();
    presentUnregister(id);
    framePicture(nullptr, 0, 0, RECT{}, 0, 0);
    const Rgb zero{}, w = pixel(two, t.format, 20, 20), h = pixel(two, t.format, 40, 20), r = pixel(two, t.format, 60, 20);
    const Rgb red = converted(0xffff0000, zero, hdr10, white);
    bool ok = most <= allowed && !bad && !outside && frameInFrameNow();
    for (int i = 0; i < 3; i++)
        ok = ok && fabs(w.v[i] * unit - want) <= allowed && fabs(h.v[i] * unit - want * 128 / 255) <= allowed &&
             fabs(r.v[i] - red.v[i]) * unit <= allowed;
    char d[400];
    snprintf(d, sizeof(d),
             "%s, white at %d nits: white %.4g (wanted %.4g), half transparent white %.4g, red %.4g %.4g %.4g (wanted %.4g %.4g %.4g); "
             "of %d mixed pixels the worst is %.3g off (%.3g allowed), %d are not a number",
             what, white, w.v[0] * unit, want, h.v[0] * unit, r.v[0] * unit, r.v[1] * unit, r.v[2] * unit, red.v[0] * unit,
             red.v[1] * unit, red.v[2] * unit, kPicW * kPicH, most, allowed, bad);
    expect(ok, d);
}

// Sets a chain's colour space. False: Windows' software renderer doesn't take it here, so what needs it is skipped. When
// Windows says it takes it, SetColorSpace1 has to work: ViceHook's hook is on it.
bool space(TestChain& t, DXGI_COLOR_SPACE_TYPE s, const char* what) {
    UINT can = 0;
    if (!t.sc || FAILED(t.sc->CheckColorSpaceSupport(s, &can)) || !(can & DXGI_SWAP_CHAIN_COLOR_SPACE_SUPPORT_FLAG_PRESENT)) {
        printf("SKIP %s: the software renderer doesn't take this colour space here\n", what);
        g_skipped++;
        return false;
    }
    const bool ok = SUCCEEDED(t.sc->SetColorSpace1(s));
    if (!ok) expect(false, (std::string(what) + ": SetColorSpace1 works").c_str());
    return ok;
}

// Whether the display that has the desktop's 0,0, where the chains' windows are, has HDR on
bool desktopHdr() {
    IDXGIAdapter1* a = nullptr;
    bool on = false;
    for (UINT i = 0; SUCCEEDED(g_factory->EnumAdapters1(i, &a)); i++) {
        IDXGIOutput* o = nullptr;
        for (UINT k = 0; SUCCEEDED(a->EnumOutputs(k, &o)); k++) {
            IDXGIOutput6* o6 = nullptr;
            DXGI_OUTPUT_DESC1 d{};
            if (SUCCEEDED(o->QueryInterface(IID_PPV_ARGS(&o6))) && SUCCEEDED(o6->GetDesc1(&d)) && d.DesktopCoordinates.left == 0 &&
                d.DesktopCoordinates.top == 0)
                on = on || d.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020;
            if (o6) o6->Release();
            o->Release();
        }
        a->Release();
    }
    return on;
}

// The order of a real start: swap chains made and set to HDR before anything is hooked, with in_frame off, and with
// in_frame=1 after the overlay's thread has started
struct Order {
    TestChain late{DXGI_FORMAT_R10G10B10A2_UNORM}, lateFloat{DXGI_FORMAT_R16G16B16A16_FLOAT};
    bool lateOk = space(late, kPq, "a space set before the hook, HDR10");
    bool lateFloatOk = space(lateFloat, kScRgb, "a space set before the hook, scRGB");
    std::vector<uint8_t> code = hooked();
    bool offLeaves = (frameHooksEarly(), hooked() == code);  // in_frame is off
    TestChain off{DXGI_FORMAT_R10G10B10A2_UNORM};
    bool offOk = space(off, kPq, "in_frame off, HDR10");
    double ms = early();
    std::vector<uint8_t> now = hooked();
    TestChain hdr10{DXGI_FORMAT_R10G10B10A2_UNORM}, scRgb{DXGI_FORMAT_R16G16B16A16_FLOAT};
    bool hdr10Ok = space(hdr10, kPq, "a space set before the first drawing, HDR10");
    bool scRgbOk = space(scRgb, kScRgb, "a space set before the first drawing, scRGB");

    std::vector<uint8_t> hooked() {  // the first bytes of the five functions, which a hook changes
        std::vector<uint8_t> b;
        for (const int slot : {8, 13, 22, 38, 39}) {
            const auto* p = static_cast<const uint8_t*>((*reinterpret_cast<void***>(late.sc))[slot]);
            b.insert(b.end(), p, p + 5);
        }
        return b;
    }
    static double early() {
        LARGE_INTEGER a, b, f;
        frameInFrameSetting(true);
        QueryPerformanceCounter(&a);
        frameHooksEarly();
        QueryPerformanceCounter(&b);
        QueryPerformanceFrequency(&f);
        frameInFrameSetting(false);
        return (b.QuadPart - a.QuadPart) * 1000. / f.QuadPart;
    }
    void before() {  // no drawing yet
        char d[160];
        expect(offLeaves, "with in_frame off the overlay's start hooks nothing");
        int in = 0;
        for (size_t i = 0; i < code.size(); i += 5) in += memcmp(&code[i], &now[i], 5) != 0;
        snprintf(d, sizeof(d), "with in_frame=1 the overlay's start hooks all five swap chain functions (%d, %.0f ms)", in, ms);
        expect(in == 5, d);
        frameInFrameSetting(true);
        const auto without = hdr10.frame();
        framePicture(mixedPicture().data(), kPicW, kPicH, kBox, kW, kH);
        const auto with = hdr10.frame();
        framePicture(nullptr, 0, 0, RECT{}, 0, 0);
        expect(with == without && !presentSeen(), "before the first drawing a frame goes out without the overlay in it");
        frameInFrameSetting(false);
    }
    void after() {
        const int id = presentRegister(bars, nullptr);
        frameWhiteSetting(150);
        frameDisplayHdr(1);
        if (hdr10Ok) expectHdr(hdr10, 150, 562, "HDR10 set before the first drawing");
        if (scRgbOk) expectHdr(scRgb, 150, 1.875, "scRGB set before the first drawing");
        if (lateOk) expectLeft(late, "HDR10 set before the hook");
        if (offOk) expectLeft(off, "HDR10 set while in_frame was off");
        if (lateFloatOk) {
            expectHdr(lateFloat, 150, 1.875, "scRGB set before the hook");
            frameDisplayHdr(0);
            expectPlain(lateFloat, "scRGB set before the hook, the display has HDR off");
            frameDisplayHdr(1);
        }
        // what the log and INSTALL.md say to do: the layer sets the space again after a new size
        if (lateOk && space(late, kPq, "HDR10 set again")) expectHdr(late, 150, 562, "HDR10 set before the hook, then again");
        frameDisplayHdr(-1);
        presentUnregister(id);
    }
};

// Everything here is on a display with HDR on, but where it says otherwise
void hdrChecks() {
    frameDisplayHdr(1);
    const int codes[][2] = {{80, 497}, {150, 562}, {200, 592}, {300, 636}};
    {
        TestChain t(DXGI_FORMAT_R10G10B10A2_UNORM);
        const bool ok = space(t, kPq, "HDR10");
        for (const auto& c : codes) if (ok) expect(frameWhiteSetting(c[0]) == c[0], "the white is set"), expectHdr(t, c[0], c[1], "HDR10");
    }
    {
        TestChain t(DXGI_FORMAT_R16G16B16A16_FLOAT);
        const bool ok = space(t, kScRgb, "scRGB");
        for (const auto& c : codes) if (ok) frameWhiteSetting(c[0]), expectHdr(t, c[0], c[0] / 80., "scRGB");
    }
    frameWhiteSetting(150);
    {  // a float chain nobody set a space on is scRGB to Windows. It is converted only while the display has HDR on
        TestChain t(DXGI_FORMAT_R16G16B16A16_FLOAT);
        expectHdr(t, 150, 1.875, "float, no space set");
        frameDisplayHdr(0);
        expectPlain(t, "float, no space set, the display's HDR goes off");
        const bool ok = space(t, kScRgb, "scRGB, the display has HDR off");
        if (ok) expectPlain(t, "scRGB, the display has HDR off");
        frameDisplayHdr(1);
        expectHdr(t, 150, 1.875, "float, the display's HDR goes on");
        frameDisplayHdr(-1);  // Windows is asked
        if (desktopHdr()) expectHdr(t, 150, 1.875, "float, Windows says the display has HDR on");
        else expectPlain(t, "float, Windows says the display has HDR off");
        frameDisplayHdr(1);
    }
    // the white: 0 is the layer's variable, else 150
    SetEnvironmentVariableW(L"LARP_HDR_PAPER_WHITE", nullptr);
    SetEnvironmentVariableW(L"DARNER_HDR_PAPER_WHITE", nullptr);
    const int none = frameWhiteSetting(0), low = frameWhiteSetting(5), high = frameWhiteSetting(9999);
    SetEnvironmentVariableW(L"DARNER_HDR_PAPER_WHITE", L"250");
    const int second = frameWhiteSetting(0);
    SetEnvironmentVariableW(L"LARP_HDR_PAPER_WHITE", L"200");
    const int first = frameWhiteSetting(0), own = frameWhiteSetting(120);
    SetEnvironmentVariableW(L"LARP_HDR_PAPER_WHITE", L"9000");
    const int held = frameWhiteSetting(0);
    SetEnvironmentVariableW(L"LARP_HDR_PAPER_WHITE", nullptr);
    SetEnvironmentVariableW(L"DARNER_HDR_PAPER_WHITE", nullptr);
    char d[200];
    snprintf(d, sizeof(d), "the white: none %d, 5 -> %d, 9999 -> %d, the layer's %d and %d (9000 -> %d), the ini key first %d", none, low,
             high, second, first, held, own);
    expect(none == 150 && low == 80 && high == 2000 && second == 250 && first == 200 && held == 500 && own == 120, d);
    frameWhiteSetting(0);
    {  // one chain, as when a player turns HDR on and off
        TestChain t(DXGI_FORMAT_B8G8R8A8_UNORM);
        expectPlain(t, "SDR, then HDR: SDR");
        expect(t.turn(DXGI_FORMAT_R10G10B10A2_UNORM), "the chain turns to 10-bit");
        if (space(t, kPq, "SDR, then HDR10")) {
            expectHdr(t, 150, 562, "SDR, then HDR10");
            if (FAILED(t.sc->SetColorSpace1(kScRgb))) expectHdr(t, 150, 562, "HDR10 after a refused SetColorSpace1");
            else printf("SKIP a refused SetColorSpace1: the software renderer takes scRGB on 10-bit here\n"), g_skipped++;
        }
        if (space(t, kSrgb, "10-bit, SDR colour space")) expectLeft(t, "10-bit, SDR colour space");
        if (space(t, kPq, "10-bit SDR, then HDR10")) expectHdr(t, 150, 562, "10-bit SDR, then HDR10");
        expect(t.turn(DXGI_FORMAT_R16G16B16A16_FLOAT), "the chain turns to float");
        if (space(t, kScRgb, "SDR, then scRGB")) expectHdr(t, 150, 1.875, "SDR, then scRGB");
        expect(t.turn(DXGI_FORMAT_B8G8R8A8_UNORM), "the chain turns back to BGRA8");
        expectPlain(t, "HDR, then SDR");
    }
    {  // HDR goes off in two steps: the colour space first, then the format
        TestChain t(DXGI_FORMAT_R10G10B10A2_UNORM);
        if (space(t, kPq, "HDR10, then off")) {
            expectHdr(t, 150, 562, "HDR10, then off: HDR10");
            if (space(t, kSrgb, "HDR10, then the SDR colour space")) expectLeft(t, "HDR10, then the SDR colour space");
            expect(t.turn(DXGI_FORMAT_B8G8R8A8_UNORM), "the chain turns from 10-bit to BGRA8");
            expectPlain(t, "HDR10, then off: BGRA8");
        }
    }
    // a blur under the picture. On scRGB the bars go and the white over them stays; HDR10 has no blur, so only the
    // panel changes
    for (const bool hdr10 : {false, true}) {
        TestChain t(hdr10 ? DXGI_FORMAT_R10G10B10A2_UNORM : DXGI_FORMAT_R16G16B16A16_FLOAT);
        if (!space(t, hdr10 ? kPq : kScRgb, hdr10 ? "HDR10 with a blur" : "scRGB with a blur")) continue;
        const std::vector<uint32_t> panel(20 * 20, 0xffffffff);
        const auto back = t.frame();
        g_testBlurs = {{0.1f, 0.1f, 0.8f, 0.8f, 0.2f}};
        framePicture(panel.data(), 20, 20, RECT{40, 25, 60, 45}, kW, kH);
        const auto got = t.frame();
        g_testBlurs.clear();
        framePicture(nullptr, 0, 0, RECT{}, 0, 0);
        const double bar = fabs(pixel(back, t.format, 26, 35).v[1] - pixel(back, t.format, 30, 35).v[1]);
        const double left = fabs(pixel(got, t.format, 26, 35).v[1] - pixel(got, t.format, 30, 35).v[1]);
        const double w = pixel(got, t.format, 50, 35).v[1] * (hdr10 ? 1023 : 1);
        const int changed = differs(got, back, bytesOf(t.format));
        snprintf(d, sizeof(d), "%s with a blur: two bars are %.3f apart, %.3f after; the white over them %.4g; %d pixels changed",
                 hdr10 ? "HDR10" : "scRGB", bar, left, w, changed);
        expect(bar > 0.2 && (hdr10 ? changed == 400 && fabs(w - 562) <= 2 : left < bar / 4 && fabs(w - 1.875) <= 0.01), d);
    }
}

void colourChecks() {
    const int id = presentRegister(bars, nullptr);
    const struct { DXGI_FORMAT f; const char* name; } plain[] = {
        {DXGI_FORMAT_B8G8R8A8_UNORM, "SDR, BGRA8"},
        {DXGI_FORMAT_R8G8B8A8_UNORM, "SDR, RGBA8"},
        {DXGI_FORMAT_R16G16B16A16_FLOAT, "float, the display has HDR off"}};
    frameDisplayHdr(0);
    for (const auto& p : plain) {
        TestChain t(p.f);
        expectPlain(t, p.name);
    }
    {
        TestChain t(DXGI_FORMAT_R10G10B10A2_UNORM);
        expectLeft(t, "10-bit, colour space not known");
        expect(t.turn(DXGI_FORMAT_B8G8R8A8_UNORM), "a 10-bit chain that never was HDR turns to BGRA8");
        expectLeft(t, "never HDR, 10-bit, then BGRA8");
    }
    if (g_dump) fclose(g_dump);  // only the pictures the code before HDR makes too
    g_dump = nullptr;
    hdrChecks();
    frameDisplayHdr(-1);
    presentUnregister(id);
}
}  // namespace


// WinMac-flash's four overlay exports, as the game's executable has them under WinMac's Metal mode: this test is the
// executable, so ViceHook finds these. They write down what they were handed.
struct WmVert { float x, y, u, v; uint32_t rgba; };
struct WmCmd { float x1, y1, x2, y2; uint64_t texture; uint32_t elems, idxOffset; int32_t vtxOffset; uint32_t pad; };
typedef void (*WmTickFn)(void*, void*, uint32_t, uint32_t);
WmTickFn g_wmTick;
int g_wmCreated, g_wmSubmits, g_wmLastCmds;
uint64_t g_wmLastTex, g_wmFreed;
uint32_t g_wmTexW, g_wmTexH, g_wmFirstPixel;
WmVert g_wmV0, g_wmV2;
extern "C" __declspec(dllexport) int winmac_overlay_register(WmTickFn tick, void*) {
    g_wmTick = tick;
    return 1;
}
extern "C" __declspec(dllexport) uint64_t winmac_overlay_create_texture(uint32_t w, uint32_t h, const uint8_t* px) {
    g_wmTexW = w, g_wmTexH = h, g_wmFirstPixel = px[0] | px[1] << 8 | px[2] << 16 | static_cast<uint32_t>(px[3]) << 24;
    return ++g_wmCreated + 100;
}
extern "C" __declspec(dllexport) void winmac_overlay_destroy_texture(uint64_t t) { g_wmFreed = t; }
extern "C" __declspec(dllexport) void winmac_overlay_submit(float, float, const WmVert* v, uint32_t, const uint16_t*,
                                                            uint32_t, const WmCmd* c, uint32_t n) {
    g_wmSubmits++, g_wmLastCmds = static_cast<int>(n);
    if (n) g_wmV0 = v[0], g_wmV2 = v[2], g_wmLastTex = c[0].texture;
}

int main(int argc, char** argv) {
    MH_Initialize();  // ViceHook does it as it starts
    IDXGIFactory4* f = nullptr;
    IDXGIAdapter* warp = nullptr;
    CreateDXGIFactory1(IID_PPV_ARGS(&f));
    f->EnumWarpAdapter(IID_PPV_ARGS(&warp));
    if (!warp || FAILED(D3D12CreateDevice(warp, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&g_dev)))) {
        printf("FAIL no D3D12 on WARP here\n");
        return 1;
    }
    D3D12_COMMAND_QUEUE_DESC qd{D3D12_COMMAND_LIST_TYPE_DIRECT};
    g_dev->CreateCommandQueue(&qd, IID_PPV_ARGS(&g_queue));
    g_dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&g_fence));
    g_factory = f, g_warp = warp;
    auto order = std::make_unique<Order>();
    order->before();
    int id = presentRegister(red, nullptr);
    expect(id > 0, "presentRegister hooks the swap chain's Present (found on a WARP swap chain)");
    HWND w = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 64, 64, nullptr, nullptr, nullptr, nullptr);
    DXGI_SWAP_CHAIN_DESC1 sd{};
    sd.Width = 64, sd.Height = 64, sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM, sd.SampleDesc.Count = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT, sd.BufferCount = 2, sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    IDXGISwapChain1* sc1 = nullptr;
    IDXGISwapChain3* sc = nullptr;
    f->CreateSwapChainForHwnd(g_queue, w, &sd, nullptr, nullptr, &sc1);
    sc1->QueryInterface(IID_PPV_ARGS(&sc));

    {  // the game runs its frame on the queue before it presents: that is how ViceHook knows the queue
        ID3D12CommandAllocator* a = nullptr;
        ID3D12GraphicsCommandList* l = nullptr;
        g_dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&a));
        g_dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, a, nullptr, IID_PPV_ARGS(&l));
        l->Close();
        ID3D12CommandList* ls = l;
        g_queue->ExecuteCommandLists(1, &ls);
        finish();
        l->Release(), a->Release();
    }
    // The overlay's picture: a 16x16 green square at 8,8 of a 64x64 window
    std::vector<uint32_t> green(16 * 16, 0xFF00FF00);
    frameInFrameSetting(true);
    framePicture(green.data(), 16, 16, RECT{8, 8, 24, 24}, 64, 64);

    UINT i = sc->GetCurrentBackBufferIndex();
    sc->Present(0, 0);
    finish();
    auto px = readBack(sc, i, 64, 64);
    expect(g_calls == 1 && px[2 * 64 + 2] == 0xFFFF0000, "the callback's command list clears the back buffer (red)");
    expect(px[16 * 64 + 16] == 0xFF00FF00 && px[30 * 64 + 30] == 0xFFFF0000,
           "the overlay's picture is drawn over it where it belongs (green at 16,16, red outside)");
    expect(presentSeen() && frameInFrameNow(), "presentSeen, and the overlay goes in the frame (its window hidden)");

    {  // drawBlur (B29): stripes under a blur over the left half turn grey there; the right half keeps them. No picture.
        presentUnregister(id);
        const int sid = presentRegister(stripes, nullptr);
        framePicture(nullptr, 0, 0, RECT{}, 0, 0);
        g_testBlurs = {{0, 0, 0.5f, 1, 4.f / 64}};
        i = sc->GetCurrentBackBufferIndex();
        sc->Present(0, 0);
        finish();
        px = readBack(sc, i, 64, 64);
        auto grey = [](uint32_t v) { const int g = (v >> 8) & 255; return g > 90 && g < 165; };
        const bool inside = grey(px[32 * 64 + 10]) && grey(px[32 * 64 + 11]) && grey(px[20 * 64 + 20]);
        const bool outside = px[32 * 64 + 50] == 0x00FFFFFF && px[32 * 64 + 51] == 0x00000000;
        char d[160];
        snprintf(d, sizeof(d), "drawBlur: stripes blurred grey inside the rectangle (%08X %08X), untouched outside (%08X %08X)",
                 px[32 * 64 + 10], px[32 * 64 + 11], px[32 * 64 + 50], px[32 * 64 + 51]);
        expect(inside && outside, d);
        g_testBlurs = {{0, 0, 0.5f, 1, 0.f}};
        i = sc->GetCurrentBackBufferIndex();
        sc->Present(0, 0);
        finish();
        px = readBack(sc, i, 64, 64);
        expect(px[32 * 64 + 10] == 0x00FFFFFF && px[32 * 64 + 11] == 0x00000000, "drawBlur of strength 0 leaves the frame as it is");
        g_testBlurs.clear();
        presentUnregister(sid);
        g_calls = 0;
        id = presentRegister(red, nullptr);
        framePicture(green.data(), 16, 16, RECT{8, 8, 24, 24}, 64, 64);
        i = sc->GetCurrentBackBufferIndex();
        sc->Present(0, 0);
        finish();
        g_calls = 1;  // the count the checks below go on from
    }

    CreateDirectoryW(vhDir().c_str(), nullptr);
    DeleteFileW((vhDir() + L"\\ViceFrame.png").c_str());
    const bool asked = frameShot();
    sc->Present(0, 0);
    finish();
    UINT fw = 0, fh = 0;
    const auto shotPx = readFrameShot(&fw, &fh);
    expect(asked && fw == 64 && fh == 64 && shotPx.size() == 64 * 64 && shotPx[16 * 64 + 16] == 0xFF00FF00 &&
               shotPx[2 * 64 + 2] == 0xFFFF0000,
           "frameshot: ViceFrame.png is the frame as presented, the overlay in it");

    i = sc->GetCurrentBackBufferIndex();
    DXGI_PRESENT_PARAMETERS pp{};
    sc1->Present1(0, 0, &pp);
    finish();
    px = readBack(sc, i, 64, 64);
    expect(g_calls == 3 && px[16 * 64 + 16] == 0xFF00FF00, "Present1 is drawn on too, once");

    expect(SUCCEEDED(sc->ResizeBuffers(0, 32, 32, DXGI_FORMAT_UNKNOWN, 0)),
           "ResizeBuffers works: ViceHook lets go of the back buffers first");
    i = sc->GetCurrentBackBufferIndex();
    sc->Present(0, 0);
    finish();
    px = readBack(sc, i, 32, 32);
    expect(px[8 * 32 + 8] == 0xFF00FF00 && px[1 * 32 + 1] == 0xFFFF0000 && px[14 * 32 + 14] == 0xFFFF0000,
           "after the resize the picture is scaled to the new back buffer (8,8 of 32 is 16,16 of 64)");

    framePicture(nullptr, 0, 0, RECT{}, 0, 0);
    i = sc->GetCurrentBackBufferIndex();
    sc->Present(0, 0);
    finish();
    px = readBack(sc, i, 32, 32);
    expect(px[8 * 32 + 8] == 0xFFFF0000, "with nothing drawn, nothing goes over the frame");

    const int bad = presentRegister(faults, nullptr);
    sc->Present(0, 0);
    finish();
    expect(bad > 0 && !presentUnregister(bad) && g_calls == 6, "a callback that faults is removed, the others still run");
    expect(presentUnregister(id), "presentUnregister");
    sc->Present(0, 0);
    finish();
    expect(g_calls == 6, "an unregistered callback isn't called");

    if (argc > 1) g_dump = fopen(argv[1], "wb");
    colourChecks();
    order->after();
    order.reset();

    sc->Release(), sc1->Release(), g_fence->Release(), g_queue->Release(), g_dev->Release(), warp->Release(), f->Release();
    DestroyWindow(w);

    // WinMac's Metal mode: the picture goes to WinMac as one straight-alpha RGBA texture under one rectangle
    winmacStart();
    expect(g_wmTick != nullptr, "WinMac: ViceHook registers its per-frame call when the executable has winmac_overlay_*");
    std::vector<uint32_t> half(16 * 16, 0x80008000);  // premultiplied: green at half alpha
    framePicture(half.data(), 16, 16, RECT{8, 8, 24, 24}, 64, 64);
    g_wmTick(nullptr, nullptr, 128, 128);
    expect(g_wmCreated == 1 && g_wmTexW == 16 && g_wmTexH == 16 && g_wmFirstPixel == 0x8000FF00,
           "WinMac: the picture goes up once, its colour no longer premultiplied (RGBA 00 FF 00 80)");
    expect(g_wmLastCmds == 1 && g_wmLastTex == 101 && g_wmV0.x == 16 && g_wmV0.y == 16 && g_wmV2.x == 48 && g_wmV2.y == 48,
           "WinMac: one rectangle with that texture, scaled to WinMac's viewport (8,8 to 24,24 of 64 is 16,16 to 48,48 of 128)");
    expect(frameInFrameNow(), "WinMac: while WinMac calls each frame, the overlay counts as in the game's frame");
    const int submits = g_wmSubmits;
    g_wmTick(nullptr, nullptr, 128, 128);
    expect(g_wmSubmits == submits && g_wmCreated == 1, "WinMac: an unchanged picture isn't sent again");
    framePicture(half.data(), 16, 16, RECT{8, 8, 24, 24}, 64, 64);
    g_wmTick(nullptr, nullptr, 128, 128);
    expect(g_wmCreated == 2 && g_wmLastTex == 102 && g_wmFreed == 101, "WinMac: a new picture replaces the texture, the old one freed after");
    framePicture(nullptr, 0, 0, RECT{}, 0, 0);
    g_wmTick(nullptr, nullptr, 128, 128);
    expect(g_wmLastCmds == 0 && g_wmFreed == 102, "WinMac: with nothing drawn, nothing is sent and the texture is freed");
    if (g_skipped) printf("SETUP: %d HDR checks were skipped, they need a colour space this Windows doesn't take\n", g_skipped);
    printf(g_failed ? "FAIL (%d)\n" : "PASS\n", g_failed);
    return g_failed ? 1 : 0;
}
