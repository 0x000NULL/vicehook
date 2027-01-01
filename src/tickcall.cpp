// The tick taken from a call inside PLAYER_PED_ID instead of from its first bytes (B82), so another mod that checks,
// hooks or restores those bytes works beside ViceHook, whichever comes first. And from the same call inside
// IS_THREAD_EXIT_REQUESTED (B107).
//
// The game's handler (build 1.0.2.1 game+0x4504480) takes the player table's lock, copies the player's entity to the
// result and lets the lock go:
//   +00 push rsi; push rdi; push rbx; sub rsp, 30h
//   +07 cmp dword [rcx+10h], 0; mov rsi, rcx; js +47    (argc below 0: the game asks for the handler's id)
//   +10 lea rdi, [the lock]; mov rcx, rdi
//   +1A call lock                                       <- this call goes to our page
//   +1F lea rbx, [rsp+20h]; mov rcx, rbx; call fetch; vmovups xmm0, [rbx]; mov rax, [rsi+8]; ...; jmp unlock
//   +47 mov rax, [rsi]; mov rcx, the id; mov [rax], rcx; jmp +10
// Every way through the handler makes that call once. There rsi is the NativeContext, the stack is aligned, and nothing
// reads a volatile register after it but the lock, which reads rcx. About 14,500 other places call the lock, so the
// call is changed and never the lock.
//
// IS_THREAD_EXIT_REQUESTED (game+0x4460600) is built the same way, with two pushes, sub rsp, 28h and the call at +19:
// it takes the scripts' lock, asks a function of its own, writes the answer and lets the lock go.
//
// Our page near the game holds three things:
//   the stub the call goes to: the tick with rcx = rsi, then the lock, with rcx and rsi as they came
//   a copy of the handler from the game's file, for plugins' own PLAYER_PED_ID calls and for ViceHook's own of the other:
//     no hook of ours or of another mod is on it, so such a call never starts a tick, on any thread
//   the unwind data of both, so a crash under the tick still gets a whole call stack
// The page is never given back: a thread, or another mod's hook, may still be on its way into it.
#include "tickcall.h"

#include "callpatch.h"
#include "core.h"

#include <windows.h>
#include <atomic>
#include <cstring>

namespace {

constexpr size_t kMostLen = kTickCallLen;
// PLAYER_PED_ID; the four places are filled in per build (lea, call lock, call fetch, jmp unlock)
constexpr uint8_t kPedShape[] = {
    0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xCE, 0x78, 0x37,
    0x48, 0x8D, 0x3D, 0,    0,    0,    0,    0x48, 0x89, 0xF9, 0xE8, 0,    0,    0,    0,    0x48,
    0x8D, 0x5C, 0x24, 0x20, 0x48, 0x89, 0xD9, 0xE8, 0,    0,    0,    0,    0xC5, 0xF8, 0x10, 0x03,
    0x48, 0x8B, 0x46, 0x08, 0x48, 0x89, 0xF9, 0xC5, 0xF8, 0x11, 0x00, 0x48, 0x83, 0xC4, 0x30, 0x5B,
    0x5F, 0x5E, 0xE9, 0,    0,    0,    0,    0x48, 0x8B, 0x06, 0x48, 0xB9, 0x77, 0x8A, 0x9D, 0xF6,
    0x1F, 0xF1, 0x71, 0x64, 0x48, 0x89, 0x08, 0xEB, 0xB7};
// IS_THREAD_EXIT_REQUESTED; the same four
constexpr uint8_t kExitShape[] = {
    0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xCE, 0x78, 0x2C, 0x48,
    0x8D, 0x3D, 0,    0,    0,    0,    0x48, 0x89, 0xF9, 0xE8, 0,    0,    0,    0,    0xE8, 0,
    0,    0,    0,    0x48, 0x8B, 0x4E, 0x08, 0x0F, 0xB6, 0xC0, 0x48, 0x89, 0x01, 0x48, 0x89, 0xF9,
    0x48, 0x83, 0xC4, 0x28, 0x5F, 0x5E, 0xE9, 0,    0,    0,    0,    0x48, 0x8B, 0x06, 0x48, 0xB9,
    0xEA, 0x09, 0xB1, 0x61, 0x41, 0x04, 0xF8, 0x1C, 0x48, 0x89, 0x08, 0xEB, 0xC2};
static_assert(sizeof(kPedShape) == kTickCallLen && sizeof(kExitShape) == kExitCallLen && kExitCallLen <= kMostLen);

struct Shape {
    const uint8_t* bytes;
    size_t len, call;
    size_t first;       // another mod's jump may be on these: up to 14 bytes, whole instructions
    size_t rel[4];      // each one counts from the end of its own 4 bytes
    uint8_t unwind[12];
};
constexpr Shape kShapes[2] = {
    {kPedShape, sizeof(kPedShape), 0x1A, 0x0E, {0x13, 0x1B, 0x28, 0x43},
     {1, 7, 4, 0, 7, 0x52, 3, 0x30, 2, 0x70, 1, 0x60}},  // alloc 30h, push rbx, push rdi, push rsi
    {kExitShape, sizeof(kExitShape), 0x19, 0x0D, {0x12, 0x1A, 0x1F, 0x37},
     {1, 6, 3, 0, 6, 0x42, 2, 0x70, 1, 0x60, 0, 0}}};    // alloc 28h, push rdi, push rsi

constexpr size_t kBody = 0x10, kRet = 0x38, kCopy = 0x40, kEntryTo = 0x100, kTickTo = 0x108, kNextTo = 0x110, kUnwind1 = 0x120,
                 kUnwind2 = 0x130, kTable = 0x140;

// Who may change a call. No thread waits for another: the state says whose turn it is. An undo that comes while the
// start is still in setCall only asks for it, and the start takes the call back out when its own setCall is done.
enum { kOut, kStarting, kIn, kUndoAsked, kUndoing };
struct Place {  // one for each native
    uint8_t* page;  // the stub's page
    uint8_t* call;  // the call it is for
    void* next;     // the lock
    std::atomic<int> state{kOut};
    bool spent;     // another mod may still come through this page: the next start takes a new one

    void qword(size_t at, const void* v) {  // aligned: a thread in the stub reads the old one or the new one
        InterlockedExchangePointer(reinterpret_cast<void* volatile*>(page + at), const_cast<void*>(v));
    }
    void ticksOff() {  // on our own page only
        qword(kTickTo, page + kRet);  // a thread already in the stub: our DLL may be about to go
        qword(kEntryTo, next);        // a thread, or another mod that kept our address, goes straight on
    }
};
Place g_places[2];

bool rel32(uint8_t* at, const uint8_t* to) {
    const int64_t rel = to - (at + 4);
    const int32_t r32 = static_cast<int32_t>(rel);
    memcpy(at, &r32, 4);
    return rel == r32;
}

const char* makePage(Place& at, const Shape& s, uint8_t* handler, const uint8_t* file, void (*tick)(NativeContext*)) {
    uint8_t* p = stubNear(handler);
    if (!p) return "no free memory near the game's code";
    const uint8_t entry[6] = {0xFF, 0x25, kEntryTo - 6, 0, 0, 0};  // jmp [entry]: the body, or straight on
    memcpy(p, entry, 6);
    const uint8_t body[] = {
        0x48, 0x83, 0xEC, 0x28,                                              // sub rsp, 28h
        0x48, 0x89, 0x4C, 0x24, 0x20,                                        // mov [rsp+20h], rcx
        0x48, 0x89, 0xF1,                                                    // mov rcx, rsi
        0xFF, 0x15, static_cast<uint8_t>(kTickTo - (kBody + 18)), 0, 0, 0,   // call [tick]
        0x48, 0x8B, 0x4C, 0x24, 0x20,                                        // mov rcx, [rsp+20h]
        0x48, 0x83, 0xC4, 0x28,                                              // add rsp, 28h
        0xFF, 0x25, static_cast<uint8_t>(kNextTo - (kBody + 33)), 0, 0, 0};  // jmp [next]
    static_assert(sizeof(body) == 33 && kBody + sizeof(body) <= kRet && kRet < kCopy && kCopy + kMostLen <= kEntryTo);
    static_assert(kEntryTo - 6 < 256 && kTickTo - (kBody + 18) < 256 && kNextTo - (kBody + 33) < 256);
    memcpy(p + kBody, body, sizeof(body));
    p[kRet] = 0xC3;  // the tick once it is undone

    uint8_t* copy = p + kCopy;
    memcpy(copy, file, s.len);
    bool reach = true;
    for (size_t r : s.rel) {
        int32_t rel;
        memcpy(&rel, file + r, 4);
        reach = rel32(copy + r, handler + r + 4 + rel) && reach;
    }
    if (!reach) return VirtualFree(p, 0, MEM_RELEASE), "the memory found is too far from the game's code";

    const uint8_t u1[] = {1, 4, 1, 0, 4, 0x42, 0, 0};  // version 1, 4-byte prolog: alloc 28h
    memcpy(p + kUnwind1, u1, sizeof(u1));
    memcpy(p + kUnwind2, s.unwind, sizeof(s.unwind));
    auto* t = reinterpret_cast<RUNTIME_FUNCTION*>(p + kTable);
    t[0].BeginAddress = kBody, t[0].EndAddress = kBody + sizeof(body), t[0].UnwindData = kUnwind1;
    t[1].BeginAddress = kCopy, t[1].EndAddress = kCopy + static_cast<DWORD>(s.len), t[1].UnwindData = kUnwind2;
    RtlAddFunctionTable(t, 2, reinterpret_cast<DWORD64>(p));

    at.page = p, at.spent = false;
    at.qword(kTickTo, reinterpret_cast<const void*>(tick));
    FlushInstructionCache(GetCurrentProcess(), p, 0x1000);
    return nullptr;
}

}  // namespace

const char* tickCallStart(uint8_t* handler, const uint8_t* file, const uint8_t* base, size_t size,
                          void (*tick)(NativeContext*), bool on, Handler* own, TickNative native) {
    Place& p = g_places[native];
    const Shape& s = kShapes[native];
    const size_t kLen = s.len;
    if (p.state != kOut) return "it is in already";
    if (!file) return "the game's file couldn't be read";
    const size_t rva = handler - base;
    if (handler < base || rva + kLen > size) return "the function isn't in the game's image";
    uint8_t shape[kMostLen];
    memcpy(shape, s.bytes, kLen);
    for (size_t at : s.rel) {
        int32_t rel;
        memcpy(&rel, file + at, 4);
        memcpy(shape + at, &rel, 4);
        const int64_t to = static_cast<int64_t>(rva + at + 4) + rel;
        if (to < 0 || to >= static_cast<int64_t>(size)) return "the function isn't the one we know (in the game's file)";
    }
    if (memcmp(file, shape, kLen) != 0) return "the function isn't the one we know (in the game's file)";
    // in memory the first bytes may be another mod's jump; the rest has to be the file's, the call included
    uint8_t* call = handler + s.call;
    if (memcmp(call, shape + s.call, 5) != 0) return "another program changed the call itself";
    if (memcmp(handler + s.first, shape + s.first, kLen - s.first) != 0) return "another program changed the function around the call";
    uint8_t* next = callTarget(call);

    if (!p.page || p.spent || p.call != call)
        if (const char* why = makePage(p, s, handler, file, tick)) return why;
    p.call = call, p.next = next;
    *own = reinterpret_cast<Handler>(p.page + kCopy);
    p.qword(kNextTo, next);
    p.qword(kTickTo, reinterpret_cast<const void*>(tick));
    p.qword(kEntryTo, p.page + kBody);
    if (!on) return nullptr;
    p.state = kStarting;  // first: a tick may come through the call before setCall is back, and may have to undo it
    if (!setCall(call, next, p.page)) {
        p.qword(kEntryTo, next);
        // undone meanwhile: no reason to give, or the caller would put the old hook in
        return p.state.exchange(kOut) == kUndoAsked ? nullptr : "the call couldn't be changed";
    }
    int was = kStarting;
    if (p.state.compare_exchange_strong(was, kIn)) return nullptr;
    if (!setCall(call, p.page, next)) p.spent = true;  // undone meanwhile, and this thread is the one that takes it out
    p.state = kOut;
    return nullptr;
}

int tickCallUndo(TickNative native) {
    Place& p = g_places[native];
    int was = p.state;
    if (was == kStarting) {
        // Known limit: if our DLL is really unloaded while the start still runs, the start thread's own code is gone.
        // Nothing unloads us that early.
        p.ticksOff();  // before the ask: once it is asked, the start may be done with the page at any moment
        if (p.state.compare_exchange_strong(was, kUndoAsked)) return 3;
    }
    // the start got done in between, or was done before: this thread takes it out
    if (was != kIn || !p.state.compare_exchange_strong(was, kUndoing)) return 0;
    // The start's closing VirtualProtect can't fall between this setCall's opening one and its write: kIn is only set
    // once the start's whole setCall is done, and before that this function writes to our own page only.
    const bool back = setCall(p.call, p.page, p.next);
    p.ticksOff();
    if (!back) p.spent = true;
    p.state = kOut;  // last: a new start may write to the page from here on
    return back ? 1 : 2;
}

void tickCallGameBytes(const void* target, uint8_t* have, size_t size) {
    for (const Place& p : g_places) {
        if (p.state != kIn || callTarget(p.call) != p.page) continue;  // not in, or another mod changed it after us
        const int32_t rel = static_cast<int32_t>(static_cast<uint8_t*>(p.next) - (p.call + 5));
        const uintptr_t from = reinterpret_cast<uintptr_t>(p.call) + 1 - reinterpret_cast<uintptr_t>(target);
        for (size_t i = 0; i < sizeof(rel); i++)
            if (from + i < size) have[from + i] = reinterpret_cast<const uint8_t*>(&rel)[i];
    }
}
