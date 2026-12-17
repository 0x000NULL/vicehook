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
#include <d2d1_3.h>
#include <d3d11on12.h>
#include <d3d12.h>
#include <dxgi1_4.h>

#include <algorithm>
#include <atomic>
#include <mutex>
#include <vector>

#include "../sdk/inc/main.h"
#include "core.h"
#include <MinHook.h>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d2d1.lib")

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
    uint64_t picSerial = 0;
    bool overlayBroken = false;
};
std::mutex g_chainLock;
Chain g_chain;

void waitIdle(Chain& c) {
    if (!c.fence || !c.queue) return;
    const UINT64 v = c.fenceNext++;
    if (FAILED(c.queue->Signal(c.fence, v))) return;
    if (c.fence->GetCompletedValue() < v && SUCCEEDED(c.fence->SetEventOnCompletion(v, c.fenceEvent)))
        WaitForSingleObject(c.fenceEvent, 2000);
}

// What holds the back buffers (Direct2D's targets, the wrapped resources): let go before the swap chain resizes.
void dropBuffers(Chain& c) {
    if (c.dc) c.dc->SetTarget(nullptr);
    for (auto*& t : c.targets) drop(t);
    for (auto*& w : c.wrapped) drop(w);
    c.targets.clear();
    c.wrapped.clear();
    if (c.c11) c.c11->ClearState(), c.c11->Flush();
    waitIdle(c);
    c.buffers = 0;
}

void dropChain(Chain& c) {
    dropBuffers(c);
    drop(c.pic);
    drop(c.dc);
    drop(c.d2dev);
    drop(c.d2f);
    drop(c.on12);
    drop(c.c11);
    drop(c.d11);
    drop(c.list);
    for (auto*& a : c.alloc) drop(a);
    drop(c.rtvHeap);
    drop(c.fence);
    if (c.fenceEvent) CloseHandle(c.fenceEvent);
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
        waitIdle(c);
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
    if (c.fence->GetCompletedValue() < c.allocDone[i] && SUCCEEDED(c.fence->SetEventOnCompletion(c.allocDone[i], c.fenceEvent)))
        WaitForSingleObject(c.fenceEvent, 2000);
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

void drawOverlay(Chain& c) {
    if (c.overlayBroken) return;
    RECT box;
    int cw, ch;
    {
        std::lock_guard<std::mutex> lock(g_picLock);
        if (g_pic.empty() || g_picCW <= 0 || g_picCH <= 0) return;
        box = g_picBox, cw = g_picCW, ch = g_picCH;
        const int w = box.right - box.left, h = box.bottom - box.top;
        if (!overlayDevices(c) || !overlayTargets(c)) {
            c.overlayBroken = true;
            vhLog("frame: the overlay can't be drawn in the game's frame here: its window is used");
            return;
        }
        if (c.picSerial != g_picSerial || !c.pic) {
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
    c.dc->SetTarget(c.targets[i]);
    c.dc->BeginDraw();
    c.dc->DrawBitmap(c.pic, D2D1::RectF(box.left * sx, box.top * sy, box.right * sx, box.bottom * sy), 1.0f,
                     D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    c.dc->EndDraw();
    c.dc->SetTarget(nullptr);
    c.on12->ReleaseWrappedResources(&c.wrapped[i], 1);
    c.c11->Flush();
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

void beforePresent(IDXGISwapChain* sc, UINT flags) {
    if (t_inPresent++ || (flags & DXGI_PRESENT_TEST)) return;
    g_lastPresent = GetTickCount64();
    IDXGISwapChain3* sc3 = nullptr;
    if (FAILED(sc->QueryInterface(IID_PPV_ARGS(&sc3)))) return;
    {
        std::lock_guard<std::mutex> lock(g_chainLock);
        if (attach(g_chain, sc3)) {
            runCallbacks(g_chain);
            if (g_inFrame) drawOverlay(g_chain);
        }
    }
    sc3->Release();
}

void STDMETHODCALLTYPE hkExecute(ID3D12CommandQueue* q, UINT n, ID3D12CommandList* const* lists) {
    if (q->GetDesc().Type == D3D12_COMMAND_LIST_TYPE_DIRECT) t_lastQueue = q, g_lastQueue = q;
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

std::once_flag g_hookOnce;
std::atomic<bool> g_hooked{false};

bool hookAt(void* target, void* detour, void** orig) {
    return MH_CreateHook(target, detour, orig) == MH_OK && MH_EnableHook(target) == MH_OK;
}

// The queue's ExecuteCommandLists (d3d12's code, the same for every queue), from a WARP device of our own
bool hookExecute() {
    IDXGIFactory4* f = nullptr;
    IDXGIAdapter* warp = nullptr;
    ID3D12Device* d = nullptr;
    ID3D12CommandQueue* q = nullptr;
    const D3D12_COMMAND_QUEUE_DESC qd{D3D12_COMMAND_LIST_TYPE_DIRECT};
    bool ok = SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&f))) && SUCCEEDED(f->EnumWarpAdapter(IID_PPV_ARGS(&warp))) &&
              SUCCEEDED(D3D12CreateDevice(warp, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&d))) &&
              SUCCEEDED(d->CreateCommandQueue(&qd, IID_PPV_ARGS(&q)));
    if (ok) ok = hookAt((*reinterpret_cast<void***>(q))[10], reinterpret_cast<void*>(&hkExecute),
                        reinterpret_cast<void**>(&g_execute));
    drop(q);
    drop(d);
    drop(warp);
    drop(f);
    return ok;
}

// dxgi.dll's swap chain functions, from a WARP swap chain on a hidden window of our own
void installHooks() {
    HWND w = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 8, 8, nullptr, nullptr, nullptr, nullptr);
    IDXGIFactory2* f = nullptr;
    ID3D11Device* d = nullptr;
    IDXGISwapChain1* sc = nullptr;
    void** vt = nullptr;
    if (w && SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &d,
                                         nullptr, nullptr)) &&
        SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&f)))) {
        DXGI_SWAP_CHAIN_DESC1 sd{};
        sd.Width = 8, sd.Height = 8, sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM, sd.SampleDesc.Count = 1;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT, sd.BufferCount = 2;
        sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        if (SUCCEEDED(f->CreateSwapChainForHwnd(d, w, &sd, nullptr, nullptr, &sc))) vt = *reinterpret_cast<void***>(sc);
    }
    IDXGISwapChain3* sc3 = nullptr;
    bool ok = vt && SUCCEEDED(sc->QueryInterface(IID_PPV_ARGS(&sc3)));
    if (ok) {
        void** vt3 = *reinterpret_cast<void***>(sc3);
        ok = hookAt(vt[13], reinterpret_cast<void*>(&hkResize), reinterpret_cast<void**>(&g_resize)) &&
             hookAt(vt3[39], reinterpret_cast<void*>(&hkResize1), reinterpret_cast<void**>(&g_resize1)) &&
             hookAt(vt[8], reinterpret_cast<void*>(&hkPresent), reinterpret_cast<void**>(&g_present)) &&
             hookAt(vt[22], reinterpret_cast<void*>(&hkPresent1), reinterpret_cast<void**>(&g_present1));
    }
    if (sc3) sc3->Release();
    if (sc) sc->Release();
    if (d) d->Release();
    if (f) f->Release();
    if (w) DestroyWindow(w);
    ok = ok && hookExecute();
    g_hooked = ok;
    vhLog(ok ? "frame: the swap chain's Present is hooked" : "frame: could not hook the swap chain's Present");
}

}  // namespace

// ---- for overlay.cpp
void frameInFrameSetting(bool on) {
    g_inFrame = on;
    if (on) std::call_once(g_hookOnce, installHooks);
}
bool frameInFrameNow() {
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
    std::call_once(g_hookOnce, installHooks);
    if (!g_hooked) return 0;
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
VH_API BOOL presentSeen() { return g_hooked && GetTickCount64() - g_lastPresent.load() < 2000; }
