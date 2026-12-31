// Story flow: the story is a graph of nodes run by game script (shared program 0x08D17348). Its runner applies node
// events on its tick: posting {node, kind 0, output port} completes an active node and fires that output, which is
// what a mission does when it ends. Above the runner sits the flow controller, which stops and starts the flow and
// runs the game's own flow jump (plan a path to target nodes and play it, over many frames). Layouts and offsets are
// for build 1.0.2.1 only; they come from decoding the script programs (story000_script.rpf) and the VM (notes in
// gta6-save-editor research/pso: findings/jumpcall.md and jumpruntime.md for the controller). Run in game on
// 2026-12-02 except "flow arm" ("flow jump" verified live on 2026-12-12 under VODKA 0.6.1, issue #20: jumping
// triggers real SARC0015 autosaves of the jumped chapter state, and jumping out of an active mission does not
// cleanly tear down the running mission script, so jump from free roam). "flow" reports before it acts.
//   flow                    status: program, runner, active node count
//   flow active [N]         the first N active node ids
//   flow finished [N]       the first N ids in the flow state's finished dictionary
//   flow node NODE          an active node's entry: its value object, the object's type, its first 8 qwords
//   flow post NODE PORT [KIND]   PostNodeEvent on the runner (refused unless NODE is active)
//   flow guid NODE          an active content node's content GUID and, for the chain to chapter 2, its name hash
//   flow pass NODE [CODE]   deliver content result CODE (default 0) to an active content node, as a mission end does
//                           (findings/resultcall.md), plus the Discovery bit and stats-bus messages of a pass
//   flow arm NODE... [code=N]   pass each node (as "flow pass") on the first frame it is active and waiting for its
//                           result while the runner ticks: before a mission that starts by itself can start
//   flow arm | flow arm clear   list / drop the armed nodes
//   flow ctl                the controller: busy byte, IsRunning, the flow API's current context
//   flow stop | flow start  StopFlow / StartFlow
//   flow jump NODE [NODE...] [flags=N] [restart=0|1] [timeout=FRAMES]   StopFlow, then the game's jump to those
//                           nodes (flags 30, restart 1, timeout 18000 by default); flowTick reports how it ended,
//                           with what the job waits on every 600 frames while it runs (findings/ticker.md, instance.md).
//                           Triggers real autosaves (back up saves first); jump from free roam, not mid-mission.
#define VICEHOOK_BUILDING
#include <windows.h>
#include <intrin.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <atomic>
#include <cstring>
#include <mutex>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "core.h"
#include "../sdk/inc/main.h"

uint64_t newArrayGuarded(uint32_t length, uint64_t elem);  // defined below, after the phone code that needs it

namespace {

constexpr uint32_t kLib = 0x08D17348;                     // shared runtime program (file 973ba46b8bfc304b)
constexpr uint32_t kRunnerType = 15749, kStateType = 19552, kProviderType = 14843;  // its type indexes
constexpr uint32_t kPostNodeEvent = 0x6E49F6;             // runner method PostNodeEvent(NodeEvent), code offset
// The engine's script_call, the VM's newobj helper and the GC heap globals (pointers to the 16 MB old / 2 MB young
// spaces) are found by pattern (patterns.cpp): flow is off without them.
constexpr uint64_t kYoungSize = 0x200000;                 // the VM's newobj helper takes [young, young+0x1FFFFF] as young
constexpr uint64_t kHeaderMask = 0x00FFFFFFFFFFFFFFull;   // object header: type record, high byte = GC bits
// Type record (0x88 bytes, re-vm/NOTES.md): +0x10 identity hash, +0x1C index in its program, +0x34 generic
// definition, +0x50 its program (the VM's callvirt resolver reads it so at 0x53F351E), +0x6C i32, negative when the
// VM substitutes another record (jumpruntime.md (c)).
constexpr uint32_t kRecHash = 0x10, kRecIndex = 0x1C, kRecGeneric = 0x34, kRecProgram = 0x50, kRecFlags = 0x6C;
constexpr uint32_t kDictionary = 0x8000004A;              // generic definition token of Dictionary`2 (NOTES.md)
constexpr uint32_t kRunnerContext = 8;                    // runner VM +0: the FlowContext (runner.md 1)
// Runner object +0x20: 1 while the runner ticks, 0 while the game holds it (seen live 2026-12-02: 0 for as long as a
// mission was in progress, events posted then were not applied; StartFlow put it back to 1). Its writer is not decoded.
constexpr uint32_t kRunnerTicking = 0x20;
constexpr uint32_t kActive = 0x18, kFinished = 0x20;      // FlowContext VM +16 / +24 dictionaries (runner.md 1)
// Flow controller 08d17348:T17881 (jumpcall.md 1, fields from its ctor f_6f7ad4): +8 flow API (T3830), +16 runner,
// +32 state store (17ca1d94:T3869 for the story), +56 busy while a jump runs, +57 and +58 two flags (VM +49, +50).
constexpr uint32_t kCtlType = 17881, kApiType = 3830, kStoryProgram = 0x17CA1D94, kStoreType = 3869;
constexpr uint32_t kCtlApi = 8, kCtlRunner = 16, kCtlStore = 32, kCtlBusy = 56;
constexpr uint32_t kApiContext = 56;                      // T3830 VM +48: current FlowContext (set by f_bbd88)
// Controller methods, vtable v4 / v5 / v6 / v12 of T17881 (jumpcall.md 1); argc 1 {controller} except Jump.
constexpr uint32_t kStartFlow = 0x38B381, kStopFlow = 0x38B3B8, kIsRunning = 0x38B3ED;
constexpr uint32_t kJump = 0x7BC90E;                      // Jump(controller, ISet<int>, flags, token, restart) -> Task
constexpr uint64_t kNoToken = 0;                          // CancellationToken.None is the cell 0 (jumpruntime.md (a))
// The target set, built as the objective-jump step does it (17ca1d94 f_1e0b26, jumpcall.md 5): type T8699 of the
// collections program 0xB6CB0CEB (an import of 08d17348), allocated with the VM's newobj helper.
constexpr uint32_t kCollections = 0xB6CB0CEB, kSetType = 8699;
constexpr uint64_t kSetTypeHash = 0xCA428A12394DDACCull;  // T8699's identity hash in its program file
constexpr uint32_t kComparer = 0x3426C;                   // f_3426c: a new EqualityComparer<int>, argc 0
constexpr uint32_t kSetAdd = 0x1EFC10;                    // T8699.v13 Add(set, int) -> bool
// The VM heap is the game TLS block +0x1470 (newobj's allocator reads it so at 0x5369279); its +0x3978 counts the
// collections (incremented before every one, 0x3E1B20D / 0x3E1B347, the only way into the young collection).
constexpr uint32_t kTlsHeap = 0x1470, kHeapCollections = 0x3978;
constexpr uint8_t kThreadDone = 2;  // thread state when script_call's function returned: only then it copies results
constexpr DWORD kNoResult = 1;      // scriptCall: the function did not return, so no result cells
constexpr DWORD kVmSuspect = 2;     // scriptCall: refused, an earlier script_call faulted
// What a running jump waits on (ticker.md 1, instance.md 2; read only, for flowTick's progress lines). The applier
// 08d17348:T3813: VM +0 RequiresUpdate (the native host task calls its Update each frame while it is 1), VM +32 the
// job (Update f_628E2A). The content-instance service T7817: VM +0 dirty, +16 store (T11823, VM +28 = loaded),
// +24 queue of lookups (count at its VM +16), +56 lookups in flight, +60 disposed (pump f_666138).
constexpr uint32_t kApplierType = 3813, kApplierRequiresUpdate = 8, kApplierJob = 40;
constexpr uint32_t kServiceType = 7817, kContentStoreType = 11823;
constexpr uint32_t kServiceDirty = 8, kServiceStore = 24, kServiceQueue = 32, kQueueCount = 24, kServiceInFlight = 64,
                   kServiceDisposed = 68, kStoreReady = 36;
constexpr uint64_t kReportEvery = 600;  // frames between flowTick's lines while a jump is busy
// A node's behaviour (resultcall.md 2): runner -> binder 08d17348:T20563 {+8 runner, +16 executor T12027} ->
// executor +0x28 (VM +32) Dictionary<int node, T1558 {+0 descriptor T15850 (+8 node id), +8 behaviour, ...}>.
constexpr uint32_t kBinderType = 20563, kExecutorType = 12027, kDescType = 15850, kDeferredType = 22700;
constexpr uint32_t kBinderRunner = 8, kBinderExecutor = 16, kExecBehaviours = 0x28, kDescNode = 8;
// Dictionary`2 as the VM's FindEntry reads it (x86 0x524F840): the entry's key offset is the u8 at dictionary +0x29,
// its value offset the u16 at +0x2C.
constexpr uint32_t kDictKeyAt = 0x29, kDictValueAt = 0x2C;
// A content node's behaviour 17ca1d94:T4883 (resultcall.md 2, object offsets): +0x08 node id, +0x10 the pending
// Deferred T22700 (its +0x10 = the executor's delegate that posts the port), +0x50 completion listeners, +0x58 the
// content GUID (16 bytes), +0x70 the node's data object (its class = the node type), +0x78 stored result (0 = none),
// +0x7E 1 while it listens for its content's result.
constexpr uint32_t kBehaviourType = 4883;
constexpr uint64_t kBehaviourHash = 0xC9B96DA99E566EC4ull;
constexpr uint32_t kBehNode = 0x08, kBehDeferred = 0x10, kBehListeners = 0x50, kBehGuid = 0x58, kBehData = 0x70,
                   kBehResult = 0x78, kBehListening = 0x7E, kDeferredSink = 0x10;
// The content's own result handler 17ca1d94 f_14823C(behaviour, T10152 {i32 code, a, b} in 2 cells), no result: content
// off, result stored, tokens, port post (queued like "flow post"), completion listeners (resultcall.md 1). Its call
// tree also runs code of gamemodes.story000 0x0E8E47D1, whose statics only the story thread has (resultcall.md 5).
constexpr uint32_t kResultHandler = 0x14823C, kStoryModes = 0x0E8E47D1;
// Node data class (17ca1d94 type index) -> node type and the highest result code its port switch takes (f_1478E4,
// resultcall.md 3). A higher code stores a result but posts no port: the node would stay active for good.
struct ContentType { uint32_t type, node; uint64_t maxCode; };
constexpr ContentType kContentTypes[] = {
    {1316, 0x35D4C724, 0}, {2293, 0x5CCD7730, 1}, {537, 0x16A2BA4B, 2}, {1430, 0x3A48571F, 3}, {4424, 0xB5DACFE6, 4}};
constexpr uint32_t kCompletedType = 1316, kCompleted = 0x362E5B2F;  // T1316 posts "completed" for code 0
constexpr uint32_t kOptionPorts[] = {0xBC3BAA01, 0xCE764E76, 0x35749C75, 0x46DD3F46, 0xF9C1A50C};  // option1..5
// What a pass writes beside the handler, done as the game's jump does (17ca1d94 f_124BBA, resultcall.md 4), C = the
// content name hash: Discovery F704(C, 7), stats bus B348(C), and one frame later D247(C, 1, 0).
constexpr uint64_t kDiscovery = 0xF7049FB4CE6EA969ull, kStatsPass = 0xB3482A05B38622A2ull,
                   kStatsResult = 0xD247C0815238CA93ull;

// Content name hash (= joaat of the mission id) of the story-chain nodes, from the content database
// (resultcall_check.py). shortcut: only the Lab Fees -> mtl_wake chain; read the content DB at run time (T13046.s0,
// not worked out) when other nodes need the Discovery / stats extras.
uint32_t contentName(uint32_t node) {
    static const uint32_t t[][2] = {
        {0xBE16EF50, 0x5AE70594}, {0x3A0F4AB6, 0xC8513199}, {0x8D1D5CB9, 0x21D03E4F}, {0x2BDCBCCF, 0x2F494854},
        {0xCF59487D, 0x617A1865}, {0x82F71C77, 0xE5A812FE}, {0x76020812, 0x7E930962}, {0x286E9662, 0x07560ABE},
        {0x018E507B, 0x3AA96629}, {0xEA7EAE22, 0xFE5BFE97}, {0xCD5BE500, 0xA4F1724D}, {0x9958F01A, 0x69342474},
        {0x8A13EAEB, 0x30F17E42}, {0xC0247E09, 0x10BE4C94}, {0x25012A4D, 0x420623AF}, {0xC86B8CD3, 0xBBBBEBF6},
        {0x57992DCC, 0xC943252B}, {0x9FD70CAD, 0x1A05C1AB}, {0x553AED00, 0xF59BC26A},
        {0xA03CE927, 0x3C9B93B4}};  // the last one: mtl_wake, the first chapter 2 mission (ch2entry.md)
    for (auto& e : t)
        if (e[0] == node) return e[1];
    return 0;
}

std::atomic<uint64_t> g_flowFrame{0};  // flowTick's calls: one a script tick
std::atomic<uint64_t> g_queries{0};    // VirtualQuery calls of readable (the self-test counts them)
// The regions VirtualQuery last called readable, per thread, kept for the frame: a read inside one asks Windows nothing.
// A heap walk's reads asked once per 4 KB page each (about a thousand kernel calls for one phone call, so 1.8 s for 229
// on a busy PC, second test PC, b41s1). A guard page is never kept, and a read that faults drops its region (the copy is always
// inside __try), so memory freed or protected within the frame is still refused.
struct ReadRegion { uint64_t base, end; };
thread_local ReadRegion t_regions[8];
thread_local int t_regionN = 0, t_regionNext = 0;
thread_local uint64_t t_regionFrame = ~0ull;
void regionForget(uint64_t p) {
    for (int i = 0; i < t_regionN; i++)
        if (p >= t_regions[i].base && p < t_regions[i].end) t_regions[i] = t_regions[--t_regionN], i--;
}
bool readable(uint64_t p, size_t n) {
    if (p < 0x10000 || p + n < p) return false;
    const uint64_t frame = g_flowFrame.load(std::memory_order_relaxed);
    if (t_regionFrame != frame) t_regionN = 0, t_regionFrame = frame;
    for (int i = 0; i < t_regionN; i++)
        if (p >= t_regions[i].base && p + n <= t_regions[i].end) return true;
    MEMORY_BASIC_INFORMATION mi;
    for (uint64_t q = p & ~0xFFFull; q < p + n;) {
        g_queries.fetch_add(1, std::memory_order_relaxed);
        if (!regionQuery(reinterpret_cast<void*>(q), &mi) || mi.State != MEM_COMMIT ||
            (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(mi.Protect & 0xEE))
            return false;
        const uint64_t base = reinterpret_cast<uint64_t>(mi.BaseAddress), end = base + mi.RegionSize;
        if (end <= q) return false;
        if (t_regionN < 8) t_regions[t_regionN++] = {base, end};
        else t_regions[t_regionNext++ % 8] = {base, end};
        q = end;
    }
    return true;
}

bool rd(uint64_t p, void* out, size_t n) {
    if (!readable(p, n)) return false;
    __try {
        memcpy(out, reinterpret_cast<void*>(p), n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        regionForget(p);
        return false;
    }
}

bool wr(uint64_t p, const void* v, size_t n) {
    if (!readable(p, n)) return false;
    __try {
        memcpy(reinterpret_cast<void*>(p), v, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        regionForget(p);
        return false;
    }
}

uint64_t q64(uint64_t p) { uint64_t v = 0; rd(p, &v, 8); return v; }
uint32_t q32(uint64_t p) { uint32_t v = 0; rd(p, &v, 4); return v; }
uint8_t q8(uint64_t p) { uint8_t v = 0; rd(p, &v, 1); return v; }

// The current script thread, as the VM keeps it: game TLS block + 0x1478 (the block from spawn.cpp's slot search).
uint64_t scriptThread(uint64_t* tls = nullptr) {
    uint64_t block = reinterpret_cast<uint64_t>(vhGameBlock()), th = block ? q64(block + 0x1478) : 0;
    if (!th || !readable(th + 0x20, 8)) return 0;
    if (tls) *tls = block;
    return th;
}

uint64_t wrapperOf(uint32_t id);                       // below, with the script access exports
uint64_t importEntry(uint64_t prog, uint32_t module);  // below

// The shared program, from the thread's root program's imports (24-byte entries: +0 program, +8 name hash).
uint64_t libProgram(uint64_t thread, bool strict) {
    uint64_t root = q64(thread + 0x20), tab = q64(root + 0x148);
    uint32_t n = q32(root + 0x144);
    for (uint32_t i = 0; tab && i < n && i < 512; i++)
        if (q32(tab + i * 24ull + 8) == kLib) return q64(tab + i * 24ull);
    if (strict) return 0;
    // The current thread doesn't import it: another running script's root program may (scriptList, wrapperOf)
    uint32_t ids[64];
    const int running = scriptList(ids, nullptr, 64);
    for (int i = 0; i < running && i < 64; i++)
        if (const uint64_t w = wrapperOf(ids[i]), e = w ? importEntry(q64(w + 0x270), kLib) : 0; e) return q64(e);
    return 0;
}

// Program NAME from PROG's imports, if the program found there carries that name hash itself.
uint64_t importOf(uint64_t prog, uint32_t name) {
    uint64_t tab = q64(prog + 0x148);
    for (uint32_t i = 0, n = q32(prog + 0x144); tab && i < n && i < 512; i++)
        if (q32(tab + i * 24ull + 8) == name) {
            uint64_t p = q64(tab + i * 24ull);
            return q32(p + 0x10) == name ? p : 0;
        }
    return 0;
}

uint64_t typeRecord(uint64_t prog, uint32_t t) {
    uint64_t types = q64(prog + 0x30);
    return types ? types + 0x88ull * t : 0;
}

bool is(uint64_t obj, uint64_t rec) { return obj && (q64(obj) & kHeaderMask) == rec; }

// "PROGRAM:T<index>" of an object's type when its record is where its own program says, else "".
std::string typeOf(uint64_t obj) {
    uint64_t rec = q64(obj) & kHeaderMask, prog = q64(rec + kRecProgram);
    uint32_t idx = q32(rec + kRecIndex);
    if (!rec || typeRecord(prog, idx) != rec) return "";
    char b[32];
    snprintf(b, sizeof(b), "%08X:T%u", q32(prog + 0x10), idx);
    return b;
}

// A Dictionary`2 by its type: a resolvable record whose generic definition is Dictionary`2.
bool dictionary(uint64_t d) { return !typeOf(d).empty() && q32((q64(d) & kHeaderMask) + kRecGeneric) == kDictionary; }

// Long-lived objects the heap scan collects by header, each checked where it is used.
constexpr uint32_t kScanned[] = {kCtlType, kBinderType, kServiceType, kApplierType};
enum { kCtls, kBinders, kServices, kAppliers, kScanCount };

struct Flow {
    uint64_t thread = 0, tls = 0, prog = 0, runner = 0, state = 0;  // tls: the game TLS block of thread
    uint64_t rec[3] = {};                               // runner, state, provider
    std::vector<std::pair<uint64_t, uint64_t>> found;  // every {runner, state}: more than one flow can run at once
    std::vector<uint64_t> objs[kScanCount];            // objects with the header of kScanned[i], not yet checked
    std::string why;
};

// fn(address, header) for every 8-byte word of each GC heap's committed read-write regions (the spaces grow in
// chunks), at most 1 GB in all. An allocation both spaces point into is walked once (B41: it was walked twice).
// fn(address, header, words, left) also gets the region's copy from that word on (LEFT words), to read an object's
// fields without a read of the game's memory each (B41: the read state search took 0.3 s that way).
template <typename F>
void scanHeaps(F&& fn) {
    static std::vector<uint64_t> buf;
    uint64_t budget = 1ull << 30;
    void* walked = nullptr;
    for (EnginePattern g : {P_OLD_SPACE, P_YOUNG_SPACE}) {
        uint64_t p = q64(reinterpret_cast<uint64_t>(pattern(g).at));  // 0 when not found: the space is skipped
        MEMORY_BASIC_INFORMATION mi;
        if (!p || !regionQuery(reinterpret_cast<void*>(p), &mi)) continue;
        if (mi.AllocationBase == walked) {
            if (static bool told; !std::exchange(told, true)) vhLog("scanHeaps: both GC spaces are in one allocation (0x%p), walked once", walked);
            continue;
        }
        void* alloc = walked = mi.AllocationBase;
        for (uint64_t q = reinterpret_cast<uint64_t>(alloc);
             regionQuery(reinterpret_cast<void*>(q), &mi) && mi.AllocationBase == alloc && budget;
             q += mi.RegionSize) {
            if (mi.State != MEM_COMMIT || !(mi.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE))) continue;
            uint64_t lo = q, n = std::min<uint64_t>(mi.RegionSize, budget);
            budget -= n;
            buf.resize(n / 8);
            if (!rd(lo, buf.data(), n)) continue;
            if constexpr (std::is_invocable_v<F&, uint64_t, uint64_t, const uint64_t*, size_t>)
                for (size_t i = 0; i < buf.size(); i++) fn(lo + i * 8, buf[i] & kHeaderMask, buf.data() + i, buf.size() - i);
            else
                for (size_t i = 0; i < buf.size(); i++) fn(lo + i * 8, buf[i] & kHeaderMask);
        }
    }
}

// Scans the heaps for an object of the runner type whose state and provider check out.
Flow findFlow() {
    Flow f;
    if (!storyLayoutKnown()) return f.why = "flow does not know this game build's programs", f;  // their layout
    if (std::string off = patternNeed({P_SCRIPT_CALL, P_OLD_SPACE, P_YOUNG_SPACE}); !off.empty())
        return f.why = "flow is " + off, f;
    f.thread = scriptThread(&f.tls);
    if (!f.thread) return f.why = "no script thread here", f;
    f.prog = libProgram(f.thread, false);
    if (!f.prog) {
        char b[160];
        snprintf(b, sizeof(b), "program 0x08D17348 not found from script thread 0x%llX (root program 0x%llX, name 0x%08X)",
                 static_cast<unsigned long long>(f.thread), static_cast<unsigned long long>(q64(f.thread + 0x20)),
                 q32(q64(f.thread + 0x20) + 0x10));
        return f.why = b, f;
    }
    f.rec[0] = typeRecord(f.prog, kRunnerType), f.rec[1] = typeRecord(f.prog, kStateType);
    f.rec[2] = typeRecord(f.prog, kProviderType);
    uint64_t scan[kScanCount];
    for (int k = 0; k < kScanCount; k++) scan[k] = typeRecord(f.prog, kScanned[k]);
    scanHeaps([&](uint64_t obj, uint64_t h) {
        for (int k = 0; k < kScanCount; k++)
            if (scan[k] && h == scan[k] && std::find(f.objs[k].begin(), f.objs[k].end(), obj) == f.objs[k].end())
                f.objs[k].push_back(obj);
        if (h != f.rec[0]) return;
        uint64_t st = q64(obj + 8);
        if (is(st, f.rec[1]) && is(q64(st + 0x10), f.rec[2]) &&
            std::find_if(f.found.begin(), f.found.end(), [&](auto& x) { return x.first == obj; }) == f.found.end())
            f.found.push_back({obj, st});
    });
    if (f.found.empty()) return f.why = "no runner object in the script heaps", f;
    return f;
}

// A dictionary of the flow state, {+0x10 entries array, +0x18 count, +0x24 free count}; the array keeps its element
// size at +0x10 and data from +0x28; an entry is {i32 hash, i32 next, i32 key, ...}, with the ActiveNode* at +16 in
// the active nodes' dictionary.
struct Active { uint32_t node; uint64_t value; };
std::vector<Active> entries(uint64_t dict) {
    std::vector<Active> out;
    uint64_t arr = q64(dict + 0x10);
    int32_t count = static_cast<int32_t>(q32(dict + 0x18));
    uint32_t esz = q32(arr + 0x10);
    if (!dict || !arr || count <= 0 || count > 100000 || esz < 16 || esz > 64) return out;
    for (int32_t i = 0; i < count; i++) {
        uint64_t e = arr + 0x28 + static_cast<uint64_t>(i) * esz;
        if (static_cast<int32_t>(q32(e)) < 0) continue;  // a free slot
        out.push_back({q32(e + 8), esz >= 24 ? q64(e + 16) : 0});
    }
    return out;
}
std::vector<Active> activeNodes(const Flow& f) { return entries(q64(f.state + kActive)); }

struct FnRef { uint32_t offset, pad; uint64_t program; };
using ScriptCallFn = void (*)(void*, FnRef*, uint32_t, const uint64_t*, uint64_t*, uint32_t);
using NewObjFn = void (*)(uint64_t* out, uint64_t rec);

// script_call runs the VM only while the thread's state byte (+0x10) is 1. This runs inside a game script's own
// native call, so the byte is put back afterwards for the script that is mid-run. script_call copies retc result
// cells to ret only when the function returned (state 2 after the run, 0x3DE206B); the run loop writes state 2 on
// every normal return whatever retc is (0x3DE7D62), so this says kNoResult when it did not.
// A fault inside script_call leaves the VM thread's frame, stack top, call depth (+0x48 / +0x50 / +0x60 / +0x90) and
// TLS+0x1478 as they were mid-call (restored only on its normal return, 0x3DE1FE2..0x3DE205B); that can't be undone
// from here, so only the state byte is put back and every later call is refused (g_vmSuspect). A function that did
// not return (a native changed the state, 0x3DE6E6D) leaves its frame pushed the same way.
bool g_vmSuspect = false;
DWORD g_lastFunctionCall = 0;  // scriptFunctionCall's scriptCall result, for the flow's messages
DWORD scriptCall(uint64_t thread, FnRef* fn, uint32_t argc, const uint64_t* args, uint64_t* ret = nullptr,
                 uint32_t retc = 0) {
    if (g_vmSuspect) return kVmSuspect;
    uint64_t own[4] = {};
    volatile bool saved = false;  // volatile: read in __except after a fault
    volatile uint8_t was = 0;
    __try {
        auto state = reinterpret_cast<uint8_t*>(thread + 0x10);
        was = *state;
        saved = true;
        *state = 1;
        reinterpret_cast<ScriptCallFn>(pattern(P_SCRIPT_CALL).at)(reinterpret_cast<void*>(thread), fn, argc, args,
                                                                  ret ? ret : own, ret ? retc : 0);
        uint8_t done = *state;
        *state = was;
        if (done == kThreadDone) return 0;
        g_vmSuspect = true;
        vhLog("flow: script_call did not return (state %u): the script thread is suspect, every later flow call is "
              "refused", done);
        return kNoResult;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        DWORD x = GetExceptionCode();
        if (saved) {
            uint8_t w = was;
            wr(thread + 0x10, &w, 1);
            g_vmSuspect = true;
            vhLog("flow: script_call faulted 0x%08X: the script thread is suspect, every later flow call is refused", x);
        }
        return x;
    }
}

// A new object of the type REC, made the way the VM's newobj does; 0 if the helper faulted, which may leave the heap
// half-updated, so every later VM call is refused then.
uint64_t newObj(uint64_t rec) {
    uint64_t out = 0;
    __try {
        reinterpret_cast<NewObjFn>(pattern(P_NEWOBJ).at)(&out, rec);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_vmSuspect = true;
        vhLog("flow: newobj faulted 0x%08X: the script thread is suspect, every later flow call is refused",
              GetExceptionCode());
        return 0;
    }
    return out;
}

// A native that faults after taking the natives' lock leaves it held, and the game's next native would hang. So it is
// given back here, as callNative does.
DWORD runHandler(void* h, NativeContext* c) {
    const uint32_t held = nativeLockHeld();
    DWORD code = 0;
    __try {
        reinterpret_cast<Handler>(h)(c);
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        code = GetExceptionCode();
    }
    if (const int n = nativeLockReleaseTo(held)) vhLog("flow: a native faulted holding the natives' lock: given back (%d)", n);
    return code;
}
// Set for the rest of the session once the native that moves the money or gives the award faulted itself: how far it got
// is not known, so no more are sent.
bool g_grantFaulted, g_removeFaulted;

std::string hex(uint64_t v) {
    char b[24];
    snprintf(b, sizeof(b), "0x%llX", static_cast<unsigned long long>(v));
    return b;
}

// base 16 for node ids: the listings print them without 0x, and base 0 would read such a token as octal or decimal.
bool num(const std::string& s, uint64_t& out, int base = 0) {
    char* end = nullptr;
    out = strtoull(s.c_str(), &end, base);
    return end && !*end && !s.empty();
}

// A native by id through its bound handler, under SEH: flowTick runs outside the plugin fibers, where vh::invoke
// refuses. "" when it returned, else why not.
std::string native(uint64_t id, std::vector<uint64_t> args) {
    void* h = nativeHandler(id);
    if (!h) return "native " + hex(id) + " is not in this build";
    uint64_t ret[4] = {};
    NativeContext c{args.data(), ret, static_cast<int32_t>(args.size()), 4};
    vhLog("flow: native %016llX, %zu args", static_cast<unsigned long long>(id), args.size());
    DWORD x = runHandler(h, &c);
    return x ? "native " + hex(id) + " faulted " + hex(x) : "";
}

// Calls the script function at OFF in PROG, with retc result cells in *ret if given (retc 0: only whether it
// returned); "" when it ran and returned, else why not.
std::string call(uint64_t thread, uint64_t prog, uint32_t off, std::vector<uint64_t> args, uint64_t* ret = nullptr,
                 uint32_t retc = 1) {
    vhLog("flow: calling 0x%X in %08X, %zu args", off, q32(prog + 0x10), args.size());
    DWORD x = 0;
    if (thread == scriptThread()) {  // the flow's calls go through the export (B19); its result code for the messages
        scriptFunctionCall(q32(prog + 0x10), off, args.data(), static_cast<int>(args.size()), ret, ret ? static_cast<int>(retc) : 0);
        x = g_lastFunctionCall;
    } else {
        FnRef fn{off, 0, prog};
        x = scriptCall(thread, &fn, static_cast<uint32_t>(args.size()), args.data(), ret, ret ? retc : 0);
    }
    vhLog("flow: 0x%X -> %s, result 0x%llX", off, x ? "failed" : "ok", static_cast<unsigned long long>(ret ? *ret : 0));
    if (!x) return "";
    if (x == kVmSuspect) return "refused: an earlier script call faulted, the script thread is suspect (reload the game)";
    return "script function " + hex(off) +
           (x == kNoResult ? " did not return: the script thread is suspect (reload the game)" : " faulted " + hex(x));
}

// IsRunning: "true", "false", or why it couldn't be read.
std::string running(uint64_t thread, uint64_t prog, uint64_t ctl) {
    uint64_t r = 0;
    std::string e = call(thread, prog, kIsRunning, {ctl}, &r);
    return !e.empty() ? e : static_cast<uint8_t>(r) ? "true" : "false";
}

// The controller passes: its own type, the given runner at +16, the API type at +8, the story's state store at +32.
// The store's program comes from its type record; it is checked by its name hash and by where the record sits.
bool ctlOk(uint64_t prog, uint64_t ctl, uint64_t runner) {
    uint64_t srec = q64(q64(ctl + kCtlStore)) & kHeaderMask, story = q64(srec + kRecProgram);
    return q32(prog + 0x10) == kLib && is(ctl, typeRecord(prog, kCtlType)) && q64(ctl + kCtlRunner) == runner &&
           is(runner, typeRecord(prog, kRunnerType)) && is(q64(ctl + kCtlApi), typeRecord(prog, kApiType)) &&
           srec && q32(story + 0x10) == kStoryProgram && srec == typeRecord(story, kStoreType);
}

// A jump in progress, watched by flowTick. The controller and runner are long-lived objects found by the heap scan,
// re-checked by their headers on every frame; no pointer to the target set or the returned task is kept.
struct PendingJump {
    bool on;
    uint64_t prog, ctl, runner, ctxBefore;
    size_t activeBefore;
    uint64_t timeout, polls, applier, service, restart;
} g_jump;

using Lines = std::vector<std::pair<std::string, bool>>;

// The applier's and the content-instance service's state, each re-checked by its header first. No manual tick and
// no fade (ticker.md 3, instance.md 5): the game's native host task calls the applier's Update every frame, and
// without a fade each content lookup waits for the next update of the service instead of completing at once.
// Open: who updates that service each frame is not pinned, and the fade-out / fade-in natives are not identified;
// these lines show which of the two a stalled jump waits on.
std::string jobState(uint64_t prog, uint64_t applier, uint64_t service) {
    std::string s = is(applier, typeRecord(prog, kApplierType))
                        ? "applier RequiresUpdate " + std::to_string(q8(applier + kApplierRequiresUpdate)) + " job " +
                              hex(q64(applier + kApplierJob))
                        : "applier not found";
    if (!is(service, typeRecord(prog, kServiceType))) return s + "; content service not found";
    uint64_t store = q64(service + kServiceStore);
    return s + "; content service dirty " + std::to_string(q8(service + kServiceDirty)) + " queued " +
           std::to_string(static_cast<int32_t>(q32(q64(service + kServiceQueue) + kQueueCount))) + " in flight " +
           std::to_string(static_cast<int32_t>(q32(service + kServiceInFlight))) + " disposed " +
           std::to_string(q8(service + kServiceDisposed)) + " store loaded " +
           (is(store, typeRecord(prog, kContentStoreType)) ? std::to_string(q8(store + kStoreReady)) : "?");
}

// The thread's root program imports the story programs (17ca1d94 and gamemodes.story000): only the story thread has
// their statics, which the jump's and the result handler's call trees use (resultcall.md 5, ticker.md 3).
std::string storyThread(const Flow& f) {
    uint64_t root = q64(f.thread + 0x20);
    if (importOf(root, kStoryProgram) && importOf(root, kStoryModes)) return "";
    char b[160];
    snprintf(b, sizeof(b), "the current script thread (root program %08X) doesn't import 17CA1D94 and 0E8E47D1: not "
             "the story thread, refused", q32(root + 0x10));
    return b;
}

// StopFlow, the target set, Jump: all inside this one call, so the raw pointers to the new set and comparer never
// outlive this frame. Anything failing after StopFlow calls StartFlow again.
void startJump(const Flow& f, uint64_t ctl, const std::vector<uint64_t>& ids, uint64_t flags, uint64_t restart,
               uint64_t timeout, Lines& out) {
    auto say = [&](const std::string& s, bool ok) {
        out.push_back({s, ok});
        vhLog("flow jump: %s", s.c_str());
    };
    if (std::string off = patternNeed({P_NEWOBJ}); !off.empty()) return say("jump is " + off, false);
    // The set's program, as 08d17348 imports it; the thread's root program must import the same one.
    uint64_t coll = importOf(f.prog, kCollections), rec = typeRecord(coll, kSetType);
    if (!coll || importOf(q64(f.thread + 0x20), kCollections) != coll || q64(rec + kRecHash) != kSetTypeHash)
        return say("program 0xB6CB0CEB or its set type T8699 is not where expected: refused", false);
    if (static_cast<int32_t>(q32(rec + kRecFlags)) < 0)
        return say("the VM substitutes another type for the set type (record +0x6C < 0): refused", false);
    if (q8(ctl + kCtlBusy)) return say("the controller is busy (a jump is running): refused", false);
    if (std::string e = storyThread(f); !e.empty()) return say(e, false);
    // The comparer, then the set, are held only here, where the GC can't see them: a collection would free or move
    // them, so every step that can allocate is followed by a look at the heap's collection count.
    uint64_t collections = q64(f.tls + kTlsHeap) + kHeapCollections;
    if (!readable(collections, 8)) return say("the VM heap's collection count is not readable: refused", false);
    uint64_t applier = f.objs[kAppliers].empty() ? 0 : f.objs[kAppliers][0];
    uint64_t service = f.objs[kServices].size() == 1 ? f.objs[kServices][0] : 0;
    uint64_t store = q64(service + kServiceStore);
    // A store that isn't loaded holds every content lookup queued: the job would stall, controller busy, flow stopped
    // (instance.md 4).
    if (is(service, typeRecord(f.prog, kServiceType)) && is(store, typeRecord(f.prog, kContentStoreType)) &&
        !q8(store + kStoreReady))
        return say("the content store is not loaded: the jump would stall at its first content item; refused", false);
    // shortcut: the first applier / the only service found by the heap scan, not the ones the controller reaches (a
    // stale one is possible; read only), upgrade once that path is decoded.
    say("before: " + jobState(f.prog, applier, service) + " (" + std::to_string(f.objs[kAppliers].size()) +
            " appliers, " + std::to_string(f.objs[kServices].size()) + " content services found; shown: applier " +
            hex(applier) + ", service " + hex(service) + ")",
        true);
    uint64_t ctxBefore = q64(f.runner + kRunnerContext);
    size_t before = activeNodes(f).size();
    auto fail = [&](const std::string& why) {
        std::string e = call(f.thread, f.prog, kStartFlow, {ctl});
        say(why + "; StartFlow " + (e.empty() ? "called, IsRunning " + running(f.thread, f.prog, ctl) : "failed: " + e),
            false);
    };
    say("StopFlow", true);
    std::string e = call(f.thread, f.prog, kStopFlow, {ctl}), r;
    if (!e.empty()) return fail("StopFlow: " + e);
    if ((r = running(f.thread, f.prog, ctl)) != "false") return fail("IsRunning is " + r + " after StopFlow");
    uint64_t cmp = 0;
    if (!(e = call(f.thread, coll, kComparer, {}, &cmp)).empty()) return fail("comparer: " + e);
    const uint64_t gc0 = q64(collections);
    const std::string gcRan = "a garbage collection ran while the set was built (the comparer or set may have moved)";
    if (typeOf(cmp).empty()) return fail("the comparer " + hex(cmp) + " has no valid type");
    uint64_t cmpHeader = q64(cmp) & kHeaderMask, young = q64(reinterpret_cast<uint64_t>(pattern(P_YOUNG_SPACE).at));
    vhLog("flow jump: comparer %s %s, allocating the set", hex(cmp).c_str(), typeOf(cmp).c_str());
    uint64_t set = newObj(rec);
    // A fresh object is young; an old one would need the card mark the VM's own reference stores make.
    if (!is(set, rec) || set < young || set - young >= kYoungSize) return fail("allocating the set gave " + hex(set));
    if (q64(collections) != gc0) return fail(gcRan);
    // The fields as f_1e0b26 0x1E0BD6..0x1E0BFE sets them: VM +16 comparer, +4 = 0, +0 = 0, +8 = -1, +12 = 0.
    int32_t zero = 0, minus1 = -1;
    if (!wr(set + 24, &cmp, 8) || !wr(set + 12, &zero, 4) || !wr(set + 8, &zero, 4) || !wr(set + 16, &minus1, 4) ||
        !wr(set + 20, &zero, 4))
        return fail("writing the set's fields failed");
    for (uint64_t id : ids) {
        uint64_t added = 0;
        if (!(e = call(f.thread, coll, kSetAdd, {set, id}, &added)).empty()) return fail("Add " + hex(id) + ": " + e);
        if (q64(collections) != gc0) return fail(gcRan);  // the set moved under Add: the next Add must not run on it
    }
    // shortcut: a collection started on another OS thread after the last count and before Jump copies its arguments
    // would go unseen (not known whether the VM collects while a script is in a native); upgrade to a VM-visible slot
    // if a live jump ever fails oddly after "Jump: set".
    if (!is(set, rec) || q64(set + 24) != cmp || (q64(cmp) & kHeaderMask) != cmpHeader)
        return fail("the set or its comparer changed while it was built (a GC?)");
    say("Jump: set " + hex(set) + " with " + std::to_string(ids.size()) + " ids, flags " + std::to_string(flags) +
            ", restart " + std::to_string(restart) + " (triggers real autosaves; jump from free roam)",
        true);
    uint64_t task = 0;
    if (!(e = call(f.thread, f.prog, kJump, {ctl, set, flags, kNoToken, restart}, &task)).empty())
        return fail("Jump: " + e);
    g_jump = {true, f.prog, ctl, f.runner, ctxBefore, before, timeout, 0, applier, service, restart};
    say("Jump returned task " + hex(task) + ", busy " + std::to_string(q8(ctl + kCtlBusy)) +
            ": the outcome is reported when busy clears (watching up to " + std::to_string(timeout) + " frames)",
        true);
}

// An active content node's behaviour and node type; beh 0 or type null with why when it isn't one.
struct Content {
    uint64_t beh = 0, story = 0;
    const ContentType* type = nullptr;
    std::string why;
};
Content contentOf(const Flow& f, uint32_t node) {
    Content c;
    uint64_t exec = 0;
    int binders = 0;
    for (uint64_t b : f.objs[kBinders])
        if (q64(b + kBinderRunner) == f.runner && is(q64(b + kBinderExecutor), typeRecord(f.prog, kExecutorType)))
            exec = q64(b + kBinderExecutor), binders++;
    if (binders != 1)
        return c.why = std::to_string(binders) + " binders (08D17348:T20563) of this runner check out, need 1", c;
    uint64_t d = q64(exec + kExecBehaviours), arr = q64(d + 0x10);
    int32_t count = static_cast<int32_t>(q32(d + 0x18));
    uint32_t esz = q32(arr + 0x10), ko = q8(d + kDictKeyAt), vo = q32(d + kDictValueAt) & 0xFFFF;
    if (!dictionary(d) || !arr || count <= 0 || count > 100000 || esz > 128 || ko < 8 || vo < ko + 4 || vo + 16 > esz)
        return c.why = "the executor's node dictionary " + hex(d) + " does not look as expected (count " +
                       std::to_string(count) + ", entry size " + std::to_string(esz) + ", key at +" +
                       std::to_string(ko) + ", value at +" + std::to_string(vo) + ")",
               c;
    for (int32_t i = 0; i < count && !c.beh; i++) {
        uint64_t e = arr + 0x28 + static_cast<uint64_t>(i) * esz, desc = q64(e + vo);
        if (static_cast<int32_t>(q32(e)) < 0 || q32(e + ko) != node) continue;  // a free slot, another node
        if (!is(desc, typeRecord(f.prog, kDescType)) || q32(desc + kDescNode) != node)
            return c.why = "the executor's entry for this node has no matching descriptor", c;
        c.beh = q64(e + vo + 8);
    }
    if (!c.beh) return c.why = "the executor has no behaviour for this node", c;
    uint64_t rec = q64(c.beh) & kHeaderMask;
    c.story = q64(rec + kRecProgram);
    if (q32(c.story + 0x10) != kStoryProgram || typeRecord(c.story, kBehaviourType) != rec ||
        q64(rec + kRecHash) != kBehaviourHash)
        return c.why = "not a content node: its behaviour " + hex(c.beh) + " is " + typeOf(c.beh), c.beh = 0, c;
    for (auto& t : kContentTypes)
        if (is(q64(c.beh + kBehData), typeRecord(c.story, t.type))) c.type = &t;
    if (!c.type)
        c.why = "a content node of a type that takes no result (data " + typeOf(q64(c.beh + kBehData)) + ")";
    return c;
}

// "content GUID <32 hex digits, memory = file order> name <hash> type <node type> ..." of a content behaviour.
std::string describe(const Content& c, uint32_t node) {
    uint8_t g[16] = {};
    rd(c.beh + kBehGuid, g, sizeof(g));
    std::string s = "node " + hex(node) + "  content GUID ";
    for (uint8_t x : g) {
        char b[4];
        snprintf(b, sizeof(b), "%02X", x);
        s += b;
    }
    uint32_t name = contentName(node);
    s += name ? "  name " + hex(name) : "  name unknown (only the chain to chapter 2 is known)";
    if (c.type) s += "  type " + hex(c.type->node) + " (codes 0.." + std::to_string(c.type->maxCode) + ")";
    return s + "  behaviour " + hex(c.beh) + "  result " + std::to_string(q32(c.beh + kBehResult)) + "  listening " +
           std::to_string(q8(c.beh + kBehListening)) + "  deferred " + hex(q64(c.beh + kBehDeferred));
}

// Content name hashes owed the stats-bus result D247 one frame after B348; true once a tick has passed.
std::vector<std::pair<uint32_t, bool>> g_stats;

// "flow pass": the content's own result handler on the node's behaviour, then the Discovery / stats extras. Every
// check comes first; nothing is changed when one fails.
// A pass on a running mission would switch its content off under its script; a mission in progress holds the
// runner (+0x20 = 0), and every caller refuses then.
void passResult(const Flow& f, uint32_t node, uint64_t code, Lines& out) {
    auto say = [&](const std::string& s, bool ok) {
        out.push_back({s, ok});
        vhLog("flow pass: %s", s.c_str());
    };
    Content c = contentOf(f, node);
    if (!c.beh) return say(c.why + ": refused, nothing done", false);
    say(describe(c, node), true);
    if (!c.type) return say(c.why + ": refused, nothing done", false);
    if (code > c.type->maxCode)
        return say("code " + std::to_string(code) + " is not valid for a " + hex(c.type->node) +
                       " node: it would store a result and post no port; refused, nothing done", false);
    uint64_t def = q64(c.beh + kBehDeferred);
    if (q32(c.beh + kBehNode) != node || q32(c.beh + kBehResult) || q8(c.beh + kBehListening) != 1 ||
        !(q64(c.beh + kBehGuid) | q64(c.beh + kBehGuid + 8)))
        return say("the behaviour is not waiting for a result (node, result, listening or GUID): refused, nothing done",
                   false);
    if (!is(def, typeRecord(f.prog, kDeferredType)) || !q64(def + kDeferredSink))
        return say("no pending Deferred with a subscriber: the port would not be posted; refused, nothing done", false);
    if (std::string e = storyThread(f); !e.empty()) return say(e + ", nothing done", false);
    if (importOf(q64(f.thread + 0x20), kStoryProgram) != c.story)
        return say("the behaviour's program is not the 17CA1D94 this thread imports: refused, nothing done", false);
    uint32_t port = c.type->type == kCompletedType ? kCompleted : kOptionPorts[code];
    bool listeners = q64(c.beh + kBehListeners) != 0;
    say("calling the result handler 0x14823C with code " + std::to_string(code) + " (port " + hex(port) + ")", true);
    // T10152 {code, a 0, b 1}, the mission framework's default event (resultcall.md 1); only code is read. Nothing
    // read before the call is used after it: the VM allocates inside it.
    uint64_t returned = 0;
    std::string e = call(f.thread, c.story, kResultHandler, {c.beh, code, 1}, &returned, 0);
    if (!e.empty())
        return say(e + ": how far it got is unknown; check with flow guid / flow active (no extras sent)", false);
    say("the handler returned. By its code it switched the content off (if it was on), stored result " +
            std::to_string(code + 1) + ", added the result tokens and queued port " + hex(port) +
            " (applied on the runner's next tick: check with flow active); completion listeners: " +
            (listeners ? "called (ScriptGameCompletion is written only if the content record is found; check the next "
                         "save)"
                       : "none on this behaviour"),
        true);
    uint32_t name = contentName(node);
    if (!name) return say("not sent: Discovery bit and stats-bus messages (the content name hash is unknown)", false);
    std::string d = native(kDiscovery, {name, 7}), s = native(kStatsPass, {name});
    if (s.empty()) g_stats.push_back({name, false});
    say("Discovery F704(" + hex(name) + ", 7) " + (d.empty() ? "sent" : d) + "; stats bus B348 " +
            (s.empty() ? "sent, D247(" + hex(name) + ", 1, 0) follows next frame" : s + ", so no D247"),
        d.empty() && s.empty());
}

// "flow arm": nodes to pass the moment they can be, checked on every frame by flowTick. The flow found when arming
// is kept (runner, state, the scanned binders and controllers) and re-checked by its headers each frame, so no heap
// scan runs per frame; the thread is the current one. Not kept across a load: arm again after loading a save.
struct Armed { uint32_t node; uint64_t code; };
std::vector<Armed> g_armed;
Flow g_armFlow;

// The kept flow, still valid for this frame (thread = the current one), or why not.
std::string armFlowNow() {
    Flow& f = g_armFlow;
    if (q32(f.prog + 0x10) != kLib || !is(f.runner, f.rec[0])) return "the runner moved or is gone";
    f.state = q64(f.runner + 8);
    if (!is(f.state, f.rec[1])) return "the runner's state no longer checks out";
    f.thread = scriptThread(&f.tls);
    return "";
}

// One frame of "flow arm": passes each armed node that is active, listening, with a subscribed Deferred, while the
// runner ticks, no jump is watched and the controller is idle; waits otherwise. Runs on the story thread only.
void armTick() {
    if (g_armed.empty()) return;
    auto say = [](const std::string& s) {
        consolePrint("flow arm: " + s);
        vhLog("flow arm: %s", s.c_str());
    };
    if (g_vmSuspect) return g_armed.clear(), say("an earlier script call faulted: every armed node dropped");
    if (std::string e = armFlowNow(); !e.empty()) return g_armed.clear(), say(e + ": every armed node dropped");
    Flow& f = g_armFlow;
    if (g_jump.on || !f.thread || !libProgram(f.thread, true) || !storyThread(f).empty() ||
        !q8(f.runner + kRunnerTicking))
        return;  // not now: try again next frame
    for (uint64_t c : f.objs[kCtls])
        if (ctlOk(f.prog, c, f.runner) && q8(c + kCtlBusy)) return;
    std::vector<Active> act = activeNodes(f);
    for (auto it = g_armed.begin(); it != g_armed.end();) {
        uint32_t node = it->node;
        if (std::none_of(act.begin(), act.end(), [&](const Active& x) { return x.node == node; })) {
            ++it;
            continue;
        }
        Content c = contentOf(f, node);
        if (!c.beh || !c.type || it->code > c.type->maxCode) {  // active, but this pass can never be given
            say("node " + hex(node) + ": " + (c.type ? "code " + std::to_string(it->code) + " is not valid for it" : c.why) +
                    ": disarmed");
            it = g_armed.erase(it);
            continue;
        }
        uint64_t def = q64(c.beh + kBehDeferred);
        if (q32(c.beh + kBehResult) || q8(c.beh + kBehListening) != 1 ||
            !is(def, typeRecord(f.prog, kDeferredType)) || !q64(def + kDeferredSink)) {
            ++it;  // active, but not waiting for its result yet
            continue;
        }
        Lines out;
        passResult(f, node, it->code, out);
        for (auto& l : out) consolePrint("flow arm: " + l.first);
        it = g_armed.erase(it);
        if (g_vmSuspect) return;
    }
}

// For the SDK's state exports: the runner the console uses (the one with the most active nodes) and, when CTL is
// asked for, its controller on a thread that may call it. "" or why not.
std::string storyFlow(Flow& f, uint64_t* ctl) {
    f = findFlow();
    size_t best = 0;
    for (auto& [obj, st] : f.found) {
        size_t n = entries(q64(st + kActive)).size();
        if (!f.runner || n > best) f.runner = obj, f.state = st, best = n;
    }
    if (!f.runner) return f.why;
    if (!ctl) return "";
    for (uint64_t c : f.objs[kCtls])
        if (!*ctl && ctlOk(f.prog, c, f.runner)) *ctl = c;
    if (!*ctl) return "no flow controller (08d17348:T17881) of this runner checks out";
    if (!libProgram(f.thread, true)) return "the current script thread doesn't run the story program; try again";
    return g_vmSuspect ? "refused: an earlier script call faulted, the script thread is suspect" : "";
}

// IsRunning as 1 or 0, -1 when the call failed. No log lines, unlike running(): plugins ask this over and over.
int isRunning(const Flow& f, uint64_t ctl) {
    FnRef fn{kIsRunning, 0, f.prog};
    uint64_t r = 0;
    return scriptCall(f.thread, &fn, 1, &ctl, &r, 1) ? -1 : static_cast<uint8_t>(r) ? 1 : 0;
}

// Logs why an export failed when the reason is not the one it gave last ("" = it worked). True when it failed.
bool exportFailed(std::string& last, const char* fn, const std::string& why) {
    if (why != last && !why.empty()) vhLog("%s: %s", fn, why.c_str());
    last = why;
    return !why.empty();
}

// ---- Phone apps (phoneAppAdd) -----------------------------------------------
// The home screen's tiles are a list the cellphone script builds each time the phone opens, in a field of the
// UiHomeScreenApp object, and announces to the UI with _0x635B9DBEC306DF1D(address of a field), once per field it
// sets. Measured in game on Xbox Series 1.0.2.1 (the method is the one FruitBasket documents for the PS5 build):
//   list  {type, data, u32 count, u32 version}
//   data  {.., u32 length at +8, .., elements from +0x28}, room for 16
//   box   {type, tile}                       one per element
//   tile  {type, u32 app id, u32 label, u64 icon, flags}   icon = name64 of the tiled texture's name
// A tile of our own is one more tile and box, made with the VM's newobj and put at the end once the script has added
// its last one (SETTINGS): the UI then draws it and gives it focus like the others, and ITEM_FOCUSED on the CELLPHONE
// channel carries its id. The game names and launches only the apps of its own table: an unknown id has no name
// pill and LaunchFocusedApp opens nothing.
constexpr uint64_t kFieldChanged = 0x635B9DBEC306DF1Dull;
constexpr uint32_t kSettingsApp = 0xA4FEB6F7;  // joaat("settings")
// The game's home screen shows 4 tiles a row and 6 rows and does not scroll: a tile after the 24th is in the list and takes
// focus but is off the phone's screen (measured in game, the 15th and 16th of 16 added tiles). The game puts 10 of its own.
// phoneScrollStart (pause.cpp) makes it scroll, and the bound stays: on each change of focus the game collects the CELLPHONE
// channel's UI objects in a list of 32 on its stack and never checks the count, so a home screen of 46 tiles crashed it.
// Other parts of the phone may use some of the 32. 24 tiles is the most that was played with.
constexpr uint32_t kPhoneVisible = 24;
constexpr int kMaxPhoneApps = 14;  // what fits beside the game's 10; the list's own room is 16, so more tiles get a bigger array
constexpr uint32_t kPhoneQuiet = 20000;  // notices with a tile added and no list seen before the log says so
struct PhoneApp { uint32_t id; uint64_t icon; int shown; bool badge, badgeNew; };  // badgeNew: still to be put on the open phone's tile
// A watcher runs on the game thread whose script made the call, beside the script thread: g_phoneMx holds all of the
// below but the two atomics. The watcher only tries the lock (a second notice meanwhile is let pass).
std::mutex g_phoneMx;
PhoneApp g_phoneApps[kMaxPhoneApps];
std::atomic<int> g_phoneAppN{0};
uint64_t g_phoneField = 0;           // where the list was last found: the field's object is new for each phone open
std::atomic<uint64_t> g_phoneAnnounce{0};  // a field to announce again from flowTick (no natives inside a watcher)
// The badge of a tile on the open phone (phoneAppBadge): while one waits, the watcher looks for the list, by its type and one of
// our ids, and writes and announces the badge right there. A collection moves the objects, and one runs nearly every frame, so
// the place a list was found at is no good to a later tick (measured in game: a badge that waited for flowTick was never written).
constexpr uint32_t kBadgeCell = 0x18;       // the badge's byte in a tile: the first of its flags word
constexpr uint64_t kBadgeWaitMs = 60000;    // then the next open shows it: its tile is made with the badge
uint64_t g_phoneListRec = 0, g_phoneGcAt = 0, g_phoneGc = 0;  // the list's type, the collection count's address, the count
uint64_t g_phoneGcStand = 0;                // selftest: a count's address, used when there is no VM heap
std::atomic<uint64_t> g_badgeUntil{0};      // a badge (or a redraw) waits until this tick, 0 when none does
int g_badgeWrites = 0, g_badgeFound = 0;    // written on an open phone; lists found while one waited
bool g_badgeRedraw = false;                 // flow phonebadge list: still to do
int g_badgeRedraws = 0;                     // done
bool g_phoneBuilding = false;        // a list not yet ending in SETTINGS was seen: this open's list is a new one
bool g_phoneSaid = false;
uint32_t g_phoneNotices = 0;         // since the first tile was added, while no list has been seen

// Reading the phone for plugins (phoneHomeApps, phoneFocusedApp, the phone_select event): the same watcher also keeps the ids
// of the list it finds, and a second one watches the UI's event poll for the CELLPHONE channel's ITEM_FOCUSED and ITEM_SELECTED.
constexpr uint64_t kPollEvent = 0x0D8086C86FDC8EFCull;  // the UI's "next event" poll: (channel, &{event, param}) -> got one
constexpr uint32_t kCellphoneChannel = 0xC44A10D7, kItemFocused = 0x984750E7, kItemSelected = 0xB841988C;
constexpr int kHomeMax = 64;
std::atomic<bool> g_phoneRead{false};
std::atomic<uint32_t> g_homeGen{0};  // changes when the home list is rebuilt or one of its tiles changes
uint64_t g_homeSig = 0;
uint32_t g_homeIds[kHomeMax], g_homeFlags[kHomeMax];  // the game's tiles of the list last seen and their flags words, under g_phoneMx
int g_homeN = 0;
std::atomic<uint32_t> g_phoneFocus{0}, g_phoneRawFocus{0}, g_phoneSelectOn{0}, g_phoneSelect{0};  // focus: the last home tile; raw: the last item of any screen
std::atomic<bool> g_phoneSelectNew{false}, g_phoneSelectHome{false};

// The home screen's reminders card (B41, build 1.0.2.1, second test PC, b41h1-b41h3): the word after the app list's field is a list
// (E435BF6C:T723 {type, data, u32 count}) of nodes (E435BF6C:T2061, +8 the item), each item a 17CA1D94:T4641 {+8 its
// source: a thread, a social account or a news id; +0x10 its title's text label; +0x20 its action's text label; +0x30 a
// name64 for its kind}. The game builds them each time the phone opens and drops them when it closes, so the watcher
// copies the values while it holds the list's field; nothing here is read again later.
constexpr int kReminderMax = 32;
constexpr uint64_t kReminderText = 0x3656CF6A2E116706ull, kReminderSocial = 0x7F9823C73700F193ull;  // the kinds' name64s seen
VhPhoneReminder g_reminders[kReminderMax];  // the copy, under g_phoneMx
int g_reminderN = 0;
bool remindersCopy(uint64_t field);
// OWNFROM is the place after the game's SETTINGS tile, where ours start (0: no SETTINGS yet). A tile with one of our ids before
// it is the game's own. OURS: one of ours is in the list.
struct PhoneList { uint64_t list, data, lastTile, boxType, countCell; uint32_t count, cap, lastId, ownFrom; bool ours; uint32_t ids[kHomeMax], flags[kHomeMax]; };
bool heapPtr(uint64_t v) { return v > 0x10000 && !(v & 7) && !(v >> 47); }

// Whether the tile at place I of S, with this ID, is one that ViceHook added. Under g_phoneMx.
bool ownTile(const PhoneList& s, uint32_t i, uint32_t id) {
    if (!s.ownFrom || i < s.ownFrom) return false;
    for (int a = 0; a < g_phoneAppN; a++)
        if (g_phoneApps[a].id == id) return true;
    return false;
}

// Whether LIST reads as the app list: every element a box of one type holding a tile of one type.
bool phoneList(uint64_t list, PhoneList& s) {
    uint64_t l[3], d[2], box[2], tile[4], tileType = 0;
    if (!heapPtr(list) || !rd(list, l, sizeof(l)) || !heapPtr(l[1]) || !rd(l[1], d, sizeof(d))) return false;
    uint32_t count = static_cast<uint32_t>(l[2]), cap = static_cast<uint32_t>(d[1]);
    if (count < 1 || cap > 64 || count > cap) return false;
    s = {list, l[1], 0, 0, l[2], count, cap, 0, 0, false};
    for (uint32_t i = 0; i < count; i++) {
        if (!rd(l[1] + 0x28 + 8ull * i, box, 8) || !heapPtr(box[0]) || !rd(box[0], box, sizeof(box)) || !heapPtr(box[1]) ||
            !rd(box[1], tile, sizeof(tile)))
            return false;
        if (i && ((box[0] & kHeaderMask) != s.boxType || (tile[0] & kHeaderMask) != tileType)) return false;
        s.boxType = box[0] & kHeaderMask, tileType = tile[0] & kHeaderMask, s.lastTile = box[1];
        s.lastId = static_cast<uint32_t>(tile[1]);
        if (i < kHomeMax) s.ids[i] = s.lastId, s.flags[i] = static_cast<uint32_t>(tile[3]);
        s.ours |= ownTile(s, i, s.lastId);
        if (!s.ownFrom && s.lastId == kSettingsApp) s.ownFrom = i + 1;
    }
    return true;
}

bool typeIsRec(uint64_t rec, uint32_t prog, uint32_t idx) { return rec && q32(rec + kRecIndex) == idx && q32(q64(rec + kRecProgram) + 0x10) == prog; }
// The reminders card's items, copied from the list beside FIELD when every part reads as expected; the copy is kept as it
// was otherwise. Under g_phoneMx, from the watcher, while the field is the live home object's.
bool remindersCopy(uint64_t field) {
    const uint64_t list = q64(field + 8);
    uint64_t hdr[3];
    if (!heapPtr(list) || !rd(list, hdr, sizeof(hdr)) || !typeIsRec(hdr[0] & kHeaderMask, 0xE435BF6C, 723) || !heapPtr(hdr[1])) return false;
    const uint32_t n = static_cast<uint32_t>(hdr[2]);
    if (n > kReminderMax || n > q32(hdr[1] + 8)) return false;
    VhPhoneReminder r[kReminderMax] = {};
    for (uint32_t k = 0; k < n; k++) {
        const uint64_t node = q64(hdr[1] + 0x28 + 8ull * k), item = heapPtr(node) ? q64(node + 8) : 0;
        uint32_t w[14];
        if (!heapPtr(node) || !typeIsRec(q64(node) & kHeaderMask, 0xE435BF6C, 2061) || !heapPtr(item) || !rd(item, w, sizeof(w)) ||
            !typeIsRec(q64(item) & kHeaderMask, kStoryProgram, 4641))
            return false;
        const uint64_t kind = w[12] | static_cast<uint64_t>(w[13]) << 32;
        r[k] = {w[2], w[4], w[8], kind == kReminderText ? VH_REMINDER_TEXT : kind == kReminderSocial ? VH_REMINDER_SOCIAL : kind == 0 ? VH_REMINDER_NEWS : 0};
    }
    std::copy(r, r + n, g_reminders);
    if (n != static_cast<uint32_t>(g_reminderN)) vhLog("phone: the reminders card holds %u", n);
    g_reminderN = static_cast<int>(n);
    return true;
}

void phoneSay(const char* why) {
    if (!g_phoneSaid) vhLog("phone apps: %s (logged once)", why);
    g_phoneSaid = true;
}

// The watcher's own cost with perf_log, logged every 10 s; both under g_phoneMx.
PerfStat g_phonePerf;
double g_phonePerfSince = 0;
struct PhonePerf {
    double t0;
    ~PhonePerf() {
        if (t0 == 0) return;
        const double t = perfMs();
        g_phonePerf.add(t - t0);
        if (g_phonePerfSince == 0) g_phonePerfSince = t0;
        if (t - g_phonePerfSince < 10000) return;
        vhLog("perf: phone apps watcher, %.0f s: %ld notices looked at, %.2f ms in all, avg %.4f ms, max %.3f",
              (t - g_phonePerfSince) / 1000.0, g_phonePerf.n, g_phonePerf.sum, g_phonePerf.avg(), g_phonePerf.max);
        g_phonePerf = PerfStat();
        g_phonePerfSince = t;
    }
};

// The UI's event poll: when it hands the phone script an event of the CELLPHONE channel, ITEM_FOCUSED carries the id of the
// tile that has focus and ITEM_SELECTED says one was chosen (flowTick makes the phone_select event of it).
void phonePoll(uint64_t, const uint64_t* args, int argc, const uint64_t* ret) {
    uint64_t cell[2];
    if (argc < 2 || !ret || !(ret[0] & 0xFF) || static_cast<uint32_t>(args[0]) != kCellphoneChannel || !rd(args[1], cell, sizeof(cell))) return;
    const uint32_t event = static_cast<uint32_t>(cell[0]), param = static_cast<uint32_t>(cell[1]);
    if (event == kItemFocused) {
        // The phone opens in the screen it was left in, and the items of its other screens (a message thread) come here too:
        // only a tile of the home list (the game's or a plugin's) counts as the focused app.
        bool tile = false;
        {
            std::lock_guard<std::mutex> lock(g_phoneMx);
            for (int i = 0; i < g_homeN; i++) tile |= g_homeIds[i] == param;
            for (int a = 0; a < g_phoneAppN; a++) tile |= g_phoneApps[a].id == param;
        }
        g_phoneRawFocus = param;
        if (tile) g_phoneFocus = param;
    } else if (event == kItemSelected) {
        g_phoneSelectOn = g_phoneFocus.load(), g_phoneSelect = param;
        g_phoneSelectHome = g_phoneRawFocus.load() == g_phoneFocus.load();  // the last item focused was a home tile
        g_phoneSelectNew = true;
    }
}

// Puts the badges that wait on the tiles of list S, which was just found; CELLS gets the address of each badge written, to
// announce. Under g_phoneMx.
void phoneBadgesWrite(const PhoneList& s, std::vector<uint64_t>& cells) {
    if (!g_badgeUntil.load(std::memory_order_relaxed) || !g_phoneGcAt || q64(g_phoneGcAt) != g_phoneGc) return;
    const uint32_t n = std::min<uint32_t>(s.count, kHomeMax);
    for (int a = 0; a < g_phoneAppN; a++) {
        PhoneApp& p = g_phoneApps[a];
        if (!p.badgeNew || !s.ownFrom) continue;  // no SETTINGS: a list still being built, or another one
        const uint32_t i = static_cast<uint32_t>(std::find(s.ids + s.ownFrom, s.ids + n, p.id) - s.ids);
        if (i == n) {  // not on this phone: the next open makes its tile with the badge
            p.badgeNew = false;
            continue;
        }
        const uint64_t tile = q64(q64(s.data + 0x28 + 8ull * i) + 8);
        const uint8_t on = static_cast<uint8_t>((s.flags[i] & 0xFE) | (p.badge ? 1 : 0));
        if (q32(tile + 8) != p.id || !wr(tile + kBadgeCell, &on, 1) || q64(g_phoneGcAt) != g_phoneGc) continue;
        p.badgeNew = false, g_badgeWrites++;
        cells.push_back(tile + kBadgeCell);
    }
    if (g_badgeRedraw && s.ours) {  // the list's version goes up as when a tile is added, so the UI reads all of it again
        const uint64_t counted = s.countCell + (1ull << 32);
        if (wr(s.list + 16, &counted, 8)) cells.push_back(g_phoneField), g_badgeRedraw = false, g_badgeRedraws++;
    }
}
// flowTick: stops the looking once no badge waits, or after kBadgeWaitMs.
void phoneBadgesSettle() {
    if (!g_badgeUntil.load(std::memory_order_relaxed)) return;
    std::lock_guard<std::mutex> lock(g_phoneMx);
    bool waits = g_badgeRedraw;
    for (int a = 0; a < g_phoneAppN; a++) waits |= g_phoneApps[a].badgeNew;
    if (!waits || GetTickCount64() > g_badgeUntil) g_badgeUntil = 0, g_badgeRedraw = false;
}
// Tells the UI a field was set, as the game's scripts do after each.
void phoneAnnounce(uint64_t cell) {
    uint64_t ret[4] = {};
    NativeContext c{&cell, ret, 1, 4};
    if (void* h = nativeHandler(kFieldChanged)) runHandler(h, &c);
}

// After each "field changed" notice of a game script: find the list next to the announced cell, and when it is
// complete and has none of ours, add ours. Any check that fails leaves the game's memory as it was. CELLS: see phoneBadgesWrite.
void phoneLook(const uint64_t* args, int argc, std::vector<uint64_t>& cells) {
    if ((!g_phoneAppN.load(std::memory_order_relaxed) && !g_phoneRead.load(std::memory_order_relaxed)) || argc < 1 || !heapPtr(args[0])) return;
    std::unique_lock<std::mutex> lock(g_phoneMx, std::try_to_lock);
    if (!lock.owns_lock() || !(g_phoneAppN || g_phoneRead)) return;
    PhonePerf perf{g_perfLog.load(std::memory_order_relaxed) ? perfMs() : 0};
    const uint64_t youngAt = reinterpret_cast<uint64_t>(pattern(P_YOUNG_SPACE).at);
    uint64_t around[65], field = 0, young = q64(youngAt);
    auto isYoung = [&](uint64_t p) { return p >= young && p - young < kYoungSize; };
    PhoneList s{};
    // The script announces every field of the UI's objects here, many times a second: only a cell that points into
    // the young space is looked at (a list being built is young), so most notices cost the read of AROUND and three
    // small ones.
    // The collection count is read before the search: one that changes meanwhile may leave FIELD in a dead copy.
    const uint64_t block = reinterpret_cast<uint64_t>(vhGameBlock()), collections = block ? q64(block + kTlsHeap) + kHeapCollections : g_phoneGcStand;
    const uint64_t gc = q64(collections);
    const bool waits = g_badgeUntil.load(std::memory_order_relaxed) && g_phoneField && g_phoneListRec;
    auto isOurs = [&](uint64_t p) { return waits && heapPtr(p) && (q64(p) & kHeaderMask) == g_phoneListRec && phoneList(p, s) && s.ours; };
    if (rd(args[0] - 0x100, around, sizeof(around)))
        for (int i = 0; i < 65 && !field; i++)
            if ((isYoung(around[i]) && phoneList(around[i], s)) || isOurs(around[i])) field = args[0] - 0x100 + 8ull * i;
    if (field && g_phoneField && field != g_phoneField && q64(g_phoneGcAt) == g_phoneGc && q64(g_phoneField) == s.list) field = g_phoneField;
    if (!field) {
        if (!g_phoneField && ++g_phoneNotices == kPhoneQuiet)
            phoneSay("no app list seen yet in 20000 UI notices: the phone was not opened, or its list is not as expected");
        return;
    }
    if (waits) g_badgeFound++;
    g_phoneField = field, g_phoneListRec = q64(s.list) & kHeaderMask, g_phoneGcAt = collections, g_phoneGc = q64(collections) == gc ? gc : ~0ull;
    remindersCopy(field);
    g_homeN = 0;  // the game's tiles: not the ones a plugin added
    for (uint32_t i = 0; i < s.count && i < kHomeMax; i++) {
        if (!ownTile(s, i, s.ids[i])) g_homeFlags[g_homeN] = s.flags[i], g_homeIds[g_homeN++] = s.ids[i];
    }
    uint64_t sig = 1469598103934665603ull ^ s.list;  // the list's object and its tiles: a new list or a changed tile makes a new generation
    for (int i = 0; i < g_homeN; i++) sig = (sig ^ g_homeIds[i] ^ (static_cast<uint64_t>(g_homeFlags[i]) << 32)) * 1099511628211ull;
    if (sig != g_homeSig) g_homeSig = sig, g_homeGen++;
    if (!g_phoneAppN) return;  // only reading: nothing to add
    phoneBadgesWrite(s, cells);
    if (s.lastId != kSettingsApp) g_phoneBuilding = true;
    if (!g_phoneBuilding || s.ours || s.lastId != kSettingsApp) return;
    g_phoneBuilding = false;
    uint64_t last[4];
    if (g_vmSuspect || !rd(s.lastTile, last, sizeof(last))) return;
    const uint64_t tileType = last[0] & kHeaderMask;
    // The new tile and box are held only here until they are in the list: a collection would free or move them, so
    // nothing is written when the heap's collection count changed while they were made (as flowJump does).
    if (!block || !readable(collections, 8)) return phoneSay("the VM heap's collection count is not readable, nothing added");
    int added = 0;
    const uint32_t room = s.count < kPhoneVisible ? kPhoneVisible - s.count : 0;  // tiles the home screen can take
    const int put = static_cast<int>(std::min<uint32_t>(room, static_cast<uint32_t>(g_phoneAppN)));
    if (put < g_phoneAppN && !g_phoneSaid) phoneSay("the home screen holds 24 tiles, so tiles of a plugin after them are left out");
    const uint32_t wanted = s.count + static_cast<uint32_t>(put);  // the list's length when our tiles are in
    for (int a = 0; a < put; a++) {
        const uint64_t gc0 = q64(collections);
        uint64_t tile = newObj(tileType), box = tile ? newObj(s.boxType) : 0;
        // No room for all of ours: a bigger array for the list's data, made now with the tile and box so one check of
        // the collection count covers all three. Its element is the box's type; the checks below accept it only when
        // it is made the way the game made the old one.
        uint64_t arr = (box && !a && wanted > s.cap) ? newArrayGuarded(wanted, s.boxType) : 0;
        young = q64(youngAt);
        if (tile && box && q64(collections) != gc0) {  // the field's young object may have moved too: the next open tries
            phoneSay("a garbage collection ran while a tile was made, nothing added this time");
            break;
        }
        // The allocations may have collected and moved things: read the list again through the field. Plain stores
        // are right only while everything written to is young (an old object would need the VM's card mark).
        PhoneList t{};
        if (arr) {  // the new data: made as the old one was, then the box pointers moved over and the list pointed at it
            uint64_t oldHead[5], newHead[5];
            bool ok = isYoung(arr) && q32(arr + 8) == wanted && phoneList(q64(field), t) && t.count == s.count && t.data != arr &&
                      rd(t.data, oldHead, sizeof(oldHead)) && rd(arr, newHead, sizeof(newHead)) &&
                      (oldHead[0] & kHeaderMask) == (newHead[0] & kHeaderMask) && oldHead[2] == newHead[2] && oldHead[3] == newHead[3] &&
                      oldHead[4] == newHead[4];
            for (uint32_t i = 0; ok && i < t.count; i++) {
                const uint64_t b = q64(t.data + 0x28 + 8ull * i);
                ok = wr(arr + 0x28 + 8ull * i, &b, 8);
            }
            for (uint32_t i = t.count; ok && i < wanted; i++) ok = q64(arr + 0x28 + 8ull * i) == 0;
            if (ok && q64(collections) == gc0 && wr(t.list + 8, &arr, 8)) {
                vhLog("phone apps: the list's array is now %u long (was %u)", wanted, t.cap);
            } else {
                vhLog("phone apps: the bigger array was not as expected (length %u, header %llX against %llX, words %llX %llX %llX against %llX %llX %llX), "
                      "nothing added", q32(arr + 8), static_cast<unsigned long long>(newHead[0]), static_cast<unsigned long long>(oldHead[0]),
                      static_cast<unsigned long long>(newHead[2]), static_cast<unsigned long long>(newHead[3]), static_cast<unsigned long long>(newHead[4]),
                      static_cast<unsigned long long>(oldHead[2]), static_cast<unsigned long long>(oldHead[3]), static_cast<unsigned long long>(oldHead[4]));
                break;
            }
        }
        if (!tile || !box || !phoneList(q64(field), t) || t.count != s.count + added || t.count >= t.cap ||
            (box > tile ? box - tile < 0x20 : tile - box < 0x10) || !isYoung(tile) || !isYoung(box) || !isYoung(t.list) ||
            !isYoung(t.data) || (q64(tile) & kHeaderMask) != tileType || (q64(box) & kHeaderMask) != s.boxType) {
            phoneSay("the app list was not as expected after allocating, nothing added");
            break;
        }
        const uint64_t flags = (last[3] & ~1ull) | (g_phoneApps[a].badge ? 1 : 0);  // SETTINGS' own, but for its badge
        const uint64_t id = g_phoneApps[a].id, counted = (((t.countCell >> 32) + 1) << 32) | (t.count + 1);
        if (!wr(tile + 8, &id, 8) || !wr(tile + 16, &g_phoneApps[a].icon, 8) || !wr(tile + kBadgeCell, &flags, 8) ||
            !wr(box + 8, &tile, 8) || !wr(t.data + 0x28 + 8ull * t.count, &box, 8) || !wr(t.list + 16, &counted, 8)) {
            phoneSay("writing a tile failed");
            break;
        }
        g_phoneApps[a].shown++, g_phoneApps[a].badgeNew = false;
        added++;
    }
    if (added) g_phoneAnnounce = field;
}
void phoneWatch(uint64_t, const uint64_t* args, int argc, const uint64_t*) {
    std::vector<uint64_t> cells;
    phoneLook(args, argc, cells);
    if (cells.empty()) return;
    // Now, not from flowTick: the native takes the cell's object from its address, and the next collection moves it. g_phoneMx is
    // free again, and t_ours keeps the call from coming back in here.
    const bool was = t_ours;
    t_ours = true;
    for (uint64_t cell : cells) phoneAnnounce(cell);
    t_ours = was;
}

}  // namespace


// selftest: the guarded reader's region cache. A page read twice in a frame asks Windows once; a page freed, or made
// PAGE_NOACCESS, after it was kept is refused (by the fault) and dropped; a guard page is refused and never kept, and
// keeps its guard; a new frame asks again. "" when all hold, else what didn't.
std::string flowReaderSelfTest() {
    auto queries = [] { return g_queries.load(); };
    std::string bad;
    auto expect = [&](bool ok, const char* what) { if (!ok) bad += std::string(bad.empty() ? "" : "; ") + what; };
    char* a = static_cast<char*>(VirtualAlloc(nullptr, 0x2000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!a) return "VirtualAlloc failed";
    a[0x10] = 42;
    const uint64_t pa = reinterpret_cast<uint64_t>(a);
    uint8_t v = 0;
    g_flowFrame++;
    uint64_t q0 = queries();
    expect(rd(pa + 0x10, &v, 1) && v == 42, "a committed page reads");
    const uint64_t q1 = queries();
    uint64_t w[2] = {};
    expect(rd(pa + 0x800, w, 16) && rd(pa + 0x1FF0, w, 16) && queries() == q1, "more reads in the same region ask Windows nothing");
    expect(q1 - q0 == 1, "a two-page region is asked for once");
    g_flowFrame++;
    q0 = queries();
    expect(rd(pa + 0x10, &v, 1) && queries() == q0 + 1, "a new frame asks again");
    DWORD old = 0;
    VirtualProtect(a, 0x1000, PAGE_NOACCESS, &old);  // within the frame, after the region was kept
    expect(!rd(pa + 0x10, &v, 1), "a page made PAGE_NOACCESS within the frame is refused (the fault is caught)");
    q0 = queries();
    expect(!rd(pa + 0x10, &v, 1) && queries() > q0, "and its region was dropped: the next read asks Windows again");
    VirtualProtect(a, 0x1000, PAGE_READWRITE, &old);
    g_flowFrame++;
    expect(rd(pa + 0x10, &v, 1), "the page reads again once readable");
    VirtualFree(a, 0, MEM_RELEASE);
    expect(!rd(pa + 0x10, &v, 1), "a freed page is refused (the fault is caught)");
    q0 = queries();
    expect(!readable(pa + 0x10, 1) && queries() > q0, "and its region was dropped");
    char* g = static_cast<char*>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE | PAGE_GUARD));
    if (g) {
        const uint64_t pg = reinterpret_cast<uint64_t>(g);
        q0 = queries();
        expect(!rd(pg, &v, 1) && !rd(pg, &v, 1) && queries() == q0 + 2, "a guard page is refused and never kept");
        MEMORY_BASIC_INFORMATION mi{};
        VirtualQuery(g, &mi, sizeof(mi));
        expect((mi.Protect & PAGE_GUARD) != 0, "and keeps its guard");
        VirtualFree(g, 0, MEM_RELEASE);
    }
    return bad;
}

static void phoneCallTick();  // below, with phoneCall

void flowTick() {
    g_flowFrame++;
    phoneCallTick();
    if (g_phoneSelectNew.exchange(false)) {  // an item of the phone was chosen: tell the plugins
        char json[80];
        snprintf(json, sizeof(json), "{\"focused\":%u,\"item\":%u,\"home\":%s}", g_phoneSelectOn.load(), g_phoneSelect.load(),
                 g_phoneSelectHome.load() ? "true" : "false");
        eventEmit("phone_select", json);
        textCardPhoneItem();
    }
    if (uint64_t field = g_phoneAnnounce.exchange(0)) phoneAnnounce(field);  // tiles were added
    phoneBadgesSettle();
    armTick();
    // The stats-bus result one frame after B348, as the game's jump does (17ca1d94 f_124BBA 0x124D03..0x124DDF);
    // "flow pass" runs in the console fiber earlier in the same tick, so the first tick only arms it.
    for (auto it = g_stats.begin(); it != g_stats.end();) {
        if (!it->second) {
            (it++)->second = true;
            continue;
        }
        std::string e = native(kStatsResult, {it->first, 1, 0}),
                    s = "flow pass: stats bus D247(" + hex(it->first) + ", 1, 0) " + (e.empty() ? "sent" : e);
        consolePrint(s);
        vhLog("%s", s.c_str());
        it = g_stats.erase(it);
    }
    if (!g_jump.on) return;
    PendingJump& j = g_jump;
    std::string frames = std::to_string(j.polls++);  // the first poll is in the frame the jump started
    auto say = [](const std::string& s) {
        consolePrint("flow jump: " + s);
        vhLog("flow jump: %s", s.c_str());
    };
    if (!ctlOk(j.prog, j.ctl, j.runner)) {
        j.on = false;
        return say("the controller no longer checks out after " + frames + " frames: stopped watching, nothing touched");
    }
    if (q8(j.ctl + kCtlBusy)) {
        if (j.polls <= j.timeout) {
            if (j.polls % kReportEvery == 0) say("busy for " + frames + " frames: " + jobState(j.prog, j.applier, j.service));
            return;
        }
        j.on = false;
        return say("still busy after " + frames + " frames: " + jobState(j.prog, j.applier, j.service) +
                   "; stopped watching, nothing touched");
    }
    j.on = false;
    uint64_t th = scriptThread(), ctx = q64(j.runner + kRunnerContext);
    size_t after = is(ctx, typeRecord(j.prog, kStateType)) ? entries(q64(ctx + kActive)).size() : 0;
    std::string run = th && libProgram(th, true) ? running(th, j.prog, j.ctl) : "unknown (no story script thread)";
    say("done after " + frames + " frames: IsRunning " + run + ", active nodes " + std::to_string(j.activeBefore) +
        " -> " + std::to_string(after) + ", runner context " + (ctx != j.ctxBefore ? "changed " : "unchanged ") +
        hex(j.ctxBefore) + " -> " + hex(ctx));
    // Ended in its first frame with the flow stopped = refused or failed (jumpcall.md 4); with restart=1, a plan that
    // failed later (f_703f7d's null-context exit 0x7040E8 skips its restart block). With restart=0 a jump that
    // finished at once also lands here; StartFlow is then what the game's own launcher does after its skip.
    if (run == "false" && (j.polls == 1 || j.restart)) {
        std::string e = call(th, j.prog, kStartFlow, {j.ctl});
        say(e.empty() ? "the flow was left stopped: StartFlow called, IsRunning " + running(th, j.prog, j.ctl)
                      : "the flow was left stopped and StartFlow failed: " + e);
    }
}

// The story cheat "playercash" (+$250,000), by running its body: program 0xC3607FD5 (file cb466d0841607aec; 729 of
// the 745 programs import it) f_40ff1(cheat, true). Its only use of the cheat object is the transaction context
// at VM field +576 (an 08d17348:T28219, implemented by T422 / T14017), so any live cheat menu object (T829, 0x260
// bytes) will do. larp ran the same body in game on 2026-12-08: $9 -> $20,000, the carried cash's cap.
// "" when it ran, else why not.
std::string storyCash() {
    constexpr uint32_t kCheatProgram = 0xC3607FD5, kCheatType = 829, kCashBody = 0x40FF1;
    constexpr uint32_t kCheatCtx = 8 + 576, kCtxTypes[] = {422, 14017};
    if (!storyLayoutKnown()) return "cash does not know this game build's programs";
    if (std::string off = patternNeed({P_SCRIPT_CALL, P_OLD_SPACE, P_YOUNG_SPACE}); !off.empty())
        return "cash is " + off;
    uint64_t thread = scriptThread();
    if (!thread) return "no script thread here";
    uint64_t cheat = importOf(q64(thread + 0x20), kCheatProgram), lib = libProgram(thread, true);
    if (!cheat || !lib)  // calling into the VM on a thread that doesn't import the program faults
        return "the current script thread doesn't import the cheat program; try again";
    uint64_t rec = typeRecord(cheat, kCheatType), obj = 0;
    scanHeaps([&](uint64_t o, uint64_t h) {
        if (obj || h != rec) return;
        uint64_t ctx = q64(o + kCheatCtx);
        for (uint32_t t : kCtxTypes)
            if (is(ctx, typeRecord(lib, t))) obj = o;
    });
    if (!obj) return "no cheat menu object in the script heaps";
    vhLog("cash: cheat object 0x%llX", static_cast<unsigned long long>(obj));
    uint64_t ret = 0;
    return call(thread, cheat, kCashBody, {obj, 1}, &ret, 1);
}

// A new VM array of LENGTH elements of type ELEM, made by the VM's own array helper; 0 if it faulted (the heap may be
// half-updated then, so every later VM call is refused).
uint64_t newArrayGuarded(uint32_t length, uint64_t elem) {
    __try {
        return reinterpret_cast<uint64_t (*)(uint32_t, uint32_t, uint64_t)>(pattern(P_NEW_ARRAY).at)(length, length, elem);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_vmSuspect = true;
        vhLog("flow: new_array faulted 0x%08X: the script thread is suspect, every later flow call is refused", GetExceptionCode());
        return 0;
    }
}

// An award the way the game's scripts give one (research 2026-12-18, vicemenu-lane's B18 and vh-reach): its one grant
// native, _0xD164F9540BA81328(inventory id, request). The request is a VM object of 48391b87:T3079, which the native's
// worker (game+0x3EABFC0) takes only with that type's identity hash, filled as 08d17348 f_57101a fills it: VM +0 the
// reason (0x43B7248B, the one it puts for none), +8 a value (0), +12 the award, +16 an array of T1626 {attribute,
// value as float bits, u8 0}, +24 none. A cash award reads its amount from attribute 0x5A4BCFC9 (0xFE3D7BB4 the
// wallet); an award that gives items (clothing: vh-reach) takes none. Its transaction id, or 0 and WHY.
uint32_t grantAward(uint32_t inventory, uint32_t award, const GrantAttr* attrs, int n, std::string& why) {
    constexpr uint32_t kProgram = 0x48391B87, kRequestType = 3079, kAttrType = 1626;
    constexpr uint64_t kRequestHash = 0xC2C570759322BA5Bull, kAttrHash = 0x66ACC9FF61642ACBull, kGrant = 0xD164F9540BA81328ull;
    const uint32_t reason = 0x43B7248B, zero = 0;
    if (n < 0 || n > 16 || (n && !attrs)) return why = "bad attributes", 0;
    if (g_grantFaulted) return why = "the grant native faulted earlier, so no more are sent until the game restarts", 0;
    if (!storyLayoutKnown()) return why = "this game build's programs are not known", 0;
    if (std::string off = patternNeed({P_NEWOBJ, P_NEW_ARRAY, P_YOUNG_SPACE}); !off.empty()) return why = off, 0;
    if (g_vmSuspect) return why = "an earlier script call faulted, the script thread is suspect", 0;
    const uint64_t thread = scriptThread(), lib = thread ? libProgram(thread, true) : 0;
    const uint64_t prog = lib ? importOf(lib, kProgram) : 0;
    if (!prog) return why = "program 48391B87 not found through the script thread's imports", 0;
    const uint64_t rec = typeRecord(prog, kRequestType), elem = typeRecord(prog, kAttrType);
    if (q64(rec + kRecHash) != kRequestHash || q64(elem + kRecHash) != kAttrHash) return why = "the grant request's types are not as expected", 0;
    void* h = nativeHandler(kGrant);
    if (!h) return why = "the grant native is not in this build", 0;
    // The request and its array are held only here: a collection would move or free them, so nothing is sent when
    // the heap's collection count changed while they were made (as the phone tiles do).
    const uint64_t block = reinterpret_cast<uint64_t>(vhGameBlock()), collections = block ? q64(block + kTlsHeap) + kHeapCollections : 0;
    if (!block || !readable(collections, 8)) return why = "the VM heap's collection count is not readable", 0;
    const uint64_t gc0 = q64(collections), req = newObj(rec), arr = req ? newArrayGuarded(static_cast<uint32_t>(n), elem) : 0;
    const uint64_t young = q64(reinterpret_cast<uint64_t>(pattern(P_YOUNG_SPACE).at));
    auto isYoung = [&](uint64_t p) { return p >= young && p - young < kYoungSize; };
    if (!req || !arr) return why = "making the request failed", 0;
    if (q64(collections) != gc0) return why = "a garbage collection ran while the request was made", 0;
    // plain stores are right only while both are young (an old object would need the VM's card mark)
    if (!is(req, rec) || !isYoung(req) || !isYoung(arr) || q32(arr + 8) != static_cast<uint32_t>(n) || q32(arr + 0x10) != 12)
        return why = "the request or its array is not as expected (array length " + std::to_string(q32(arr + 8)) + ", element size " +
                     std::to_string(q32(arr + 0x10)) + ")", 0;
    if (!wr(req + 8, &reason, 4) || !wr(req + 16, &zero, 4) || !wr(req + 20, &award, 4) || !wr(req + 24, &arr, 8))
        return why = "writing the request failed", 0;
    const uint8_t flag = 0;
    for (int i = 0; i < n; i++)
        if (!wr(arr + 0x28 + i * 12, &attrs[i].attribute, 4) || !wr(arr + 0x2C + i * 12, &attrs[i].value, 4) || !wr(arr + 0x30 + i * 12, &flag, 1))
            return why = "writing the request failed", 0;
    uint64_t args[2] = {inventory, req}, ret[4] = {};
    NativeContext c{args, ret, 2, 4};
    if (DWORD x = runHandler(h, &c)) return g_grantFaulted = true, why = "the grant native faulted " + hex(x), 0;
    vhLog("award grant: award 0x%08X (%d attributes) into inventory %u: transaction 0x%08X", award, n, inventory, static_cast<uint32_t>(ret[0]));
    if (!static_cast<uint32_t>(ret[0])) why = "the game made no transaction (0)";
    return static_cast<uint32_t>(ret[0]);
}

// An amount out of one stack (of cash, or of another item for takeItem) the way the game's scripts use an item up: their preflight native, then the remove native,
// both with a request object of 48391b87:T1466: +8 the reason (0x518E5C1C, use up), +12 a context (0), +20 the item, +24
// the stack's guid, +40 the amount. The preflight takes an array of requests (T1920). It answers 0 when the game would
// take it and 0xAB0603BC for more than the stack has. A stack it can't find gives that code too, so HAS is asked for
// first (0 wanted), then HAS + 1 (that code wanted): the two together show it read this stack. Its transaction id, or 0 and WHY.
uint32_t removeFromStack(uint32_t inventory, uint32_t item, const uint64_t guid[2], int64_t has, int64_t amount, std::string& why) {
    constexpr uint32_t kProgram = 0x48391B87, kRequestType = 1466, kReason = 0x518E5C1C, kTooMuch = 0xAB0603BC;
    constexpr uint64_t kRequestHash = 0x5C1D1191FBC36CF7ull, kPreflight = 0xDB7F6CAE1493F80Eull, kRemove = 0x57630A15EAAA0AC4ull;
    const uint64_t context = 0;
    if (g_removeFaulted) return why = "the remove native faulted earlier, so no more are sent until the game restarts", 0;
    if (!guid || !(guid[0] | guid[1])) return why = "the stack has no id", 0;
    if (amount <= 0 || amount > has) return why = "the stack has less than that", 0;
    if (!storyLayoutKnown()) return why = "this game build's programs are not known", 0;
    if (std::string off = patternNeed({P_NEWOBJ, P_NEW_ARRAY, P_YOUNG_SPACE}); !off.empty()) return why = off, 0;
    if (g_vmSuspect) return why = "an earlier script call faulted, the script thread is suspect", 0;
    const uint64_t thread = scriptThread(), lib = thread ? libProgram(thread, true) : 0;
    const uint64_t prog = lib ? importOf(lib, kProgram) : 0;
    if (!prog) return why = "program 48391B87 not found through the script thread's imports", 0;
    const uint64_t rec = typeRecord(prog, kRequestType);
    if (q64(rec + kRecHash) != kRequestHash) return why = "the remove request's type is not as expected", 0;
    void *preflight = nativeHandler(kPreflight), *remove = nativeHandler(kRemove);
    if (!preflight || !remove) return why = "the remove natives are not in this build", 0;
    // Held only here, as grantAward's request: nothing is sent once a collection ran, which could move or free them
    const uint64_t block = reinterpret_cast<uint64_t>(vhGameBlock()), collections = block ? q64(block + kTlsHeap) + kHeapCollections : 0;
    if (!block || !readable(collections, 8)) return why = "the VM heap's collection count is not readable", 0;
    const uint64_t gc0 = q64(collections), req = newObj(rec), arr = req ? newArrayGuarded(1, rec) : 0;
    const uint64_t young = q64(reinterpret_cast<uint64_t>(pattern(P_YOUNG_SPACE).at));
    auto isYoung = [&](uint64_t p) { return p >= young && p - young < kYoungSize; };
    if (!req || !arr) return why = "making the request failed", 0;
    if (q64(collections) != gc0) return why = "a garbage collection ran while the request was made", 0;
    if (!is(req, rec) || !isYoung(req) || !isYoung(arr) || q32(arr + 8) != 1 || q32(arr + 0x10) != 8)
        return why = "the request or its array is not as expected (array length " + std::to_string(q32(arr + 8)) + ", element size " +
                     std::to_string(q32(arr + 0x10)) + ")", 0;
    if (!wr(req + 8, &kReason, 4) || !wr(req + 12, &context, 8) || !wr(req + 20, &item, 4) || !wr(req + 24, guid, 16) || !wr(arr + 0x28, &req, 8))
        return why = "writing the request failed", 0;
    // The request for N sent to H (the preflight takes the array, the remove the request itself); false with WHY
    auto send = [&](void* h, uint64_t what, int64_t n, uint32_t* got) {
        if (q64(collections) != gc0) return why = "a garbage collection ran before the request was sent", false;  // before the write: REQ may have moved
        if (!wr(req + 40, &n, 8)) return why = "writing the request failed", false;
        uint64_t args[2] = {inventory, what}, ret[4] = {};
        NativeContext c{args, ret, 2, 4};
        if (DWORD x = runHandler(h, &c)) return g_removeFaulted |= h == remove, why = "the game's native faulted " + hex(x), false;
        return *got = static_cast<uint32_t>(ret[0]), true;
    };
    // For the log only: the scripts' own array is 48391B87:T1920, hash 0x77F7E723FE961BD2
    const std::string arrType = typeOf(arr);
    const uint64_t arrHash = q64((q64(arr) & kHeaderMask) + kRecHash);
    uint32_t all = 0, more = 0, this_ = 0, tx = 0;
    if (!send(preflight, arr, has, &all) || !send(preflight, arr, has + 1, &more) || !send(preflight, arr, amount, &this_)) return 0;
    const char* unit = item == 0x7C407083 ? "$" : "";
    vhLog("remove from stack: preflight for %s%lld 0x%08X, for %s%lld 0x%08X, for %s%lld 0x%08X; request array %s, type hash 0x%016llX", unit, static_cast<long long>(has), all,
          unit, static_cast<long long>(has + 1), more, unit, static_cast<long long>(amount), this_, arrType.c_str(), static_cast<unsigned long long>(arrHash));
    if (all) {
        // The whole stack is refused, so the request was read wrong or the stack wasn't found. Two more questions for the
        // log, which move nothing. An empty id gives 0x48BDD911 or 0x5F048CF2 when the game reads the id where it is
        // written. Item 0 gives 0x1AE73071, but only once the stack is found. REQ is not used after this.
        const uint32_t noItem = 0;
        const uint64_t noId[2] = {};
        uint32_t a = 0, b = 0;
        why = "a garbage collection ran, or writing the request failed";
        if (q64(collections) != gc0 || !wr(req + 20, &noItem, 4) || !send(preflight, arr, amount, &a) || q64(collections) != gc0 ||
            !wr(req + 20, &item, 4) || !wr(req + 24, noId, 16) || !send(preflight, arr, amount, &b))
            return why = "the game refused the whole stack: " + hex(all) + " (the two questions after it didn't go through: " + why + ")", 0;
        vhLog("remove from stack: the game's check answers 0x%08X for item 0 and 0x%08X for an empty id (id sent 0x%016llX 0x%016llX)", a, b,
              static_cast<unsigned long long>(guid[0]), static_cast<unsigned long long>(guid[1]));
        return why = "the game refused the whole stack: " + hex(all), 0;
    }
    if (this_) return why = "the game refused it: " + hex(this_), 0;
    if (more != kTooMuch) return why = "the game's own check doesn't read this stack as ViceHook does", 0;
    if (!send(remove, req, amount, &tx)) return 0;
    vhLog("remove from stack: %s%lld of %s%lld out of inventory 0x%08X: transaction 0x%08X", unit, static_cast<long long>(amount), unit, static_cast<long long>(has), inventory, tx);
    if (!tx) why = "the game made no transaction (0)";
    return tx;
}

// The story exports run the game's script VM and share this file's statics with the tick: script thread only.
VH_API BOOL addStoryCash() {
    if (!onScriptThread()) return vhLog("addStoryCash: refused off the script thread"), FALSE;
    std::string e = storyCash();
    if (!e.empty()) vhLog("addStoryCash: %s", e.c_str());
    return e.empty() ? TRUE : FALSE;
}

// The console's `flow` command for plugins: LINE is what follows "flow" ("" for the status, "active 300", "pass
// 0x1234ABCD"). The output lines go into OUT ('\n' between them, cut to CAP); returns 1 when no line is an error.
VH_API int flowRun(const char* line, char* out, int cap) {
    if (!onScriptThread()) {
        if (out && cap > 0) snprintf(out, cap, "refused: flowRun is for the script thread");
        return 0;
    }
    std::vector<std::string> t{"flow"};
    std::string cur;
    for (const char* p = line ? line : ""; ; p++) {
        if (*p && *p != ' ' && *p != '\t') { cur += *p; continue; }
        if (!cur.empty()) t.push_back(cur), cur.clear();
        if (!*p) break;
    }
    std::string all;
    int ok = 1;
    for (auto& l : flowCommand(t)) {
        if (!l.second) ok = 0;
        all += (all.empty() ? "" : "\n") + l.first;
    }
    if (out && cap > 0) snprintf(out, static_cast<size_t>(cap), "%s", all.c_str());
    return ok;
}

VH_API BOOL getFlowState(VhFlow* out) {
    static std::string last;
    if (!out) return FALSE;
    *out = {};
    if (!onScriptThread()) return FALSE;
    Flow f;
    uint64_t ctl = 0;
    std::string why = storyFlow(f, &ctl);
    int run = why.empty() ? isRunning(f, ctl) : -1;
    if (why.empty() && run < 0) why = "IsRunning could not be called";
    if (exportFailed(last, "getFlowState", why)) return FALSE;
    *out = {run, q8(f.runner + kRunnerTicking) != 0, q8(ctl + kCtlBusy) != 0, static_cast<int>(activeNodes(f).size())};
    return TRUE;
}

VH_API BOOL setFlowRunning(BOOL run) {
    static std::string last;
    // StopFlow clears the runner's ticking byte too (seen in game 2026-12-14), so a start after our own stop would look
    // like a start under a mission: this says we stopped a ticking flow. Gone once the flow is seen running again.
    static bool stoppedHere;
    if (!onScriptThread()) return FALSE;
    Flow f;
    uint64_t ctl = 0;
    std::string why = storyFlow(f, &ctl);
    int now = why.empty() ? isRunning(f, ctl) : -1;
    if (now == 1) stoppedHere = false;  // started again by anyone (the console, a jump, a load): not ours any more
    const bool ticking = why.empty() && q8(f.runner + kRunnerTicking) != 0;
    if (why.empty() && now < 0) why = "IsRunning could not be called";
    else if (why.empty() && now == (run ? 1 : 0)) return exportFailed(last, "setFlowRunning", ""), TRUE;
    else if (why.empty() && (g_jump.on || q8(ctl + kCtlBusy))) why = "a flow jump is running: refused";
    else if (why.empty() && run && !stoppedHere && !ticking)
        why = "the runner is paused (a mission is probably in progress): StartFlow refused";
    if (exportFailed(last, "setFlowRunning", why)) return FALSE;
    std::string e = call(f.thread, f.prog, run ? kStartFlow : kStopFlow, {ctl});
    now = e.empty() ? isRunning(f, ctl) : -1;
    vhLog("setFlowRunning: %s %s, IsRunning %d", run ? "StartFlow" : "StopFlow", e.empty() ? "done" : e.c_str(), now);
    if (e.empty()) stoppedHere = !run && now == 0 && ticking;  // stopped under a mission: its start stays refused
    return now == (run ? 1 : 0);
}

VH_API int getFlowActiveNodes(uint32_t* out, int cap) {
    static std::string last;
    Flow f;
    if (!onScriptThread() || exportFailed(last, "getFlowActiveNodes", storyFlow(f, nullptr))) return -1;
    std::vector<Active> act = activeNodes(f);
    for (int i = 0; out && i < cap && i < static_cast<int>(act.size()); i++) out[i] = act[i].node;
    return static_cast<int>(act.size());
}

namespace { std::string phoneCacheCommand(const std::string& sub); }  // B41, with the phone's messages below
namespace { std::string phoneCallsCommand(); std::vector<std::string> phoneObjects(); }  // B41, with the phone's calls below
std::vector<std::pair<std::string, bool>> flowCommand(const std::vector<std::string>& t) {
    std::vector<std::pair<std::string, bool>> out;
    std::string sub = t.size() > 1 ? t[1] : "";
    for (auto& c : sub) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    if (sub == "phoneobjects" && t.size() == 2) {
        for (const std::string& line : phoneObjects()) out.push_back({line, line.rfind("the phone's", 0) && line.rfind("the story", 0) && line.rfind("a type", 0)});
        return out;
    }
    if (sub == "phonecalls" && t.size() == 2) {
        const std::string line = phoneCallsCommand();
        return out.push_back({line, line.rfind("phonecalls ", 0) == 0}), out;
    }
    if (sub == "phonecache" && t.size() <= 3) {
        const std::string line = phoneCacheCommand(t.size() == 3 ? t[2] : "");
        return out.push_back({line, line.rfind("phonecache", 0) == 0}), out;
    }
    if (sub == "phonebadge" && t.size() <= 3) {  // what phoneAppBadge did on an open phone; list: have the UI read the list again (for tests)
        std::lock_guard<std::mutex> lock(g_phoneMx);
        if (t.size() == 3 && _stricmp(t[2].c_str(), "list")) return out.push_back({"flow phonebadge [list]", false}), out;
        if (t.size() == 3) g_badgeRedraw = true, g_badgeUntil = GetTickCount64() + kBadgeWaitMs;
        return out.push_back({"phonebadge written " + std::to_string(g_badgeWrites) + " found again " + std::to_string(g_badgeFound) + " waiting " +
                              (g_badgeUntil ? "1" : "0") + " redrawn " + std::to_string(g_badgeRedraws), true}), out;
    }
    if (sub == "arm" && t.size() <= 3 && (t.size() == 2 || _stricmp(t[2].c_str(), "clear") == 0)) {
        if (t.size() == 3) g_armed.clear();
        std::string line = g_armed.empty() ? "no node armed" : "armed:";
        for (auto& a : g_armed) line += " " + hex(a.node) + (a.code ? " (code " + std::to_string(a.code) + ")" : "");
        return out.push_back({line, true}), out;
    }
    Flow f = findFlow();
    size_t best = 0;
    std::string all;
    for (auto& [obj, st] : f.found) {  // the story flow is the big one; side flows hold a handful of nodes
        size_t n = entries(q64(st + kActive)).size();
        all += " " + hex(obj) + ":" + std::to_string(n);
        if (!f.runner || n > best) f.runner = obj, f.state = st, best = n;
    }
    out.push_back({"program " + hex(f.prog) + "  runner type rec " + hex(f.rec[0]) + " (hash " + hex(q64(f.rec[0] + 0x10)) +
                       ")  state rec " + hex(f.rec[1]) + "  provider rec " + hex(f.rec[2]), true});
    if (!f.runner) return out.push_back({f.why, false}), out;
    std::vector<Active> act = activeNodes(f);
    out.push_back({"runner " + hex(f.runner) + "  state " + hex(f.state) + "  active nodes " + std::to_string(act.size()) +
                       "  (runners:" + all + "; the biggest is used)", true});
    // Up front, so no step of these is printed as if it ran ("flow ctl" still shows IsRunning as refused).
    if (g_vmSuspect && (sub == "stop" || sub == "start" || sub == "jump" || sub == "pass" || sub == "post" ||
                        sub == "arm"))
        return out.push_back({"refused: an earlier script call faulted, the script thread is suspect", false}), out;
    if (sub == "active" || sub == "finished") {
        uint64_t n = 300;
        if (t.size() > 2) num(t[2], n);
        std::vector<Active> ids = act;
        if (sub == "finished") {
            uint64_t dict = q64(f.state + kFinished);
            if (!dictionary(dict))
                return out.push_back({"the finished dictionary " + hex(dict) + " is not a Dictionary", false}), out;
            ids = entries(dict);
            out.push_back({"runner " + hex(f.runner) + "  state " + hex(f.state) + "  finished nodes " +
                               std::to_string(ids.size()), true});
        }
        std::string line;
        for (size_t i = 0; i < ids.size() && i < n; i++) {
            char b[32];
            snprintf(b, sizeof(b), "%08X ", ids[i].node);
            line += b;
            if (line.size() > 90) out.push_back({line, true}), line.clear();
        }
        if (!line.empty()) out.push_back({line, true});
        if (ids.size() > n)
            out.push_back({"(listed " + std::to_string(n) + " of " + std::to_string(ids.size()) + ": give a larger N)",
                           false});
    } else if (sub == "node") {
        uint64_t node = 0;
        if (t.size() < 3 || !num(t[2], node, 16)) return out.push_back({"flow node NODE", false}), out;
        auto a = std::find_if(act.begin(), act.end(), [&](const Active& x) { return x.node == static_cast<uint32_t>(node); });
        if (a == act.end()) return out.push_back({"node " + hex(node) + " is not active", false}), out;
        std::string ty = typeOf(a->value);
        out.push_back({"node " + hex(node) + "  value " + hex(a->value) + "  type " +
                           (ty.empty() ? "record " + hex(q64(a->value) & kHeaderMask) + " (not resolvable)" : ty), true});
        for (uint64_t row = 0; row < 2; row++) {
            std::string line = row ? "+0x20" : "+0x00";
            for (uint64_t k = 0; k < 4; k++) line += " " + hex(q64(a->value + row * 32 + k * 8));
            out.push_back({line, true});
        }
    } else if (sub == "ctl" || sub == "stop" || sub == "start" || sub == "jump") {
        uint64_t ctl = 0;
        for (uint64_t c : f.objs[kCtls])
            if (!ctl && ctlOk(f.prog, c, f.runner)) ctl = c;
        if (!ctl)
            return out.push_back({"no flow controller (08d17348:T17881) of this runner checks out (" +
                                      std::to_string(f.objs[kCtls].size()) + " candidates)", false}), out;
        if (!libProgram(f.thread, true))  // calling into the VM on a thread that doesn't import the program faults
            return out.push_back({"the current script thread doesn't run the story program; try again", false}), out;
        uint64_t api = q64(ctl + kCtlApi);
        std::string line = "controller " + hex(ctl) + "  busy " + std::to_string(q8(ctl + kCtlBusy)) + "  +57 " +
                           std::to_string(q8(ctl + 57)) + "  +58 " + std::to_string(q8(ctl + 58)) + "  IsRunning " +
                           running(f.thread, f.prog, ctl) + "  api " + hex(api) + "  api context " +
                           hex(q64(api + kApiContext)) + "  runner context " + hex(q64(f.runner + kRunnerContext));
        vhLog("flow: %s", line.c_str());
        out.push_back({line, true});
        if (sub == "stop" || sub == "start") {
            std::string e = call(f.thread, f.prog, sub == "stop" ? kStopFlow : kStartFlow, {ctl});
            line = (sub == "stop" ? "StopFlow " : "StartFlow ") + (e.empty() ? "done" : e) + ", IsRunning " +
                   running(f.thread, f.prog, ctl);
            vhLog("flow: %s", line.c_str());
            out.push_back({line, e.empty()});
        } else if (sub == "jump") {
            uint64_t flags = 30, restart = 1, timeout = 18000, v = 0;
            bool bad = false;
            std::vector<uint64_t> ids;
            auto opt = [](const std::string& s, const char* key, uint64_t& o) {
                size_t k = strlen(key);
                return s.size() > k && _strnicmp(s.c_str(), key, k) == 0 && num(s.substr(k), o);
            };
            for (size_t i = 2; i < t.size(); i++) {
                if (opt(t[i], "flags=", flags) || opt(t[i], "restart=", restart) || opt(t[i], "timeout=", timeout)) continue;
                bad |= !num(t[i], v, 16) || v > 0xFFFFFFFF;
                ids.push_back(v);
            }
            if (bad || ids.empty() || restart > 1 || flags > 0xFFFFFFFF)
                return out.push_back({"flow jump NODE [NODE...] [flags=30] [restart=0|1] [timeout=18000]   "
                                      "(triggers real autosaves: back up saves first; jump from free roam)",
                                      false}),
                       out;
            if (g_jump.on) return out.push_back({"a jump is still being watched: wait for its result", false}), out;
            startJump(f, ctl, ids, flags, restart, timeout, out);
        }
    } else if (sub == "guid" || sub == "pass") {
        uint64_t node = 0, code = 0;
        if (t.size() < 3 || !num(t[2], node, 16) || node > 0xFFFFFFFF || t.size() > (sub == "pass" ? 4u : 3u) ||
            (t.size() > 3 && !num(t[3], code)))
            return out.push_back({sub == "guid" ? "flow guid NODE"
                                                : "flow pass NODE [CODE]   (CODE 0..4: completed or option1 .. option5)",
                                  false}), out;
        if (std::none_of(act.begin(), act.end(), [&](const Active& x) { return x.node == node; }))
            return out.push_back({"node " + hex(node) + " is not active", false}), out;
        if (sub == "guid") {
            Content c = contentOf(f, static_cast<uint32_t>(node));
            if (!c.beh) return out.push_back({c.why, false}), out;
            out.push_back({describe(c, static_cast<uint32_t>(node)), true});
            if (!c.type) out.push_back({c.why, false});
            return out;
        }
        if (g_jump.on) return out.push_back({"a jump is being watched: wait for its result", false}), out;
        // A stale runner left in the heap (e.g. from before a load) would get the result instead of the live one, and
        // the handler's content-off and completion writes are global (keyed by GUID / name).
        if (f.found.size() != 1)
            return out.push_back({"more than one runner found (" + all.substr(1) + "): refused, nothing done", false}), out;
        for (uint64_t c : f.objs[kCtls])
            if (ctlOk(f.prog, c, f.runner) && q8(c + kCtlBusy))
                return out.push_back({"the flow controller is busy (a jump is running): refused", false}), out;
        if (!libProgram(f.thread, true))  // calling into the VM on a thread that doesn't import the program faults
            return out.push_back({"the current script thread doesn't run the story program; try again", false}), out;
        // A result given to a mission whose script runs is stored but not applied, and the mission goes on under it.
        if (!q8(f.runner + kRunnerTicking))
            return out.push_back({"the runner is paused (a mission is probably in progress): refused, nothing done", false}), out;
        passResult(f, static_cast<uint32_t>(node), code, out);
    } else if (sub == "arm") {
        uint64_t code = 0, v = 0;
        bool bad = false;
        std::vector<uint32_t> ids;
        for (size_t i = 2; i < t.size(); i++) {
            if (t[i].size() > 5 && _strnicmp(t[i].c_str(), "code=", 5) == 0 && num(t[i].substr(5), code)) continue;
            bad |= !num(t[i], v, 16) || v > 0xFFFFFFFF;
            ids.push_back(static_cast<uint32_t>(v));
        }
        if (bad || ids.empty() || code > 4)
            return out.push_back({"flow arm NODE [NODE...] [code=0..4]  |  flow arm  |  flow arm clear", false}), out;
        // The same runner rule as "flow pass": a stale runner would get the results.
        if (f.found.size() != 1)
            return out.push_back({"more than one runner found (" + all.substr(1) + "): refused, nothing armed", false}), out;
        g_armFlow = f;
        for (uint32_t id : ids) {
            auto a = std::find_if(g_armed.begin(), g_armed.end(), [&](const Armed& x) { return x.node == id; });
            if (a != g_armed.end()) a->code = code;
            else g_armed.push_back({id, code});
        }
        std::string line = "armed:";
        for (auto& a : g_armed) line += " " + hex(a.node);
        out.push_back({line + "  (each is passed on the first frame it is active and waiting for its result while the "
                              "runner ticks; arm again after loading a save)", true});
    } else if (sub == "post") {
        uint64_t node = 0, port = 0, kind = 0;
        if (t.size() < 4 || !num(t[2], node, 16) || !num(t[3], port) || (t.size() > 4 && !num(t[4], kind)))
            return out.push_back({"flow post NODE PORT [KIND]   (port: a joaat output name, e.g. completed 0x362E5B2F)", false}), out;
        bool found = false;
        for (auto& a : act) found |= a.node == static_cast<uint32_t>(node);
        if (!found) return out.push_back({"node " + hex(node) + " is not active: the runner would ignore it", false}), out;
        // Whether events queued on a stopped runner survive the jump's Initialize is not decoded (jumpruntime.md (e)).
        if (g_jump.on) return out.push_back({"a jump is being watched: wait for its result", false}), out;
        if (!libProgram(f.thread, true))  // calling into the VM on a thread that doesn't import the program faults
            return out.push_back({"the current script thread doesn't run the story program; try again", false}), out;
        if (!q8(f.runner + kRunnerTicking))  // it would sit in the queue until the mission ends
            return out.push_back({"the runner is paused (a mission is probably in progress): refused, nothing done", false}), out;
        FnRef fn{kPostNodeEvent, 0, f.prog};
        uint64_t args[3] = {f.runner, (node & 0xFFFFFFFF) | (kind << 32), port & 0xFFFFFFFF};
        DWORD x = scriptCall(f.thread, &fn, 3, args);
        out.push_back({x == kNoResult ? "PostNodeEvent did not return: the script thread is suspect (reload the game)"
                       : x        ? "PostNodeEvent faulted " + hex(x)
                                  : "posted {node " + hex(node) + ", kind " + std::to_string(kind) + ", port " + hex(port) +
                                 "}: applies on the runner's next tick",
                       !x});
        vhLog("flow post node %08llX kind %llu port %08llX -> %s", node, kind, port, x ? "fault" : "ok");
    } else if (!sub.empty()) {  // without this flowRun answers 1 for a line that did nothing
        out.push_back({"flow: nothing done, no such command: " + sub + " (active, finished, node, ctl, stop, start, jump, guid, "
                       "pass, arm, post, phoneobjects, phonecalls, phonecache)", false});
    }
    return out;
}

// ViceHook.ini [phone] tiles=0: no tile is added. Reading the home screen is a switch of its own ([phone] read, below).
static IniSwitch g_tilesSwitch(L"phone", L"tiles", "phone: tiles from plugins are off ([phone] tiles=0 in ViceHook.ini)");
bool phoneTilesOff() { return g_tilesSwitch.off(); }

namespace {
// Under g_phoneMx. Its badge waits for the open phone, where a tile of this id from before a reload may still be.
void phoneBadgePut(PhoneApp& p, bool on) {
    p.badge = on;
    if (g_phoneField) p.badgeNew = true, g_badgeUntil = GetTickCount64() + kBadgeWaitMs;
}
void phoneAppPut(uint32_t id, uint64_t icon) {
    PhoneApp& p = g_phoneApps[g_phoneAppN];
    p = {id, icon, 0, false, false};
    phoneBadgePut(p, false);
    g_phoneAppN++;
}
}  // namespace

VH_API BOOL phoneAppAdd(uint32_t id, uint64_t icon) {
    if (!id || phoneTilesOff() || !storyLayoutKnown() || !patternNeed({P_NEWOBJ, P_YOUNG_SPACE}).empty()) return FALSE;  // the phone list's layout
    std::lock_guard<std::mutex> lock(g_phoneMx);
    for (int a = 0; a < g_phoneAppN; a++)
        if (g_phoneApps[a].id == id) return g_phoneApps[a].icon = icon, TRUE;
    if (g_phoneAppN == kMaxPhoneApps || !nativeWatch(kFieldChanged, &phoneWatch)) return FALSE;
    phoneAppPut(id, icon);
    return TRUE;
}

VH_API BOOL phoneAppRemove(uint32_t id) {
    std::lock_guard<std::mutex> lock(g_phoneMx);
    for (int a = 0; a < g_phoneAppN; a++)
        if (g_phoneApps[a].id == id) {  // the ones after it move up, so the others keep their order on the phone
            std::copy(g_phoneApps + a + 1, g_phoneApps + g_phoneAppN, g_phoneApps + a);
            return g_phoneAppN--, TRUE;
        }
    return FALSE;
}

VH_API BOOL phoneAppBadge(uint32_t id, BOOL on) {
    std::lock_guard<std::mutex> lock(g_phoneMx);
    for (int a = 0; a < g_phoneAppN; a++) {
        PhoneApp& p = g_phoneApps[a];
        if (p.id != id) continue;
        if (p.badge != (on != FALSE)) phoneBadgePut(p, on != FALSE);  // the phone may be open
        return TRUE;
    }
    return FALSE;
}

VH_API int phoneAppShown(uint32_t id) {
    std::lock_guard<std::mutex> lock(g_phoneMx);
    for (int a = 0; a < g_phoneAppN; a++)
        if (g_phoneApps[a].id == id) return g_phoneApps[a].shown;
    return -1;
}

// Reading the home screen starts at a plugin's first call (the watchers on the script thread), once; ViceHook.ini [phone]
// read=0 keeps it off, so phoneHomeApps, phoneHomeStatus and phoneHomeGeneration give -1 and phoneFocusedApp 0.
static bool phoneReadOn() {
    if (g_phoneRead) return true;
    static const bool off = GetPrivateProfileIntW(L"phone", L"read", 1, (vhDir() + L"\\ViceHook.ini").c_str()) == 0;
    static bool said;
    if (off) {
        if (!said) said = true, vhLog("phone: a plugin asked to read the home screen; off ([phone] read=0 in ViceHook.ini)");
        return false;
    }
    if (!(nativeWatch(kFieldChanged, &phoneWatch) && nativeWatch(kPollEvent, &phonePoll))) return false;
    g_phoneRead = true;
    vhLog("phone: reading the home screen, for a plugin that asked ([phone] read=0 in ViceHook.ini turns it off)");
    return true;
}

// The ids of the game's tiles on the phone's home screen, as the list was last seen (the game builds it each time the phone
// opens): up to CAP of them into OUT, and the number there are (count with CAP 0). 0 until the phone has been opened, -1 when
// this build's phone is not known or this is not the script thread (the first call starts the looking).
// The reminders card of the phone's home screen as it was last seen (sdk/inc/main.h). As phoneHomeApps: the first call starts the
// looking.
VH_API int phoneReminders(VhPhoneReminder* out, int cap) {
    if (cap < 0 || (cap && !out) || !storyLayoutKnown() || !patternNeed({P_YOUNG_SPACE}).empty()) return -1;
    if (!phoneReadOn()) return -1;
    std::lock_guard<std::mutex> lock(g_phoneMx);
    for (int i = 0; i < cap && i < g_reminderN; i++) out[i] = g_reminders[i];
    return g_reminderN;
}

VH_API int phoneHomeApps(uint32_t* out, int cap) {
    if (cap < 0 || (cap && !out) || !storyLayoutKnown() || !patternNeed({P_YOUNG_SPACE}).empty()) return -1;
    if (!phoneReadOn()) return -1;
    std::lock_guard<std::mutex> lock(g_phoneMx);
    for (int i = 0; i < cap && i < g_homeN; i++) out[i] = g_homeIds[i];
    return g_homeN;
}

// The game's tiles on the phone's home screen with their flags words, copied together in one pass: up to CAP of each into IDS
// and FLAGS (the same order as phoneHomeApps), and how many tiles there are (call it with CAP 0 to count). Bit 0 of a flags word is
// the red notification badge (seen on 3 of the 10 tiles of a new story game: messages, fitness, social media); the other bits are
// not known. As phoneHomeApps otherwise.
VH_API int phoneHomeStatus(uint32_t* ids, uint32_t* flags, int cap) {
    if (cap < 0 || (cap && (!ids || !flags)) || !storyLayoutKnown() || !patternNeed({P_YOUNG_SPACE}).empty()) return -1;
    if (!phoneReadOn()) return -1;
    std::lock_guard<std::mutex> lock(g_phoneMx);
    for (int i = 0; i < cap && i < g_homeN; i++) ids[i] = g_homeIds[i], flags[i] = g_homeFlags[i];
    return g_homeN;
}

// A counter that changes each time the phone's home list is rebuilt (the phone was opened again) or one of its tiles changes (a badge came or
// went), so a mod can tell a new grid from the same one. -1 as phoneHomeApps (which also starts the looking on the script thread).
VH_API int phoneHomeGeneration() {
    if (!storyLayoutKnown() || !patternNeed({P_YOUNG_SPACE}).empty()) return -1;
    if (!phoneReadOn()) return -1;
    return static_cast<int>(g_homeGen.load() & 0x7FFFFFFF);
}

// The tile that has focus on the phone's home screen (its app id), 0 when none has been seen. The first call starts the
// looking; -1 values are not used: 0 also means this build's phone is not known.
VH_API uint32_t phoneFocusedApp() {
    if (!storyLayoutKnown() || !patternNeed({P_YOUNG_SPACE}).empty()) return 0;
    if (!phoneReadOn()) return 0;
    return g_phoneFocus;
}

// ---- The phone's text messages (B41, build 1.0.2.1) ------------------------
// The player's message history is a Dictionary<int thread, List<int message>> in the shared program 08D17348: its
// entries are a native array whose element type is T16262 (0x18-byte entries {u32 hash = key & 0x7FFFFFFF, -1 when
// free; i32 next; u64 key; value}), each value a T6358 list {+8 native array of u32 message keys, +0x10 u32 count}.
// A native array: {-0x20 its own tag, -0x18 u32 count, u32 room, -0x10 element size, -0x08 flags, +0 element type,
// items from +8} for the entries; for a list's keys the element type is at +0x20 and the items from +0x28. Found by the
// element type in the GC spaces (second test PC, b41k-b41n, 2026-12-20). A message key is the message's text label.
namespace {
constexpr uint32_t kThreadEntryType = 16262, kThreadListType = 6358;
struct PhoneThread { uint32_t thread; std::vector<uint32_t> messages; };
// One store's threads, from its entries array
std::vector<PhoneThread> threadsAt(uint64_t entries, uint64_t listRec, std::string* why) {
    std::vector<PhoneThread> out;
    const uint32_t count = q32(entries - 0x18), size = q32(entries - 0x10);
    if (size != 0x18 || count > 4096) return *why = "the message store isn't as expected (entry size " + std::to_string(size) + ")", out;
    for (uint32_t i = 0; i < count; i++) {
        const uint64_t e = entries + 8 + 0x18ull * i;
        if (static_cast<int32_t>(q32(e)) < 0) continue;  // a free entry
        const uint64_t list = q64(e + 0x10), arr = q64(list + 8);
        if (!is(list, listRec)) continue;
        PhoneThread t{static_cast<uint32_t>(q64(e + 8)), {}};
        const uint32_t n = q32(list + 0x10);
        if (n > 4096 || n > q32(arr + 8) || q32(arr + 0x10) != 4) continue;
        t.messages.resize(n);
        if (n && !rd(arr + 0x28, t.messages.data(), n * 4ull)) continue;
        out.push_back(std::move(t));
    }
    return out;
}
// The store last found: the Dictionary that owns its entries array, the field that holds the array and the program the
// types came from. Each call checks them and reads through them; a miss scans the heaps again (85 ms on the test save, b41t), so a
// mod that reads every thread at once pays one scan, not one a call. A field that now points at another entries
// array (the dictionary grew) is followed without a scan. shortcut: with no owner found, the entries array itself is
// kept and checked by its type only, so a grown dictionary is missed until the next scan; seen on no run so far.
struct StoreCache { uint64_t prog = 0, owner = 0, ownerRec = 0, entries = 0; uint32_t off = 0; int64_t delta = 0; int scans = 0; };
StoreCache g_store;
uint64_t storeCached(uint64_t prog, uint64_t entryRec, uint64_t listRec) {
    const StoreCache& c = g_store;
    if (!c.entries || c.prog != prog) return 0;
    if (!c.owner) return is(c.entries, entryRec) && is(q64(c.entries + 24), listRec) ? c.entries : 0;
    if (!is(c.owner, c.ownerRec)) return 0;
    const uint64_t e = q64(c.owner + c.off) + c.delta;
    return is(e, entryRec) ? e : 0;
}
// Scans for the store and the Dictionary that holds it: a word in the heaps that points at the entries array (or at
// its header, up to 0x20 before), in an object up to 0x80 bytes before it that is a Dictionary.
uint64_t storeScan(uint64_t prog, uint64_t entryRec, uint64_t listRec, std::string* why) {
    std::vector<uint64_t> stores;
    scanHeaps([&](uint64_t at, uint64_t h) {
        if (h == entryRec && is(q64(at + 24), listRec) && stores.size() < 8 && std::find(stores.begin(), stores.end(), at) == stores.end())
            stores.push_back(at);  // first value a thread list
    });
    g_store = {prog, 0, 0, 0, 0, 0, g_store.scans + 1};
    if (stores.empty()) return *why = "the message store isn't in the script heaps", 0;
    if (stores.size() > 1) {  // shortcut: the first is taken; one store was seen on every run since the scan stopped walking one allocation twice
        static size_t told;
        if (stores.size() != told) vhLog("phoneThreads: %zu message stores in the heaps, the first taken", stores.size()), told = stores.size();
    }
    const uint64_t at = stores[0];
    StoreCache c{prog, 0, 0, at, 0, 0, g_store.scans};
    scanHeaps([&](uint64_t r, uint64_t v) {  // V: the word itself (its top byte cleared; a heap address has none)
        if (c.owner || v > at || at - v > 0x20) return;
        for (uint32_t off = 8; off <= 0x80; off += 8)
            if (dictionary(r - off)) { c.owner = r - off, c.ownerRec = q64(c.owner) & kHeaderMask, c.off = off, c.delta = static_cast<int64_t>(at - v); return; }
    });
    g_store = c;
    vhLog("phoneThreads: the message store found at 0x%llX (scan %d), %s", static_cast<unsigned long long>(at), c.scans,
          c.owner ? ("owner Dictionary " + hex(c.owner) + " field +" + std::to_string(c.off) + (c.delta ? " (to the array's header -" + std::to_string(c.delta) + ")" : "")).c_str()
                  : "no owner found: the array itself is kept");
    return at;
}
std::vector<PhoneThread> phoneThreadsRead(std::string* why) {
    const uint64_t thread = scriptThread(), prog = thread ? libProgram(thread, false) : 0;
    const uint64_t entryRec = prog ? typeRecord(prog, kThreadEntryType) : 0, listRec = prog ? typeRecord(prog, kThreadListType) : 0;
    if (!entryRec || !listRec) return *why = "program 08D17348 not found", std::vector<PhoneThread>{};
    uint64_t at = storeCached(prog, entryRec, listRec);
    if (!at && !(at = storeScan(prog, entryRec, listRec, why))) return {};
    std::vector<PhoneThread> t = threadsAt(at, listRec, why);
    if (why->empty()) return t;
    g_store.entries = 0;  // read wrong: scan next time
    return {};
}
// flow phonecache [show|spoil]: the cache's state, or (tests) point the owner's field 8 bytes off, so the next call
// finds it wrong and scans again
std::string phoneCacheCommand(const std::string& sub) {
    StoreCache& c = g_store;
    if (sub == "spoil") {
        if (!c.entries) return "nothing cached";
        if (c.owner) c.off += 8; else c.entries += 8;
    } else if (!sub.empty() && sub != "show") return "flow phonecache [show|spoil]";
    return "phonecache scans " + std::to_string(c.scans) + " entries " + hex(c.entries) + " owner " + hex(c.owner) + " field +" + std::to_string(c.off) + (sub == "spoil" ? " (spoiled)" : "");
}
// The read state (B41 slice 2b): each message's flags word, in a table of the script program 48391B87 (type T3715: a
// native array of {u32 message key, u32 flags}, 5280 slots on 1.0.2.1, the save's ScriptTextMessage #2c453141[] slot
// for slot; second test PC, b41u, b41v). The masks are the message script's own, as the save editor decoded them
// (gta6-save-editor research/pso/findings/content.md). The table is found by its element type, in the native array
// form the store has, and kept until the store's cache scans again (a save load makes a new store, b41l3); its type
// is checked on every call too.
constexpr uint32_t kReadStateProgram = 0x48391B87, kReadStateType = 3715;
struct StateCache { uint64_t table = 0; int storeScan = -1; };
StateCache g_state;
bool stateType(uint64_t rec) { return rec && q32(rec + kRecIndex) == kReadStateType && q32(q64(rec + kRecProgram) + 0x10) == kReadStateProgram; }
// The thread order (B41 slice 2b): a list of the same program (type T1625, 200 slots on 1.0.2.1) holds every thread,
// newest first; each lead's phone list (type T3972) is that order with the other phone's threads left out (second test PC,
// b41z). Found by its element type, as the read state is, and checked on every call to hold only the store's threads.
constexpr uint32_t kThreadOrderType = 1625;
struct OrderCache { uint64_t list = 0; int storeScan = -1; };
OrderCache g_order;
bool orderType(uint64_t rec) { return rec && q32(rec + kRecIndex) == kThreadOrderType && q32(q64(rec + kRecProgram) + 0x10) == kReadStateProgram; }
// The list's filled items when every one is a thread of THREADS, else empty
std::vector<uint32_t> orderAt(uint64_t a, const std::unordered_set<uint32_t>& threads) {
    std::vector<uint32_t> items(q32(a + 8) <= 4096 ? q32(a + 8) : 0), out;
    if (items.empty() || !rd(a + 0x28, items.data(), items.size() * 4)) return out;
    for (uint32_t k : items)
        if (k && !threads.count(k)) return {};
        else if (k) out.push_back(k);
    return out;
}
// The store's threads, newest first, from that list; empty with WHY when it can't be found. Call after phoneThreadsRead.
std::vector<uint32_t> threadOrder(const std::unordered_set<uint32_t>& threads, std::string* why) {
    const uint64_t tag = g_store.entries ? q64(g_store.entries - 0x20) : 0;
    if (!tag) return *why = "no message store", std::vector<uint32_t>{};
    if (g_order.storeScan == g_store.scans && g_order.list && q64(g_order.list) == tag && orderType(q64(g_order.list + 0x20)))
        if (std::vector<uint32_t> o = orderAt(g_order.list, threads); !o.empty()) return o;
    uint64_t best = 0;
    size_t bestN = 0;
    std::unordered_map<uint64_t, bool> recs;
    std::vector<uint64_t> lists;
    scanHeaps([&](uint64_t p, uint64_t v, const uint64_t* w, size_t left) {
        if (v != tag || left < 5 || static_cast<uint32_t>(w[2]) != 4 || lists.size() >= 64) return;
        const auto r = recs.try_emplace(w[4], false);
        if (r.second) r.first->second = orderType(w[4]);
        if (r.first->second) lists.push_back(p);
    });
    for (uint64_t p : lists)  // the one holding the most of the store's threads, and nothing else
        if (const size_t n = orderAt(p, threads).size(); n > bestN) best = p, bestN = n;
    g_order = {best, g_store.scans};
    if (!best) return *why = "the thread order isn't in the script heaps", std::vector<uint32_t>{};
    vhLog("phoneThreads: the thread order found at 0x%llX (%zu of %zu threads, %zu lists of its type)", static_cast<unsigned long long>(best), bestN,
          threads.size(), lists.size());
    return orderAt(best, threads);
}
// Every message's flags in the table, by key; empty with WHY when the table can't be found. Call after phoneThreadsRead.
// The table's address, 0 with WHY when it can't be found. Call after the store is found (its tag).
uint64_t stateTable(std::string* why) {
    const uint64_t tag = g_store.entries ? q64(g_store.entries - 0x20) : 0;  // the native arrays' tag, as the store's
    if (!tag) return *why = "no message store", 0;
    uint64_t a = g_state.storeScan == g_store.scans ? g_state.table : 0;
    if (a && !(q64(a) == tag && q32(a + 0x10) == 8 && stateType(q64(a + 0x20)))) a = 0;
    if (!a) {
        std::vector<uint64_t> found;
        std::unordered_map<uint64_t, bool> recs;  // each element type checked once
        scanHeaps([&](uint64_t p, uint64_t v, const uint64_t* w, size_t left) {
            if (v != tag || left < 5 || static_cast<uint32_t>(w[2]) != 8 || found.size() >= 4) return;  // +0x10 element size
            const auto r = recs.try_emplace(w[4], false);  // +0x20 element type
            if (r.second) r.first->second = stateType(w[4]);
            if (r.first->second && std::find(found.begin(), found.end(), p) == found.end()) found.push_back(p);
        });
        g_state = {found.empty() ? 0 : found[0], g_store.scans};
        if (found.empty()) return *why = "the messages' read state isn't in the script heaps", 0;
        vhLog("phoneThreads: the messages' read state found at 0x%llX (%u slots)%s", static_cast<unsigned long long>(found[0]), q32(found[0] + 8),
              found.size() > 1 ? ", the first of more than one" : "");  // shortcut: the first is taken; one was seen on every run
        a = found[0];
    }
    return a;
}
// The table's {key, flags} cells, empty with WHY when it can't be read. Read once a frame (flowTick counts them) and kept for
// the rest of it: a mod asking for every message's state read the whole 42 KB table for each (229 calls 0.19 s, and 0.8 s
// to 1.2 s when the PC was busy, second test PC, b41k3 and b41r1).
const std::vector<uint32_t>& stateCells(std::string* why) {
    static std::vector<uint32_t> cells;
    static uint64_t frame = ~0ull;
    static int scans = -1;
    if (frame == g_flowFrame.load() && scans == g_store.scans && !cells.empty()) return cells;  // no reads at all
    const uint64_t a = stateTable(why);
    cells.clear(), frame = ~0ull;
    const uint32_t n = a ? q32(a + 8) : 0;
    if (!a || n > 65536) return cells;
    cells.resize(n * 2ull);
    if (!rd(a + 0x28, cells.data(), cells.size() * 4)) return cells.clear(), g_state.table = 0, *why = "the messages' read state can't be read", cells;
    frame = g_flowFrame.load(), scans = g_store.scans;
    return cells;
}
std::unordered_map<uint32_t, uint32_t> messageStates(std::string* why) {
    std::unordered_map<uint32_t, uint32_t> out;
    const std::vector<uint32_t>& cells = stateCells(why);
    for (size_t i = 0; i + 1 < cells.size(); i += 2)
        if (cells[i]) out[cells[i]] = cells[i + 1];
    return out;
}
// Contacts and SIMs (B41 slice 3, second test PC, b41c1 and b41c2, build 1.0.2.1). Each lead's phone is a SIM. Four native arrays,
// in the form the store's are, found by element type:
//   contacts 48391B87:T3384, 200 x 44 bytes {u32 contact = joaat of its name, u32 SIM ids x 8, u32 how many, u32 flag}
//   SIMs     48391B87:T141,  4 x 28 bytes {u32 SIM id, 5 words not known, u32 the phone's newest thread}; the test
//            save has 3, the third (26A2B782, its lead 0C5B75FB) with no threads (second test PC, b41k1)
//   leads    B6CB0CEB:T9685, Dictionary<int lead, int SIM> entries {i32 hash, i32 next, u32 key, u32 value};
//            the keys are joaat("player_jason"), joaat("player_lucia") and the third's
//   lists    B6CB0CEB:T602,  Dictionary<int SIM, List> entries {i32 hash, i32 next, u32 key, pad, u64 value}: the
//            List (E435BF6C:T533, +8 its 48391B87:T3972 array, +0x10 count) is that phone's threads in its Messages order.
//            Three dictionaries have this entry type (b41k1): the one whose values are such Lists is taken
// They are kept until the store's cache scans again, as the read state is, and checked on every call.
constexpr uint32_t kSimProgram = 0xB6CB0CEB, kSimListProgram = 0xE435BF6C, kPhoneListType = 3972;
bool typeIs(uint64_t rec, uint32_t prog, uint32_t idx) { return rec && q32(rec + kRecIndex) == idx && q32(q64(rec + kRecProgram) + 0x10) == prog; }
struct SimArrays { uint64_t at[4] = {}; int storeScan = -1; ULONGLONG when = 0; };
enum { kContacts, kSims, kLeads, kLists };
struct SimKind { uint32_t prog, type, size; const char* what; };
constexpr SimKind kSimKinds[4] = {{kReadStateProgram, 3384, 44, "contacts"}, {kReadStateProgram, 141, 28, "SIMs"},
                                  {kSimProgram, 9685, 16, "leads' SIMs"}, {kSimProgram, 602, 24, "SIMs' thread lists"}};
SimArrays g_simArrays;
// A dictionary of the lists' kind with an entry whose key is one of the SIMs in array SIMS and whose value is a thread
// List. A slot never used is all zero (b41k2: the right dictionary has 3 slots, 2 used), so a value of 0 is skipped.
bool holdsLists(uint64_t a, uint64_t sims) {
    const uint32_t n = q32(a + 8), ns = sims ? q32(sims + 8) : 0;
    for (uint32_t i = 0; i < n && i < 64; i++) {
        const uint64_t e = a + 0x28 + 24ull * i, v = q64(e + 16);
        if (static_cast<int32_t>(q32(e)) < 0 || !v || !typeIs(q64(v) & kHeaderMask, kSimListProgram, 533)) continue;
        for (uint32_t k = 0; k < ns && k < 64; k++)
            if (const uint32_t sim = q32(sims + 0x28 + 28ull * k); sim && sim == q32(e + 8)) return true;
    }
    return false;
}
// The array of kind K, 0 with WHY when it can't be found. Call after the store is found (its tag).
uint64_t simArray(int k, std::string* why) {
    const uint64_t tag = g_store.entries ? q64(g_store.entries - 0x20) : 0;
    if (!tag) return *why = "no message store", 0;
    auto ok = [&](int i, uint64_t a) {
        return a && q64(a) == tag && q32(a + 0x10) == kSimKinds[i].size && typeIs(q64(a + 0x20), kSimKinds[i].prog, kSimKinds[i].type) &&
               (i != kLists || holdsLists(a, g_simArrays.at[kSims]));
    };
    SimArrays& c = g_simArrays;
    // a table found is checked on every call; one not found is looked for again after 10 s, or when the store moves (b41k2:
    // a scan on every call cost 70 ms each)
    if (c.storeScan != g_store.scans || (c.at[k] ? !ok(k, c.at[k]) : GetTickCount64() - c.when > 10000)) {
        SimArrays f;
        f.storeScan = g_store.scans, f.when = GetTickCount64();
        std::vector<uint64_t> found[4];
        std::unordered_map<uint64_t, int> recs;  // each element type checked once: its kind, -1 for none
        scanHeaps([&](uint64_t p, uint64_t v, const uint64_t* w, size_t left) {
            if (v != tag || left < 5) return;
            const auto r = recs.try_emplace(w[4], -1);
            if (r.second)
                for (int i = 0; i < 4; i++)
                    if (typeIs(w[4], kSimKinds[i].prog, kSimKinds[i].type)) r.first->second = i;
            const int i = r.first->second;
            if (i >= 0 && static_cast<uint32_t>(w[2]) == kSimKinds[i].size && found[i].size() < 16) found[i].push_back(p);
        });
        c = f;  // the SIMs (kind 1) are set before the lists (kind 3) are checked against them
        for (int i = 0; i < 4; i++)  // shortcut: the first that fits is taken; one of each fit on every run
            for (uint64_t a : found[i])
                if (!c.at[i] && ok(i, a)) c.at[i] = a;
        f = c;
        vhLog("phoneSims: contacts 0x%llX, SIMs 0x%llX, leads 0x%llX, thread lists 0x%llX (scan %d; arrays of each type %d %d %d %d)",
              static_cast<unsigned long long>(f.at[0]), static_cast<unsigned long long>(f.at[1]), static_cast<unsigned long long>(f.at[2]),
              static_cast<unsigned long long>(f.at[3]), f.storeScan, static_cast<int>(found[0].size()), static_cast<int>(found[1].size()), static_cast<int>(found[2].size()), static_cast<int>(found[3].size()));
    }
    if (!c.at[k]) *why = std::string("the phone's ") + kSimKinds[k].what + " aren't in the script heaps";
    return c.at[k];
}
// Kind K's elements as words, empty with WHY when they can't be read
std::vector<uint32_t> simWords(int k, std::string* why) {
    std::vector<uint32_t> w;
    const uint64_t a = simArray(k, why);
    const uint32_t n = a ? q32(a + 8) : 0;
    if (!a || n > 4096) return w;
    w.resize(n * (kSimKinds[k].size / 4ull));
    if (!rd(a + 0x28, w.data(), w.size() * 4)) w.clear(), g_simArrays.at[k] = 0, *why = std::string("the phone's ") + kSimKinds[k].what + " can't be read";
    return w;
}
// The store found (cached or scanned), as phoneMessageState wants it
// Once found in a frame, taken as found for the rest of it: each look walks the script's imports and checks the store
// with a VirtualQuery per read, about a thousand of them, so a mod asking for every message's state paid that for each
// (229 calls 1.8 s on a busy PC, second test PC, b41s1).
bool storeReady() {
    static uint64_t okFrame = ~0ull;
    if (okFrame == g_flowFrame.load() && g_store.entries) return true;
    std::string why;
    const uint64_t thread = scriptThread(), prog = thread ? libProgram(thread, false) : 0;
    const uint64_t entryRec = prog ? typeRecord(prog, kThreadEntryType) : 0, listRec = prog ? typeRecord(prog, kThreadListType) : 0;
    const bool ok = entryRec && listRec && (storeCached(prog, entryRec, listRec) || !phoneThreadsRead(&why).empty());
    okFrame = ok ? g_flowFrame.load() : ~0ull;
    return ok;
}
void simLog(const std::string& why) {
    static std::string last;
    if (why != last) vhLog("phoneSims: %s", why.empty() ? "readable again" : why.c_str()), last = why;
}
}  // namespace

// The phone's message threads and their messages (sdk/inc/main.h). Script thread; -1 when this build isn't known.
VH_API int phoneThreads(VhPhoneThread* out, int cap) {
    if (cap < 0 || (cap && !out) || !onScriptThread() || !storyLayoutKnown() || !patternNeed({P_OLD_SPACE, P_YOUNG_SPACE}).empty()) return -1;
    std::string why;
    std::vector<PhoneThread> t = phoneThreadsRead(&why);
    if (!why.empty()) {
        static std::string last;
        if (why != last) vhLog("phoneThreads: %s", why.c_str()), last = why;
        return -1;
    }
    std::unordered_map<uint32_t, uint32_t> st;
    if (cap) {
        st = messageStates(&why);
        static std::string last;
        if (why != last) vhLog("phoneThreads: %s", why.empty() ? "the read state is readable again" : why.c_str()), last = why;
        // newest first, as the order list has them; a thread it doesn't hold yet goes after, in the store's order
        std::string owhy;
        std::unordered_set<uint32_t> keys;
        for (const PhoneThread& x : t) keys.insert(x.thread);
        const std::vector<uint32_t> order = threadOrder(keys, &owhy);
        static std::string lastOrder;
        if (owhy != lastOrder) vhLog("phoneThreads: %s", owhy.empty() ? "the thread order is readable again" : owhy.c_str()), lastOrder = owhy;
        std::unordered_map<uint32_t, size_t> place;
        for (size_t i = 0; i < order.size(); i++) place.emplace(order[i], i);
        std::stable_sort(t.begin(), t.end(), [&](const PhoneThread& a, const PhoneThread& b) {
            const auto pa = place.find(a.thread), pb = place.find(b.thread);
            return (pa == place.end() ? SIZE_MAX : pa->second) < (pb == place.end() ? SIZE_MAX : pb->second);
        });
    }
    for (int i = 0; i < cap && i < static_cast<int>(t.size()); i++) {
        int unread = st.empty() ? -1 : 0;
        for (uint32_t m : t[i].messages)
            if (const auto s = st.find(m); s != st.end() && (s->second & 0xFF000) == 0x1000) unread++;
        out[i] = {t[i].thread, static_cast<int>(t[i].messages.size()), t[i].messages.empty() ? 0 : t[i].messages.back(), unread};
    }
    return static_cast<int>(t.size());
}

VH_API int phoneMessageState(uint32_t message) {
    if (!onScriptThread() || !storyLayoutKnown() || !patternNeed({P_OLD_SPACE, P_YOUNG_SPACE}).empty()) return -1;
    // one message: the caches checked and the table searched, no read of the store (b41o3: a mod asking for every
    // message's state read the whole store each time, 2 s for 229)
    std::string why;
    if (!storeReady()) return -1;
    const std::vector<uint32_t>& cells = stateCells(&why);
    for (size_t i = 0; i + 1 < cells.size(); i += 2)
        if (message && cells[i] == message) return static_cast<int>(cells[i + 1] & 0x7FFFFFFF);
    return -1;
}

VH_API int phoneMessages(uint32_t thread, uint32_t* out, int cap) {
    if (cap < 0 || (cap && !out) || !onScriptThread() || !storyLayoutKnown() || !patternNeed({P_OLD_SPACE, P_YOUNG_SPACE}).empty()) return -1;
    std::string why;
    for (const PhoneThread& t : phoneThreadsRead(&why))
        if (t.thread == thread) {
            for (int i = 0; i < cap && i < static_cast<int>(t.messages.size()); i++) out[i] = t.messages[i];
            return static_cast<int>(t.messages.size());
        }
    return -1;
}

// The phone's contacts, its SIMs and each SIM's threads (sdk/inc/main.h). Script thread; -1 when they can't be read.
VH_API int phoneContacts(VhPhoneContact* out, int cap) {
    if (cap < 0 || (cap && !out) || !onScriptThread() || !storyLayoutKnown() || !patternNeed({P_OLD_SPACE, P_YOUNG_SPACE}).empty() || !storeReady()) return -1;
    std::string why;
    const std::vector<uint32_t> w = simWords(kContacts, &why);
    simLog(why);
    if (w.empty()) return -1;
    int n = 0;
    for (size_t e = 0; e + 11 <= w.size(); e += 11) {
        if (!w[e] || w[e + 9] > 8) continue;  // a free slot, or not a contact
        if (n < cap) {
            out[n] = {w[e], static_cast<int>(w[e + 9]), {}};
            for (uint32_t i = 0; i < w[e + 9] && i < 4; i++) out[n].sims[i] = w[e + 1 + i];
        }
        n++;
    }
    return n;
}

VH_API int phoneSims(VhPhoneSim* out, int cap) {
    if (cap < 0 || (cap && !out) || !onScriptThread() || !storyLayoutKnown() || !patternNeed({P_OLD_SPACE, P_YOUNG_SPACE}).empty() || !storeReady()) return -1;
    std::string why;
    const std::vector<uint32_t> s = simWords(kSims, &why);
    std::vector<uint32_t> l = s.empty() ? s : simWords(kLeads, &why);  // the leads are a dictionary: {hash, next, lead, SIM}
    simLog(why);
    if (s.empty()) return -1;
    int n = 0;
    for (size_t e = 0; e + 7 <= s.size(); e += 7) {
        if (!s[e]) continue;
        uint32_t lead = 0;
        for (size_t d = 0; d + 4 <= l.size(); d += 4)
            if (static_cast<int32_t>(l[d]) >= 0 && l[d + 3] == s[e]) lead = l[d + 2];
        if (n < cap) out[n] = {s[e], lead, s[e + 6]};
        n++;
    }
    return n;
}

VH_API int phoneSimThreads(uint32_t sim, uint32_t* out, int cap) {
    if (cap < 0 || (cap && !out) || !onScriptThread() || !storyLayoutKnown() || !patternNeed({P_OLD_SPACE, P_YOUNG_SPACE}).empty() || !storeReady()) return -1;
    std::string why;
    const std::vector<uint32_t> d = simWords(kLists, &why);  // {hash, next, SIM, pad, List lo, List hi}
    simLog(why);
    const uint64_t tag = q64(g_store.entries - 0x20);
    for (size_t e = 0; e + 6 <= d.size(); e += 6) {
        if (static_cast<int32_t>(d[e]) < 0 || d[e + 2] != sim || !sim) continue;
        const uint64_t list = d[e + 4] | static_cast<uint64_t>(d[e + 5]) << 32, arr = q64(list + 8);
        const uint32_t n = q32(list + 0x10);
        if (!typeIs(q64(list) & kHeaderMask, kSimListProgram, 533) || q64(arr) != tag || !typeIs(q64(arr + 0x20), kReadStateProgram, kPhoneListType) ||
            q32(arr + 0x10) != 4 || n > q32(arr + 8)) {
            simLog("SIM " + hex(sim) + "'s thread list isn't as expected");
            return -1;
        }
        std::vector<uint32_t> t(n);
        if (n && !rd(arr + 0x28, t.data(), n * 4ull)) return -1;
        for (int i = 0; i < cap && i < static_cast<int>(n); i++) out[i] = t[i];
        return static_cast<int>(n);
    }
    return -1;
}

// ---- The phone's calls (phoneCall) ------------------------------------------------------------------------------
// The story's call manager, 17CA1D94:T2388, holds the call that is on now. Read in the scripts; dialing and
// talking were seen in game, ringing and an incoming call weren't:
//   manager  T2388: +8 its T2020 (whose +24 is the current call, null for none), +44 the contact the player is dialling.
//            By the scripts, dialling a contact with no call to give shows the dial screen for about 20 s and makes no
//            call object. Not seen: both dials in game got one after about 11 s.
//   call     T2014: +8 handle, +20 conversation, +24 its set, +40 contact, +48 direction (0 incoming), +64 flags,
//            +96 state (2 ended), +97 phase (-1 queued, 0 1 dialling, 2 3 ringing, 4 to 6 talking, 7 ended)
//            A queued call (phase -1) is told of as no call until it starts.
//   listener T3505: +8 the manager, +32 the calls waiting to be given, by contact. The game calls it when the player dials,
//            so the manager it points at is the live one, and a copy the collector left behind isn't read.
//   page     T1994, the Contacts app: +72 the manager, +160 its state (3 the list), +176 a contact's page is open, +180 whose
// The game drops the call right after phase 7, so the last one is kept and its end is told from the pointer going null
// or the handle changing. Nothing here writes to the game.
namespace {
constexpr uint32_t kCallTypes[3] = {2388, 2020, 2014};
constexpr uint32_t kCallAnswered = 2, kCallStopped = 4, kCallHungUp = 8, kCallTalk = 64, kCallMainDone = 128, kCallHeard = 256;
constexpr size_t kCallManagers = 8;
constexpr uint32_t kCallListener = 3505, kCallPageType = 1994;
struct CallRaw { int handle; uint32_t conversation, set, contact, flags; int direction, state, phase; };
struct CallWatch {
    VhPhoneCall now{0, 0, 0, 0, 0, 0, 0, -1, 0};
    bool talked = false;
    bool gone = true;      // the game dropped the call: the next one is new, even with the same handle
    uint32_t dialled = 0;  // the dialled contact already told of
    uint64_t at = 0;       // the call object last read
};
struct CallPair { uint64_t manager, listener; };
struct CallFinder {
    CallWatch watch;
    uint64_t prog = 0, rec[3] = {}, listenerRec = 0, pageRec = 0;
    std::vector<CallPair> managers;  // the one read, or none
    ULONGLONG progAt = 0, nextScan = 0, scanAt = 0;
    uint64_t frame = ~0ull;  // the tick the watch was last brought up to date
    uint64_t gc = 0;         // the heap's collection count at the last scan
    decltype(g_store.scans) storeScan = 0;  // the message store's scan count then: it scans again after a load
    bool young = false;  // a manager was in the young space, which the next collection empties
    bool again = false;  // look again on the next ask
};
CallFinder g_call;
std::atomic<bool> g_callDrop{false};

bool callOn(const VhPhoneCall& c) { return c.state >= VH_CALL_RINGING && c.state <= VH_CALL_TALKING; }

void callEnd(CallWatch& w) {
    const uint32_t f = w.now.flags;
    w.now.state = VH_CALL_ENDED;
    if ((f & kCallHeard) || ((f & kCallMainDone) && !(f & (kCallStopped | kCallHungUp)))) w.now.end = VH_CALL_HEARD;
    else w.now.end = w.talked || (f & (kCallAnswered | kCallTalk)) ? VH_CALL_HUNG_UP : VH_CALL_NOT_ANSWERED;
}

// One tick of the watch: RAW is the current call, null for none, DIALLED the contact being dialled. A call that another
// one replaces is ended first, and the new one is told of a tick later.
void callStep(CallWatch& w, const CallRaw* raw, uint32_t dialled) {
    if (!raw) {
        const bool dialOnly = callOn(w.now) && !w.now.handle;
        if (!dialled) w.dialled = 0;
        if (dialOnly && dialled == w.now.contact) return;
        if (callOn(w.now)) return callEnd(w), w.gone = true, void();
        w.gone = true;
        if (!dialled || dialled == w.dialled) return;
        w = CallWatch{};
        w.now.state = VH_CALL_DIALING, w.now.contact = w.dialled = dialled, w.now.direction = VH_CALL_OUTGOING;
        w.gone = false;
        return;
    }
    const bool same = !w.gone && w.now.handle == raw->handle;
    const bool dialOnly = callOn(w.now) && !w.now.handle && w.now.contact == raw->contact && raw->direction;
    if (!same && !dialOnly && callOn(w.now)) return callEnd(w), w.gone = true, void();
    if (raw->phase < 0) return;  // queued: it hasn't started
    w.dialled = dialled;
    if (!same && !dialOnly) w.now = VhPhoneCall{0, 0, 0, 0, 0, 0, 0, -1, 0}, w.talked = false;
    w.gone = false;
    const bool ended = w.now.state == VH_CALL_ENDED || raw->phase == 7 || raw->state == 2;
    if (raw->phase >= 4 && raw->phase <= 6) w.talked = true;
    w.now.contact = raw->contact, w.now.direction = raw->direction ? VH_CALL_OUTGOING : VH_CALL_INCOMING;
    w.now.set = raw->set, w.now.conversation = raw->conversation, w.now.handle = raw->handle;
    w.now.phase = raw->phase, w.now.flags = raw->flags;
    if (ended) callEnd(w);
    else w.now.state = raw->phase <= 1 ? VH_CALL_DIALING : raw->phase <= 3 ? VH_CALL_RINGING : VH_CALL_TALKING;
}

// The call object at AT, if it is one and its fields are in range.
bool callObject(uint64_t at, uint64_t rec, CallRaw& r) {
    uint8_t b[100];
    uint64_t head;
    auto i32 = [&](size_t o) { int32_t v; return memcpy(&v, b + o, 4), v; };
    if (!heapPtr(at) || !rd(at, b, sizeof(b))) return false;
    memcpy(&head, b, 8);
    r = {i32(8), static_cast<uint32_t>(i32(20)), static_cast<uint32_t>(i32(24)), static_cast<uint32_t>(i32(40)),
         static_cast<uint16_t>(i32(64)), b[48], static_cast<int8_t>(b[96]), static_cast<int8_t>(b[97])};
    return rec && (head & kHeaderMask) == rec && r.direction <= 2 && r.state >= 0 && r.state <= 2 && r.phase >= -1 && r.phase <= 7;
}

// -1 when MANAGER doesn't read as the call manager, 0 with no current call, 1 with one in R (its address in AT).
int callRead(uint64_t manager, const uint64_t (&rec)[3], CallRaw& r, uint32_t& dialled, uint64_t& at) {
    uint64_t m[6], q[4];
    if (!rec[0] || !rec[1] || !heapPtr(manager) || !rd(manager, m, sizeof(m)) || (m[0] & kHeaderMask) != rec[0]) return -1;
    if (!heapPtr(m[1]) || !rd(m[1], q, sizeof(q)) || (q[0] & kHeaderMask) != rec[1]) return -1;
    dialled = static_cast<uint32_t>(m[5] >> 32), at = q[3];
    return !at ? 0 : callObject(at, rec[2], r) ? 1 : -1;
}

// Brings the watch up to date from MANAGER; false when it can't be read, and the watch is left as it was.
bool callSample(CallWatch& w, uint64_t manager, const uint64_t (&rec)[3]) {
    CallRaw r;
    uint32_t dialled = 0;
    uint64_t at = 0;
    const int got = callRead(manager, rec, r, dialled, at);
    if (got < 0) return false;
    // The object the game just dropped is still there for a moment, with the flags that say how the call ended
    if (w.at && at != w.at && !w.gone && callObject(w.at, rec[2], r) && r.handle == w.now.handle)
        w.now.flags = r.flags, w.talked |= r.phase >= 4 && r.phase <= 6;
    if (got && at != w.at) callObject(at, rec[2], r);  // R was used for the old one
    callStep(w, got ? &r : nullptr, dialled);
    w.at = at;
    return true;
}

void callLog(const std::string& why) {
    static std::string last;
    if (why != last) vhLog("phoneCall: %s", why.empty() ? "readable again" : why.c_str()), last = why;
}

// The story's program, from the current script's imports or another running script's; 0 when none has it.
uint64_t storyProgram() {
    const uint64_t thread = scriptThread();
    if (const uint64_t p = thread ? importOf(q64(thread + 0x20), kStoryProgram) : 0) return p;
    uint32_t ids[64];
    const int running = scriptList(ids, nullptr, 64);
    for (int i = 0; i < running && i < 64; i++)
        if (const uint64_t w = wrapperOf(ids[i]), p = w ? importOf(q64(w + 0x270), kStoryProgram) : 0; p) return p;
    return 0;
}

// Whether LISTENER is the dial listener and points at MANAGER.
bool callPaired(uint64_t listener, uint64_t manager, uint64_t rec) {
    uint64_t l[2];
    return rec && heapPtr(listener) && rd(listener, l, sizeof(l)) && (l[0] & kHeaderMask) == rec && l[1] == manager;
}

// How many collections the script heap has had, 0 when that can't be read.
uint64_t callCollections() {
    const uint64_t block = reinterpret_cast<uint64_t>(vhGameBlock()), at = block ? q64(block + kTlsHeap) + kHeapCollections : 0;
    return at && readable(at, 8) ? q64(at) : 0;
}

// What a manager found AGE ms ago is worth: 0 read it, 1 read it but look again, 2 drop it. A collection moves everything
// out of the young space, so what was found there is a stale copy. In the old space it may be one, with intact bytes.
int callAge(bool young, uint64_t gcWas, uint64_t gcNow, ULONGLONG age) {
    if (young && gcNow != gcWas) return 2;
    return age >= (young ? 5000u : 60000u) && (gcNow != gcWas || !gcNow) ? 1 : 0;
}

// Whether REG, the calls waiting to be given (a Dictionary of Lists), has one for CONTACT: 1 yes, 0 no, -1 can't be read.
int callRegistered(uint64_t reg, uint32_t contact) {
    uint64_t r[5];
    if (!heapPtr(reg) || !rd(reg, r, sizeof(r))) return -1;
    const uint32_t count = static_cast<uint32_t>(r[3]), freed = static_cast<uint32_t>(r[4] >> 32);
    if (count > 4096 || freed > count) return -1;
    if (!r[2]) return count ? -1 : 0;
    uint32_t len = 0, used = 0;
    if (!heapPtr(r[2]) || !rd(r[2] + 8, &len, 4) || len > 4096 || count > len) return -1;
    int found = 0;
    for (uint32_t i = 0; i < count; i++) {
        struct { int32_t hash, next; uint32_t key, pad; uint64_t value; } e;
        static_assert(sizeof(e) == 24);
        if (!rd(r[2] + 0x28 + 24ull * i, &e, sizeof(e))) return -1;
        if (e.hash < 0) continue;  // a free slot
        used++;
        if (e.key != contact) continue;
        uint64_t l[3];
        if (!heapPtr(e.value) || !rd(e.value, l, sizeof(l))) return -1;
        const uint32_t n = static_cast<uint32_t>(l[2]);
        if (n > 4096 || (n && !heapPtr(l[1]))) return -1;
        found = n ? 1 : 0;
    }
    return used == count - freed ? found : -1;
}

struct CallPage { int state = -1; bool open = false; uint32_t contact = 0; };
// The Contacts app at AT, when it is MANAGER's and its fields are in range.
bool callPage(uint64_t at, uint64_t manager, CallPage& p) {
    uint8_t b[0xB8];
    uint64_t m;
    if (!heapPtr(at) || !rd(at, b, sizeof(b))) return false;
    memcpy(&m, b + 0x48, 8), memcpy(&p.state, b + 0xA0, 4), memcpy(&p.contact, b + 0xB4, 4);
    p.open = b[0xB0] == 1;
    return manager && m == manager && b[0xB0] <= 1;
}

// One read a tick. A manager that doesn't read any more, or that the dial listener no longer points at, is dropped.
bool callUpdate() {
    CallFinder& c = g_call;
    if (c.frame == g_flowFrame.load()) return !c.managers.empty();
    if (!c.managers.empty()) {
        const ULONGLONG age = GetTickCount64() - c.scanAt;
        const int old = callAge(c.young, c.gc, callCollections(), age);
        if (old == 2) c.managers.clear();
        else if (old || (c.storeScan != g_store.scans && age >= 5000)) c.again = true;
        c.managers.erase(std::remove_if(c.managers.begin(), c.managers.end(),
                                        [&](const CallPair& p) { return !callPaired(p.listener, p.manager, c.listenerRec); }),
                         c.managers.end());
    }
    while (!c.managers.empty() && !callSample(c.watch, c.managers[0].manager, c.rec)) c.managers.erase(c.managers.begin());
    if (c.managers.empty()) return false;
    c.frame = g_flowFrame.load();
    return true;
}

// Finds the manager when there is none or it is time to look again, at most once a second, or once in 10 s while the
// heap has none. A look walks the script heap, about 85 ms.
bool callReady() {
    CallFinder& c = g_call;
    const ULONGLONG now = GetTickCount64();
    if (!c.progAt || now - c.progAt >= 1000) {
        const uint64_t p = storyProgram();
        if (p != c.prog) {  // another story session: what was read before is over
            c = CallFinder{};
            c.prog = p;
            for (int i = 0; i < 3; i++)
                if (c.rec[i] = p ? typeRecord(p, kCallTypes[i]) : 0; !typeIs(c.rec[i], kStoryProgram, kCallTypes[i])) c.rec[i] = 0;
            if (c.listenerRec = p ? typeRecord(p, kCallListener) : 0; !typeIs(c.listenerRec, kStoryProgram, kCallListener)) c.listenerRec = 0;
            if (c.pageRec = p ? typeRecord(p, kCallPageType) : 0; !typeIs(c.pageRec, kStoryProgram, kCallPageType)) c.pageRec = 0;
        }
        c.progAt = now;
    }
    if (!c.prog) return callLog("no running script has the story's program"), false;
    if (!c.rec[0] || !c.rec[1] || !c.rec[2] || !c.listenerRec) return callLog("the call types aren't where they should be"), false;
    if (callUpdate() && (!c.again || now < c.nextScan)) return callLog(""), true;
    if (now < c.nextScan) return false;
    std::vector<uint64_t> found;
    std::vector<CallPair> listeners;
    c.gc = callCollections(), c.storeScan = g_store.scans;
    scanHeaps([&](uint64_t obj, uint64_t h) {
        CallRaw r;
        uint32_t dialled;
        uint64_t at, l[2];
        if (h == c.rec[0] && found.size() < kCallManagers && callRead(obj, c.rec, r, dialled, at) >= 0) found.push_back(obj);
        if (h == c.listenerRec && listeners.size() < 64 && rd(obj, l, sizeof(l))) listeners.push_back({l[1], obj});
    });
    c.managers.clear();
    const uint64_t young = q64(reinterpret_cast<uint64_t>(pattern(P_YOUNG_SPACE).at));
    c.young = false;
    for (uint64_t m : found)
        for (const CallPair& l : listeners)
            if (l.manager == m) {
                c.managers.push_back(l);
                c.young |= m - young < kYoungSize || l.listener - young < kYoungSize;
                break;
            }
    c.scanAt = GetTickCount64(), c.again = false;
    c.nextScan = c.scanAt + (c.managers.empty() ? 10000 : 1000);
    vhLog("phoneCall: looked for the call manager in %llu ms, found %zu managers, %zu listeners, %zu pairs", c.scanAt - now, found.size(),
          listeners.size(), c.managers.size());
    if (c.managers.size() > 1) {  // one is an old copy, and nothing says which: no answer is better than its answer
        c.managers.clear(), c.nextScan = c.scanAt + 10000;
        return callLog("more than one call manager was found"), false;
    }
    if (!callUpdate()) return callLog("the call manager wasn't found"), false;
    return callLog(""), true;
}
}  // namespace

// Once a tick from flowTick, after a plugin has asked, so a call that ends between two of its reads is told of. It never
// looks for a lost manager: that waits for the next ask, and an end in between can be missed.
static void phoneCallTick() {
    if (g_callDrop.exchange(false)) g_call = CallFinder{};
    if (!g_call.managers.empty()) callUpdate();
}

VH_API int phoneCall(VhPhoneCall* out) {
    if (!onScriptThread() || !storyLayoutKnown() || !patternNeed({P_OLD_SPACE, P_YOUNG_SPACE}).empty() || !callReady()) return -1;
    if (out) *out = g_call.watch.now;
    return callOn(g_call.watch.now) ? 1 : 0;
}

// flow phonecalls: the Contacts page that is open and whether its contact has a call waiting. It only reads. Always looks for
// the manager again.
namespace {
std::string phoneCallsCommand() {
    if (!onScriptThread() || !storyLayoutKnown() || !patternNeed({P_OLD_SPACE, P_YOUNG_SPACE}).empty()) return "the calls can't be read here";
    g_call.again = true, g_call.nextScan = 0;
    if (!callReady()) return "the calls can't be read now, ViceHook.log says why";
    const CallFinder& c = g_call;
    if (!c.pageRec) return "the Contacts app's type isn't where it should be";
    const CallPair p = c.managers[0];
    CallPage page;
    size_t pages = 0;
    scanHeaps([&](uint64_t obj, uint64_t h) {
        CallPage one;
        if (h == c.pageRec && callPage(obj, p.manager, one)) page = one, pages++;
    });
    const int waiting = pages == 1 && page.open ? callRegistered(q64(p.listener + 32), page.contact) : -1;
    char s[200];
    snprintf(s, sizeof(s), "phonecalls pairs %zu pages %zu state %d open %d contact %08X registered %d conversation %d", c.managers.size(), pages,
             page.state, page.open, page.contact, waiting, static_cast<int>(q32(q64(p.manager + 8) + 0x24)));
    return s;
}
}  // namespace

// flow phoneobjects: the phone's app list, its home and Contacts objects and their lists, as they are right now (B41). It only
// reads, all in one call on the script thread, so the scripts change nothing in between (a collection can: the first and the last
// line have the count), and it checks the type of each object before the
// object is read. The self-test's "phoneobjects" part takes the lines apart: NAME KEY=VALUE ..., addresses and ids in hex.
namespace {
constexpr uint32_t kHomeAppId = 0x0B4A69C4, kContactsAppId = 0xDAAF4950;
constexpr uint32_t kIdSetType = 19347;  // a shared set of ids: {type, array, count, version, sync object}
constexpr uint64_t kAnyType = ~0ull;

struct IdList {
    uint64_t array = 0;
    uint32_t count = 0, version = 0, length = 0, size = 0;
    int n = 0;
    uint32_t ids[64] = {};
    const char* why = "ok";
};
// The ids in the set or list at AT, whose type record has to be REC (kAnyType: not known, 0: never right), CAP of them at most.
IdList idList(uint64_t at, uint64_t rec, int cap) {
    IdList l;
    uint64_t o[3], a[3];
    auto no = [&](const char* why) { return l.why = why, l; };
    if (!at) return no("null");
    if (!heapPtr(at) || !rd(at, o, sizeof(o))) return no("unreadable");
    if (rec != kAnyType && (!rec || (o[0] & kHeaderMask) != rec)) return no("other-type");
    l.array = o[1], l.count = static_cast<uint32_t>(o[2]), l.version = static_cast<uint32_t>(o[2] >> 32);
    if (!l.array) return no("no-array");
    if (!heapPtr(l.array) || !rd(l.array, a, sizeof(a))) return no("array-unreadable");
    l.length = static_cast<uint32_t>(a[1]), l.size = static_cast<uint32_t>(a[2]);
    if (l.count > l.length) return no("count-over-length");
    if (l.size != 4) return no("not-ids");
    const int n = static_cast<int>(std::min<uint32_t>(l.count, std::min(cap, 64)));
    if (n > 0 && !rd(l.array + 0x28, l.ids, 4 * static_cast<size_t>(n))) return no("ids-unreadable");
    l.n = n;
    return l;
}

std::string lineOf(const char* f, ...) {
    char s[700];
    va_list a;
    va_start(a, f);
    vsnprintf(s, sizeof(s), f, a);
    va_end(a);
    return s;
}
std::string idLine(const char* name, uint64_t at, uint64_t rec, int cap) {
    const IdList l = idList(at, rec, cap);
    std::string s = lineOf("%s at=%llX type=%s read=%s array=%llX count=%u version=%u length=%u size=%u", name, at,
                           heapPtr(at) ? typeOf(at).c_str() : "", l.why, l.array, l.count, l.version, l.length, l.size);
    if (rec != kAnyType && !strcmp(l.why, "ok")) s += lineOf(" sync=%llX", q64(at + 0x18));
    s += " ids=";
    for (int i = 0; i < l.n; i++) s += lineOf(i ? ",%08X" : "%08X", l.ids[i]);
    return s;
}

std::vector<std::string> phoneObjects() {
    if (!onScriptThread() || !storyLayoutKnown() || !patternNeed({P_OLD_SPACE, P_YOUNG_SPACE}).empty()) return {"the phone's objects can't be read here"};
    const uint64_t story = storyProgram(), lib = libProgram(scriptThread(), false);
    if (!story || !lib) return {"the story's scripts aren't loaded"};
    const uint64_t appsRec = typeRecord(story, 6100), entryRec = typeRecord(story, 5650), homeRec = typeRecord(story, 1161),
                   contactsRec = typeRecord(story, 1994), callsRec = typeRecord(story, 2388), setRec = typeRecord(lib, kIdSetType),
                   managerRec = typeRecord(lib, 8424);
    if (!typeIsRec(appsRec, kStoryProgram, 6100) || !typeIsRec(entryRec, kStoryProgram, 5650) || !typeIsRec(homeRec, kStoryProgram, 1161) ||
        !typeIsRec(contactsRec, kStoryProgram, 1994) || !typeIsRec(callsRec, kStoryProgram, 2388) || !typeIsRec(setRec, kLib, kIdSetType) ||
        !typeIsRec(managerRec, kLib, 8424))
        return {"a type of the phone's isn't where it should be"};

    // A closed app's object, or an old copy of an open one, can still be in the heap: what is found only says where to look, and
    // the app manager's own list says what is open. The count goes on past the 64 that are kept.
    struct Found { size_t n = 0; std::vector<uint64_t> at; } apps, homes, contacts;
    auto keep = [](Found& f, uint64_t obj) { if (f.n++ < 64) f.at.push_back(obj); };
    scanHeaps([&](uint64_t obj, uint64_t h) {
        if (h == appsRec) keep(apps, obj);
        else if (h == homeRec) keep(homes, obj);
        else if (h == contactsRec) keep(contacts, obj);
    });
    auto live = [](const Found& f) { return std::count_if(f.at.begin(), f.at.end(), [](uint64_t obj) { return q64(obj + 0x70) != 0; }); };
    std::vector<std::string> out{lineOf("scan apps=%zu home=%zu homelive=%d contacts=%zu contactslive=%d collections=%llu", apps.n, homes.n,
                                        static_cast<int>(live(homes)), contacts.n, static_cast<int>(live(contacts)), callCollections())};
    auto screens = [&](const char* name, const std::vector<uint64_t>& v) {
        for (size_t i = 0; i < v.size() && i < 8; i++) {
            const uint64_t screen = q64(v[i] + 0x70);
            out.push_back(lineOf("%s at=%llX m8=%u m30=%llX m50=%llX m70=%llX m70type=%s", name, v[i], q8(v[i] + 8), q64(v[i] + 0x30), q64(v[i] + 0x50), screen,
                                 heapPtr(screen) ? typeOf(screen).c_str() : ""));
        }
    };
    screens("homefound", homes.at), screens("contactsfound", contacts.at);

    // Every app manager's list. One fits when its list has the home app or Contacts made (state 2) and that object names it back.
    // The one that fits is picked, or the only one there is; with two that fit, or none of several, none is.
    struct Manager { uint64_t at = 0, home = 0, contact = 0; int homes = 0; bool fits = false; };
    std::vector<Manager> managers;
    for (size_t k = 0; k < apps.at.size() && k < 4; k++) {
        Manager m;
        m.at = apps.at[k];
        if (!is(m.at, appsRec)) continue;
        const uint64_t list = q64(m.at + 0x1C0);
        out.push_back(lineOf("apps at=%llX m48=%llX m1C0=%llX", m.at, q64(m.at + 0x48), list));
        uint64_t o[3] = {}, a[3] = {};
        const char* why = !list ? "null" : !heapPtr(list) || !rd(list, o, sizeof(o)) ? "unreadable" : !o[1] ? "no-array" :
                          !heapPtr(o[1]) || !rd(o[1], a, sizeof(a)) ? "array-unreadable" : static_cast<uint32_t>(o[2]) > static_cast<uint32_t>(a[1]) ? "count-over-length" : "ok";
        const uint32_t count = static_cast<uint32_t>(o[2]);
        out.push_back(lineOf("applist in=%llX at=%llX type=%s read=%s array=%llX count=%u version=%u length=%u size=%u", m.at, list,
                             heapPtr(list) ? typeOf(list).c_str() : "", why, o[1], count, static_cast<uint32_t>(o[2] >> 32), static_cast<uint32_t>(a[1]),
                             static_cast<uint32_t>(a[2])));
        for (uint32_t i = 0; !strcmp(why, "ok") && i < count && i < 16; i++) {
            const uint64_t entry = q64(o[1] + 0x28 + 8ull * i);
            if (!heapPtr(entry) || !is(entry, entryRec)) {
                out.push_back(lineOf("app in=%llX i=%u at=%llX type=%s read=%s", m.at, i, entry, heapPtr(entry) ? typeOf(entry).c_str() : "", entry ? "other-type" : "null"));
                continue;
            }
            const uint64_t obj = q64(entry + 0x148);
            const uint32_t id = q32(entry + 0x154), state = q32(entry + 0x150);
            const bool isHome = id == kHomeAppId && heapPtr(obj) && is(obj, homeRec), isContacts = id == kContactsAppId && heapPtr(obj) && is(obj, contactsRec);
            const uint64_t names = isHome ? q64(obj + 0x50) : isContacts ? q64(obj + 0x30) : 0;
            out.push_back(lineOf("app in=%llX i=%u at=%llX type=%s read=ok id=%08X state=%d object=%llX objecttype=%s names=%llX", m.at, i, entry, typeOf(entry).c_str(), id,
                                 static_cast<int>(state), obj, heapPtr(obj) ? typeOf(obj).c_str() : "", names));
            if (isHome) m.home = m.homes++ ? 0 : obj;  // a closed entry has no object; with two open ones it can't be told which
            if (isContacts) m.contact = obj;
            if (state == 2 && names == m.at && (isContacts || q64(obj + 0x70))) m.fits = true;
        }
        managers.push_back(m);
    }
    const size_t fits = static_cast<size_t>(std::count_if(managers.begin(), managers.end(), [](const Manager& m) { return m.fits; }));
    Manager picked;
    if (apps.n == managers.size())
        for (const Manager& m : managers)
            if (fits == 1 ? m.fits : managers.size() == 1) picked = m;
    out.push_back(lineOf("managers found=%zu fits=%zu picked=%llX homes=%d", apps.n, fits, picked.at, picked.homes));
    const uint64_t home = picked.home, contact = picked.contact;
    uint64_t manager = picked.at ? q64(picked.at + 0x48) : 0, field = 0;
    {
        std::lock_guard<std::mutex> lock(g_phoneMx);
        field = g_phoneField;
        PhoneList tiles{};  // the tiles of the home app's own screen, without the ones a plugin added
        const uint64_t screen = home ? q64(home + 0x70) : 0, list = heapPtr(screen) ? q64(screen + 0x30) : 0;
        if (home) {
            const bool ok = phoneList(list, tiles);
            std::string s = lineOf("screenids at=%llX read=%s count=%u ids=", list, ok ? "ok" : "not-tiles", tiles.count);
            const size_t start = s.size();
            for (uint32_t i = 0; ok && i < tiles.count && i < kHomeMax; i++) {
                if (!ownTile(tiles, i, tiles.ids[i])) s += lineOf(s.size() > start ? ",%08X" : "%08X", tiles.ids[i]);
            }
            out.push_back(s);
        }
    }
    if (is(home, homeRec)) {
        const uint64_t calls = q64(home + 0x48), screen = q64(home + 0x70);
        if (!manager) manager = q64(home + 0x38);
        out.push_back(lineOf("home at=%llX m8=%u m9=%u mC=%u m38=%llX m48=%llX m50=%llX m70=%llX m70type=%s field=%llX m80=%llX mA8=%llX mB0=%llX mB8=%llX", home,
                             q8(home + 8), q8(home + 9), q32(home + 0xC), q64(home + 0x38), calls, q64(home + 0x50), screen,
                             heapPtr(screen) ? typeOf(screen).c_str() : "", field ? field - 0x30 : 0, q64(home + 0x80), q64(home + 0xA8), q64(home + 0xB0), q64(home + 0xB8)));
        out.push_back(idLine("unavailable", q64(home + 0xA8), setRec, 32));
        out.push_back(idLine("onhome", q64(home + 0xB0), setRec, 32));
        if (heapPtr(calls) && is(calls, callsRec)) out.push_back(lineOf("calls at=%llX read=ok m8=%llX m28=%08X m2C=%08X", calls, q64(calls + 8), q32(calls + 0x28), q32(calls + 0x2C)));
        else out.push_back(lineOf("calls at=%llX read=%s", calls, calls ? "other-type" : "null"));
    }
    if (heapPtr(manager) && is(manager, managerRec)) {
        out.push_back(lineOf("manager at=%llX read=ok", manager));
        out.push_back(idLine("stock", q64(manager + 0x50), setRec, 32));
        out.push_back(idLine("two", q64(manager + 0xA0), setRec, 32));
        out.push_back(idLine("disabled", q64(manager + 0xF0), setRec, 32));
    } else {
        out.push_back(lineOf("manager at=%llX read=%s", manager, manager ? "other-type" : "null"));
    }
    if (is(contact, contactsRec)) {
        out.push_back(lineOf("contacts at=%llX mC=%u m30=%llX m70=%llX m78=%llX m80=%llX m88=%llX mA0=%08X mA4=%08X mB0=%08X mB4=%08X", contact,
                             q32(contact + 0xC), q64(contact + 0x30), q64(contact + 0x70), q64(contact + 0x78), q64(contact + 0x80), q64(contact + 0x88),
                             q32(contact + 0xA0), q32(contact + 0xA4), q32(contact + 0xB0), q32(contact + 0xB4)));
        out.push_back(idLine("source", q64(contact + 0x78), kAnyType, 64));
        out.push_back(idLine("second", q64(contact + 0x80), kAnyType, 64));
        out.push_back(idLine("rows", q64(contact + 0x88), kAnyType, 64));
    }
    out.push_back(lineOf("end collections=%llu", callCollections()));  // the same as in the first line, or the heap was collected meanwhile
    return out;
}
}  // namespace

// selftest: idList on made-up sets in memory. "" when all hold, else what didn't.
std::string phoneObjectsSelfTest() {
    std::string bad;
    auto expect = [&](bool ok, const char* what) { if (!ok) bad += std::string(bad.empty() ? "" : "; ") + what; };
    uint8_t* mem = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x2000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!mem) return "VirtualAlloc failed";
    const uint64_t base = reinterpret_cast<uint64_t>(mem), set = base + 0x100, array = base + 0x200, rec = 0x11110;
    auto p64 = [&](uint64_t at, uint64_t v) { memcpy(mem + (at - base), &v, 8); };
    auto p32 = [&](uint64_t at, uint32_t v) { memcpy(mem + (at - base), &v, 4); };
    auto why = [&](uint64_t at, uint64_t r, const char* w) { const IdList l = idList(at, r, 32); return !strcmp(l.why, w) && !l.n; };
    p64(set, rec | 0x4000000000000000ull), p64(set + 8, array), p32(set + 0x10, 2), p32(set + 0x14, 5);  // the high byte is the collector's
    p32(array + 8, 4), p32(array + 0x10, 4), p32(array + 0x28, 0xE64B7E34), p32(array + 0x2C, 0xAC967F6F);
    const IdList l = idList(set, rec, 32);
    expect(!strcmp(l.why, "ok") && l.n == 2 && l.count == 2 && l.version == 5 && l.length == 4 && l.size == 4 && l.ids[0] == 0xE64B7E34 && l.ids[1] == 0xAC967F6F,
           "a set of two reads");
    expect(idList(set, kAnyType, 1).n == 1 && idList(set, kAnyType, 1).count == 2, "the cap holds and the count stays");
    expect(why(0, rec, "null") && why(set + 4, rec, "unreadable") && why(0x10, rec, "unreadable"), "null and bad pointers");
    expect(why(set, 0x22220, "other-type") && why(set, 0, "other-type"), "another type, or none known, is refused");
    p32(set + 0x10, 5);
    expect(why(set, rec, "count-over-length"), "more ids than the array holds");
    p32(set + 0x10, 0xFFFFFFFF);
    expect(why(set, rec, "count-over-length"), "a negative count");
    p32(set + 0x10, 2), p32(array + 0x10, 8);
    expect(why(set, rec, "not-ids"), "an array of something else");
    p32(array + 0x10, 4), p32(array + 8, 0x7FFFFFFF), p32(set + 0x10, 0x7FFFFFFF);
    const IdList big = idList(set, rec, 1000);
    expect(!strcmp(big.why, "ok") && big.n == 64, "a huge count reads 64 and no more");
    p32(set + 0x10, 0);
    expect(why(set, rec, "ok"), "an empty set is fine");
    p64(set + 8, 0);
    expect(why(set, rec, "no-array"), "no array");
    const uint64_t end = base + 0x1000 - 0x28;  // its ids are on the next page
    p64(set + 8, end), p32(set + 0x10, 2), p32(end + 8, 4), p32(end + 0x10, 4);
    DWORD old = 0;
    VirtualProtect(mem + 0x1000, 0x1000, PAGE_NOACCESS, &old);
    expect(why(set, rec, "ids-unreadable"), "ids on a page that can't be read");
    p64(set + 8, base + 0x1000);
    expect(why(set, rec, "array-unreadable"), "an array that can't be read");
    VirtualFree(mem, 0, MEM_RELEASE);
    expect(why(set, rec, "unreadable"), "a freed page");
    return bad;
}

// selftest: the call watch on a made-up manager, holder and two calls in memory. "" when all hold, else what didn't.
std::string callStateSelfTest() {
    std::string bad;
    auto expect = [&](bool ok, const char* what) { if (!ok) bad += std::string(bad.empty() ? "" : "; ") + what; };
    uint8_t* mem = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x2000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!mem) return "VirtualAlloc failed";
    const uint64_t base = reinterpret_cast<uint64_t>(mem), mgr = base + 0x100, holder = base + 0x200, one = base + 0x300, two = base + 0x400;
    const uint64_t rec[3] = {0x11110, 0x22220, 0x33330};
    auto p64 = [&](uint64_t at, uint64_t v) { memcpy(mem + (at - base), &v, 8); };
    auto p32 = [&](uint64_t at, uint32_t v) { memcpy(mem + (at - base), &v, 4); };
    auto call = [&](uint64_t at, int handle, uint32_t contact, int direction, int phase, uint16_t flags) {
        p64(at, rec[2] | 0x4000000000000000ull);  // the high byte is the collector's
        p32(at + 8, handle), p32(at + 20, 0x5C9364DD), p32(at + 24, 0x2521F1C2), p32(at + 40, contact), p32(at + 64, flags);
        mem[at - base + 48] = static_cast<uint8_t>(direction), mem[at - base + 97] = static_cast<uint8_t>(phase);
        mem[at - base + 96] = static_cast<uint8_t>(phase < 0 ? 0 : phase == 7 ? 2 : 1);
    };
    auto current = [&](uint64_t at) { p64(holder + 24, at); };
    auto dial = [&](uint32_t contact) { p32(mgr + 44, contact); };
    p64(mgr, rec[0]), p64(mgr + 8, holder), p64(holder, rec[1]);
    CallWatch w;
    const VhPhoneCall& c = w.now;
    auto step = [&] { return g_flowFrame++, callSample(w, mgr, rec); };
    auto ended = [&](int how) { return c.state == VH_CALL_ENDED && c.end == how; };
    constexpr uint32_t A = 0x2913C629, B = 0xDFA7F6E3;

    expect(step() && c.state == VH_CALL_NONE && c.phase == -1 && !c.contact && !c.handle, "idle is no call");
    call(one, 7, A, 0, -1, 0), current(one);
    expect(step() && c.state == VH_CALL_NONE, "a queued call isn't ringing yet");
    call(one, 7, A, 0, 2, 1), step();
    call(one, 7, A, 0, 3, 1);
    expect(step() && c.state == VH_CALL_RINGING && c.contact == A && c.handle == 7 && c.direction == VH_CALL_INCOMING && c.phase == 3 &&
               c.conversation == 0x5C9364DD && c.set == 0x2521F1C2 && c.flags == 1 && !c.end, "an incoming call rings, with its details");
    call(one, 7, A, 0, 4, 2 | 64);
    expect(step() && c.state == VH_CALL_TALKING, "answered is talking");
    call(one, 7, A, 0, 5, 2 | 64);
    expect(step() && c.state == VH_CALL_TALKING, "waiting for a reply is still talking");
    call(one, 7, A, 0, 7, 2 | 64 | 128 | 256);
    expect(step() && ended(VH_CALL_HEARD), "heard to the end");
    current(0);
    expect(step() && step() && ended(VH_CALL_HEARD) && c.contact == A && c.handle == 7, "the last call is kept after the game drops it");

    call(one, 7, B, 0, 3, 1), current(one);
    expect(step() && c.state == VH_CALL_RINGING && c.contact == B && !c.end, "a new call with the same handle is a new call");
    call(one, 7, B, 0, 7, 1 | 8);
    expect(step() && ended(VH_CALL_NOT_ANSWERED), "declined");
    current(0), step();
    call(one, 8, B, 0, 3, 1), current(one), step(), current(0);
    expect(step() && ended(VH_CALL_NOT_ANSWERED) && c.contact == B && c.handle == 8, "never answered, the end not seen");

    call(one, 9, A, 1, 0, 0), current(one);
    expect(step() && c.state == VH_CALL_DIALING && c.direction == VH_CALL_OUTGOING, "an outgoing call dials");
    call(one, 9, A, 1, 4, 64), step();
    call(one, 9, A, 1, 7, 64 | 8);
    expect(step() && ended(VH_CALL_HUNG_UP), "hung up");
    current(0), step();
    call(one, 10, A, 0, 4, 2 | 64), current(one), step();
    call(one, 10, A, 0, 7, 2 | 64 | 256), current(0);
    expect(step() && ended(VH_CALL_HEARD), "a call cleared before its end was seen takes the flags left in it");
    call(one, 11, A, 0, 4, 2 | 64), current(one), step(), p64(one, 0), current(0);
    expect(step() && ended(VH_CALL_HUNG_UP), "a call cleared and its object gone still ends");

    call(one, 12, A, 0, 4, 2 | 64), current(one), step();
    call(two, 13, B, 0, 3, 1), current(two);
    expect(step() && ended(VH_CALL_HUNG_UP) && c.contact == A && c.handle == 12, "a call that another replaces ends first");
    expect(step() && c.state == VH_CALL_RINGING && c.contact == B && c.handle == 13, "and the other is told of next");
    current(0), step();

    dial(B);
    expect(step() && step() && c.state == VH_CALL_DIALING && c.contact == B && !c.handle && c.direction == VH_CALL_OUTGOING && c.phase == -1,
           "dialling a contact with no call object");
    dial(0);
    expect(step() && ended(VH_CALL_NOT_ANSWERED) && c.contact == B, "and nobody answers");
    dial(A), step(), call(one, 14, A, 1, 1, 0), current(one);
    expect(step() && c.state == VH_CALL_DIALING && c.handle == 14 && c.contact == A, "a call object made while dialling is the same call");
    call(one, 14, A, 1, 7, 64 | 256), step(), current(0);
    expect(step() && step() && ended(VH_CALL_HEARD) && c.handle == 14, "the dialled contact left behind isn't a second call");
    dial(0), step(), dial(A);
    expect(step() && c.state == VH_CALL_DIALING && !c.handle, "dialling it again is");
    dial(0), step();

    call(one, 15, A, 0, 3, 1), current(one), step();
    const VhPhoneCall was = c;
    auto refused = [&](const char* what) { expect(!step() && !memcmp(&was, &c, sizeof(was)), what); };
    current(0x10), refused("a bad call pointer is refused");
    current(base + 0x100000000000ull), refused("an unmapped call pointer is refused");
    current(holder), refused("a call pointer to another type is refused");
    call(one, 15, A, 0, 55, 1), current(one), refused("a phase out of range is refused");
    call(one, 15, A, 0, 3, 1), p64(mgr, 0x44440), refused("a manager whose header changed is refused");
    p64(mgr, rec[0]), p64(mgr + 8, 0x123), refused("a bad holder pointer is refused");
    p64(mgr + 8, holder);
    expect(step() && c.state == VH_CALL_RINGING && c.handle == 15, "and it reads on when it is right again");
    expect(!c.reserved[0] && !c.reserved[1] && !c.reserved[2] && !c.reserved[3], "the reserved fields are 0");

    const uint64_t listener = base + 0x500, reg = base + 0x600, slots = base + 0x700, list = base + 0x900, page = base + 0xA00, lrec = 0x55550;
    p64(listener, lrec | 0x4000000000000000ull), p64(listener + 8, mgr);
    expect(callPaired(listener, mgr, lrec), "the listener that points at the manager is its pair");
    expect(!callPaired(listener, mgr + 0x40, lrec) && !callPaired(listener, mgr, 0), "a manager no listener points at is refused");
    p64(listener, 0x44440);
    expect(!callPaired(listener, mgr, lrec), "a listener whose header changed is refused");
    expect(callAge(true, 5, 5, 9000) == 0 && callAge(true, 5, 6, 10) == 2 && callAge(false, 5, 6, 59000) == 0 && callAge(false, 5, 6, 60000) == 1 &&
               callAge(false, 5, 5, 90000) == 0 && callAge(false, 0, 0, 60000) == 1, "when a found manager is dropped or looked for again");

    expect(callRegistered(reg, A) == 0, "an empty registry has no call");
    auto slot = [&](int i, int hash, uint32_t key, uint64_t value) {
        const uint64_t at = slots + 0x28 + 24 * i;
        p32(at, static_cast<uint32_t>(hash)), p32(at + 8, key), p64(at + 16, value);
    };
    p64(reg + 16, slots), p32(reg + 24, 2), p32(reg + 36, 0), p32(slots + 8, 4);
    slot(0, 5, B, list), slot(1, 6, A, list), p64(list + 8, base + 0x980), p32(list + 16, 1);
    expect(callRegistered(reg, A) == 1 && callRegistered(reg, 0x1234) == 0, "a contact with a waiting call, and one that isn't there");
    p32(list + 16, 0);
    expect(callRegistered(reg, A) == 0, "an empty list is no call");
    p32(list + 16, 1), slot(1, -1, A, list);
    expect(callRegistered(reg, A) == -1, "a free slot the count doesn't know of is refused");
    p32(reg + 36, 1);
    expect(callRegistered(reg, A) == 0 && callRegistered(reg, B) == 1, "a free slot is skipped");
    slot(0, 5, B, 0x123);
    expect(callRegistered(reg, B) == -1, "a bad list pointer is refused");
    p32(reg + 24, 9);
    expect(callRegistered(reg, A) == -1, "more entries than the array has is refused");
    p64(reg + 16, 0x123), p32(reg + 24, 2);
    expect(callRegistered(reg, A) == -1 && callRegistered(0, A) == -1, "a bad registry pointer is refused");

    CallPage pg;
    p64(page + 0x48, mgr), p32(page + 0xA0, 3), mem[page - base + 0xB0] = 1, p32(page + 0xB4, A);
    expect(callPage(page, mgr, pg) && pg.state == 3 && pg.open && pg.contact == A, "the Contacts page and whose it is");
    expect(!callPage(page, mgr + 0x40, pg), "another manager's page is refused");
    VirtualFree(mem, 0, MEM_RELEASE);
    g_flowFrame++;
    expect(!callSample(w, mgr, rec), "freed memory is refused");
    return bad;
}

// reloadPlugins: the plugins that added the tiles are about to be unloaded (watchersDrop takes the watcher).
void phoneAppsDrop() {
    g_callDrop = true;
    std::lock_guard<std::mutex> lock(g_phoneMx);
    g_reminderN = 0;
    g_phoneRead = false, g_homeN = 0, g_phoneFocus = 0, g_phoneSelectNew = false, g_homeSig = 0;
    g_phoneAppN = 0, g_phoneAnnounce = 0, g_phoneNotices = 0;
    g_badgeUntil = 0, g_badgeRedraw = false;
}

// selftest: how many tiles LIST holds as the app list (0 when it does not read as one), and the last one's id.
int phoneListCount(uint64_t list, uint32_t* lastId) {
    PhoneList s{};
    if (!phoneList(list, s)) return 0;
    if (lastId) *lastId = s.lastId;
    return static_cast<int>(s.count);
}

// selftest: a badge on the open phone's tile, on a stand-in list of a game's tile and two of ours. The collection count
// changes after every notice, as it does in the game. "" when all hold, else what didn't.
std::string phoneBadgeSelfTest() {
    std::string bad;
    auto expect = [&](bool ok, const char* what) { if (!ok) bad += std::string(bad.empty() ? "" : "; ") + what; };
    auto at = [](const void* p) { return reinterpret_cast<uint64_t>(p); };
    uint64_t tiles[3][4] = {{0x1000, kSettingsApp, 0, 0x101}, {0x1000, 71, 0, 0x100}, {0x1000, 72, 0, 0x100}};
    uint64_t boxes[3][2] = {{0x2000, at(tiles[0])}, {0x2000, at(tiles[1])}, {0x2000, at(tiles[2])}};
    uint64_t data[5 + 16] = {0, 16, 0, 0, 0, at(boxes[0]), at(boxes[1]), at(boxes[2])}, list[3] = {0x3000, at(data), (7ull << 32) | 3};
    uint64_t gone[80] = {}, home[80] = {}, gc = 5;  // the field sits in the middle of an object, with room to read around it
    home[40] = at(list);
    phoneAppsDrop();
    {
        std::lock_guard<std::mutex> lock(g_phoneMx);
        g_phoneApps[0] = {71, 1, 1, false, false}, g_phoneApps[1] = {72, 1, 0, false, false}, g_phoneAppN = 2;
        g_phoneField = at(&home[40]), g_phoneListRec = 0x3000, g_phoneGcStand = at(&gc);
    }
    std::vector<uint64_t> cells;
    auto notice = [&](const uint64_t* beside) {
        const uint64_t cell = at(beside);
        return cells.clear(), phoneLook(&cell, 1, cells), gc++, phoneBadgesSettle(), cells.size();
    };
    auto write = [&] { return notice(&home[38]); };
    expect(!phoneAppBadge(73, TRUE) && write() == 0, "FALSE for a tile that was not added");
    expect(phoneAppBadge(71, TRUE) && write() == 1 && cells[0] == at(&tiles[1][3]) && tiles[1][3] == 0x101, "on: the tile's badge is set and its cell announced");
    expect(tiles[0][3] == 0x101 && tiles[2][3] == 0x100 && list[2] == ((7ull << 32) | 3), "the other tiles and the list stay as they were");
    expect(phoneAppBadge(71, TRUE) && write() == 0, "on twice writes once");
    expect(phoneAppRemove(71) && write() == 0 && tiles[1][3] == 0x101, "a tile taken off is left alone");
    {
        std::lock_guard<std::mutex> lock(g_phoneMx);
        phoneAppPut(71, 1), phoneAppPut(kSettingsApp, 1);
    }
    expect(write() == 1 && tiles[1][3] == 0x100, "added again on the open phone (a reload): the old dot goes");
    expect(phoneAppBadge(71, TRUE) && write() == 1 && tiles[1][3] == 0x101, "and its new one comes");
    expect(phoneAppBadge(kSettingsApp, FALSE) && write() == 0 && tiles[0][3] == 0x101 && !g_badgeUntil, "a game app's tile is left alone, and nothing waits");
    phoneAppRemove(kSettingsApp);
    expect(phoneAppBadge(71, FALSE) && notice(&gone[40]) == 0 && tiles[1][3] == 0x101 && g_badgeUntil, "a notice from an object without the list writes nothing, and the badge waits");
    phoneBadgesSettle();
    expect(tiles[1][3] == 0x101 && g_badgeUntil, "nor does a tick");
    g_phoneField = at(&gone[40]);  // where a collection moved it away from
    expect(write() == 1 && tiles[1][3] == 0x100 && g_phoneField == at(&home[40]) && !g_badgeUntil, "a notice beside the list's field finds it again and the badge goes off, and none waits");
    const bool asked = flowCommand({"flow", "phonebadge", "list"})[0].second;
    expect(asked && notice(&gone[40]) == 0 && g_badgeRedraw && list[2] == ((7ull << 32) | 3), "a redraw waits for the list too");
    expect(write() == 1 && cells[0] == at(&home[40]) && list[2] == ((8ull << 32) | 3) && g_badgeRedraws == 1 && !g_badgeUntil, "then the list's version goes up and its field is announced");
    expect(phoneAppBadge(71, TRUE) && g_badgeUntil, "a badge waits");
    {
        std::lock_guard<std::mutex> lock(g_phoneMx);
        PhoneList s{};
        cells.clear(), g_phoneGc = ~0ull;  // the count changed during the search
        expect(phoneList(at(list), s) && (phoneBadgesWrite(s, cells), cells.empty()) && tiles[1][3] == 0x100, "a list found while a collection ran is not trusted");
    }
    g_badgeUntil = 1;
    expect(notice(&gone[40]) == 0 && !g_badgeUntil && phoneAppBadge(71, TRUE) && !g_badgeUntil, "the wait runs out, and the same value does not start it again");
    expect(phoneAppBadge(71, FALSE) && g_badgeUntil, "a new value does");
    expect(write() == 1 && tiles[1][3] == 0x100 && !g_badgeUntil, "and is written");
    tiles[0][1] = 70;
    expect(phoneAppBadge(71, TRUE) && write() == 0 && tiles[1][3] == 0x100 && g_badgeUntil, "a list without SETTINGS is left alone, and the badge waits");
    tiles[0][1] = kSettingsApp;
    expect(write() == 1 && tiles[1][3] == 0x101 && phoneAppBadge(71, FALSE) && write() == 1, "until SETTINGS is there");
    // A game app's tile with our id: only the one after SETTINGS is ours.
    uint64_t same[3][4] = {{0x1000, 71, 0, 0x101}, {0x1000, kSettingsApp, 0, 0x100}, {0x1000, 71, 0, 0x101}};
    uint64_t sameBoxes[3][2] = {{0x2000, at(same[0])}, {0x2000, at(same[1])}, {0x2000, at(same[2])}};
    uint64_t sameData[5 + 16] = {0, 16, 0, 0, 0, at(sameBoxes[0]), at(sameBoxes[1]), at(sameBoxes[2])}, sameList[3] = {0x3000, at(sameData), 1};
    {
        std::lock_guard<std::mutex> lock(g_phoneMx);
        PhoneList s{};
        expect(phoneList(at(sameList), s) && !s.ours && !s.ownFrom, "a game app's tile with our id, no SETTINGS yet: not ours");
        sameList[2] = 2;
        expect(phoneList(at(sameList), s) && !s.ours && s.ownFrom == 2, "nor when SETTINGS is there, so ours is still to be added");
        sameList[2] = 3;
        expect(phoneList(at(sameList), s) && s.ours && s.ownFrom == 2, "the tile after SETTINGS is ours");
    }
    home[40] = at(sameList);
    expect(phoneAppBadge(71, TRUE) && phoneAppBadge(71, FALSE) && write() == 1 && cells[0] == at(&same[2][3]) && same[2][3] == 0x100 && same[0][3] == 0x101,
           "ours loses its dot and the game's tile with our id keeps its own");
    {
        std::lock_guard<std::mutex> lock(g_phoneMx);
        expect(g_homeN == 2 && g_homeIds[0] == 71 && g_homeFlags[0] == 0x101 && g_homeIds[1] == kSettingsApp, "and stays one of the game's");
    }
    home[40] = 0;  // the phone closed
    expect(phoneAppBadge(71, TRUE) && write() == 0 && tiles[1][3] == 0x100, "a closed phone is left alone");
    phoneAppsDrop();
    expect(!g_badgeUntil && !phoneAppBadge(71, FALSE), "a reload forgets it");
    std::lock_guard<std::mutex> lock(g_phoneMx);
    g_phoneField = g_phoneListRec = g_phoneGcAt = g_phoneGc = g_phoneGcStand = 0, g_badgeWrites = g_badgeFound = g_badgeRedraws = 0;
    return bad;
}

// ---- Script access (scriptList, scriptStatics, scriptFunctionCall, scriptNativeAs) ------------------------------
// The running scripts come from the game's own iterator natives. A thread id goes to its thread object (the wrapper)
// the way IS_THREAD_ACTIVE's handler does it: its call at +0x1A to a check (game+0x20F2E30 on 1.0.2.1) whose two
// calls turn the id into a handle (+0x12) and the handle into the wrapper (+0x1D). The wrapper keeps the script's hash
// at +0x2B8, its root program at +0x270 and its statics block at +0x2C0, the block the VM's static loads read (cases
// 90 to 97: the block plus the module's static offset, +0xC of its entry in the root program's imports). The VM
// thread running now (TLS +0x1478) points at its own wrapper at +8, which is where natives read "this thread" from
// (GET_ID_OF_THIS_THREAD, GET_HASH_OF_THIS_SCRIPT_NAME). Measured in game on 1.0.2.1, 2026-12-18.
namespace {
constexpr uint64_t kIterReset = 0x232797B2C6C7D147ull, kIterNext = 0x817C8283C31C04E9ull, kHashOfThread = 0xCA4D7C2F8DB34762ull,
                   kIsThreadActive = 0x27059BE8B91651C9ull;
struct ThreadLookup { void (*idToHandle)(uint32_t*, uint32_t); uint64_t (*handleToWrapper)(uint32_t); };
const ThreadLookup& threadLookup() {
    static const ThreadLookup t = [] {
        ThreadLookup r{};
        static const uint8_t kHead[] = {0x56, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x8D, 0x74, 0x24, 0x24, 0x89, 0xD3, 0x89, 0xCA, 0x48, 0x89, 0xF1, 0xE8};
        auto target = [](uint64_t call) { int32_t d = static_cast<int32_t>(q32(call + 1)); return call + 5 + d; };
        const uint64_t h = reinterpret_cast<uint64_t>(nativeHandler(kIsThreadActive));
        if (!h || q8(h + 0x1A) != 0xE8) return r;
        const uint64_t f = target(h + 0x1A);
        uint8_t b[sizeof(kHead)];
        if (!rd(f, b, sizeof(b)) || memcmp(b, kHead, sizeof(kHead)) || q8(f + 0x1D) != 0xE8) return r;
        r.idToHandle = reinterpret_cast<void (*)(uint32_t*, uint32_t)>(target(f + 0x12));
        r.handleToWrapper = reinterpret_cast<uint64_t (*)(uint32_t)>(target(f + 0x1D));
        return r;
    }();
    return t;
}
uint64_t wrapperGuarded(const ThreadLookup& l, uint32_t id) {
    __try {
        uint32_t handle = 0;
        l.idToHandle(&handle, id);
        return handle ? l.handleToWrapper(handle) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
// Thread ID's wrapper, 0 when it isn't running or isn't laid out as measured (its program must carry its hash)
uint64_t wrapperOf(uint32_t id) {
    const ThreadLookup& l = threadLookup();
    if (!id || !l.idToHandle || !knownBuild()) return 0;
    const uint64_t w = wrapperGuarded(l, id), prog = w && readable(w + 0x2C0, 8) ? q64(w + 0x270) : 0;
    return prog && readable(prog + 0x148, 8) && q32(prog + 0x10) == q32(w + 0x2B8) && q64(w + 0x2C0) ? w : 0;
}
// PROG's import entry for MODULE (0: PROG itself, entry 0); 0 when it doesn't import it
uint64_t importEntry(uint64_t prog, uint32_t module) {
    const uint64_t tab = q64(prog + 0x148);
    const uint32_t n = q32(prog + 0x144);
    if (!tab || !n) return 0;
    if (!module) return tab;
    for (uint32_t i = 0; i < n && i < 512; i++)
        if (q32(tab + i * 24ull + 8) == module) return tab + i * 24ull;
    return 0;
}
}  // namespace

VH_API int scriptList(uint32_t* ids, uint32_t* hashes, int cap) {
    if (!onScriptThread() || !knownBuild() || cap < 0 || (cap && !ids)) return -1;
    nativeInit(kIterReset), nativeCall();
    int n = 0;
    for (int guard = 0; guard < 1024; guard++) {
        nativeInit(kIterNext);
        const uint32_t id = static_cast<uint32_t>(nativeCall()[0]);
        if (!id) break;
        if (n < cap) {
            ids[n] = id;
            if (hashes) nativeInit(kHashOfThread), nativePush64(id), hashes[n] = static_cast<uint32_t>(nativeCall()[0]);
        }
        n++;
    }
    return n;
}

VH_API void* scriptStatics(uint32_t threadId, uint32_t module) {
    const uint64_t w = wrapperOf(threadId), e = w ? importEntry(q64(w + 0x270), module) : 0;
    return e ? reinterpret_cast<void*>(q64(w + 0x2C0) + q32(e + 0xC)) : nullptr;
}

VH_API BOOL scriptFunctionCall(uint32_t program, uint32_t offset, const uint64_t* args, int argc, uint64_t* ret, int retc) {
    g_lastFunctionCall = kVmSuspect + 1;
    if (!onScriptThread() || !knownBuild() || argc < 0 || argc > 64 || (argc && !args) || retc < 0 || retc > 16 || (retc && !ret))
        return FALSE;
    if (!pattern(P_SCRIPT_CALL).at) return vhLog("scriptFunctionCall: %s", patternNeed({P_SCRIPT_CALL}).c_str()), FALSE;
    const uint64_t thread = scriptThread(), root = thread ? q64(thread + 0x20) : 0;
    const uint64_t e = root ? importEntry(root, program) : 0, prog = e ? q64(e) : 0;
    if (!prog) return vhLog("scriptFunctionCall: program %08X isn't imported by the script ViceHook runs in", program), FALSE;
    FnRef fn{offset, 0, prog};
    const DWORD x = scriptCall(thread, &fn, static_cast<uint32_t>(argc), args, ret, static_cast<uint32_t>(retc));
    g_lastFunctionCall = x;
    if (x) vhLog("scriptFunctionCall: 0x%X in %08X %s", offset, program, x == kVmSuspect ? "refused: an earlier call faulted" : x == kNoResult ? "did not return" : "faulted");
    return x ? FALSE : TRUE;
}

VH_API BOOL scriptNativeAs(uint32_t threadId, uint64_t native, const uint64_t* args, int argc, uint64_t* ret, int retc) {
    if (!onScriptThread() || argc < 0 || argc > 32 || (argc && !args) || retc < 0 || retc > 4 || (retc && !ret)) return FALSE;
    const uint64_t thread = scriptThread(), w = wrapperOf(threadId);
    void* h = nativeHandler(native);
    if (!thread || !w || !h) return FALSE;
    uint64_t cells[32] = {}, out[4] = {};
    if (argc) memcpy(cells, args, sizeof(uint64_t) * argc);
    NativeContext c{cells, out, argc, 4};
    const uint64_t own = q64(thread + 8);
    *reinterpret_cast<uint64_t*>(thread + 8) = w;  // the natives read "this thread" through it
    const DWORD x = runHandler(h, &c);
    *reinterpret_cast<uint64_t*>(thread + 8) = own;
    if (x) return vhLog("scriptNativeAs: native %016llX as thread %u faulted 0x%08lX", static_cast<unsigned long long>(native), threadId, x), FALSE;
    if (retc) memcpy(ret, out, sizeof(uint64_t) * retc);
    return TRUE;
}
