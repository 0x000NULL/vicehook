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
#include <wincodec.h>

#include <algorithm>
#include <atomic>
#include <mutex>
#include <string>
#include <thread>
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
    // frameshot
    ID3D12CommandAllocator* shotAlloc = nullptr;
    ID3D12CommandAllocator* markAlloc = nullptr;  // shortcut: B31 probe's marker
    ID3D12GraphicsCommandList* markList = nullptr;
    ID3D12DescriptorHeap* markHeap = nullptr;
    ID3D12GraphicsCommandList* shotList = nullptr;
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
    drop(c.shotList);
    drop(c.shotAlloc);
    drop(c.markList);
    drop(c.markAlloc);
    drop(c.markHeap);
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

// Copies back buffer I as it is now and writes it as the request says, opaque, 8 bits a channel
void saveFrame(Chain& c, UINT i, const ShotRequest& r, D3D12_RESOURCE_STATES inState = D3D12_RESOURCE_STATE_PRESENT) {
    const auto fail = [&](const char* why) {
        shotDone(r.id, false);
        vhLog("frame: %ls not saved: %s", r.path.c_str(), why);
    };
    const DXGI_FORMAT f = c.format;
    const bool bgra = f == DXGI_FORMAT_B8G8R8A8_UNORM || f == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    const bool rgba = f == DXGI_FORMAT_R8G8B8A8_UNORM || f == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    const bool ten = f == DXGI_FORMAT_R10G10B10A2_UNORM;
    if (!bgra && !rgba && !ten) return fail(("back buffer format " + std::to_string(static_cast<int>(f))).c_str());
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
    waitIdle(c);  // the allocator's last list is done
    c.shotAlloc->Reset();
    c.shotList->Reset(c.shotAlloc, nullptr);
    D3D12_RESOURCE_BARRIER b{};
    b.Transition = {bb, 0, inState, D3D12_RESOURCE_STATE_COPY_SOURCE};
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
    waitIdle(c);
    const UINT w = static_cast<UINT>(d.Width), h = d.Height;
    std::vector<uint32_t> px(static_cast<size_t>(w) * h);
    uint8_t* m = nullptr;
    if (SUCCEEDED(rb->Map(0, nullptr, reinterpret_cast<void**>(&m)))) {
        for (UINT y = 0; y < h; y++) {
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

// shortcut: B31 probe state, see hkExecute below
struct ThreadCalls {
    std::atomic<DWORD> tid{0};
    std::atomic<int> now{0}, last{0}, lists{0};
};
ThreadCalls g_tc[8];
std::atomic<int> g_probeCall{-1};
std::atomic<bool> g_probeMark{false};
std::atomic<DWORD> g_probeThread{0};
thread_local bool t_inProbe;
thread_local ThreadCalls* t_tc;
ThreadCalls* callsOfThisThread() {
    if (t_tc) return t_tc;
    const DWORD me = GetCurrentThreadId();
    for (auto& s : g_tc) {
        DWORD none = 0;
        if (s.tid.load() == me || s.tid.compare_exchange_strong(none, me)) return t_tc = &s;
    }
    return nullptr;
}
void beforePresent(IDXGISwapChain* sc, UINT flags) {
    if (t_inPresent++ || (flags & DXGI_PRESENT_TEST)) return;
    g_lastPresent = GetTickCount64();
    for (auto& s : g_tc) s.last = s.now.exchange(0);
    IDXGISwapChain3* sc3 = nullptr;
    if (FAILED(sc->QueryInterface(IID_PPV_ARGS(&sc3)))) return;
    {
        std::lock_guard<std::mutex> lock(g_chainLock);
        if (attach(g_chain, sc3)) {
            const UINT i = sc3->GetCurrentBackBufferIndex();
            ShotRequest shot;
            if (takeShot(false, &shot)) saveFrame(g_chain, i, shot);  // the game's frame alone
            runCallbacks(g_chain);
            if (g_inFrame) drawOverlay(g_chain);
            if (takeShot(true, &shot)) saveFrame(g_chain, i, shot);
        }
    }
    sc3->Release();
}

// shortcut: probe for B31's clean frame, out before a merge. Where in a frame the game draws its HUD: the console's `probe`
// says how many ExecuteCommandLists calls the presenting thread made on the direct queue last frame, `probe K` takes the
// next frameshot right after call K of a frame (the back buffer assumed in the render target state).
// Clears the back buffer to magenta before the game's first list of the frame, so a picture taken after call K shows
// only what the calls up to K drew (the buffer holds an old frame otherwise). The buffer is assumed in the present state.
void markBackBuffer(Chain& c) {
    const UINT i = c.sc->GetCurrentBackBufferIndex();
    if (!c.markList &&
        (FAILED(c.dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&c.markAlloc))) ||
         FAILED(c.dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, c.markAlloc, nullptr, IID_PPV_ARGS(&c.markList))) ||
         FAILED(c.markList->Close()))) {
        drop(c.markList), drop(c.markAlloc);
        return;
    }
    if (!c.markHeap) {
        const D3D12_DESCRIPTOR_HEAP_DESC hd{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
        if (FAILED(c.dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&c.markHeap)))) return;
    }
    ID3D12Resource* bb = nullptr;
    if (FAILED(c.sc->GetBuffer(i, IID_PPV_ARGS(&bb)))) return;
    const D3D12_CPU_DESCRIPTOR_HANDLE rtv = c.markHeap->GetCPUDescriptorHandleForHeapStart();
    c.dev->CreateRenderTargetView(bb, nullptr, rtv);
    waitIdle(c);
    c.markAlloc->Reset();
    c.markList->Reset(c.markAlloc, nullptr);
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition = {bb, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET};
    c.markList->ResourceBarrier(1, &b);
    const float magenta[4] = {1, 0, 1, 1};
    c.markList->ClearRenderTargetView(rtv, magenta, 0, nullptr);
    std::swap(b.Transition.StateBefore, b.Transition.StateAfter);
    c.markList->ResourceBarrier(1, &b);
    c.markList->Close();
    ID3D12CommandList* l = c.markList;
    c.queue->ExecuteCommandLists(1, &l);
    waitIdle(c);
    drop(bb);
}
void STDMETHODCALLTYPE hkExecute(ID3D12CommandQueue* q, UINT n, ID3D12CommandList* const* lists) {
    const bool direct = q->GetDesc().Type == D3D12_COMMAND_LIST_TYPE_DIRECT;
    if (direct) t_lastQueue = q, g_lastQueue = q;
    if (direct && !t_inProbe && g_probeMark.load() && g_probeCall.load() >= 0) {  // the frame's first call on the probed thread
        ThreadCalls* tc0 = callsOfThisThread();
        if (tc0 && tc0->now.load() == 0 && tc0->tid.load() == g_probeThread.load()) {
            std::unique_lock<std::mutex> lock(g_chainLock, std::try_to_lock);
            if (lock.owns_lock() && g_chain.sc) {
                t_inProbe = true;
                markBackBuffer(g_chain);
                t_inProbe = false;
            }
        }
    }
    g_execute(q, n, lists);
    if (!direct || t_inProbe) return;
    ThreadCalls* tc = callsOfThisThread();
    if (!tc) return;
    const int idx = tc->now++;
    tc->lists += static_cast<int>(n);
    if (idx != g_probeCall.load() || tc->tid.load() != g_probeThread.load()) return;
    ShotRequest shot;
    std::unique_lock<std::mutex> lock(g_chainLock, std::try_to_lock);
    if (!lock.owns_lock() || !g_chain.sc || !takeShot(true, &shot)) return;
    g_probeCall = -1;
    t_inProbe = true;
    saveFrame(g_chain, g_chain.sc->GetCurrentBackBufferIndex(), shot, D3D12_RESOURCE_STATE_RENDER_TARGET);
    t_inProbe = false;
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

// A hook made by an earlier try that failed later on is enabled again (its trampoline is kept)
bool hookAt(void* target, void* detour, void** orig) {
    const MH_STATUS made = MH_CreateHook(target, detour, orig);
    if (made != MH_OK && made != MH_ERROR_ALREADY_CREATED) return false;
    const MH_STATUS on = MH_EnableHook(target);
    return on == MH_OK || on == MH_ERROR_ENABLED;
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
    if (ok) vhLog("frame: the swap chain's Present is hooked");
    else if (g_hookFails++ < 3) vhLog("frame: could not hook the swap chain's Present (tried again in 5 s)");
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

// ---- for overlay.cpp
void frameInFrameSetting(bool on) { g_inFrame = on; }  // the hook goes in from the overlay's thread (frameInFrameNow)
bool frameInFrameNow() {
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
// shortcut: the probe's console side (see hkExecute): K -1 reads the counts, else sets the call to take the next frameshot after
std::string probeFrame(int k) {
    ensureHooks();  // the counts need the swap chain and the queue hooked; the first call starts them
    ThreadCalls* best = nullptr;
    std::string s;
    for (auto& t : g_tc) {
        if (!t.tid.load()) continue;
        s += " thread " + std::to_string(t.tid.load()) + ": " + std::to_string(t.last.load()) + " calls;";
        if (!best || t.last.load() > best->last.load()) best = &t;
    }
    if (k >= 0 && best) g_probeThread = best->tid.load(), g_probeCall = k, g_probeMark = true;
    return s.empty() ? " no direct-queue ExecuteCommandLists seen" : s;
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
