// Offline check of the game's frame (src/present.cpp), no game: a D3D12 swap chain on WARP stands in for the game's.
// A presentRegister callback clears the back buffer red, the overlay's picture (a green square) is drawn over it, and
// the presented buffer is read back; then a resize, a callback that faults, and unregister.
//   presenttest.exe
#define VICEHOOK_BUILDING
#include <windows.h>
#include <DirectXPackedVector.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wincodec.h>

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

#include "../sdk/inc/main.h"
#include "../src/core.h"
#include "tmpdir.h"
#include "../src/gate.h"
#include <MinHook.h>

#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")

std::vector<std::string> g_shapes;  // log lines about the picture's and the window's size
int g_otherHook;  // log lines that say another hook is in the way
void vhLog(const char* fmt, ...) {
    g_otherHook += !strncmp(fmt, "frame: another hook is on", 25);
    va_list a;
    va_start(a, fmt);
    char line[1024];
    vsnprintf(line, sizeof(line), fmt, a);
    va_end(a);
    printf("  log: %s\n", line);
    if (!strncmp(line, "frame: the game's picture is ", 29)) g_shapes.push_back(line);
}
void pluginFaultLater(HMODULE) {}
std::atomic<bool> g_perfLog{false};  // core.cpp's
double perfMs() { return static_cast<double>(GetTickCount64()); }
// core.cpp's, for the hooks (src/gate.h)
VH_API void* getGameImage(size_t* size) { return *size = 0, nullptr; }
VH_API BOOL memRead(const void* address, void* out, size_t size) {
    __try {
        memcpy(out, address, size);
        return TRUE;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return FALSE;
    }
}
std::vector<OverlayBlur> g_testBlurs;  // overlay.cpp's drawBlur list, which this test doesn't build
void overlayBlurRects(std::vector<OverlayBlur>* out) { *out = g_testBlurs; }
const HMODULE kTestPlugin = reinterpret_cast<HMODULE>(0x1000);
HMODULE g_phoneOwner;  // the owner phoneScreenShow gave the last layer
bool phoneScreenLayer(int, HMODULE owner) { return g_phoneOwner = owner, true; }        // overlay.cpp's (B14)
void textCardOwnerOff(HMODULE, bool) {}  // spawn.cpp's (B41)
HMODULE pluginOf(const void* code) { return code ? kTestPlugin : nullptr; }  // modfiles.cpp's
const std::wstring& vhDir() {
    static std::wstring d = ownTemp(L"vh-presenttest");
    return d;
}
std::wstring modFile(const std::wstring& relative) { return vhDir() + L"\\" + relative; }

namespace {
int g_failed;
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

// The pixels of back buffer I (BGRA as uint32), W x H. A 16-bit one has two uint32 a pixel: WORDS 2
std::vector<uint32_t> readBack(IDXGISwapChain3* sc, UINT i, UINT w, UINT h, UINT words = 1) {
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
    w *= words;
    std::vector<uint32_t> px(static_cast<size_t>(w) * h);
    uint8_t* m = nullptr;
    rb->Map(0, nullptr, reinterpret_cast<void**>(&m));
    for (UINT y = 0; y < h; y++) memcpy(&px[static_cast<size_t>(y) * w], m + fp.Offset + y * fp.Footprint.RowPitch, w * 4);
    rb->Unmap(0, nullptr);
    l->Release(), a->Release(), rb->Release(), bb->Release();
    return px;
}

struct Rgb { float r, g, b; };
Rgb halfPixel(const std::vector<uint32_t>& px, int x, int y) {  // of a 64 wide 16-bit picture
    const auto* v = reinterpret_cast<const uint16_t*>(&px[(static_cast<size_t>(y) * 64 + x) * 2]);
    const auto f = [](uint16_t n) { return DirectX::PackedVector::XMConvertHalfToFloat(n); };
    return {f(v[0]), f(v[1]), f(v[2])};
}
bool isRgb(const Rgb& a, float r, float g, float b) {  // a NaN is never near
    const auto near1 = [](float v, float want) { return std::fabs(v - want) <= 0.012f; };
    return near1(a.r, r) && near1(a.g, g) && near1(a.b, b);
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

// Florida Driving Sim's table of calls for mods, version 1, laid out by its offsets. The test's executable has the
// export as the game's has there; it gives no table until a check wants one.
typedef void (*FdsPresentFn)(uint64_t, uint32_t, uint32_t, void*);
alignas(8) uint8_t g_fdsTable[200];
const void* g_fdsExport;
FdsPresentFn g_fdsPresent;
bool g_fdsRefuse;  // no room for another present call
int g_fdsAsked, g_fdsSubmits, g_fdsClears, g_fdsTakes = 1;
uint32_t g_fdsW, g_fdsH, g_fdsStride, g_fdsFlags;
std::vector<uint32_t> g_fdsPx;
extern "C" __declspec(dllexport) const void* FdsGetModHostApi() { return g_fdsExport; }
int32_t fdsSubmit(const uint8_t* px, uint32_t w, uint32_t h, uint32_t stride, uint32_t flags) {
    g_fdsSubmits++, g_fdsW = w, g_fdsH = h, g_fdsStride = stride, g_fdsFlags = flags;
    g_fdsPx.assign(reinterpret_cast<const uint32_t*>(px), reinterpret_cast<const uint32_t*>(px) + static_cast<size_t>(w) * h);
    return g_fdsTakes;
}
int32_t fdsClear() { return g_fdsClears++, 1; }
uint64_t fdsOnPresent(FdsPresentFn fn, void*) {
    g_fdsAsked++;
    if (g_fdsRefuse) return 0;
    g_fdsPresent = fn;
    return 7;
}
void fdsTable(uint32_t version, uint32_t size) {
    auto put = [](size_t at, auto v) { memcpy(g_fdsTable + at, &v, sizeof(v)); };
    put(0, version), put(4, size);
    put(80, &fdsSubmit), put(104, &fdsClear), put(136, &fdsOnPresent);
}

// A plugin's hook on Present
HRESULT(STDMETHODCALLTYPE* g_pluginPresent)(IDXGISwapChain*, UINT, UINT);
int g_pluginCalls;
HRESULT STDMETHODCALLTYPE pluginPresent(IDXGISwapChain* sc, UINT sync, UINT flags) {
    g_pluginCalls++;
    return g_pluginPresent(sc, sync, flags);
}

// The phone's screen (B14) with a made-up phone: a 512 x 1024 target that a list clears to blue and takes out of the render target
// layout each frame, as the game's UI pass does. ViceHook's own list then draws the picture on it.
struct Phone {
    ID3D12Resource* rt = nullptr;
    ID3D12DescriptorHeap* heap = nullptr;
    std::vector<IUnknown*> kept;  // everything the graphics card may still use
    int frames = 0;
    ID3D12GraphicsCommandList7* list() {
        ID3D12CommandAllocator* a = nullptr;
        ID3D12GraphicsCommandList* l = nullptr;
        ID3D12GraphicsCommandList7* l7 = nullptr;
        g_dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&a));
        g_dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, a, nullptr, IID_PPV_ARGS(&l));
        l->QueryInterface(IID_PPV_ARGS(&l7));
        kept.push_back(a), kept.push_back(l), kept.push_back(l7);
        return l7;
    }
    static void run(ID3D12GraphicsCommandList7* l) {
        l->Close();
        ID3D12CommandList* cl = l;
        g_queue->ExecuteCommandLists(1, &cl);
    }
    void to(ID3D12GraphicsCommandList7* l, bool read) {
        D3D12_TEXTURE_BARRIER t{};
        t.SyncBefore = D3D12_BARRIER_SYNC_RENDER_TARGET, t.SyncAfter = D3D12_BARRIER_SYNC_COPY | D3D12_BARRIER_SYNC_ALL_SHADING;
        t.AccessBefore = D3D12_BARRIER_ACCESS_RENDER_TARGET, t.AccessAfter = D3D12_BARRIER_ACCESS_SHADER_RESOURCE | D3D12_BARRIER_ACCESS_COPY_SOURCE;
        t.LayoutBefore = D3D12_BARRIER_LAYOUT_RENDER_TARGET, t.LayoutAfter = D3D12_BARRIER_LAYOUT_GENERIC_READ;
        if (!read) std::swap(t.SyncBefore, t.SyncAfter), std::swap(t.AccessBefore, t.AccessAfter), std::swap(t.LayoutBefore, t.LayoutAfter);
        t.pResource = rt;
        t.Subresources.IndexOrFirstMipLevel = 0xFFFFFFFF;
        D3D12_BARRIER_GROUP g{};
        g.Type = D3D12_BARRIER_TYPE_TEXTURE, g.NumBarriers = 1, g.pTextureBarriers = &t;
        l->Barrier(1, &g);
    }
    bool make() {
        D3D12_FEATURE_DATA_D3D12_OPTIONS12 o{};
        if (FAILED(g_dev->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS12, &o, sizeof(o))) || !o.EnhancedBarriersSupported) return false;
        const D3D12_HEAP_PROPERTIES hp{D3D12_HEAP_TYPE_DEFAULT};
        const D3D12_RESOURCE_DESC td{D3D12_RESOURCE_DIMENSION_TEXTURE2D, 0, 512, 1024, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0}, D3D12_TEXTURE_LAYOUT_UNKNOWN,
                                     D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET};
        const D3D12_DESCRIPTOR_HEAP_DESC hd{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1};
        if (FAILED(g_dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &td, D3D12_RESOURCE_STATE_RENDER_TARGET, nullptr, IID_PPV_ARGS(&rt))) ||
            FAILED(g_dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&heap))))
            return false;
        g_dev->CreateRenderTargetView(rt, nullptr, heap->GetCPUDescriptorHandleForHeapStart());  // ViceHook sees the target here
        return true;
    }
    void frame() {
        ID3D12GraphicsCommandList7* l = list();
        if (frames++) to(l, false);
        const float blue[4] = {0, 0, 1, 1};
        l->ClearRenderTargetView(heap->GetCPUDescriptorHandleForHeapStart(), blue, 0, nullptr);
        to(l, true);
        run(l);
    }
    ID3D12Resource* copy() {  // what the target holds after the frame, for look()
        const D3D12_HEAP_PROPERTIES hp{D3D12_HEAP_TYPE_READBACK};
        const D3D12_RESOURCE_DESC bd{D3D12_RESOURCE_DIMENSION_BUFFER, 0, 512 * 4 * 1024, 1, 1, 1, DXGI_FORMAT_UNKNOWN, {1, 0}, D3D12_TEXTURE_LAYOUT_ROW_MAJOR};
        ID3D12Resource* rb = nullptr;
        g_dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&rb));
        kept.push_back(rb);
        D3D12_TEXTURE_COPY_LOCATION dst{rb, D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT}, src{rt, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX};
        dst.PlacedFootprint = {0, {DXGI_FORMAT_R8G8B8A8_UNORM, 512, 1024, 1, 512 * 4}};
        src.SubresourceIndex = 0;
        ID3D12GraphicsCommandList7* l = list();
        l->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
        run(l);
        return rb;
    }
    static uint32_t look(ID3D12Resource* rb) {  // its colour (RGBA in memory), or 1 when the corners and the middle are not the same
        uint32_t* m = nullptr;
        rb->Map(0, nullptr, reinterpret_cast<void**>(&m));
        const uint32_t c = m[0];
        const bool same = m[511] == c && m[512 * 1023] == c && m[512 * 1024 - 1] == c && m[512 * 500 + 256] == c;
        rb->Unmap(0, nullptr);
        return same ? c : 1;
    }
    void done() {
        finish();
        for (auto* k : kept) k->Release();
        kept.clear();
    }
};
void phonePicture(uint32_t bgra) {  // one colour, premultiplied
    const std::vector<uint32_t> px(512 * 1024, bgra);
    phonePictureSet(px.data(), 512, 1024);
}
uint32_t green(int n) { return 0xFF000000u | static_cast<uint32_t>(40 + n) << 8; }  // the same number as BGRA and as RGBA
void phoneTest() {
    const uint32_t blue = 0xFFFF0000;  // RGBA
    Phone ph;
    if (!ph.make()) return void(printf("skip the phone's screen: no enhanced barriers on this device\n"));
    ph.frame();
    auto* none = ph.copy();
    phonePicture(green(0));
    ph.frame();
    auto* one = ph.copy();
    phonePicture(0x80800000);  // half-clear red
    ph.frame();
    auto* half = ph.copy();
    finish();
    const uint32_t h = Phone::look(half);
    expect(Phone::look(none) == blue && Phone::look(one) == green(0), "phone: the plugin's picture is on the phone's screen, the game's own is there without one");
    expect((h & 255) >= 0x7E && (h & 255) <= 0x82 && (h >> 16 & 255) >= 0x7D && (h >> 16 & 255) <= 0x81, "phone: a half-clear picture lets the game's screen through");
    ph.done();

    for (int n = 0; n < 60; n++) phonePicture(green(n)), ph.frame();
    finish();
    ph.frame();
    auto* last = ph.copy();
    finish();
    expect(Phone::look(last) == green(59), "phone: with a new picture each frame the last one ends up on the screen");
    ph.done();

    // The graphics card stands still for 12 frames, each with a new picture. No buffer or list it still needs may be used again.
    ID3D12Fence* hold = nullptr;
    g_dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&hold));
    g_queue->Wait(hold, 1);
    std::vector<ID3D12Resource*> seen;
    const ULONGLONG t = GetTickCount64();
    for (int n = 0; n < 12; n++) phonePicture(green(100 + n)), ph.frame(), seen.push_back(ph.copy());
    const ULONGLONG took = GetTickCount64() - t;
    hold->Signal(1);
    finish();
    bool up = true, keeps = true, rest = true;
    for (int n = 0; n < 12; n++) {
        const uint32_t c = Phone::look(seen[n]);
        printf("  frame %d behind a card that stands still: %08X\n", n, c);
        if (n < 4) up &= c == green(100 + n);
        else if (n < 8) keeps &= c == green(103);
        else rest &= c == blue;
    }
    expect(up, "phone: the card behind: four new pictures each reach their own frame");
    expect(keeps, "phone: then the frames keep the last picture that went up");
    expect(rest && took < 2000, "phone: then the game's own screen stays, and nothing waits");
    ph.frame();
    auto* after = ph.copy();
    finish();
    expect(Phone::look(after) == green(111), "phone: the newest picture goes up once the card is done");
    phonePictureSet(nullptr, 0, 0);
    ph.frame();
    auto* off = ph.copy();
    finish();
    expect(Phone::look(off) == blue, "phone: a picture taken away gives the game's own screen back");
    ph.done();
    hold->Release(), ph.heap->Release(), ph.rt->Release();
}

int main() {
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
    HWND w = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 64, 64, nullptr, nullptr, nullptr, nullptr);
    DXGI_SWAP_CHAIN_DESC1 sd{};
    sd.Width = 64, sd.Height = 64, sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM, sd.SampleDesc.Count = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT, sd.BufferCount = 2, sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    IDXGISwapChain1* sc1 = nullptr;
    IDXGISwapChain3* sc = nullptr;
    f->CreateSwapChainForHwnd(g_queue, w, &sd, nullptr, nullptr, &sc1);
    sc1->QueryInterface(IID_PPV_ARGS(&sc));

    void* present = (*reinterpret_cast<void***>(sc))[8];
    gateOpen(present, reinterpret_cast<void*>(&pluginPresent), reinterpret_cast<void**>(&g_pluginPresent));
    expect(presentRegister(red, nullptr) == 0 && g_otherHook == 1, "a plugin's hook is on Present: ViceHook's can't go on it, and the log says so");
    sc->Present(0, 0);
    expect(g_pluginCalls == 1 && g_calls == 0, "and the plugin's hook still runs");
    gateClose(present);
    int id = 0;
    for (const ULONGLONG t = GetTickCount64(); !id && GetTickCount64() - t < 60000; Sleep(100)) id = presentRegister(red, nullptr);  // a new try each 5 s
    expect(id > 0, "with that hook gone, presentRegister hooks the swap chain's Present (found on a WARP swap chain)");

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
    // Both answer for a present less than 2 s ago. On a busy machine the reading back above takes longer, so then a new
    // frame is presented and asked about at once.
    bool seen = presentSeen() && frameInFrameNow();
    for (int n = 0; n < 5 && !seen; n++) {
        sc->Present(0, 0);
        seen = presentSeen() && frameInFrameNow();
    }
    finish();
    expect(seen, "presentSeen, and the overlay goes in the frame (its window hidden)");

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

    {  // the log line about the picture's shape: once, again after a change that stays, not for one that passes
        auto frames = [&](int ms) {
            for (const ULONGLONG t = GetTickCount64(); GetTickCount64() - t < static_cast<ULONGLONG>(ms); Sleep(20)) sc->Present(0, 0), finish();
        };
        const int calls = g_calls;  // the checks below count from the start
        g_shapes.clear();
        frames(1700);
        const bool once = g_shapes.size() == 1 && g_shapes[0] == "frame: the game's picture is 32x32, its window 64x64 (stretched over the window when the two differ)";
        SetWindowPos(w, nullptr, 0, 0, 96, 40, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        frames(1700);
        const bool again = g_shapes.size() == 2 && g_shapes[1].find("32x32, its window 96x40 ") != std::string::npos;
        for (int k = 0; k < 14; k++) SetWindowPos(w, nullptr, 0, 0, 100 + k, 40, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE), frames(100);
        const bool quiet = g_shapes.size() == 2;
        SetWindowPos(w, nullptr, 0, 0, 64, 64, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        g_calls = calls;
        expect(once && again && quiet, "the log says the picture's size, the window's and the scaling once, again when one changed, and nothing while the window is being dragged");
    }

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

    {  // A 10-bit back buffer (a game in HDR): Direct2D can't draw on it, so a pass of ViceHook's own draws the picture
        expect(SUCCEEDED(sc->ResizeBuffers(0, 64, 64, DXGI_FORMAT_R10G10B10A2_UNORM, 0)), "ResizeBuffers to a 10-bit back buffer");
        bool screenHdr = true;  // asked here too, so that a wrong choice of colours fails; can't say: in HDR, as in the pass
        {
            IDXGIOutput* o = nullptr;
            IDXGIOutput6* o6 = nullptr;
            DXGI_OUTPUT_DESC1 od{};
            if (SUCCEEDED(sc->GetContainingOutput(&o)) && o && SUCCEEDED(o->QueryInterface(IID_PPV_ARGS(&o6))) && SUCCEEDED(o6->GetDesc1(&od)))
                screenHdr = od.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020;
            if (o6) o6->Release();
            if (o) o->Release();
        }
        frameHdrNits(200);
        const int clears = presentRegister(red, nullptr);  // the frame under it: red, whatever the buffer held
        framePicture(green.data(), 16, 16, RECT{8, 8, 24, 24}, 64, 64);
        for (int n = 0; n < 3; n++) {  // the first frame takes the picture up, the next ones draw the texture as it is
            i = sc->GetCurrentBackBufferIndex();
            sc->Present(0, 0);
            finish();
        }
        px = readBack(sc, i, 64, 64);
        const uint32_t in = px[16 * 64 + 16], edge = px[23 * 64 + 23], out = px[40 * 64 + 40], out2 = px[24 * 64 + 24];
        const unsigned r = in & 1023, g = (in >> 10) & 1023, b = (in >> 20) & 1023;
        const auto isPq = [](uint32_t v) {  // green at 200 nits, BT.2020 PQ
            const unsigned vr = v & 1023, vg = (v >> 10) & 1023, vb = (v >> 20) & 1023;
            return v >> 30 == 3 && vg > 520 && vg < 640 && vr < vg && vb < vr;
        };
        printf("  10-bit, screen %s: inside r %u g %u b %u a %u, edge 0x%08X, outside 0x%08X 0x%08X\n", screenHdr ? "in HDR" : "not in HDR", r, g, b,
               in >> 30, edge, out, out2);
        const bool colour = screenHdr ? isPq(in) : in == 0xC00FFC00;  // not in HDR: the colour as it is
        constexpr uint32_t kRed10 = 0xC00003FF;
        expect(colour && edge == in && out == kRed10 && out2 == kRed10 && frameInFrameNow(),
               "on a 10-bit back buffer the overlay's picture is drawn where it belongs, and the overlay stays in the frame");
        for (const int hdr : {!screenHdr, screenHdr}) {  // both kinds of screen, whatever this PC has, and its own last
            frameHdrScreen(hdr);
            i = sc->GetCurrentBackBufferIndex();
            sc->Present(0, 0);
            finish();
            const uint32_t v = readBack(sc, i, 64, 64)[16 * 64 + 16];
            printf("  10-bit: screen %s HDR: inside 0x%08X\n", hdr ? "in" : "not in", v);
            expect(hdr ? isPq(v) : v == 0xC00FFC00, hdr ? "on a screen in HDR the picture is BT.2020 PQ" : "on a screen not in HDR the picture keeps its colours");
        }
        frameHdrScreen(-1);
        std::vector<uint32_t> half(16 * 16, 0x80008000);  // half-transparent green, premultiplied
        framePicture(half.data(), 16, 16, RECT{8, 8, 24, 24}, 64, 64);
        i = sc->GetCurrentBackBufferIndex();
        sc->Present(0, 0);
        finish();
        px = readBack(sc, i, 64, 64);
        const unsigned r2 = px[16 * 64 + 16] & 1023, g2 = (px[16 * 64 + 16] >> 10) & 1023;
        printf("  10-bit: half-transparent over red r %u g %u, outside 0x%08X\n", r2, g2, px[40 * 64 + 40]);
        expect(g2 + 8 > g / 2 && g2 < g / 2 + 8 && r2 + 8 > (r + 1023) / 2 && r2 < (r + 1023) / 2 + 8 && (px[40 * 64 + 40] & 1023) == 1023,
               "and a half-transparent one is blended over the frame");
        bool fresh = true;  // more new pictures than there are upload buffers: each frame shows its own, black or white
        for (int n = 0; n < 10; n++) {
            std::vector<uint32_t> flat(16 * 16, n % 2 ? 0xFFFFFFFF : 0xFF000000);
            framePicture(flat.data(), 16, 16, RECT{8, 8, 24, 24}, 64, 64);
            i = sc->GetCurrentBackBufferIndex();
            sc->Present(0, 0);
            finish();
            px = readBack(sc, i, 64, 64);
            const unsigned g3 = (px[16 * 64 + 16] >> 10) & 1023;
            fresh = fresh && (n % 2 ? g3 > 520 : g3 < 8);
        }
        expect(fresh && frameInFrameNow(), "ten new pictures in a row: each frame shows its own, with the upload buffers used again");

        // A 16-bit back buffer holds scRGB: linear light, 1.0 is 80 nits. The same swap chain, so the pass is made again
        expect(SUCCEEDED(sc->ResizeBuffers(0, 64, 64, DXGI_FORMAT_R16G16B16A16_FLOAT, 0)), "ResizeBuffers to a 16-bit back buffer");
        const auto shown = [&](uint32_t colour) {  // the frame with a square of this colour (premultiplied BGRA) over red
            std::vector<uint32_t> flat(16 * 16, colour);
            framePicture(flat.data(), 16, 16, RECT{8, 8, 24, 24}, 64, 64);
            i = sc->GetCurrentBackBufferIndex();
            sc->Present(0, 0);
            finish();
            return readBack(sc, i, 64, 64, 2);
        };
        for (const int hdr : {1, 0}) {
            frameHdrScreen(hdr);
            const float white = hdr ? 200.f / 80 : 1.f;  // hdr_nits is 200
            const float grey = std::pow((128 / 255.f + 0.055f) / 1.055f, 2.4f) * white, a = 128 / 255.f;
            px = shown(0xFFFFFFFF);
            const Rgb v = halfPixel(px, 16, 16), e = halfPixel(px, 23, 23), o = halfPixel(px, 24, 24), o2 = halfPixel(px, 40, 40);
            printf("  16-bit, screen %s HDR: white %.3f %.3f %.3f, outside %.3f %.3f %.3f\n", hdr ? "in" : "not in", v.r, v.g, v.b, o.r, o.g, o.b);
            expect(isRgb(v, white, white, white) && isRgb(e, white, white, white) && isRgb(o, 1, 0, 0) && isRgb(o2, 1, 0, 0) && frameInFrameNow(),
                   hdr ? "on a 16-bit back buffer of a screen in HDR white is at hdr_nits (200 nits is 2.5), and the frame around it is as it was"
                       : "on a 16-bit back buffer of a screen not in HDR white is 1.0, and the frame around it is as it was");
            const Rgb m = halfPixel(shown(0xFF808080), 16, 16), h = halfPixel(shown(0x80808080), 16, 16);
            printf("  16-bit: middle grey %.3f (%.3f), half-transparent white over red %.3f %.3f\n", m.r, grey, h.r, h.g);
            expect(isRgb(m, grey, grey, grey), "a middle grey is linear light there, not its sRGB number");
            expect(isRgb(h, a * white + 1 - a, a * white, a * white), "and a half-transparent white is blended over the frame");
            shown(0xFFFFFFFF);
            DeleteFileW((vhDir() + L"\\ViceFrame.png").c_str());
            const bool asked16 = frameShot();
            shown(0xFFFFFFFF);
            UINT sw = 0, sh = 0;
            const auto shot = readFrameShot(&sw, &sh);
            const uint32_t in16 = shot.size() == 64 * 64 ? shot[16 * 64 + 16] : 0, out16 = shot.size() == 64 * 64 ? shot[40 * 64 + 40] : 0;
            printf("  16-bit: frameshot inside 0x%08X, outside 0x%08X\n", in16, out16);
            // red at 80 nits beside a white at 200 is 0.4 of it, 170 as an sRGB byte
            expect(asked16 && in16 == 0xFFFFFFFF && (hdr ? out16 >= 0xFFA90000 && out16 <= 0xFFAB0000 && !(out16 & 0xFFFF) : out16 == 0xFFFF0000),
                   "frameshot saves a 16-bit frame, with the overlay's white as white");
        }
        presentUnregister(clears);
        const int lines = presentRegister(stripes, nullptr);
        frameHdrScreen(1);
        g_testBlurs = {{0, 0, 0.5f, 1, 4.f / 64}};
        px = shown(0xFFFFFFFF);
        g_testBlurs.clear();
        const Rgb soft = halfPixel(px, 16, 40), soft2 = halfPixel(px, 17, 40), over = halfPixel(px, 16, 16), hard = halfPixel(px, 48, 40), hard2 = halfPixel(px, 49, 40);
        printf("  16-bit: blurred %.3f %.3f, the picture over it %.3f, not blurred %.3f %.3f\n", soft.g, soft2.g, over.g, hard.g, hard2.g);
        expect(std::fabs(soft.g - 0.5f) < 0.1f && std::fabs(soft2.g - 0.5f) < 0.1f && isRgb(over, 2.5f, 2.5f, 2.5f) && isRgb(hard, 1, 1, 1) && isRgb(hard2, 0, 0, 0),
               "on a 16-bit back buffer a blur is still drawn, under the picture");
        presentUnregister(lines);
        expect(SUCCEEDED(sc->ResizeBuffers(0, 64, 64, DXGI_FORMAT_R10G10B10A2_UNORM, 0)), "ResizeBuffers back to 10 bits");
        frameHdrScreen(0);
        std::vector<uint32_t> flat(16 * 16, 0xFFFFFFFF);
        framePicture(flat.data(), 16, 16, RECT{8, 8, 24, 24}, 64, 64);
        i = sc->GetCurrentBackBufferIndex();
        sc->Present(0, 0);
        finish();
        expect(readBack(sc, i, 64, 64)[16 * 64 + 16] == 0xFFFFFFFF && frameInFrameNow(), "and the picture is drawn there again");
        frameHdrScreen(-1);
        framePicture(nullptr, 0, 0, RECT{}, 0, 0);
    }

    if (phoneScreenShow(0))
        expect(g_phoneOwner == kTestPlugin, "phoneScreenShow says which plugin the layer belongs to"), phoneTest();
    else
        printf("skip phoneScreenShow: the phone's hooks don't go in on this device\n");

    sc->Release(), sc1->Release(), g_fence->Release(), g_queue->Release(), g_dev->Release(), warp->Release(), f->Release();
    DestroyWindow(w);

    // Florida Driving Sim: the window's whole picture goes to its overlay_submit. Before WinMac, whose call of the last
    // 2 s would count for frameInFrameNow too.
    frameInFrameSetting(false);
    fdsStart();
    expect(!g_fdsAsked, "FDS: no table, nothing asked of it");
    g_fdsExport = g_fdsTable;
    fdsTable(2, 200);
    fdsStart();
    fdsTable(1, 136);
    fdsStart();
    g_fdsExport = reinterpret_cast<const void*>(8);
    fdsStart();
    expect(!g_fdsAsked, "FDS: another version, a table too short or a bad address is left alone");
    g_fdsExport = nullptr;
    fdsTable(1, 200);
    char at[32];
    snprintf(at, sizeof(at), "0x%llx", static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(g_fdsTable)));
    SetEnvironmentVariableA("FDS_MOD_HOST_API", at);
    g_fdsRefuse = true;
    fdsStart();
    SetEnvironmentVariableA("FDS_MOD_HOST_API", nullptr);
    expect(g_fdsAsked == 1 && !frameInFrameNow(), "FDS: the table is found by the address in FDS_MOD_HOST_API; refused, the overlay keeps its window");
    g_fdsRefuse = false;
    g_fdsExport = g_fdsTable;
    fdsStart();
    expect(g_fdsPresent != nullptr && !frameInFrameNow(), "FDS: the table is found by the export, the call before each present is in");
    if (g_fdsPresent) {
        auto tick = [] { g_fdsPresent(1, 128, 128, nullptr); };
        auto pixel = [](int x, int y) { return g_fdsPx[static_cast<size_t>(y) * 64 + x]; };
        framePicture(nullptr, 0, 0, RECT{}, 0, 0);
        tick();
        expect(!g_fdsSubmits && !g_fdsClears && frameInFrameNow(),
               "FDS: with nothing drawn, another mod's picture is left alone, and the overlay counts as in the game's frame");
        std::vector<uint32_t> pic(16 * 16, 0x80008000);
        pic[15 * 16 + 8] = 0xFF123456;
        framePicture(pic.data(), 16, 16, RECT{8, 8, 24, 24}, 64, 64);
        tick();
        expect(g_fdsSubmits == 1 && g_fdsW == 64 && g_fdsH == 64 && g_fdsStride == 256 && g_fdsFlags == 3,
               "FDS: the window's whole picture goes up, 64x64, premultiplied BGRA");
        expect(g_fdsPx.size() == 64 * 64 && pixel(8, 8) == 0x80008000 && pixel(23, 23) == 0x80008000 &&
                   pixel(16, 23) == 0xFF123456 && !pixel(7, 8) && !pixel(24, 23) && !pixel(8, 24),
               "FDS: what is drawn lies where it belongs, the rest is clear");
        tick();
        expect(g_fdsSubmits == 1, "FDS: an unchanged picture isn't sent again");
        framePicture(pic.data(), 16, 16, RECT{-8, 40, 8, 56}, 64, 64);
        tick();
        expect(g_fdsSubmits == 2 && pixel(0, 55) == 0xFF123456 && pixel(7, 40) == 0x80008000 && !pixel(8, 40) && !pixel(63, 40),
               "FDS: a picture that sticks out of the window is cut off");
        framePicture(nullptr, 0, 0, RECT{}, 0, 0);
        tick();
        tick();
        expect(g_fdsSubmits == 2 && g_fdsClears == 1, "FDS: with nothing drawn any more, ours is taken away once");
        g_fdsTakes = 0;
        framePicture(pic.data(), 16, 16, RECT{8, 8, 24, 24}, 64, 64);
        tick();
        tick();
        const bool tries = frameInFrameNow();
        tick();
        expect(tries && g_fdsSubmits == 5 && !frameInFrameNow(), "FDS: a picture refused three times: the overlay goes back to its window");
        tick();
        expect(g_fdsSubmits == 5 && !frameInFrameNow(), "FDS: and it isn't asked again at once");
        g_fdsTakes = 1;
        Sleep(5100);
        tick();
        expect(g_fdsSubmits == 6 && frameInFrameNow(), "FDS: after 5 s it's asked again, and takes the picture");
        g_fdsTakes = 0;
        framePicture(pic.data(), 16, 16, RECT{8, 8, 24, 24}, 64, 64);
        for (int more = 4; more; more--) tick();
        expect(g_fdsSubmits == 9 && g_fdsClears == 2 && !frameInFrameNow(), "FDS: refused again: ours is taken away, back to the window");
    }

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
    printf(g_failed ? "FAIL (%d)\n" : "PASS\n", g_failed);
    return g_failed ? 1 : 0;
}
