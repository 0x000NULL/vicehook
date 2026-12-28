// Drawing in the game's own frame (sdk/inc/main.h, "The game's frame"). The swap chain's Present, Present1,
// ResizeBuffers and ResizeBuffers1 are hooked, found on a throwaway WARP swap chain of our own (dxgi.dll's code is the
// same for every swap chain). At each present, before the game's picture goes out:
//   - plugins' presentRegister callbacks get an open D3D12 command list with the back buffer as a render target;
//   - with ViceHook.ini [overlay] in_frame=1, the overlay's finished picture (overlay.cpp paints it as before, into
//     memory) is drawn over the back buffer through D3D11On12 and Direct2D, and its window stays hidden.
// The hook goes in only when one of those asks for it, so with the setting off and no plugin using it nothing changes.
// When no present is seen for 2 s (a layer whose swap chain isn't dxgi.dll's), the overlay window is used again.
#define VICEHOOK_BUILDING
#include <windows.h>
#include <DirectXPackedVector.h>
#include <d2d1_3.h>
#include <d3d11on12.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <intrin.h>
#include <wincodec.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "../sdk/inc/main.h"
#include "core.h"
#include "gate.h"
#include <MinHook.h>
#include <intrin.h>  // _ReturnAddress: the plugin that shows a layer on the phone

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dxguid.lib")  // CLSID_D2D1GaussianBlur

namespace {

template <class T> void drop(T*& p) {
    if (p) p->Release();
    p = nullptr;
}

// ---- the overlay's picture, from overlay.cpp's thread
std::mutex g_picLock;
std::vector<uint32_t> g_pic;  // premultiplied BGRA, box size; empty: nothing drawn
int g_picCW, g_picCH;         // the game window's client size it was painted for
RECT g_picBox;                // where in that client area
uint64_t g_picSerial;
std::atomic<bool> g_inFrame{false};
std::atomic<ULONGLONG> g_lastPresent{0};

// ---- plugins' callbacks
struct Callback {
    int id;
    HMODULE module;
    VhPresentFn fn;
    void* ctx;
};
std::recursive_mutex g_cbLock;  // held while they run, so a reload waits for the frame's calls to end
std::vector<Callback> g_callbacks;
int g_nextId = 1;

// ---- per swap chain
struct Chain {
    IDXGISwapChain3* sc = nullptr;  // identity only, not held
    ID3D12CommandQueue* queue = nullptr;
    ID3D12Device* dev = nullptr;
    UINT buffers = 0, width = 0, height = 0;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    // plugins
    std::vector<ID3D12CommandAllocator*> alloc;
    std::vector<UINT64> allocDone;
    ID3D12GraphicsCommandList* list = nullptr;
    ID3D12Fence* fence = nullptr;
    UINT64 fenceNext = 1;
    HANDLE fenceEvent = nullptr;
    ID3D12DescriptorHeap* rtvHeap = nullptr;
    UINT rtvStep = 0;
    bool listBroken = false;
    // the overlay
    ID3D11Device* d11 = nullptr;
    ID3D11DeviceContext* c11 = nullptr;
    ID3D11On12Device* on12 = nullptr;
    ID2D1Factory1* d2f = nullptr;
    ID2D1Device* d2dev = nullptr;
    ID2D1DeviceContext* dc = nullptr;
    std::vector<ID3D11Resource*> wrapped;
    std::vector<ID2D1Bitmap1*> targets;
    ID2D1Bitmap* pic = nullptr;
    int picW = 0, picH = 0;
    // drawBlur: the parts of the back buffer under the blurs, copied (opaque), and the blur effect that draws them back
    ID3D11Texture2D* blurTex = nullptr;  // copied into with D3D11, read by Direct2D with its alpha ignored
    ID2D1Bitmap1* blurCopy = nullptr;
    ID2D1Effect* blurFx = nullptr;
    uint64_t picSerial = 0;
    bool overlayBroken = false;
    // frameshot
    ID3D12CommandAllocator* shotAlloc = nullptr;
    ID3D12GraphicsCommandList* shotList = nullptr;
};
std::mutex g_chainLock;
Chain g_chain;

// ---- the overlay over an HDR back buffer: the 10-bit one (format 24), which Direct2D can't draw on, and the 16-bit one
// (format 10), where it can but gives the wrong brightness. The picture goes up into a texture of ours and a triangle of
// ours blends it over the back buffer (drawOverlayTen, below)
constexpr unsigned kTenSlots = 4;  // a slot is used again four presents later, when the card is done with it
struct TenPipe {
    ID3D12RootSignature* root = nullptr;
    ID3D12PipelineState* pso = nullptr;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;  // the back buffer pso draws on
    ID3D12DescriptorHeap* srvHeap = nullptr;
    ID3D12DescriptorHeap* rtvHeap = nullptr;
    ID3D12Resource* tex = nullptr;  // the picture, BGRA8 premultiplied
    int texW = 0, texH = 0;
    bool haveTex = false;
    uint64_t serial = 0;
    ID3D12CommandAllocator* alloc[kTenSlots] = {};
    ID3D12Resource* upload[kTenSlots] = {};
    UINT64 uploadSize[kTenSlots] = {};
    UINT64 done[kTenSlots] = {};
    unsigned next = 0;
    ID3D12GraphicsCommandList* list = nullptr;
    bool pq = true;  // the screen is in HDR: a 10-bit back buffer holds BT.2020 PQ
    bool pqKnown = false;  // the screen said so itself
    ULONGLONG pqLook = 0;
    bool said = false, lateSaid = false;
} g_ten;
std::atomic<int> g_hdrNits{200};
std::atomic<int> g_hdrScreen{-1};  // frameHdrScreen

// IDLE: the card is done with all of it. If not, letting go could take memory away that it still reads, so it is kept.
void dropTen(bool idle) {
    TenPipe& t = g_ten;
    if (!idle && t.root) {
        t = TenPipe{};
        vhLog("frame: the graphics card did not finish in 2 s: what drew the overlay on the HDR back buffer stays in memory");
        return;
    }
    for (auto*& a : t.alloc) drop(a);
    for (auto*& u : t.upload) drop(u);
    drop(t.list), drop(t.tex), drop(t.rtvHeap), drop(t.srvHeap), drop(t.pso), drop(t.root);
    t = TenPipe{};
}

// Waits up to 2 s for the card to reach VALUE. Only the fence says whether it did: the event of a wait that gave up
// earlier can still be set later, and would end this one too soon.
bool waitFor(Chain& c, UINT64 value) {
    const ULONGLONG start = GetTickCount64();
    while (c.fence->GetCompletedValue() < value) {
        const ULONGLONG gone = GetTickCount64() - start;
        if (gone >= 2000 || FAILED(c.fence->SetEventOnCompletion(value, c.fenceEvent))) return false;
        WaitForSingleObject(c.fenceEvent, static_cast<DWORD>(2000 - gone));
    }
    return true;
}

// Waits for everything sent to the queue so far. False: the card may still be at it.
bool waitIdle(Chain& c) {
    if (!c.fence || !c.queue) return true;  // nothing of ours was sent
    const UINT64 v = c.fenceNext++;
    return SUCCEEDED(c.queue->Signal(c.fence, v)) && waitFor(c, v);
}

// What holds the back buffers (Direct2D's targets, the wrapped resources): let go before the swap chain resizes.
// Gives waitIdle's answer.
bool dropBuffers(Chain& c) {
    if (c.dc) c.dc->SetTarget(nullptr);
    if (c.blurFx) c.blurFx->SetInput(0, nullptr);
    drop(c.blurCopy);
    drop(c.blurTex);
    for (auto*& t : c.targets) drop(t);
    for (auto*& w : c.wrapped) drop(w);
    c.targets.clear();
    c.wrapped.clear();
    if (c.c11) c.c11->ClearState(), c.c11->Flush();
    const bool idle = waitIdle(c);
    c.buffers = 0;
    return idle;
}

void dropChain(Chain& c) {
    const bool idle = dropBuffers(c);
    dropTen(idle);
    drop(c.pic);
    drop(c.blurFx);
    drop(c.dc);
    drop(c.d2dev);
    drop(c.d2f);
    drop(c.on12);
    drop(c.c11);
    drop(c.d11);
    if (idle) {  // else the card may still run these lists, and signal the event: they stay in memory
        drop(c.list);
        drop(c.shotList);
        drop(c.shotAlloc);
        for (auto*& a : c.alloc) drop(a);
        drop(c.fence);
        if (c.fenceEvent) CloseHandle(c.fenceEvent);
    }
    drop(c.rtvHeap);
    drop(c.queue);
    drop(c.dev);
    c = Chain{};
}

// The direct queue that last ran command lists, on this thread and on any: the swap chain's queue can't be asked of
// it (its GetDevice gives the device), so it is the one the presenting thread used last, on the same device.
// shortcut: the queue on any thread is a raw pointer and could be gone; it is used only when the presenting thread ran
// none, and only once (attach holds it). Hook the factory's CreateSwapChain* if a layer ever trips on it.
thread_local ID3D12CommandQueue* t_lastQueue;
std::atomic<ID3D12CommandQueue*> g_lastQueue{nullptr};

// The swap chain's queue, device and buffers. False: not a D3D12 one, or its queue isn't known yet.
bool attach(Chain& c, IDXGISwapChain3* sc) {
    if (c.sc == sc && c.buffers) return true;
    if (c.sc != sc) {
        dropChain(c);
        ID3D12Device* dev = nullptr;
        if (FAILED(sc->GetDevice(IID_PPV_ARGS(&dev))) || !dev) return false;
        ID3D12CommandQueue* q = t_lastQueue ? t_lastQueue : g_lastQueue.load();
        ID3D12Device* qd = nullptr;
        const bool same = q && SUCCEEDED(q->GetDevice(IID_PPV_ARGS(&qd))) && qd == dev;
        drop(qd);
        if (!same) return drop(dev), false;
        q->AddRef();
        c.queue = q, c.dev = dev;
        if (FAILED(c.dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&c.fence)))) return dropChain(c), false;
        c.fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        c.sc = sc;
        vhLog("frame: drawing in the game's own frame (the swap chain's queue found)");
    }
    DXGI_SWAP_CHAIN_DESC1 d{};
    if (FAILED(sc->GetDesc1(&d)) || !d.BufferCount) return false;
    c.buffers = d.BufferCount, c.width = d.Width, c.height = d.Height, c.format = d.Format;
    return true;
}

// The log says the size of the game's picture, of its window and how Windows puts the one on the other: once, and again
// when one of them changed and stayed so for a look (twice a second), so dragging the window's edge isn't a line a frame.
void sayShape(const Chain& c, IDXGISwapChain3* sc) {
    struct Shape {
        UINT w, h;
        LONG winW, winH;
        int scaling;
        bool operator==(const Shape& o) const {
            return w == o.w && h == o.h && winW == o.winW && winH == o.winH && scaling == o.scaling;
        }
    };
    static Shape seen{}, said{};
    static ULONGLONG next;
    if (GetTickCount64() < next) return;
    next = GetTickCount64() + 500;
    HWND window = nullptr;
    RECT r{};
    DXGI_SWAP_CHAIN_DESC1 d{};
    if (FAILED(sc->GetHwnd(&window)) || !GetClientRect(window, &r) || !r.right || !r.bottom || FAILED(sc->GetDesc1(&d))) return;
    const Shape now{c.width, c.height, r.right, r.bottom, static_cast<int>(d.Scaling)};
    const bool stayed = now == seen;
    seen = now;
    if (!stayed || now == said) return;
    said = now;
    const char* how = d.Scaling == DXGI_SCALING_STRETCH ? "stretched over the window"
                      : d.Scaling == DXGI_SCALING_NONE  ? "not scaled"
                                                        : "scaled with bars";
    vhLog("frame: the game's picture is %ux%u, its window %ldx%ld (%s when the two differ)", now.w, now.h, now.winW, now.winH, how);
}

// ---- plugins: an open command list, the back buffer a render target
bool callGuarded(VhPresentFn fn, const VhPresent* p, void* ctx) {
    __try {
        fn(p, ctx);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void runCallbacks(Chain& c) {
    std::lock_guard<std::recursive_mutex> lock(g_cbLock);
    if (g_callbacks.empty() || c.listBroken) return;
    const UINT i = c.sc->GetCurrentBackBufferIndex();
    if (c.alloc.size() != c.buffers) {
        if (!waitIdle(c)) return;  // the card may still run the old ones: next frame
        for (auto*& a : c.alloc) drop(a);
        c.alloc.assign(c.buffers, nullptr);
        c.allocDone.assign(c.buffers, 0);
        drop(c.rtvHeap);
        D3D12_DESCRIPTOR_HEAP_DESC hd{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, c.buffers, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
        bool ok = SUCCEEDED(c.dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&c.rtvHeap)));
        for (UINT b = 0; ok && b < c.buffers; b++)
            ok = SUCCEEDED(c.dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&c.alloc[b])));
        if (ok && !c.list)
            ok = SUCCEEDED(c.dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, c.alloc[0], nullptr,
                                                    IID_PPV_ARGS(&c.list))) &&
                 SUCCEEDED(c.list->Close());
        if (!ok) {
            c.listBroken = true;
            vhLog("frame: could not make a command list for presentRegister: its callbacks are off");
            return;
        }
        c.rtvStep = c.dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    }
    if (!waitFor(c, c.allocDone[i])) return;  // the card still runs this one's last list: not in this frame
    ID3D12Resource* bb = nullptr;
    if (FAILED(c.sc->GetBuffer(i, IID_PPV_ARGS(&bb)))) return;
    D3D12_CPU_DESCRIPTOR_HANDLE rtv = c.rtvHeap->GetCPUDescriptorHandleForHeapStart();
    rtv.ptr += static_cast<SIZE_T>(i) * c.rtvStep;
    c.dev->CreateRenderTargetView(bb, nullptr, rtv);
    c.alloc[i]->Reset();
    c.list->Reset(c.alloc[i], nullptr);
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition = {bb, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, D3D12_RESOURCE_STATE_PRESENT,
                    D3D12_RESOURCE_STATE_RENDER_TARGET};
    c.list->ResourceBarrier(1, &b);
    c.list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    const D3D12_VIEWPORT vp{0, 0, static_cast<float>(c.width), static_cast<float>(c.height), 0, 1};
    const D3D12_RECT sr{0, 0, static_cast<LONG>(c.width), static_cast<LONG>(c.height)};
    c.list->RSSetViewports(1, &vp);
    c.list->RSSetScissorRects(1, &sr);
    VhPresent info{sizeof(VhPresent), c.sc, c.queue, c.dev, c.list, bb, rtv.ptr, static_cast<int>(c.width),
                   static_cast<int>(c.height), static_cast<uint32_t>(c.format)};
    for (size_t k = 0; k < g_callbacks.size();) {
        if (callGuarded(g_callbacks[k].fn, &info, g_callbacks[k].ctx)) {
            k++;
            continue;
        }
        vhLog("frame: a presentRegister callback (module %p) faulted: it is removed", g_callbacks[k].module);
        pluginFaultLater(g_callbacks[k].module);
        g_callbacks.erase(g_callbacks.begin() + k);
    }
    std::swap(b.Transition.StateBefore, b.Transition.StateAfter);
    c.list->ResourceBarrier(1, &b);
    if (SUCCEEDED(c.list->Close())) {
        ID3D12CommandList* l = c.list;
        c.queue->ExecuteCommandLists(1, &l);
        c.allocDone[i] = c.fenceNext++;
        c.queue->Signal(c.fence, c.allocDone[i]);
    } else {
        c.listBroken = true;
        vhLog("frame: a presentRegister callback left the command list unusable: the callbacks are off");
    }
    bb->Release();
}

// ---- the overlay: its picture drawn over the back buffer with Direct2D on D3D11On12
bool overlayDevices(Chain& c) {
    if (c.dc) return true;
    IUnknown* q = c.queue;
    if (FAILED(D3D11On12CreateDevice(c.dev, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, &q, 1, 0, &c.d11, &c.c11,
                                     nullptr)) ||
        FAILED(c.d11->QueryInterface(IID_PPV_ARGS(&c.on12))))
        return false;
    IDXGIDevice* dx = nullptr;
    const D2D1_FACTORY_OPTIONS fo{D2D1_DEBUG_LEVEL_NONE};
    bool ok = SUCCEEDED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), &fo,
                                          reinterpret_cast<void**>(&c.d2f))) &&
              SUCCEEDED(c.d11->QueryInterface(IID_PPV_ARGS(&dx))) && SUCCEEDED(c.d2f->CreateDevice(dx, &c.d2dev)) &&
              SUCCEEDED(c.d2dev->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &c.dc));
    drop(dx);
    return ok;
}

bool overlayTargets(Chain& c) {
    if (c.targets.size() == c.buffers) return true;
    for (UINT i = 0; i < c.buffers; i++) {
        ID3D12Resource* bb = nullptr;
        ID3D11Resource* w = nullptr;
        IDXGISurface* s = nullptr;
        ID2D1Bitmap1* t = nullptr;
        const D3D11_RESOURCE_FLAGS f{D3D11_BIND_RENDER_TARGET, 0, 0, 0};
        const auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
                                                   D2D1::PixelFormat(DXGI_FORMAT_UNKNOWN, D2D1_ALPHA_MODE_PREMULTIPLIED));
        const bool ok = SUCCEEDED(c.sc->GetBuffer(i, IID_PPV_ARGS(&bb))) &&
                        SUCCEEDED(c.on12->CreateWrappedResource(bb, &f, D3D12_RESOURCE_STATE_PRESENT,
                                                                D3D12_RESOURCE_STATE_PRESENT, IID_PPV_ARGS(&w))) &&
                        SUCCEEDED(w->QueryInterface(IID_PPV_ARGS(&s))) &&
                        SUCCEEDED(c.dc->CreateBitmapFromDxgiSurface(s, &props, &t));
        drop(bb);
        drop(s);
        if (!ok) {
            drop(w);
            drop(t);
            vhLog("frame: Direct2D can't draw on the back buffer (format %d)", static_cast<int>(c.format));
            dropBuffers(c);
            return false;
        }
        c.wrapped.push_back(w);
        c.targets.push_back(t);
    }
    return true;
}

// drawBlur: each rectangle of the back buffer blurred in place (Direct2D's Gaussian blur, standard deviation a third of
// the strength in pixels). copyBlurs copies the parts under them, with the strength's reach around each, into a texture
// of our own with D3D11; Direct2D reads that texture with its alpha ignored, as a game's back buffer alpha is often 0
// (Direct2D's own copy keeps the target's premultiplied alpha, and blurs such a picture to black). drawBlurs then draws
// them blurred, clipped to each rectangle, inside BeginDraw and before the overlay's picture goes over them.
struct BlurPass { D2D1_RECT_F clip; float sigma; };
void logBlurFailure(const char* what, HRESULT hr) {
    static bool told = false;  // once
    if (!told) told = true, vhLog("frame: drawBlur can't %s (0x%08X): no blur", what, static_cast<unsigned>(hr));
}
DXGI_FORMAT plainFormat(DXGI_FORMAT f) {  // the same bits without sRGB: Direct2D blurs them as they are
    return f == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB ? DXGI_FORMAT_B8G8R8A8_UNORM : f == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB ? DXGI_FORMAT_R8G8B8A8_UNORM : f;
}
std::vector<BlurPass> copyBlurs(Chain& c, UINT i, const std::vector<OverlayBlur>& blurs) {
    std::vector<BlurPass> passes;
    ID3D11Texture2D* bb = nullptr;
    HRESULT hr = c.wrapped[i]->QueryInterface(IID_PPV_ARGS(&bb));
    if (FAILED(hr)) return logBlurFailure("read the back buffer", hr), passes;
    D3D11_TEXTURE2D_DESC d{};
    bb->GetDesc(&d);
    if (!c.blurCopy) {
        D3D11_TEXTURE2D_DESC td{d.Width, d.Height, 1, 1, plainFormat(d.Format), {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE, 0, 0};
        IDXGISurface* surf = nullptr;
        if (FAILED(hr = c.d11->CreateTexture2D(&td, nullptr, &c.blurTex)) || FAILED(hr = c.blurTex->QueryInterface(IID_PPV_ARGS(&surf))) ||
            FAILED(hr = c.dc->CreateBitmapFromDxgiSurface(
                       surf, D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE, D2D1::PixelFormat(td.Format, D2D1_ALPHA_MODE_IGNORE)), &c.blurCopy))) {
            drop(surf), drop(c.blurTex), drop(bb);
            return logBlurFailure("make its copy of the back buffer", hr), passes;
        }
        drop(surf);
    }
    if (!c.blurFx) {
        if (FAILED(hr = c.dc->CreateEffect(CLSID_D2D1GaussianBlur, &c.blurFx))) return drop(bb), logBlurFailure("make the blur effect", hr), passes;
        c.blurFx->SetValue(D2D1_GAUSSIANBLUR_PROP_BORDER_MODE, D2D1_BORDER_MODE_HARD);
        c.blurFx->SetValue(D2D1_GAUSSIANBLUR_PROP_OPTIMIZATION, D2D1_GAUSSIANBLUR_OPTIMIZATION_BALANCED);
    }
    for (const OverlayBlur& b : blurs) {
        const float px = std::clamp(b.strength * c.height, 0.f, 250.f);
        if (px < 0.5f) continue;
        const float l = b.x * c.width, t = b.y * c.height, r = (b.x + b.w) * c.width, bo = (b.y + b.h) * c.height;
        auto at = [](float v, UINT most) { return static_cast<UINT>(std::clamp(v, 0.f, float(most))); };
        const D3D11_BOX box{at(l - px, d.Width), at(t - px, d.Height), 0, at(r + px, d.Width), at(bo + px, d.Height), 1};
        if (box.right <= box.left || box.bottom <= box.top) continue;
        c.c11->CopySubresourceRegion(c.blurTex, 0, box.left, box.top, 0, bb, 0, &box);
        passes.push_back({D2D1::RectF(l, t, r, bo), px / 3});
    }
    drop(bb);
    return passes;
}
void drawBlurs(Chain& c, const std::vector<BlurPass>& passes) {
    c.blurFx->SetInput(0, c.blurCopy);
    for (const BlurPass& p : passes) {
        c.blurFx->SetValue(D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION, p.sigma);
        c.dc->PushAxisAlignedClip(p.clip, D2D1_ANTIALIAS_MODE_ALIASED);
        c.dc->DrawImage(c.blurFx, D2D1_INTERPOLATION_MODE_LINEAR, D2D1_COMPOSITE_MODE_SOURCE_COPY);
        c.dc->PopAxisAlignedClip();
    }
    c.blurFx->SetInput(0, nullptr);
}

// ---- the same picture over an HDR back buffer (TenPipe, above). The picture's colours are sRGB. A 10-bit back buffer
// holds BT.2020 PQ when the screen is in HDR, so the shader puts them there with the picture's white at [overlay]
// hdr_nits. The blend is done on the encoded values, as it is for the 8-bit back buffer. Blurs behind widgets are not
// drawn there. A 16-bit back buffer holds scRGB: linear light, 1.0 is 80 nits. White is at hdr_nits there too, and at 1.0
// when the screen is not in HDR. The blend is done in linear light, and drawOverlay draws the blurs before.
typedef HRESULT(WINAPI* D3DCompileFn)(LPCVOID, SIZE_T, LPCSTR, const void*, void*, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob**, ID3DBlob**);
const char kTenShader[] =
    "Texture2D<float4> pic : register(t0);\n"
    "SamplerState lin : register(s0);\n"
    "cbuffer K : register(b0) { float nits; float mode; float2 pad; };\n"
    "struct VOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; };\n"
    "VOut VS(uint id : SV_VertexID) {\n"
    "  VOut o;\n"
    "  float2 p = float2((id << 1) & 2, id & 2);\n"
    "  o.uv = p;\n"
    "  o.pos = float4(p * float2(2, -2) + float2(-1, 1), 0, 1);\n"
    "  return o;\n"
    "}\n"
    "float3 dec(float3 c) { return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4); }\n"
    "float3 enc(float3 l) {\n"  // SMPTE ST 2084, l = nits / 10000
    "  float3 p = pow(max(l, 0), 0.1593017578125);\n"
    "  return pow((0.8359375 + 18.8515625 * p) / (1 + 18.6875 * p), 78.84375);\n"
    "}\n"
    "float4 PS(VOut i) : SV_Target {\n"
    "  float4 s = pic.Sample(lin, i.uv);\n"
    "  if (s.a <= 0) return 0;\n"
    "  float3 c = saturate(s.rgb / s.a);\n"
    "  if (mode > 1.5) {\n"  // scRGB
    "    c = dec(c) * (nits / 80.0);\n"
    "  } else if (mode > 0.5) {\n"  // BT.2020 PQ
    "    float3 l = dec(c);\n"
    "    float3 w = float3(dot(l, float3(0.627404, 0.329283, 0.043313)), dot(l, float3(0.069097, 0.919540, 0.011362)),\n"
    "                      dot(l, float3(0.016391, 0.088013, 0.895595)));\n"
    "    c = enc(w * (nits / 10000.0));\n"
    "  }\n"
    "  return float4(c, s.a);\n"
    "}\n";

bool tenSay(const char* what, HRESULT hr) {
    vhLog("frame: the overlay on an HDR back buffer: %s (0x%08lx)", what, static_cast<unsigned long>(hr));
    return false;
}

// The root signature, the pipeline, the heaps and the list: once for a device
bool tenPipe(Chain& c) {
    TenPipe& t = g_ten;
    if (t.pso && t.list) return true;
    static HMODULE comp = LoadLibraryExW(L"d3dcompiler_47.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    const auto compile = comp ? reinterpret_cast<D3DCompileFn>(GetProcAddress(comp, "D3DCompile")) : nullptr;
    if (!compile) return tenSay("no d3dcompiler_47.dll", 0);
    ID3DBlob *vs = nullptr, *ps = nullptr, *err = nullptr;
    HRESULT hr = compile(kTenShader, sizeof(kTenShader) - 1, "ten", nullptr, nullptr, "VS", "vs_5_0", 0, 0, &vs, &err);
    if (SUCCEEDED(hr)) hr = compile(kTenShader, sizeof(kTenShader) - 1, "ten", nullptr, nullptr, "PS", "ps_5_0", 0, 0, &ps, &err);
    if (FAILED(hr)) {
        if (err) vhLog("frame: the overlay on an HDR back buffer: shader: %s", static_cast<const char*>(err->GetBufferPointer()));
        drop(vs), drop(ps), drop(err);
        return tenSay("the shader did not compile", hr);
    }
    drop(err);
    const D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0, 0, 0};
    D3D12_ROOT_PARAMETER params[2]{};
    params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    params[0].DescriptorTable = {1, &range};
    params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    params[1].Constants = {0, 0, 4};
    params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_STATIC_SAMPLER_DESC smp{};
    smp.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    smp.AddressU = smp.AddressV = smp.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    smp.MaxAnisotropy = 1, smp.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER, smp.MaxLOD = D3D12_FLOAT32_MAX;
    smp.ShaderRegister = 0, smp.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    const D3D12_ROOT_SIGNATURE_DESC rd{2, params, 1, &smp, D3D12_ROOT_SIGNATURE_FLAG_NONE};
    ID3DBlob *sig = nullptr, *serr = nullptr;
    hr = D3D12SerializeRootSignature(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &sig, &serr);
    if (SUCCEEDED(hr)) hr = c.dev->CreateRootSignature(0, sig->GetBufferPointer(), sig->GetBufferSize(), IID_PPV_ARGS(&t.root));
    drop(sig), drop(serr);
    if (FAILED(hr)) return drop(vs), drop(ps), tenSay("the root signature", hr);
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pd{};
    pd.pRootSignature = t.root;
    pd.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
    pd.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
    for (auto& r : pd.BlendState.RenderTarget) {  // every field a valid value, as the usual defaults have them
        r.BlendEnable = FALSE, r.LogicOpEnable = FALSE;
        r.SrcBlend = D3D12_BLEND_ONE, r.DestBlend = D3D12_BLEND_ZERO, r.BlendOp = D3D12_BLEND_OP_ADD;
        r.SrcBlendAlpha = D3D12_BLEND_ONE, r.DestBlendAlpha = D3D12_BLEND_ZERO, r.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        r.LogicOp = D3D12_LOGIC_OP_NOOP, r.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    }
    pd.DepthStencilState.DepthEnable = FALSE, pd.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
    pd.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS, pd.DepthStencilState.StencilEnable = FALSE;
    pd.DepthStencilState.StencilReadMask = pd.DepthStencilState.StencilWriteMask = D3D12_DEFAULT_STENCIL_READ_MASK;
    pd.DepthStencilState.FrontFace = pd.DepthStencilState.BackFace = {D3D12_STENCIL_OP_KEEP, D3D12_STENCIL_OP_KEEP, D3D12_STENCIL_OP_KEEP, D3D12_COMPARISON_FUNC_ALWAYS};
    auto& rtb = pd.BlendState.RenderTarget[0];  // the shader gives the colour not premultiplied: SRC_ALPHA and INV_SRC_ALPHA
    rtb.BlendEnable = TRUE, rtb.SrcBlend = D3D12_BLEND_SRC_ALPHA, rtb.DestBlend = D3D12_BLEND_INV_SRC_ALPHA, rtb.BlendOp = D3D12_BLEND_OP_ADD;
    rtb.SrcBlendAlpha = D3D12_BLEND_ONE, rtb.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA, rtb.BlendOpAlpha = D3D12_BLEND_OP_ADD;
    pd.SampleMask = UINT_MAX;
    pd.RasterizerState = {D3D12_FILL_MODE_SOLID, D3D12_CULL_MODE_NONE, FALSE, 0, 0.f, 0.f, TRUE, FALSE, FALSE, 0, D3D12_CONSERVATIVE_RASTERIZATION_MODE_OFF};
    pd.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pd.NumRenderTargets = 1;
    pd.RTVFormats[0] = t.format = c.format;
    pd.SampleDesc.Count = 1;
    hr = c.dev->CreateGraphicsPipelineState(&pd, IID_PPV_ARGS(&t.pso));
    drop(vs), drop(ps);
    if (FAILED(hr)) return tenSay("CreateGraphicsPipelineState", hr);
    const D3D12_DESCRIPTOR_HEAP_DESC sh{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 1, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE};
    const D3D12_DESCRIPTOR_HEAP_DESC rh{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1};
    if (FAILED(hr = c.dev->CreateDescriptorHeap(&sh, IID_PPV_ARGS(&t.srvHeap))) || FAILED(hr = c.dev->CreateDescriptorHeap(&rh, IID_PPV_ARGS(&t.rtvHeap))))
        return tenSay("descriptor heaps", hr);
    for (auto*& a : t.alloc)
        if (FAILED(hr = c.dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&a)))) return tenSay("a command allocator", hr);
    if (FAILED(hr = c.dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, t.alloc[0], nullptr, IID_PPV_ARGS(&t.list))) || FAILED(hr = t.list->Close()))
        return tenSay("the command list", hr);
    return true;
}

// Whether the screen the game is on is in HDR, asked again every 2 s. A swap chain that can't say counts as in HDR: a
// game picks these formats for HDR
bool tenScreenHdr(Chain& c) {
    TenPipe& t = g_ten;
    if (const int set = g_hdrScreen; set >= 0) return set != 0;
    const ULONGLONG now = GetTickCount64();
    if (now < t.pqLook) return t.pq;
    t.pqLook = now + 2000;
    IDXGIOutput* o = nullptr;
    IDXGIOutput6* o6 = nullptr;
    DXGI_OUTPUT_DESC1 d{};
    t.pqKnown = SUCCEEDED(c.sc->GetContainingOutput(&o)) && o && SUCCEEDED(o->QueryInterface(IID_PPV_ARGS(&o6))) && SUCCEEDED(o6->GetDesc1(&d));
    t.pq = !t.pqKnown || d.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020;
    drop(o6), drop(o);
    return t.pq;
}

// The nits the picture's white gets. 80 is scRGB's 1.0, the white of a screen that is not in HDR
float hdrWhite(bool hdr) { return hdr ? static_cast<float>(std::clamp(g_hdrNits.load(), 40, 1000)) : 80.f; }

void drawOverlayTen(Chain& c) {
    TenPipe& t = g_ten;
    const auto broke = [&](const char* what, HRESULT hr) {
        if (what) tenSay(what, hr);
        c.overlayBroken = true;
        vhLog("frame: the overlay can't be drawn in the game's frame here: its window is used");
    };
    {
        std::lock_guard<std::mutex> lock(g_picLock);
        if (g_pic.empty() || g_picCW <= 0 || g_picCH <= 0) return;  // nothing to draw (blurs alone are not drawn here)
    }
    const auto late = [&] {
        if (!t.lateSaid) vhLog("frame: the graphics card did not finish in 2 s: the overlay is left out of the frames until it does");
        t.lateSaid = true;
    };
    if (t.pso && t.format != c.format) {  // a resize gave the swap chain the other HDR format
        if (!waitIdle(c)) return late();
        dropTen(true);
    }
    if (!tenPipe(c)) return broke(nullptr, 0);
    const unsigned k = t.next % kTenSlots;
    if (!waitFor(c, t.done[k])) return late();
    ID3D12Resource* bb = nullptr;
    if (const HRESULT hr = c.sc->GetBuffer(c.sc->GetCurrentBackBufferIndex(), IID_PPV_ARGS(&bb)); FAILED(hr)) return broke("the back buffer", hr);
    struct Release { ID3D12Resource* r; ~Release() { r->Release(); } } rel{bb};
    RECT box{};
    int cw = 0, ch = 0;
    bool upload = false;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};
    {
        std::lock_guard<std::mutex> lock(g_picLock);
        if (g_pic.empty() || g_picCW <= 0 || g_picCH <= 0) return;
        box = g_picBox, cw = g_picCW, ch = g_picCH;
        const int w = box.right - box.left, h = box.bottom - box.top;
        if (w <= 0 || h <= 0 || g_pic.size() < static_cast<size_t>(w) * h) return;
        if (!t.tex || t.texW != w || t.texH != h) {
            if (t.tex && !waitIdle(c)) return late();  // the card may still read the old one
            drop(t.tex);
            t.haveTex = false;
            const D3D12_HEAP_PROPERTIES hp{D3D12_HEAP_TYPE_DEFAULT};
            const D3D12_RESOURCE_DESC td{D3D12_RESOURCE_DIMENSION_TEXTURE2D, 0, static_cast<UINT64>(w), static_cast<UINT>(h), 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D12_TEXTURE_LAYOUT_UNKNOWN, D3D12_RESOURCE_FLAG_NONE};
            const HRESULT hr = c.dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &td, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&t.tex));
            if (FAILED(hr)) return broke("the picture's texture", hr);
            c.dev->CreateShaderResourceView(t.tex, nullptr, t.srvHeap->GetCPUDescriptorHandleForHeapStart());
            t.texW = w, t.texH = h;
        }
        if (!t.haveTex || t.serial != g_picSerial) {
            UINT rows = 0;
            UINT64 rowSize = 0, total = 0;
            const D3D12_RESOURCE_DESC td = t.tex->GetDesc();
            c.dev->GetCopyableFootprints(&td, 0, 1, 0, &fp, &rows, &rowSize, &total);
            if (!t.upload[k] || t.uploadSize[k] < total) {
                drop(t.upload[k]);
                const D3D12_HEAP_PROPERTIES hp{D3D12_HEAP_TYPE_UPLOAD};
                const D3D12_RESOURCE_DESC bd{D3D12_RESOURCE_DIMENSION_BUFFER, 0, total, 1, 1, 1, DXGI_FORMAT_UNKNOWN, {1, 0}, D3D12_TEXTURE_LAYOUT_ROW_MAJOR, D3D12_RESOURCE_FLAG_NONE};
                const HRESULT hr = c.dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&t.upload[k]));
                if (FAILED(hr)) return broke("the upload buffer", hr);
                t.uploadSize[k] = total;
            }
            uint8_t* map = nullptr;
            const HRESULT hr = t.upload[k]->Map(0, nullptr, reinterpret_cast<void**>(&map));
            if (FAILED(hr)) return broke("the upload buffer's memory", hr);
            for (UINT y = 0; y < rows; y++)
                memcpy(map + fp.Offset + static_cast<size_t>(y) * fp.Footprint.RowPitch, &g_pic[static_cast<size_t>(y) * w], static_cast<size_t>(w) * 4);
            t.upload[k]->Unmap(0, nullptr);
            t.serial = g_picSerial;
            upload = true;
        }
    }
    const bool pq = tenScreenHdr(c), linear = c.format == DXGI_FORMAT_R16G16B16A16_FLOAT;
    const float nits = hdrWhite(pq);
    const int bits = linear ? 16 : 10;
    if (!t.said) {
        t.said = true;
        if (pq)
            vhLog("frame: the back buffer is %d-bit (format %d) and the screen %s: the overlay is drawn in the game's frame by a pass of ViceHook's own, its white at %d nits ([overlay] hdr_nits)",
                  bits, static_cast<int>(c.format), t.pqKnown ? "is in HDR" : "doesn't say whether it is in HDR, so it counts as in HDR", static_cast<int>(nits));
        else
            vhLog("frame: the back buffer is %d-bit (format %d) and the screen is not in HDR: the overlay is drawn in the game's frame by a pass of ViceHook's own",
                  bits, static_cast<int>(c.format));
    }
    ID3D12CommandAllocator* a = t.alloc[k];
    if (FAILED(a->Reset()) || FAILED(t.list->Reset(a, nullptr))) return broke("the command list could not be used again", 0);
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    if (upload) {
        b.Transition = {t.tex, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST};
        t.list->ResourceBarrier(1, &b);
        D3D12_TEXTURE_COPY_LOCATION dst{t.tex, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX}, src{t.upload[k], D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT};
        dst.SubresourceIndex = 0;
        src.PlacedFootprint = fp;
        t.list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
        std::swap(b.Transition.StateBefore, b.Transition.StateAfter);
        t.list->ResourceBarrier(1, &b);
        t.haveTex = true;
    }
    b.Transition = {bb, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET};
    t.list->ResourceBarrier(1, &b);
    const D3D12_CPU_DESCRIPTOR_HANDLE rtv = t.rtvHeap->GetCPUDescriptorHandleForHeapStart();
    c.dev->CreateRenderTargetView(bb, nullptr, rtv);
    const float sx = static_cast<float>(c.width) / cw, sy = static_cast<float>(c.height) / ch;
    const D3D12_VIEWPORT vp{box.left * sx, box.top * sy, (box.right - box.left) * sx, (box.bottom - box.top) * sy, 0, 1};
    const D3D12_RECT sr{std::max<LONG>(0, static_cast<LONG>(vp.TopLeftX)), std::max<LONG>(0, static_cast<LONG>(vp.TopLeftY)),
                        std::min<LONG>(static_cast<LONG>(c.width), static_cast<LONG>(vp.TopLeftX + vp.Width + 0.5f)),
                        std::min<LONG>(static_cast<LONG>(c.height), static_cast<LONG>(vp.TopLeftY + vp.Height + 0.5f))};
    const float k4[4] = {nits, linear ? 2.f : pq ? 1.f : 0.f, 0, 0};
    ID3D12DescriptorHeap* heaps[] = {t.srvHeap};
    t.list->SetGraphicsRootSignature(t.root);
    t.list->SetPipelineState(t.pso);
    t.list->SetDescriptorHeaps(1, heaps);
    t.list->SetGraphicsRootDescriptorTable(0, t.srvHeap->GetGPUDescriptorHandleForHeapStart());
    t.list->SetGraphicsRoot32BitConstants(1, 4, k4, 0);
    t.list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    t.list->RSSetViewports(1, &vp);
    t.list->RSSetScissorRects(1, &sr);
    t.list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    if (sr.right > sr.left && sr.bottom > sr.top) t.list->DrawInstanced(3, 1, 0, 0);
    std::swap(b.Transition.StateBefore, b.Transition.StateAfter);
    t.list->ResourceBarrier(1, &b);
    if (FAILED(t.list->Close())) return broke("the command list did not close", 0);
    ID3D12CommandList* l = t.list;
    c.queue->ExecuteCommandLists(1, &l);
    t.next++;
    t.done[k] = c.fenceNext++;
    if (const HRESULT hr = c.queue->Signal(c.fence, t.done[k]); FAILED(hr)) broke("the fence", hr);
}

void drawOverlay(Chain& c) {
    if (c.overlayBroken) return;
    if (c.format == DXGI_FORMAT_R10G10B10A2_UNORM) return drawOverlayTen(c);
    const bool linear = c.format == DXGI_FORMAT_R16G16B16A16_FLOAT;  // Direct2D draws the blurs, our own pass the picture
    std::vector<OverlayBlur> blurs;
    overlayBlurRects(&blurs);
    if (linear && blurs.empty()) return drawOverlayTen(c);
    RECT box{};
    int cw = 0, ch = 0;
    bool picture = false;
    {
        std::lock_guard<std::mutex> lock(g_picLock);
        picture = !linear && !g_pic.empty() && g_picCW > 0 && g_picCH > 0;
        if (!picture && blurs.empty()) return;
        box = g_picBox, cw = g_picCW, ch = g_picCH;
        const int w = box.right - box.left, h = box.bottom - box.top;
        if (!overlayDevices(c) || !overlayTargets(c)) {
            c.overlayBroken = true;
            vhLog("frame: the overlay can't be drawn in the game's frame here: its window is used");
            return;
        }
        if (picture && (c.picSerial != g_picSerial || !c.pic)) {
            if (c.pic && (c.picW != w || c.picH != h)) drop(c.pic);
            if (!c.pic) {
                const auto props = D2D1::BitmapProperties(
                    D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
                if (FAILED(c.dc->CreateBitmap(D2D1::SizeU(w, h), g_pic.data(), w * 4, props, &c.pic))) return;
                c.picW = w, c.picH = h;
            } else {
                c.pic->CopyFromMemory(nullptr, g_pic.data(), w * 4);
            }
            c.picSerial = g_picSerial;
        }
    }
    const UINT i = c.sc->GetCurrentBackBufferIndex();
    if (i >= c.targets.size()) return;
    const float sx = static_cast<float>(c.width) / cw, sy = static_cast<float>(c.height) / ch;
    c.on12->AcquireWrappedResources(&c.wrapped[i], 1);
    const std::vector<BlurPass> passes = blurs.empty() ? std::vector<BlurPass>() : copyBlurs(c, i, blurs);
    c.dc->SetTarget(c.targets[i]);
    c.dc->BeginDraw();
    if (!passes.empty()) drawBlurs(c, passes);
    if (picture && c.pic)
        c.dc->DrawBitmap(c.pic, D2D1::RectF(box.left * sx, box.top * sy, box.right * sx, box.bottom * sy), 1.0f,
                         D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    c.dc->EndDraw();
    c.dc->SetTarget(nullptr);
    c.on12->ReleaseWrappedResources(&c.wrapped[i], 1);
    c.c11->Flush();
    if (linear) drawOverlayTen(c);
}

// ---- captureScreen, and frameshot (the console and the control pipe): the frame as it goes out, as a PNG. A request waits
// for the next frame; one that overlay is FALSE for is taken before ViceHook's overlay and the plugins' present
// callbacks draw, so it is the game's picture alone
struct ShotRequest {
    int id;
    std::wstring path;
    bool overlay;
    ULONGLONG asked;
    int state = 0;  // 0 waiting for a frame, 2 taken and being written, 1 saved, -1 failed
};
std::mutex g_shotLock;
std::vector<ShotRequest> g_shots;  // every request, oldest first; finished ones are dropped past 64
int g_shotNext = 1;
constexpr ULONGLONG kShotWaitMs = 10000;  // a request no frame took in this long failed

void shotDone(int id, bool ok) {
    std::lock_guard<std::mutex> lock(g_shotLock);
    for (auto& r : g_shots)
        if (r.id == id) r.state = ok ? 1 : -1;
}
// The oldest waiting request of this kind, if there is one: one a frame, as each waits for the GPU
bool takeShot(bool overlay, ShotRequest* out) {
    std::lock_guard<std::mutex> lock(g_shotLock);
    for (auto& r : g_shots)
        if (r.state == 0 && r.overlay == overlay) return r.state = 2, *out = r, true;
    return false;
}

void writePng(std::vector<uint32_t> px, UINT w, UINT h, std::wstring path, int id) {  // on a thread of its own: COM, and the present goes on
    const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IWICImagingFactory* wic = nullptr;
    IWICBitmap* bmp = nullptr;
    IWICStream* st = nullptr;
    IWICBitmapEncoder* enc = nullptr;
    IWICBitmapFrameEncode* fr = nullptr;
    WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
    const bool ok =
        SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) &&
        SUCCEEDED(wic->CreateBitmapFromMemory(w, h, GUID_WICPixelFormat32bppBGRA, w * 4, w * h * 4,
                                              reinterpret_cast<BYTE*>(px.data()), &bmp)) &&
        SUCCEEDED(wic->CreateStream(&st)) && SUCCEEDED(st->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) &&
        SUCCEEDED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) &&
        SUCCEEDED(enc->Initialize(st, WICBitmapEncoderNoCache)) && SUCCEEDED(enc->CreateNewFrame(&fr, nullptr)) &&
        SUCCEEDED(fr->Initialize(nullptr)) && SUCCEEDED(fr->SetSize(w, h)) && SUCCEEDED(fr->SetPixelFormat(&fmt)) &&
        SUCCEEDED(fr->WriteSource(bmp, nullptr)) && SUCCEEDED(fr->Commit()) && SUCCEEDED(enc->Commit());
    drop(fr), drop(enc), drop(st), drop(bmp), drop(wic);
    if (SUCCEEDED(co)) CoUninitialize();
    shotDone(id, ok);
    vhLog(ok ? "frame: saved %ls, %ux%u" : "frame: %ls not saved (%ux%u)", path.c_str(), w, h);
}

// Every 16-bit float as an sRGB byte, for a picture of an scRGB back buffer: WHITE and above is 255
std::vector<uint8_t> halfToByte(float white) {
    std::vector<uint8_t> to(65536);
    for (size_t n = 0; n < to.size(); n++) {
        const float v = DirectX::PackedVector::XMConvertHalfToFloat(static_cast<DirectX::PackedVector::HALF>(n)) / white;
        const float l = v > 0 ? std::min(v, 1.f) : 0.f;  // a NaN is black
        to[n] = static_cast<uint8_t>((l <= 0.0031308f ? l * 12.92f : 1.055f * std::pow(l, 1 / 2.4f) - 0.055f) * 255 + 0.5f);
    }
    return to;
}

// Copies back buffer I as it is now and writes it as the request says, opaque, 8 bits a channel. A 16-bit one is written
// with the overlay's white as white: what is brighter is cut off
void saveFrame(Chain& c, UINT i, const ShotRequest& r) {
    const auto fail = [&](const char* why) {
        shotDone(r.id, false);
        vhLog("frame: %ls not saved: %s", r.path.c_str(), why);
    };
    const DXGI_FORMAT f = c.format;
    const bool bgra = f == DXGI_FORMAT_B8G8R8A8_UNORM || f == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    const bool rgba = f == DXGI_FORMAT_R8G8B8A8_UNORM || f == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    const bool ten = f == DXGI_FORMAT_R10G10B10A2_UNORM;
    const bool linear = f == DXGI_FORMAT_R16G16B16A16_FLOAT;
    if (!bgra && !rgba && !ten && !linear) return fail(("back buffer format " + std::to_string(static_cast<int>(f))).c_str());
    if (!c.shotList &&
        (FAILED(c.dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&c.shotAlloc))) ||
         FAILED(c.dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, c.shotAlloc, nullptr, IID_PPV_ARGS(&c.shotList))) ||
         FAILED(c.shotList->Close()))) {
        drop(c.shotList);
        return fail("no command list");
    }
    ID3D12Resource* bb = nullptr;
    if (FAILED(c.sc->GetBuffer(i, IID_PPV_ARGS(&bb)))) return fail("no back buffer");
    const D3D12_RESOURCE_DESC d = bb->GetDesc();
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};
    UINT64 total = 0;
    c.dev->GetCopyableFootprints(&d, 0, 1, 0, &fp, nullptr, nullptr, &total);
    const D3D12_HEAP_PROPERTIES hp{D3D12_HEAP_TYPE_READBACK};
    const D3D12_RESOURCE_DESC bd{D3D12_RESOURCE_DIMENSION_BUFFER, 0, total, 1, 1, 1, DXGI_FORMAT_UNKNOWN, {1, 0},
                                 D3D12_TEXTURE_LAYOUT_ROW_MAJOR, D3D12_RESOURCE_FLAG_NONE};
    ID3D12Resource* rb = nullptr;
    if (FAILED(c.dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                              IID_PPV_ARGS(&rb)))) {
        drop(bb);
        return fail("no memory to read the frame back");
    }
    if (!waitIdle(c)) {  // the allocator's last list may still run
        drop(rb), drop(bb);
        return fail("the graphics card did not finish in 2 s");
    }
    c.shotAlloc->Reset();
    c.shotList->Reset(c.shotAlloc, nullptr);
    D3D12_RESOURCE_BARRIER b{};
    b.Transition = {bb, 0, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_SOURCE};
    c.shotList->ResourceBarrier(1, &b);
    D3D12_TEXTURE_COPY_LOCATION dst{rb, D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT};
    dst.PlacedFootprint = fp;
    D3D12_TEXTURE_COPY_LOCATION src{bb, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX};
    src.SubresourceIndex = 0;
    c.shotList->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
    std::swap(b.Transition.StateBefore, b.Transition.StateAfter);
    c.shotList->ResourceBarrier(1, &b);
    c.shotList->Close();
    ID3D12CommandList* l = c.shotList;
    c.queue->ExecuteCommandLists(1, &l);
    if (!waitIdle(c)) {
        drop(bb);  // rb is kept: the card may still write to it
        return fail("the graphics card did not finish in 2 s");
    }
    const UINT w = static_cast<UINT>(d.Width), h = d.Height;
    std::vector<uint32_t> px(static_cast<size_t>(w) * h);
    const std::vector<uint8_t> to = linear ? halfToByte(hdrWhite(tenScreenHdr(c)) / 80) : std::vector<uint8_t>();
    uint8_t* m = nullptr;
    if (SUCCEEDED(rb->Map(0, nullptr, reinterpret_cast<void**>(&m)))) {
        for (UINT y = 0; y < h; y++) {
            if (linear) {
                const auto* half = reinterpret_cast<const uint16_t*>(m + fp.Offset + static_cast<size_t>(y) * fp.Footprint.RowPitch);
                for (UINT x = 0; x < w; x++, half += 4)
                    px[static_cast<size_t>(y) * w + x] = 0xFF000000u | to[half[0]] << 16 | to[half[1]] << 8 | to[half[2]];
                continue;
            }
            const auto* row = reinterpret_cast<const uint32_t*>(m + fp.Offset + static_cast<size_t>(y) * fp.Footprint.RowPitch);
            for (UINT x = 0; x < w; x++) {
                const uint32_t v = row[x];
                uint32_t o = v;
                if (rgba) o = (v & 0xFF00FF00) | ((v >> 16) & 0xFF) | ((v & 0xFF) << 16);
                if (ten) o = (((v >> 2) & 0xFF) << 16) | (((v >> 12) & 0xFF) << 8) | ((v >> 22) & 0xFF);
                px[static_cast<size_t>(y) * w + x] = o | 0xFF000000;
            }
        }
        rb->Unmap(0, nullptr);
        std::thread(writePng, std::move(px), w, h, r.path, r.id).detach();
    } else {
        fail("the frame could not be read back");
    }
    drop(rb);
    drop(bb);
}

// ---- the hooks
typedef HRESULT(STDMETHODCALLTYPE* PresentFn)(IDXGISwapChain*, UINT, UINT);
typedef HRESULT(STDMETHODCALLTYPE* Present1Fn)(IDXGISwapChain1*, UINT, UINT, const DXGI_PRESENT_PARAMETERS*);
typedef HRESULT(STDMETHODCALLTYPE* ResizeFn)(IDXGISwapChain*, UINT, UINT, UINT, DXGI_FORMAT, UINT);
typedef HRESULT(STDMETHODCALLTYPE* Resize1Fn)(IDXGISwapChain3*, UINT, UINT, UINT, DXGI_FORMAT, UINT, const UINT*,
                                              IUnknown* const*);
typedef void(STDMETHODCALLTYPE* ExecuteFn)(ID3D12CommandQueue*, UINT, ID3D12CommandList* const*);
PresentFn g_present;
ExecuteFn g_execute;
Present1Fn g_present1;
ResizeFn g_resize;
Resize1Fn g_resize1;
thread_local int t_inPresent;  // Present1 may call Present inside dxgi: the frame is drawn on once

void phoneScreenAge();  // the phone's screen (below)
void beforePresent(IDXGISwapChain* sc, UINT flags) {
    if (t_inPresent++ || (flags & DXGI_PRESENT_TEST)) return;
    g_lastPresent = GetTickCount64();
    IDXGISwapChain3* sc3 = nullptr;
    if (FAILED(sc->QueryInterface(IID_PPV_ARGS(&sc3)))) return;
    {
        std::lock_guard<std::mutex> lock(g_chainLock);
        if (attach(g_chain, sc3)) {
            sayShape(g_chain, sc3);
            const UINT i = sc3->GetCurrentBackBufferIndex();
            ShotRequest shot;
            if (takeShot(false, &shot)) saveFrame(g_chain, i, shot);  // the game's frame alone
            runCallbacks(g_chain);
            if (g_inFrame) drawOverlay(g_chain);
            if (takeShot(true, &shot)) saveFrame(g_chain, i, shot);
            phoneScreenAge();
        }
    }
    sc3->Release();
}

// ---- The phone's screen (phoneScreenShow). The phone's screen is a 512 x 1024 render target that the game's UI draws into
// each frame and the phone model samples later in the same frame, so a picture drawn at Present is too late. The game moves
// it with enhanced barriers (ID3D12GraphicsCommandList7::Barrier): once a frame, in one list, from the render target layout
// to generic read when the UI's pass ends, and a few ms later in another list back. The device's CreateRenderTargetView
// finds the target (the one 512 x 1024 RGBA8 target); the list that takes it out of the render target layout is remembered,
// and when it is submitted (ExecuteCommandLists) a list of ours is submitted right after it: a full-screen triangle that
// blends the plugin's picture over the phone's screen, between two barriers of the same kind. The game's own lists are never
// touched. The picture is a recorded layer that overlay.cpp paints (phonePictureSet). Found on build 1.0.2.1 under larp
// (docs/research/phone-screen.md).
typedef void(STDMETHODCALLTYPE* CreateRtvFn)(ID3D12Device*, ID3D12Resource*, const D3D12_RENDER_TARGET_VIEW_DESC*, D3D12_CPU_DESCRIPTOR_HANDLE);
typedef void(STDMETHODCALLTYPE* Barrier7Fn)(ID3D12GraphicsCommandList7*, UINT32, const D3D12_BARRIER_GROUP*);
CreateRtvFn g_createRtv;
Barrier7Fn g_barrier7;
std::atomic<ID3D12Resource*> g_phoneRt{nullptr};   // the phone's target (held: a reference of ours)
std::atomic<bool> g_phoneTrack{false};             // phoneScreenShow or phoneScreenOpen was called: the hooks look
std::atomic<ULONGLONG> g_phoneSince{0};            // when that was
std::atomic<bool> g_phoneHasPic{false};            // a picture is to be drawn
std::atomic<ULONGLONG> g_phoneLastEnd{0};          // when the UI's pass was last seen to end
std::atomic<uint32_t> g_phoneSync{0x1200}, g_phoneAccess{0x880}, g_phoneLayout{1};  // what the game's barrier leaves the target in
std::atomic<int> g_phoneInjected{0};
std::mutex g_phoneMx;
struct PhoneMark { ID3D12CommandList* l; unsigned frame; };
PhoneMark g_phoneEnd[64];  // the lists that took the target out of the render target layout and are not submitted yet
int g_phoneEndN = 0;
std::atomic<unsigned> g_phoneFrame{0};
std::mutex g_phonePicMx;
std::vector<uint32_t> g_phonePicPx;  // the picture, 512 x 1024 premultiplied BGRA (empty: none)
unsigned g_phonePicSerial = 0;

void phoneScreenAge() {  // each Present: a list the engine recorded and never submitted is not kept for ever
    if (!g_phoneTrack.load(std::memory_order_relaxed)) return;
    std::lock_guard<std::mutex> lock(g_phoneMx);
    const unsigned now = ++g_phoneFrame;
    for (int k = 0; k < g_phoneEndN;)
        if (now - g_phoneEnd[k].frame > 8) g_phoneEnd[k] = g_phoneEnd[--g_phoneEndN];
        else k++;
}
void markPhoneEnd(ID3D12CommandList* l) {
    std::lock_guard<std::mutex> lock(g_phoneMx);
    for (int k = 0; k < g_phoneEndN; k++)
        if (g_phoneEnd[k].l == l) return void(g_phoneEnd[k].frame = g_phoneFrame.load());
    if (g_phoneEndN < 64) g_phoneEnd[g_phoneEndN++] = {l, g_phoneFrame.load()};
}
void STDMETHODCALLTYPE hkCreateRtv(ID3D12Device* d, ID3D12Resource* r, const D3D12_RENDER_TARGET_VIEW_DESC* v, D3D12_CPU_DESCRIPTOR_HANDLE h) {
    if (g_phoneTrack.load(std::memory_order_relaxed) && r && r != g_phoneRt.load(std::memory_order_relaxed)) {
        const D3D12_RESOURCE_DESC rd = r->GetDesc();
        if (rd.Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE2D && rd.Width == 512 && rd.Height == 1024 &&
            (rd.Format == DXGI_FORMAT_R8G8B8A8_UNORM || rd.Format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || rd.Format == DXGI_FORMAT_R8G8B8A8_TYPELESS)) {
            r->AddRef();  // held, so the address is not another resource's while it is the phone's
            if (ID3D12Resource* old = g_phoneRt.exchange(r)) old->Release();
            vhLog("phone screen: the phone's target is resource %p (format %d)", r, rd.Format);
        }
    }
    g_createRtv(d, r, v, h);
}
void STDMETHODCALLTYPE hkBarrier7(ID3D12GraphicsCommandList7* l, UINT32 n, const D3D12_BARRIER_GROUP* g) {
    ID3D12Resource* rt = g_phoneRt.load(std::memory_order_relaxed);
    if (rt && g_phoneTrack.load(std::memory_order_relaxed))
        for (UINT32 i = 0; i < n; i++)
            if (g[i].Type == D3D12_BARRIER_TYPE_TEXTURE)
                for (UINT32 j = 0; j < g[i].NumBarriers; j++) {
                    const D3D12_TEXTURE_BARRIER& t = g[i].pTextureBarriers[j];
                    if (t.pResource != rt || t.LayoutBefore != D3D12_BARRIER_LAYOUT_RENDER_TARGET || t.LayoutAfter == D3D12_BARRIER_LAYOUT_RENDER_TARGET) continue;
                    g_phoneLastEnd = GetTickCount64();  // the UI's pass ends: the phone is on screen
                    if (g_phoneHasPic.load(std::memory_order_relaxed)) {
                        markPhoneEnd(l);
                        g_phoneSync = t.SyncAfter, g_phoneAccess = t.AccessAfter, g_phoneLayout = t.LayoutAfter;
                    }
                }
    g_barrier7(l, n, g);
}

const char kPhoneShader[] =
    "Texture2D<float4> pic : register(t0);\n"
    "struct VOut { float4 pos : SV_Position; };\n"
    "VOut VS(uint id : SV_VertexID) {\n"
    "  VOut o;\n"
    "  float2 p = float2((id << 1) & 2, id & 2);\n"
    "  o.pos = float4(p * float2(2, -2) + float2(-1, 1), 0, 1);\n"
    "  return o;\n"
    "}\n"
    "float3 dec(float3 c) { return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4); }\n"
    "float4 PS(VOut i) : SV_Target {\n"
    "  float4 s = pic.Load(int3(int2(i.pos.xy), 0));\n"
    "  if (s.a <= 0) return 0;\n"
    "#ifdef SRGB\n"
    "  return float4(dec(s.rgb / s.a) * s.a, s.a);\n"
    "#else\n"
    "  return s;\n"
    "#endif\n"
    "}\n";
struct PhonePipe {
    ID3D12RootSignature* root = nullptr;
    ID3D12PipelineState* pso = nullptr;
    DXGI_FORMAT psoFormat = DXGI_FORMAT_UNKNOWN;
    ID3D12DescriptorHeap* srvHeap = nullptr;
    ID3D12DescriptorHeap* rtvHeap = nullptr;
    ID3D12Resource* rtvFor = nullptr;
    ID3D12Resource* tex = nullptr;
    // Kept and mapped for good. One is written again only when the graphics card is done with it (uploadDone, the fence's value)
    ID3D12Resource* upload[4] = {};
    uint8_t* uploadMap[4] = {};
    UINT64 uploadDone[4] = {};
    bool haveTex = false;  // tex holds a picture to draw
    unsigned serial = 0;   // the picture (phonePictureSet) that tex holds
    ID3D12CommandAllocator* alloc[8] = {};
    UINT64 allocDone[8] = {};  // the same for the allocators
    ID3D12GraphicsCommandList* list = nullptr;
    ID3D12Fence* fence = nullptr;
    UINT64 fenceNext = 1;
    bool failed = false;
    int said = 0;
    // [debug] perf_log: the game thread's time in a frame that takes a new picture up, and in one that doesn't
    PerfStat perfNew, perfSame;
    long perfLate = 0;  // frames that kept the old picture, or drew none: the graphics card still had every buffer
    double perfSince = 0;
} g_pp;
void phonePerf(double from, bool fresh) {
    const double now = perfMs();
    if (!g_pp.perfSince) g_pp.perfSince = from;
    (fresh ? g_pp.perfNew : g_pp.perfSame).add(now - from);
    if (now - g_pp.perfSince < 10000) return;
    vhLog("perf: phone screen, %.0f s: %ld new pictures, each avg %.2f ms, max %.2f of the game's frame; %ld frames without one, avg %.2f ms, "
          "max %.2f; %ld put off, the graphics card was behind",
          (now - g_pp.perfSince) / 1000, g_pp.perfNew.n, g_pp.perfNew.avg(), g_pp.perfNew.max, g_pp.perfSame.n, g_pp.perfSame.avg(), g_pp.perfSame.max,
          g_pp.perfLate);
    g_pp.perfNew = g_pp.perfSame = {}, g_pp.perfLate = 0, g_pp.perfSince = now;
}
bool phonePipeSay(const char* what, HRESULT hr) {
    if (g_pp.said++ < 8) vhLog("phone screen: %s (0x%08lx)", what, static_cast<unsigned long>(hr));
    return false;
}
// The pipeline for the format of the target (an sRGB target gets the shader's decode: its hardware encodes on write)
bool phonePipeFor(ID3D12Device* d, DXGI_FORMAT fmt) {
    if (g_pp.pso && g_pp.psoFormat == fmt) return true;
    if (g_pp.failed) return false;
    static HMODULE comp = LoadLibraryExW(L"d3dcompiler_47.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    const auto compile = comp ? reinterpret_cast<D3DCompileFn>(GetProcAddress(comp, "D3DCompile")) : nullptr;
    if (!compile) return g_pp.failed = true, phonePipeSay("no d3dcompiler_47.dll", 0);
    const bool srgb = fmt == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || fmt == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    const D3D_SHADER_MACRO macros[] = {{"SRGB", "1"}, {nullptr, nullptr}};
    ID3DBlob *vs = nullptr, *ps = nullptr, *err = nullptr;
    HRESULT hr = compile(kPhoneShader, sizeof(kPhoneShader) - 1, "phone", nullptr, nullptr, "VS", "vs_5_0", 0, 0, &vs, &err);
    if (SUCCEEDED(hr)) hr = compile(kPhoneShader, sizeof(kPhoneShader) - 1, "phone", srgb ? macros : nullptr, nullptr, "PS", "ps_5_0", 0, 0, &ps, &err);
    if (FAILED(hr)) {
        if (err) vhLog("phone screen: shader: %s", static_cast<const char*>(err->GetBufferPointer()));
        drop(vs), drop(ps), drop(err);
        return g_pp.failed = true, phonePipeSay("the shader did not compile", hr);
    }
    drop(err);
    if (!g_pp.root) {
        D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0, 0, 0};
        D3D12_ROOT_PARAMETER param{};
        param.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        param.DescriptorTable = {1, &range};
        param.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_ROOT_SIGNATURE_DESC rd{1, &param, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_NONE};
        ID3DBlob *sig = nullptr, *serr = nullptr;
        hr = D3D12SerializeRootSignature(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &sig, &serr);
        if (SUCCEEDED(hr)) hr = d->CreateRootSignature(0, sig->GetBufferPointer(), sig->GetBufferSize(), IID_PPV_ARGS(&g_pp.root));
        drop(sig), drop(serr);
        if (FAILED(hr)) return drop(vs), drop(ps), g_pp.failed = true, phonePipeSay("the root signature", hr);
    }
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pd{};
    pd.pRootSignature = g_pp.root;
    pd.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
    pd.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
    for (auto& r : pd.BlendState.RenderTarget) {  // every field a valid value, as the usual defaults have them
        r.BlendEnable = FALSE, r.LogicOpEnable = FALSE;
        r.SrcBlend = D3D12_BLEND_ONE, r.DestBlend = D3D12_BLEND_ZERO, r.BlendOp = D3D12_BLEND_OP_ADD;
        r.SrcBlendAlpha = D3D12_BLEND_ONE, r.DestBlendAlpha = D3D12_BLEND_ZERO, r.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        r.LogicOp = D3D12_LOGIC_OP_NOOP, r.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    }
    pd.DepthStencilState.DepthEnable = FALSE, pd.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
    pd.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS, pd.DepthStencilState.StencilEnable = FALSE;
    pd.DepthStencilState.StencilReadMask = pd.DepthStencilState.StencilWriteMask = D3D12_DEFAULT_STENCIL_READ_MASK;
    pd.DepthStencilState.FrontFace = pd.DepthStencilState.BackFace = {D3D12_STENCIL_OP_KEEP, D3D12_STENCIL_OP_KEEP, D3D12_STENCIL_OP_KEEP, D3D12_COMPARISON_FUNC_ALWAYS};
    auto& rtb = pd.BlendState.RenderTarget[0];  // the picture is premultiplied: ONE and INV_SRC_ALPHA
    rtb.BlendEnable = TRUE, rtb.SrcBlend = D3D12_BLEND_ONE, rtb.DestBlend = D3D12_BLEND_INV_SRC_ALPHA, rtb.BlendOp = D3D12_BLEND_OP_ADD;
    rtb.SrcBlendAlpha = D3D12_BLEND_ONE, rtb.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA, rtb.BlendOpAlpha = D3D12_BLEND_OP_ADD;
    pd.SampleMask = UINT_MAX;
    pd.RasterizerState = {D3D12_FILL_MODE_SOLID, D3D12_CULL_MODE_NONE, FALSE, 0, 0.f, 0.f, TRUE, FALSE, FALSE, 0, D3D12_CONSERVATIVE_RASTERIZATION_MODE_OFF};
    pd.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pd.NumRenderTargets = 1;
    pd.RTVFormats[0] = fmt;
    pd.SampleDesc.Count = 1;
    drop(g_pp.pso);
    hr = d->CreateGraphicsPipelineState(&pd, IID_PPV_ARGS(&g_pp.pso));
    drop(vs), drop(ps);
    if (FAILED(hr)) return g_pp.failed = true, phonePipeSay("CreateGraphicsPipelineState", hr);
    g_pp.psoFormat = fmt;
    return true;
}
// Our list for the phone's screen: the picture, if it is new, goes up; then it is drawn over the target between two barriers
// of the same kind as the game's (from the layout the game left the target in to the render target, and back)
bool injectPhone(ID3D12CommandQueue* q, ID3D12Resource* rt) {
    const bool perf = g_perfLog.load(std::memory_order_relaxed);
    const double from = perf ? perfMs() : 0;
    ID3D12Device* d = nullptr;
    if (FAILED(q->GetDevice(IID_PPV_ARGS(&d)))) return false;
    struct Release { ID3D12Device* d; ~Release() { d->Release(); } } rel{d};
    const D3D12_RESOURCE_DESC rd = rt->GetDesc();
    DXGI_FORMAT fmt = rd.Format;
    if (fmt == DXGI_FORMAT_R8G8B8A8_TYPELESS) fmt = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    if (!phonePipeFor(d, fmt)) return false;
    bool upload = false;
    {
        std::lock_guard<std::mutex> lock(g_phonePicMx);
        if (g_phonePicPx.empty()) g_pp.haveTex = false, g_pp.serial = g_phonePicSerial;
        else upload = g_phonePicSerial != g_pp.serial;
    }
    if (!upload && !g_pp.haveTex) return true;  // nothing to draw: the game's own screen stays
    if (!g_pp.srvHeap) {
        const D3D12_DESCRIPTOR_HEAP_DESC sh{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 1, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE};
        const D3D12_DESCRIPTOR_HEAP_DESC rh{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1};
        if (FAILED(d->CreateDescriptorHeap(&sh, IID_PPV_ARGS(&g_pp.srvHeap))) || FAILED(d->CreateDescriptorHeap(&rh, IID_PPV_ARGS(&g_pp.rtvHeap))))
            return g_pp.failed = true, phonePipeSay("descriptor heaps", 0);
    }
    if (!g_pp.tex) {
        const D3D12_HEAP_PROPERTIES hp{D3D12_HEAP_TYPE_DEFAULT};
        D3D12_RESOURCE_DESC td{D3D12_RESOURCE_DIMENSION_TEXTURE2D, 0, 512, 1024, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D12_TEXTURE_LAYOUT_UNKNOWN, D3D12_RESOURCE_FLAG_NONE};
        const HRESULT hr = d->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &td, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&g_pp.tex));
        if (FAILED(hr)) return g_pp.failed = true, phonePipeSay("the picture's texture", hr);
        d->CreateShaderResourceView(g_pp.tex, nullptr, g_pp.srvHeap->GetCPUDescriptorHandleForHeapStart());
    }
    if (g_pp.rtvFor != rt) d->CreateRenderTargetView(rt, nullptr, g_pp.rtvHeap->GetCPUDescriptorHandleForHeapStart()), g_pp.rtvFor = rt;
    if (!g_pp.fence) {
        const HRESULT hr = d->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&g_pp.fence));
        if (FAILED(hr)) return g_pp.failed = true, phonePipeSay("the fence", hr);
    }
    // What the graphics card is done with. With none free nothing waits here: the old picture stays and the new one goes up in a later frame.
    const UINT64 done = g_pp.fence->GetCompletedValue(), mark = g_pp.fenceNext;
    int ai = 0, ui = 0;
    while (ai < 8 && g_pp.allocDone[ai] > done) ai++;
    while (ui < 4 && g_pp.uploadDone[ui] > done) ui++;
    if (ai == 8 || (upload && ui == 4)) g_pp.perfLate += g_pp.perfSince != 0, upload = false;  // counted from the first timed frame on
    if (ai == 8 || (!upload && !g_pp.haveTex)) return true;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};
    unsigned serial = 0;  // the picture that goes up now
    if (upload) {
        UINT rows = 0;
        UINT64 total = 0;
        const D3D12_RESOURCE_DESC td = g_pp.tex->GetDesc();
        d->GetCopyableFootprints(&td, 0, 1, 0, &fp, &rows, nullptr, &total);
        ID3D12Resource*& up = g_pp.upload[ui];
        uint8_t*& map = g_pp.uploadMap[ui];
        if (!up) {
            const D3D12_HEAP_PROPERTIES hp{D3D12_HEAP_TYPE_UPLOAD};
            const D3D12_RESOURCE_DESC bd{D3D12_RESOURCE_DIMENSION_BUFFER, 0, total, 1, 1, 1, DXGI_FORMAT_UNKNOWN, {1, 0}, D3D12_TEXTURE_LAYOUT_ROW_MAJOR, D3D12_RESOURCE_FLAG_NONE};
            const D3D12_RANGE none{0, 0};  // never read here
            HRESULT hr = d->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&up));
            if (SUCCEEDED(hr)) hr = up->Map(0, &none, reinterpret_cast<void**>(&map));
            if (FAILED(hr)) return drop(up), g_pp.failed = true, phonePipeSay("the upload buffer", hr);
        }
        std::lock_guard<std::mutex> lock(g_phonePicMx);
        if (g_phonePicPx.empty()) return g_pp.haveTex = false, g_pp.serial = g_phonePicSerial, true;  // taken away since
        for (UINT y = 0; y < rows; y++) memcpy(map + fp.Offset + static_cast<size_t>(y) * fp.Footprint.RowPitch, &g_phonePicPx[static_cast<size_t>(y) * 512], 512 * 4);
        serial = g_phonePicSerial;
    }
    ID3D12CommandAllocator*& a = g_pp.alloc[ai];
    HRESULT hr = a ? a->Reset() : d->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&a));
    if (SUCCEEDED(hr)) hr = g_pp.list ? g_pp.list->Reset(a, nullptr) : d->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, a, nullptr, IID_PPV_ARGS(&g_pp.list));
    if (FAILED(hr)) return g_pp.failed = true, phonePipeSay("the command list", hr);
    ID3D12GraphicsCommandList7* l7 = nullptr;
    if (FAILED(g_pp.list->QueryInterface(IID_PPV_ARGS(&l7)))) return g_pp.list->Close(), g_pp.failed = true, phonePipeSay("no ID3D12GraphicsCommandList7", 0);
    if (upload) {  // the picture goes up when it is new
        D3D12_RESOURCE_BARRIER b{};
        b.Transition = {g_pp.tex, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST};
        g_pp.list->ResourceBarrier(1, &b);
        D3D12_TEXTURE_COPY_LOCATION dst{g_pp.tex, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX}, src{g_pp.upload[ui], D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT};
        dst.SubresourceIndex = 0;
        src.PlacedFootprint = fp;
        g_pp.list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
        std::swap(b.Transition.StateBefore, b.Transition.StateAfter);
        g_pp.list->ResourceBarrier(1, &b);
        g_pp.haveTex = true, g_pp.serial = serial, g_pp.uploadDone[ui] = mark;
    }
    D3D12_TEXTURE_BARRIER tb{};
    tb.SyncBefore = static_cast<D3D12_BARRIER_SYNC>(g_phoneSync.load()), tb.SyncAfter = D3D12_BARRIER_SYNC_RENDER_TARGET;
    tb.AccessBefore = static_cast<D3D12_BARRIER_ACCESS>(g_phoneAccess.load()), tb.AccessAfter = D3D12_BARRIER_ACCESS_RENDER_TARGET;
    tb.LayoutBefore = static_cast<D3D12_BARRIER_LAYOUT>(g_phoneLayout.load()), tb.LayoutAfter = D3D12_BARRIER_LAYOUT_RENDER_TARGET;
    tb.pResource = rt;
    tb.Subresources.IndexOrFirstMipLevel = 0xFFFFFFFF;  // every subresource
    D3D12_BARRIER_GROUP bg{};
    bg.Type = D3D12_BARRIER_TYPE_TEXTURE, bg.NumBarriers = 1, bg.pTextureBarriers = &tb;
    l7->Barrier(1, &bg);
    const D3D12_CPU_DESCRIPTOR_HANDLE rtv = g_pp.rtvHeap->GetCPUDescriptorHandleForHeapStart();
    ID3D12DescriptorHeap* heaps[] = {g_pp.srvHeap};
    const D3D12_VIEWPORT vp{0, 0, static_cast<float>(rd.Width), static_cast<float>(rd.Height), 0, 1};
    const D3D12_RECT sc{0, 0, static_cast<LONG>(rd.Width), static_cast<LONG>(rd.Height)};
    g_pp.list->SetGraphicsRootSignature(g_pp.root);
    g_pp.list->SetPipelineState(g_pp.pso);
    g_pp.list->SetDescriptorHeaps(1, heaps);
    g_pp.list->SetGraphicsRootDescriptorTable(0, g_pp.srvHeap->GetGPUDescriptorHandleForHeapStart());
    g_pp.list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    g_pp.list->RSSetViewports(1, &vp);
    g_pp.list->RSSetScissorRects(1, &sc);
    g_pp.list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    g_pp.list->DrawInstanced(3, 1, 0, 0);
    std::swap(tb.SyncBefore, tb.SyncAfter), std::swap(tb.AccessBefore, tb.AccessAfter), std::swap(tb.LayoutBefore, tb.LayoutAfter);
    l7->Barrier(1, &bg);
    drop(l7);
    g_pp.list->Close();
    ID3D12CommandList* cl = g_pp.list;
    g_execute(q, 1, &cl);
    g_pp.allocDone[ai] = mark, g_pp.fenceNext++;
    q->Signal(g_pp.fence, mark);  // if this one fails, a later one that is higher frees them too
    g_phoneInjected++;
    if (perf) phonePerf(from, upload);
    else if (g_pp.perfSince) g_pp.perfNew = g_pp.perfSame = {}, g_pp.perfLate = 0, g_pp.perfSince = 0;
    return true;
}

void STDMETHODCALLTYPE hkExecute(ID3D12CommandQueue* q, UINT n, ID3D12CommandList* const* lists) {
    if (q->GetDesc().Type == D3D12_COMMAND_LIST_TYPE_DIRECT) t_lastQueue = q, g_lastQueue = q;
    if (n && g_phoneHasPic.load(std::memory_order_relaxed) && g_phoneTrack.load(std::memory_order_relaxed)) {
        ID3D12Resource* rt = g_phoneRt.load();
        int at = -1;
        {
            std::lock_guard<std::mutex> lock(g_phoneMx);
            for (UINT i = 0; i < n && rt; i++)
                for (int k = 0; k < g_phoneEndN; k++)
                    if (g_phoneEnd[k].l == lists[i]) at = static_cast<int>(i), g_phoneEnd[k] = g_phoneEnd[--g_phoneEndN], k = -1;
        }
        if (at >= 0) {  // the lists up to and including the one that ended the phone's UI pass, then ours, then the rest
            g_execute(q, at + 1, lists);
            injectPhone(q, rt);
            if (static_cast<UINT>(at + 1) < n) g_execute(q, n - at - 1, lists + at + 1);
            return;
        }
    }
    g_execute(q, n, lists);
}

HRESULT STDMETHODCALLTYPE hkPresent(IDXGISwapChain* sc, UINT sync, UINT flags) {
    beforePresent(sc, flags);
    const HRESULT r = g_present(sc, sync, flags);
    t_inPresent--;
    return r;
}
HRESULT STDMETHODCALLTYPE hkPresent1(IDXGISwapChain1* sc, UINT sync, UINT flags, const DXGI_PRESENT_PARAMETERS* p) {
    beforePresent(sc, flags);
    const HRESULT r = g_present1(sc, sync, flags, p);
    t_inPresent--;
    return r;
}
void beforeResize(IDXGISwapChain* sc) {
    std::lock_guard<std::mutex> lock(g_chainLock);
    IDXGISwapChain3* sc3 = nullptr;
    if (SUCCEEDED(sc->QueryInterface(IID_PPV_ARGS(&sc3)))) {
        if (sc3 == g_chain.sc) dropBuffers(g_chain);
        sc3->Release();
    }
}
HRESULT STDMETHODCALLTYPE hkResize(IDXGISwapChain* sc, UINT n, UINT w, UINT h, DXGI_FORMAT f, UINT fl) {
    beforeResize(sc);
    return g_resize(sc, n, w, h, f, fl);
}
HRESULT STDMETHODCALLTYPE hkResize1(IDXGISwapChain3* sc, UINT n, UINT w, UINT h, DXGI_FORMAT f, UINT fl,
                                    const UINT* mask, IUnknown* const* queues) {
    beforeResize(sc);
    return g_resize1(sc, n, w, h, f, fl, mask, queues);
}

std::atomic<bool> g_hooked{false};
std::mutex g_hookLock;
ULONGLONG g_hookTried;
int g_hookFails;

// The step of a try that failed, for the log (under g_hookLock): what it was and Windows' answer, 0 for a hook of ours
const char* g_hookStep = "";
HRESULT g_hookHr;
bool did(HRESULT hr, const char* step) {
    if (SUCCEEDED(hr)) return true;
    g_hookStep = step, g_hookHr = hr;
    return false;
}
bool didHook(bool ok, const char* step) {
    if (!ok) g_hookStep = step, g_hookHr = S_OK;
    return ok;
}

// Ours from an earlier try that failed later on still counts. Another mod's hook on the function doesn't: ours wouldn't
// run, so the try fails, and one after that hook is gone works.
bool hookAt(void* target, void* detour, void** orig) {
    const MH_STATUS s = gateOpen(target, detour, orig);
    if (s == MH_OK || gateLeadsTo(target, detour)) return true;
    static std::atomic<void*> said{nullptr};  // once, not every 5 s
    if (s == MH_ERROR_ALREADY_CREATED && said.exchange(target) != target)
        vhLog("frame: another hook is on the function at %p, so ViceHook's own can't go on it until that one is gone", target);
    return false;
}

// The queue's ExecuteCommandLists (d3d12's code, the same for every queue), from a WARP device of our own
bool hookExecute() {
    IDXGIFactory4* f = nullptr;
    IDXGIAdapter* warp = nullptr;
    ID3D12Device* d = nullptr;
    ID3D12CommandQueue* q = nullptr;
    const D3D12_COMMAND_QUEUE_DESC qd{D3D12_COMMAND_LIST_TYPE_DIRECT};
    bool ok = did(CreateDXGIFactory1(IID_PPV_ARGS(&f)), "CreateDXGIFactory1 (D3D12)") &&
              did(f->EnumWarpAdapter(IID_PPV_ARGS(&warp)), "EnumWarpAdapter") &&
              did(D3D12CreateDevice(warp, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&d)), "D3D12CreateDevice") &&
              did(d->CreateCommandQueue(&qd, IID_PPV_ARGS(&q)), "CreateCommandQueue");
    if (ok) ok = didHook(hookAt((*reinterpret_cast<void***>(q))[10], reinterpret_cast<void*>(&hkExecute),
                                reinterpret_cast<void**>(&g_execute)), "the hook on ExecuteCommandLists");
    drop(q);
    drop(d);
    drop(warp);
    drop(f);
    return ok;
}

// The device's CreateRenderTargetView (slot 20) and the enhanced Barrier of a command list (ID3D12GraphicsCommandList7, its last
// slot, 80), from a WARP device and list of our own (d3d12.dll's code, the same for every device and list), when the phone's
// screen is first asked for. A plugin may ask every tick, so a try that fails is made again 5 s later.
bool hookPhoneScreen() {
    static bool done = false;
    static ULONGLONG tried = 0;
    static int fails = 0;
    std::lock_guard<std::mutex> lock(g_hookLock);
    if (done) return true;
    const ULONGLONG now = GetTickCount64();
    if (tried && now - tried < 5000) return false;
    tried = now;
    IDXGIFactory4* f = nullptr;
    IDXGIAdapter* warp = nullptr;
    ID3D12Device* d = nullptr;
    ID3D12CommandAllocator* a = nullptr;
    ID3D12GraphicsCommandList* l = nullptr;
    ID3D12GraphicsCommandList7* l7 = nullptr;
    bool ok = SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&f))) && SUCCEEDED(f->EnumWarpAdapter(IID_PPV_ARGS(&warp))) &&
              SUCCEEDED(D3D12CreateDevice(warp, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&d))) &&
              SUCCEEDED(d->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&a))) &&
              SUCCEEDED(d->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, a, nullptr, IID_PPV_ARGS(&l))) &&
              SUCCEEDED(l->QueryInterface(IID_PPV_ARGS(&l7)));
    const bool list7 = ok;
    if (ok)
        ok = hookAt((*reinterpret_cast<void***>(d))[20], reinterpret_cast<void*>(&hkCreateRtv), reinterpret_cast<void**>(&g_createRtv)) &&
             hookAt((*reinterpret_cast<void***>(l7))[80], reinterpret_cast<void*>(&hkBarrier7), reinterpret_cast<void**>(&g_barrier7));
    if (!ok && fails++ < 3)
        vhLog(list7 ? "phone screen: the render target view or the enhanced barrier could not be hooked (tried again in 5 s)"
                    : "phone screen: no ID3D12GraphicsCommandList7 here: the phone's screen can't be drawn on (tried again in 5 s)");
    drop(l7);
    drop(l);
    drop(a);
    drop(d);
    drop(warp);
    drop(f);
    return done = ok;
}

// dxgi.dll's swap chain functions, from a WARP swap chain on a hidden window of our own
void installHooks() {
    HWND w = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 8, 8, nullptr, nullptr, nullptr, nullptr);
    const DWORD noWindow = w ? 0 : GetLastError();
    IDXGIFactory2* f = nullptr;
    ID3D11Device* d = nullptr;
    IDXGISwapChain1* sc = nullptr;
    void** vt = nullptr;
    if (did(w ? S_OK : noWindow ? HRESULT_FROM_WIN32(noWindow) : E_FAIL, "CreateWindowEx") &&
        did(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &d, nullptr, nullptr),
            "D3D11CreateDevice (WARP)") &&
        did(CreateDXGIFactory1(IID_PPV_ARGS(&f)), "CreateDXGIFactory1")) {
        DXGI_SWAP_CHAIN_DESC1 sd{};
        sd.Width = 8, sd.Height = 8, sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM, sd.SampleDesc.Count = 1;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT, sd.BufferCount = 2;
        sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        if (did(f->CreateSwapChainForHwnd(d, w, &sd, nullptr, nullptr, &sc), "CreateSwapChainForHwnd"))
            vt = *reinterpret_cast<void***>(sc);
    }
    IDXGISwapChain3* sc3 = nullptr;
    bool ok = vt && did(sc->QueryInterface(IID_PPV_ARGS(&sc3)), "IDXGISwapChain3");
    if (ok) {
        void** vt3 = *reinterpret_cast<void***>(sc3);
        ok = didHook(hookAt(vt[13], reinterpret_cast<void*>(&hkResize), reinterpret_cast<void**>(&g_resize)),
                     "the hook on ResizeBuffers") &&
             didHook(hookAt(vt3[39], reinterpret_cast<void*>(&hkResize1), reinterpret_cast<void**>(&g_resize1)),
                     "the hook on ResizeBuffers1") &&
             didHook(hookAt(vt[8], reinterpret_cast<void*>(&hkPresent), reinterpret_cast<void**>(&g_present)),
                     "the hook on Present") &&
             didHook(hookAt(vt[22], reinterpret_cast<void*>(&hkPresent1), reinterpret_cast<void**>(&g_present1)),
                     "the hook on Present1");
    }
    if (sc3) sc3->Release();
    if (sc) sc->Release();
    if (d) d->Release();
    if (f) f->Release();
    if (w) DestroyWindow(w);
    ok = ok && hookExecute();
    g_hooked = ok;
    if (ok) vhLog("frame: the swap chain's Present is hooked");
    else if (g_hookFails++ < 3)
        vhLog("frame: could not hook the swap chain's Present: %s failed (0x%08lX) (tried again in 5 s)", g_hookStep,
              static_cast<unsigned long>(g_hookHr));
}

// Hooks once MinHook runs: not from ViceHook's start, which reads the setting before it (a try that fails is made
// again 5 s later)
bool ensureHooks() {
    if (g_hooked) return true;
    std::lock_guard<std::mutex> lock(g_hookLock);
    if (g_hooked) return true;
    const ULONGLONG now = GetTickCount64();
    if (g_hookTried && now - g_hookTried < 5000) return false;
    g_hookTried = now;
    installHooks();
    return g_hooked;
}

}  // namespace

// ---- WinMac's Metal mode
// WinMac (a layer for Macs) draws the game with Metal when WINMAC_GPU=metal, so there is no D3D12 swap chain to draw on.
// Its fork WinMac-flash exports four C functions on the game's executable for an outside overlay: register a call made
// on the presenting thread just before each Metal present, make and free an RGBA texture, and hand it triangles. The
// overlay's picture goes up as one texture, again only when it changes, under one rectangle. Upstream WinMac has none
// of the four: then the overlay stays in its window, and the log says so.
namespace {
struct WmVert {  // 20 bytes: position in the viewport's pixels, texture position, colour (ABGR)
    float x, y, u, v;
    uint32_t rgba;
};
struct WmCmd {  // 40 bytes: clip rectangle (left, top, right, bottom), texture, then which indices
    float x1, y1, x2, y2;
    uint64_t texture;
    uint32_t elems, idxOffset;
    int32_t vtxOffset;
    uint32_t pad;
};
static_assert(sizeof(WmVert) == 20 && sizeof(WmCmd) == 40, "WinMac's layout");
typedef void (*WmTickFn)(void* user, void* hwnd, uint32_t w, uint32_t h);
typedef int (*WmRegisterFn)(WmTickFn, void*);
typedef uint64_t (*WmCreateFn)(uint32_t, uint32_t, const uint8_t*);
typedef void (*WmDestroyFn)(uint64_t);
typedef void (*WmSubmitFn)(float, float, const WmVert*, uint32_t, const uint16_t*, uint32_t, const WmCmd*, uint32_t);
WmCreateFn g_wmCreate;
WmDestroyFn g_wmDestroy;
WmSubmitFn g_wmSubmit;
std::atomic<bool> g_wmOn{false};
std::atomic<ULONGLONG> g_wmTick{0};
// the presenting thread's: what was handed to WinMac last
uint64_t g_wmSerial = ~0ull, g_wmTex;
uint32_t g_wmW, g_wmH;
std::vector<uint8_t> g_wmRgba;

void wmTick(void*, void*, uint32_t w, uint32_t h) {
    g_wmTick = GetTickCount64();
    if (!w || !h) return;
    RECT box{};
    int bw = 0, bh = 0, cw = 0, ch = 0;
    bool fresh = false;
    {
        std::lock_guard<std::mutex> lock(g_picLock);
        if (g_picSerial == g_wmSerial && w == g_wmW && h == g_wmH) return;
        fresh = g_picSerial != g_wmSerial;
        g_wmSerial = g_picSerial;
        if (!g_pic.empty() && g_picCW > 0 && g_picCH > 0) {
            box = g_picBox, cw = g_picCW, ch = g_picCH;
            bw = box.right - box.left, bh = box.bottom - box.top;
            if (fresh && static_cast<size_t>(bw) * bh == g_pic.size()) {
                g_wmRgba.resize(g_pic.size() * 4);
                uint8_t* o = g_wmRgba.data();
                for (uint32_t p : g_pic) {  // premultiplied BGRA to straight RGBA, as WinMac takes it
                    const uint32_t al = p >> 24;
                    auto un = [al](uint32_t c) { return static_cast<uint8_t>(al ? (std::min)(255u, c * 255 / al) : 0); };
                    *o++ = un((p >> 16) & 255), *o++ = un((p >> 8) & 255), *o++ = un(p & 255), *o++ = static_cast<uint8_t>(al);
                }
            } else if (static_cast<size_t>(bw) * bh != g_pic.size()) {
                bw = bh = 0;
            }
        }
    }
    g_wmW = w, g_wmH = h;
    const uint64_t old = g_wmTex;
    if (fresh) g_wmTex = bw > 0 && bh > 0 ? g_wmCreate(bw, bh, g_wmRgba.data()) : 0;
    if (!g_wmTex || bw <= 0 || bh <= 0) {
        g_wmSubmit(static_cast<float>(w), static_cast<float>(h), nullptr, 0, nullptr, 0, nullptr, 0);  // nothing over it
    } else {
        const float sx = static_cast<float>(w) / cw, sy = static_cast<float>(h) / ch;
        const float x0 = box.left * sx, y0 = box.top * sy, x1 = box.right * sx, y1 = box.bottom * sy;
        const WmVert v[4] = {{x0, y0, 0, 0, 0xFFFFFFFF}, {x1, y0, 1, 0, 0xFFFFFFFF}, {x1, y1, 1, 1, 0xFFFFFFFF},
                             {x0, y1, 0, 1, 0xFFFFFFFF}};
        const uint16_t idx[6] = {0, 1, 2, 0, 2, 3};
        const WmCmd cmd{0, 0, static_cast<float>(w), static_cast<float>(h), g_wmTex, 6, 0, 0, 0};
        g_wmSubmit(static_cast<float>(w), static_cast<float>(h), v, 4, idx, 6, &cmd, 1);
    }
    if (fresh && old && old != g_wmTex) g_wmDestroy(old);  // after the new list is in, so no frame draws a freed texture
}
}  // namespace

void winmacStart() {
    HMODULE exe = GetModuleHandleW(nullptr);
    auto reg = reinterpret_cast<WmRegisterFn>(GetProcAddress(exe, "winmac_overlay_register"));
    auto create = reinterpret_cast<WmCreateFn>(GetProcAddress(exe, "winmac_overlay_create_texture"));
    auto destroy = reinterpret_cast<WmDestroyFn>(GetProcAddress(exe, "winmac_overlay_destroy_texture"));
    auto submit = reinterpret_cast<WmSubmitFn>(GetProcAddress(exe, "winmac_overlay_submit"));
    char gpu[32] = {};
    const bool gpuSet = GetEnvironmentVariableA("WINMAC_GPU", gpu, sizeof(gpu)) > 0;
    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW(exe, path, MAX_PATH);
    const wchar_t* name = wcsrchr(path, L'\\') ? wcsrchr(path, L'\\') + 1 : path;
    if (!reg && !gpuSet && _wcsicmp(name, L"winmac.exe") != 0) return;  // not WinMac
    char host[64] = "not under Wine";
    typedef void (*HostFn)(const char**, const char**);
    if (auto hv = reinterpret_cast<HostFn>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_host_version"))) {
        const char *sys = nullptr, *rel = nullptr;
        hv(&sys, &rel);
        snprintf(host, sizeof(host), "Wine on %s %s", sys ? sys : "?", rel ? rel : "");
    }
    const char* mode = gpuSet ? gpu : "unset (WinMac's default is metal)";
    if (reg && create && destroy && submit) {
        g_wmCreate = create, g_wmDestroy = destroy, g_wmSubmit = submit;
        if (reg(wmTick, nullptr) == 1) {
            g_wmOn = true;
            vhLog("WinMac (%s, WINMAC_GPU %s): Metal mode, so the overlay is drawn through WinMac's winmac_overlay_* "
                  "calls before each present, not in a window", host, mode);
        } else {
            vhLog("WinMac (%s, WINMAC_GPU %s): winmac_overlay_* are there but WinMac isn't drawing with Metal: the "
                  "overlay uses its window (or the game's frame with in_frame=1)", host, mode);
        }
    } else {
        vhLog("WinMac (%s, WINMAC_GPU %s): this WinMac has no winmac_overlay_* exports%s. With WINMAC_GPU=metal there is "
              "no D3D12 for the overlay to draw on, so expect no overlay there; with WINMAC_GPU=d3d12 it uses its window "
              "(or the game's frame with in_frame=1). Everything else works without the overlay",
              host, mode, reg ? " (only some of them)" : "");
    }
}

// ---- Florida Driving Sim's Metal mode
// Florida Driving Sim (another way to play on a Mac) draws the game with Metal too. It hands mods a table of C calls
// (docs/mod-bridge.md there, version 1), from an export on the game's executable or by address in an environment
// variable. Two of them do here: a call on the presenting thread before each present, and a picture that is stretched
// over the whole frame. So it gets the window's whole picture, and only when that changed. All mods share the one
// picture: ours is taken away only when we had put one there.
namespace {
typedef void (*FdsPresentFn)(uint64_t frame, uint32_t w, uint32_t h, void* user);
struct FdsHost {
    uint32_t version, size;
    uint64_t image, imageSize;
    const char* names[4];
    void* windowSizeLog[3];
    int32_t (*submit)(const uint8_t* px, uint32_t w, uint32_t h, uint32_t stride, uint32_t flags);  // 1: taken
    void* rectVisible[2];
    int32_t (*clear)();
    void* input[3];
    uint64_t (*onPresent)(FdsPresentFn, void*);  // 0: refused
};
static_assert(offsetof(FdsHost, submit) == 80 && offsetof(FdsHost, clear) == 104 && offsetof(FdsHost, onPresent) == 136 &&
                  sizeof(FdsHost) == 144, "Florida Driving Sim's layout, up to the last call used");
constexpr uint32_t kFdsPremultiplied = 1, kFdsBgra = 2;
FdsHost g_fds;
std::atomic<ULONGLONG> g_fdsTick{0};  // 0: it doesn't take the picture
// the presenting thread's
bool g_fdsShown, g_fdsSaid, g_fdsRefusedSaid;
int g_fdsFails;
ULONGLONG g_fdsRetry, g_fdsWait = 5000;  // refused: not asked again before this; twice the wait each time
uint64_t g_fdsSerial = ~0ull;
std::vector<uint32_t> g_fdsPx;

void fdsTick(uint64_t, uint32_t, uint32_t, void*) {
    const ULONGLONG now = GetTickCount64();
    if (now < g_fdsRetry) return;
    g_fdsTick = now;
    uint64_t serial = 0;
    int cw = 0, ch = 0;
    {
        std::lock_guard<std::mutex> lock(g_picLock);
        if (g_picSerial == g_fdsSerial) return;
        serial = g_picSerial;
        const int bw = g_picBox.right - g_picBox.left, bh = g_picBox.bottom - g_picBox.top;
        if (g_picCW > 0 && g_picCH > 0 && !g_pic.empty() && static_cast<size_t>(bw) * bh == g_pic.size()) {
            cw = g_picCW, ch = g_picCH;
            g_fdsPx.assign(static_cast<size_t>(cw) * ch, 0);
            const int x0 = (std::max)(0L, g_picBox.left), x1 = (std::min)(static_cast<LONG>(cw), g_picBox.right);
            const int y0 = (std::max)(0L, g_picBox.top), y1 = (std::min)(static_cast<LONG>(ch), g_picBox.bottom);
            for (int y = y0; y < y1 && x0 < x1; y++)
                memcpy(&g_fdsPx[static_cast<size_t>(y) * cw + x0],
                       &g_pic[static_cast<size_t>(y - g_picBox.top) * bw + (x0 - g_picBox.left)], (x1 - x0) * sizeof(uint32_t));
        }
    }
    if (!cw) {  // nothing drawn
        if (g_fdsShown) g_fds.clear();
        g_fdsShown = false;
        g_fdsSerial = serial;
        return;
    }
    if (g_fds.submit(reinterpret_cast<const uint8_t*>(g_fdsPx.data()), cw, ch, cw * 4, kFdsPremultiplied | kFdsBgra) == 1) {
        g_fdsShown = true, g_fdsFails = 0, g_fdsWait = 5000, g_fdsSerial = serial;
        if (!g_fdsSaid) vhLog("Florida Driving Sim: it took the overlay's first picture (%dx%d)", cw, ch);
        g_fdsSaid = true;
        return;
    }
    if (++g_fdsFails < 3) return;  // tried again on the next frame
    if (g_fdsShown) g_fds.clear();
    g_fdsShown = false, g_fdsFails = 0;
    // It also refuses when it couldn't make a texture, which can pass. Each try hides the window for a few frames,
    // so the wait gets longer.
    g_fdsRetry = now + g_fdsWait;
    g_fdsWait = (std::min)(g_fdsWait * 2, 300000ull);
    g_fdsTick = 0;
    if (g_fdsRefusedSaid) return;
    g_fdsRefusedSaid = true;
    vhLog("Florida Driving Sim: it didn't take the overlay's picture (%dx%d), so it may not be drawing with Metal: the "
          "overlay uses its window (or the game's frame with in_frame=1), and it's asked again later (said once)", cw, ch);
}
}  // namespace

void fdsStart() {
    typedef const void* (*HostFn)();
    const void* at = nullptr;
    if (auto get = reinterpret_cast<HostFn>(GetProcAddress(GetModuleHandleW(nullptr), "FdsGetModHostApi"))) at = get();
    char env[32] = {};
    const DWORD n = GetEnvironmentVariableA("FDS_MOD_HOST_API", env, sizeof(env));
    if (!at && n && n < sizeof(env)) at = reinterpret_cast<const void*>(strtoull(env, nullptr, 16));
    if (!at) return;  // not Florida Driving Sim
    uint32_t head[2] = {};
    if (!memRead(at, head, sizeof(head)) || head[0] != 1 || head[1] < sizeof(FdsHost) || !memRead(at, &g_fds, sizeof(g_fds)) ||
        !g_fds.submit || !g_fds.clear || !g_fds.onPresent) {
        vhLog("Florida Driving Sim: its calls for mods are version %u (%u bytes), ViceHook knows version 1: the overlay uses "
              "its window (or the game's frame with in_frame=1)", head[0], head[1]);
        return;
    }
    if (g_fds.onPresent(fdsTick, nullptr))
        vhLog("Florida Driving Sim: the overlay is drawn through its overlay_submit call, not in a window");
    else
        vhLog("Florida Driving Sim: it refused a call before each present: the overlay uses its window (or the game's frame "
              "with in_frame=1)");
}

// ---- for overlay.cpp
void frameHdrNits(int nits) { g_hdrNits = nits; }
void frameHdrScreen(int hdr) { g_hdrScreen = hdr; }
void frameInFrameSetting(bool on) { g_inFrame = on; }  // the hook goes in from the overlay's thread (frameInFrameNow)
void phonePictureSet(const uint32_t* px, int w, int h) {  // overlay.cpp: the picture of the phone's layer, or none (px null)
    {
        std::lock_guard<std::mutex> lock(g_phonePicMx);
        if (!px || w != 512 || h != 1024) g_phonePicPx.clear();
        else g_phonePicPx.assign(px, px + static_cast<size_t>(w) * h);
        g_phonePicSerial++;
        g_phoneHasPic = !g_phonePicPx.empty();
    }
}
std::string phoneScreenStatus() {  // the console's `phone`
    char b[240];
    const ULONGLONG last = g_phoneLastEnd.load();
    snprintf(b, sizeof(b), "phone screen: %s; target %s; %s; %d pictures drawn", g_phoneTrack.load() ? "watching" : "not watching",
             g_phoneRt.load() ? "found" : "not seen", last && GetTickCount64() - last < 700 ? "open" : "not open", g_phoneInjected.load());
    return b;
}
void phoneTrackStart() {
    if (!g_phoneTrack.exchange(true)) g_phoneSince = GetTickCount64();
}
int phoneScreenState() {
    if (!g_phoneRt.load()) return -1;  // never seen: the phone may have been open since before the watching began
    const ULONGLONG last = g_phoneLastEnd.load(), since = g_phoneSince.load();
    const ULONGLONG now = GetTickCount64();  // after the two, or a pass that ends in between lies ahead of it
    if (last && now - last < 700) return 1;
    return since && now - since >= 700 ? 0 : -1;
}
VH_API BOOL phoneScreenShow(int layer) {
    const void* ret = _ReturnAddress();
    if (!ensureHooks() || !hookPhoneScreen()) return FALSE;
    phoneTrackStart();
    const HMODULE owner = pluginOf(ret);
    if (!layer) textCardOwnerOff(owner, false);  // also a layer of it that a text card covers
    return phoneScreenLayer(layer, owner) ? TRUE : FALSE;
}
VH_API BOOL phoneScreenOpen() {
    if (!ensureHooks() || !hookPhoneScreen()) return FALSE;
    phoneTrackStart();  // from now on the phone's UI pass is looked for
    const ULONGLONG last = g_phoneLastEnd.load();
    return last && GetTickCount64() - last < 700;
}
bool frameInFrameNow() {
    if (g_wmOn && GetTickCount64() - g_wmTick.load() < 2000) return true;  // WinMac's Metal mode takes the picture
    const ULONGLONG fds = g_fdsTick.load();
    if (fds && GetTickCount64() - fds < 2000) return true;  // Florida Driving Sim does
    if (g_inFrame && !g_hooked) ensureHooks();
    return g_inFrame && g_hooked && GetTickCount64() - g_lastPresent.load() < 2000 && !g_chain.overlayBroken;
}
void framePicture(const uint32_t* px, int bw, int bh, RECT box, int cw, int ch) {
    std::lock_guard<std::mutex> lock(g_picLock);
    if (!px || bw <= 0 || bh <= 0) {
        if (g_pic.empty()) return;
        g_pic.clear();
    } else {
        g_pic.assign(px, px + static_cast<size_t>(bw) * bh);
        g_picBox = box, g_picCW = cw, g_picCH = ch;
    }
    g_picSerial++;
}
// A request for PATH (absolute, or relative to ViceHook's folder); its id, or 0 when it is refused: no hooked swap chain,
// a path that isn't a .png in a folder that exists, or 8 requests waiting already
int shotAsk(const std::wstring& given, bool overlay) {
    if (given.empty() || given.size() >= MAX_PATH * 2) return 0;
    std::wstring path = given;
    if (path.size() < 2 || (path[1] != L':' && path[0] != L'\\' && path[0] != L'/')) path = vhDir() + L"\\" + path;
    const size_t dot = path.rfind(L'.'), slash = path.find_last_of(L"\\/");
    if (dot == std::wstring::npos || slash == std::wstring::npos || dot < slash || _wcsicmp(path.c_str() + dot, L".png") != 0) return 0;
    const DWORD dir = GetFileAttributesW(path.substr(0, slash).c_str());
    if (dir == INVALID_FILE_ATTRIBUTES || !(dir & FILE_ATTRIBUTE_DIRECTORY)) return 0;
    if (!ensureHooks() || !g_hooked) return 0;
    std::lock_guard<std::mutex> lock(g_shotLock);
    const ULONGLONG now = GetTickCount64();
    int waiting = 0;
    for (auto& r : g_shots) {
        if (r.state == 0 && now - r.asked > kShotWaitMs) r.state = -1;  // no frame took it
        waiting += r.state == 0 || r.state == 2;
    }
    if (waiting >= 8) return 0;
    while (g_shots.size() >= 64 && g_shots.front().state != 0 && g_shots.front().state != 2) g_shots.erase(g_shots.begin());
    const int id = g_shotNext++;
    g_shots.push_back({id, path, overlay, now});
    return id;
}
bool frameShot() { return shotAsk(L"ViceFrame.png", true) != 0; }
void frameDrop(HMODULE module) {
    std::lock_guard<std::recursive_mutex> lock(g_cbLock);
    g_callbacks.erase(std::remove_if(g_callbacks.begin(), g_callbacks.end(),
                                     [&](const Callback& c) { return c.module == module; }),
                      g_callbacks.end());
}

// ---- exports
VH_API int presentRegister(VhPresentFn fn, void* ctx) {
    if (!fn) return 0;
    HMODULE m = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(fn), &m);
    if (!ensureHooks()) return 0;
    std::lock_guard<std::recursive_mutex> lock(g_cbLock);
    g_callbacks.push_back({g_nextId, m, fn, ctx});
    return g_nextId++;
}
VH_API BOOL presentUnregister(int id) {
    std::lock_guard<std::recursive_mutex> lock(g_cbLock);
    for (auto it = g_callbacks.begin(); it != g_callbacks.end(); ++it)
        if (it->id == id) return g_callbacks.erase(it), TRUE;
    return FALSE;
}
VH_API int captureScreen(const char* utf8Path, BOOL overlay) {
    if (!utf8Path || !*utf8Path) return 0;
    const int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8Path, -1, nullptr, 0);
    if (n <= 1) return 0;
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8Path, -1, w.data(), n);
    w.resize(static_cast<size_t>(n) - 1);
    const int id = shotAsk(w, overlay != FALSE);
    if (!id) vhLog("captureScreen: refused for %s (a .png in a folder that exists, a swap chain ViceHook hooks, and fewer than 8 waiting)", utf8Path);
    return id;
}
VH_API int captureScreenState(int id) {
    std::lock_guard<std::mutex> lock(g_shotLock);
    for (auto& r : g_shots)
        if (r.id == id) {
            if (r.state == 0 && GetTickCount64() - r.asked > kShotWaitMs) r.state = -1;
            return r.state == 2 ? 0 : r.state;  // being written is still waiting: the file is complete only at 1
        }
    return -1;
}
VH_API BOOL presentSeen() { return g_hooked && GetTickCount64() - g_lastPresent.load() < 2000; }
