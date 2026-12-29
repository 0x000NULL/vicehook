// VISE's Luau scripts on ViceHook (lua/luauhost.h). The `vise` functions are written from what VISE's documents say
// each one does; the code is ours. Units follow those documents: vise.ui in pixels with colours 0..1, entity handles
// as 16-byte strings, 64-bit values as "0x..." strings, positions as Luau vectors.
#include "luauhost.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "lua.h"
#include "luacode.h"
#include "lualib.h"

#include "../menu/luanatives.h"
#include "../menu/settings.h"
#include "../menu/wholefile.h"

// luaL_error never returns (l_noret in Luau): this makes "return LERR(...)" read as the Lua 5.4 code does
#define LERR(L, ...) (luaL_error(L, __VA_ARGS__), 0)
#pragma warning(disable : 4702)  // the 0 after it is never reached, which is the point

namespace lu {
namespace {

// ---- helpers ---------------------------------------------------------------------------------------------------

Script& scriptOf(lua_State* L) { return *static_cast<Script*>(lua_callbacks(L)->userdata); }
lh::Game& gameOf(lua_State* L) { return scriptOf(L).host->game(); }

std::string narrow(const std::wstring& w) {
    if (w.empty()) return {};
    std::string s(WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), s.data(), static_cast<int>(s.size()), nullptr, nullptr);
    return s;
}
std::wstring wide(const std::string& s) {
    if (s.empty()) return {};
    std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), w.data(), static_cast<int>(w.size()));
    return w;
}
bool readAll(const std::wstring& path, std::string* out, bool* cut = nullptr) {  // CUT: it's over 8 MB, the rest is left out
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return false;
    char b[8192];
    out->clear();
    size_t n;
    while ((n = fread(b, 1, sizeof(b), f)) > 0 && out->size() < (8u << 20)) out->append(b, n);
    if (cut) *cut = n > 0;
    fclose(f);
    return true;
}
bool writeAll(const std::wstring& path, const std::string& text) { return vm::writeWhole(path, text, 10); }  // a write that fails leaves the old file
uint64_t fileStamp(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a)) return 0;
    return (static_cast<uint64_t>(a.ftLastWriteTime.dwHighDateTime) << 32 | a.ftLastWriteTime.dwLowDateTime) ^ a.nFileSizeLow;
}
uint32_t joaat(const char* s, bool keepCase) {
    uint32_t h = 0;
    for (; *s; ++s) {
        h += static_cast<uint8_t>(keepCase ? *s : tolower(static_cast<unsigned char>(*s)));
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    h += h << 15;
    return h;
}
// The game's 64-bit name hash: the low half of MurmurHash3 x64 128 of the lowercased name, seed 0 (as the model keys)
uint64_t mm3(const std::string& in) {
    std::string s = in;
    for (char& c : s) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    const auto* data = reinterpret_cast<const uint8_t*>(s.data());
    const size_t len = s.size(), blocks = len / 16;
    uint64_t h1 = 0, h2 = 0;
    const uint64_t c1 = 0x87c37b91114253d5ull, c2 = 0x4cf5ad432745937full;
    auto rotl = [](uint64_t x, int r) { return (x << r) | (x >> (64 - r)); };
    auto fmix = [](uint64_t k) { k ^= k >> 33; k *= 0xff51afd7ed558ccdull; k ^= k >> 33; k *= 0xc4ceb9fe1a85ec53ull; k ^= k >> 33; return k; };
    for (size_t i = 0; i < blocks; i++) {
        uint64_t k1, k2;
        memcpy(&k1, data + i * 16, 8), memcpy(&k2, data + i * 16 + 8, 8);
        k1 *= c1, k1 = rotl(k1, 31), k1 *= c2, h1 ^= k1;
        h1 = rotl(h1, 27), h1 += h2, h1 = h1 * 5 + 0x52dce729;
        k2 *= c2, k2 = rotl(k2, 33), k2 *= c1, h2 ^= k2;
        h2 = rotl(h2, 31), h2 += h1, h2 = h2 * 5 + 0x38495ab5;
    }
    const uint8_t* tail = data + blocks * 16;
    uint64_t k1 = 0, k2 = 0;
    for (size_t i = len & 15; i > 8; i--) k2 ^= static_cast<uint64_t>(tail[i - 1]) << ((i - 9) * 8);
    if ((len & 15) > 8) k2 *= c2, k2 = rotl(k2, 33), k2 *= c1, h2 ^= k2;
    for (size_t i = std::min<size_t>(len & 15, 8); i > 0; i--) k1 ^= static_cast<uint64_t>(tail[i - 1]) << ((i - 1) * 8);
    if (len & 15) k1 *= c1, k1 = rotl(k1, 31), k1 *= c2, h1 ^= k1;
    h1 ^= len, h2 ^= len;
    h1 += h2, h2 += h1;
    h1 = fmix(h1), h2 = fmix(h2);
    h1 += h2;
    return h1;
}
void pushHex(lua_State* L, uint64_t v) {
    char b[24];
    snprintf(b, sizeof(b), "0x%016llX", static_cast<unsigned long long>(v));
    lua_pushstring(L, b);
}
// A 64-bit value: a number, or a "0x..." (or decimal) string as natives return them
uint64_t check64(lua_State* L, int i) {
    if (lua_type(L, i) == LUA_TSTRING) {
        const char* s = lua_tostring(L, i);
        char* end = nullptr;
        const uint64_t v = _strtoui64(s, &end, (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) ? 16 : 10);
        if (!end || *end) luaL_error(L, "\"%s\" is not a 64-bit number", s);
        return v;
    }
    const double d = luaL_checknumber(L, i);
    return d < 0 ? static_cast<uint64_t>(static_cast<int64_t>(d)) : static_cast<uint64_t>(d);
}
uint32_t hashArg(lua_State* L, int i) {  // a hash, or a name hashed as the game does
    return lua_type(L, i) == LUA_TSTRING ? joaat(lua_tostring(L, i), false) : static_cast<uint32_t>(static_cast<int64_t>(luaL_checknumber(L, i)));
}
int ref(lua_State* L, int i) {
    luaL_checktype(L, i, LUA_TFUNCTION);
    return lua_ref(L, i);
}
int failWith(lua_State* L, const char* why) { return lua_pushboolean(L, 0), lua_pushstring(L, why), 2; }
int nilWith(lua_State* L, const char* why) { return lua_pushnil(L), lua_pushstring(L, why), 2; }
constexpr const char* kNotYet = "not in ViceHook yet";
constexpr const char* kOlder = "needs a newer ViceHook";

// ---- JSON (events, storage, vise.hot, vise.exports) -------------------------------------------------------------

// A value's JSON is at most as long as the memory a script can use. A table is written out each time it is met, so a few small
// ones that hold each other many times could be a text without end.
bool fits(const std::string& out, std::string* why) {
    if (out.size() <= Host::kMemCap) return true;
    return *why = "it is over " + std::to_string(Host::kMemCap >> 20) + " MB as JSON, a script's memory limit", false;
}
bool encode(lua_State* L, int i, std::string& out, int depth, std::string* why) {
    i = lua_absindex(L, i);
    if (!fits(out, why)) return false;
    switch (lua_type(L, i)) {
    case LUA_TNIL: case LUA_TNONE: out += "null"; return true;  // an emit with no payload at all is a null one
    case LUA_TBOOLEAN: out += lua_toboolean(L, i) ? "true" : "false"; return true;
    case LUA_TNUMBER: {
        const double d = lua_tonumber(L, i);
        if (!std::isfinite(d)) return *why = "a number that is not finite", false;
        char b[32];
        if (d == std::floor(d) && std::fabs(d) < 9e15) snprintf(b, sizeof(b), "%.0f", d);
        else snprintf(b, sizeof(b), "%.17g", d);
        out += b;
        return true;
    }
    case LUA_TSTRING: {
        size_t n;
        const char* s = lua_tolstring(L, i, &n);
        out += '"';
        for (size_t k = 0; k < n && out.size() <= Host::kMemCap; k++) {
            const unsigned char c = static_cast<unsigned char>(s[k]);
            if (c == '"' || c == '\\') out += '\\', out += static_cast<char>(c);
            else if (c == '\n') out += "\\n";
            else if (c == '\r') out += "\\r";
            else if (c == '\t') out += "\\t";
            else if (c < 0x20) { char b[8]; snprintf(b, sizeof(b), "\\u%04x", c); out += b; }
            else out += static_cast<char>(c);
        }
        out += '"';
        return fits(out, why);
    }
    case LUA_TTABLE: {
        if (depth >= 32) return *why = "tables nested deeper than 32", false;  // so what is in the last one is still read back
        const int n = lua_objlen(L, i);
        int count = 0;
        bool strings = true;
        for (lua_pushnil(L); lua_next(L, i); lua_pop(L, 1)) {
            count++;
            if (lua_type(L, -2) != LUA_TSTRING) strings = false;
        }
        if (count == 0) return out += "[]", true;
        if (count == n) {
            out += '[';
            for (int k = 1; k <= n; k++) {
                if (k > 1) out += ',';
                lua_rawgeti(L, i, k);
                const bool ok = encode(L, -1, out, depth + 1, why);
                lua_pop(L, 1);
                if (!ok) return false;
            }
            return out += ']', true;
        }
        if (!strings) return *why = "a table with keys that are neither 1..n nor all strings", false;
        out += '{';
        bool first = true;
        for (lua_pushnil(L); lua_next(L, i); lua_pop(L, 1)) {
            if (!first) out += ',';
            first = false;
            lua_pushvalue(L, -2);
            const bool ok = encode(L, -1, out, depth + 1, why);
            lua_pop(L, 1);
            if (!ok) return lua_pop(L, 2), false;
            out += ':';
            if (!encode(L, -1, out, depth + 1, why)) return lua_pop(L, 2), false;
        }
        return out += '}', true;
    }
    default: return *why = std::string("a ") + luaL_typename(L, i) + " can't be JSON", false;
    }
}
struct Reader {
    const char* p;
    const char* end;
    void ws() { while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++; }
};
bool decodeValue(lua_State* L, Reader& r, int depth);
bool decodeString(lua_State* L, Reader& r) {
    std::string s;
    for (r.p++; r.p < r.end && *r.p != '"'; r.p++) {
        if (*r.p != '\\') { s += *r.p; continue; }
        if (++r.p >= r.end) return false;
        const char e = *r.p;
        if (e == 'n') s += '\n'; else if (e == 'r') s += '\r'; else if (e == 't') s += '\t'; else if (e == 'b') s += '\b';
        else if (e == 'f') s += '\f';
        else if (e == 'u') {
            if (r.end - r.p < 5) return false;
            const unsigned cp = static_cast<unsigned>(strtoul(std::string(r.p + 1, 4).c_str(), nullptr, 16));
            r.p += 4;
            if (cp < 0x80) s += static_cast<char>(cp);
            else if (cp < 0x800) s += static_cast<char>(0xC0 | cp >> 6), s += static_cast<char>(0x80 | (cp & 0x3F));
            else s += static_cast<char>(0xE0 | cp >> 12), s += static_cast<char>(0x80 | (cp >> 6 & 0x3F)), s += static_cast<char>(0x80 | (cp & 0x3F));
        } else s += e;
    }
    if (r.p >= r.end) return false;
    r.p++;
    lua_pushlstring(L, s.data(), s.size());
    return true;
}
bool decodeValue(lua_State* L, Reader& r, int depth) {
    if (depth > 32) return false;
    r.ws();
    if (r.p >= r.end) return false;
    lua_checkstack(L, 4);
    const char c = *r.p;
    if (c == '"') return decodeString(L, r);
    if (c == '{' || c == '[') {
        lua_newtable(L);
        r.p++;
        r.ws();
        const char close = c == '{' ? '}' : ']';
        int k = 0;
        if (r.p < r.end && *r.p == close) return r.p++, true;
        for (;;) {
            if (c == '{') {
                r.ws();
                if (r.p >= r.end || *r.p != '"' || !decodeString(L, r)) return false;
                r.ws();
                if (r.p >= r.end || *r.p != ':') return false;
                r.p++;
                if (!decodeValue(L, r, depth + 1)) return false;
                lua_rawset(L, -3);
            } else {
                if (!decodeValue(L, r, depth + 1)) return false;
                lua_rawseti(L, -2, ++k);
            }
            r.ws();
            if (r.p < r.end && *r.p == ',') { r.p++; continue; }
            if (r.p < r.end && *r.p == close) return r.p++, true;
            return false;
        }
    }
    if (!strncmp(r.p, "true", 4)) return r.p += 4, lua_pushboolean(L, 1), true;
    if (!strncmp(r.p, "false", 5)) return r.p += 5, lua_pushboolean(L, 0), true;
    if (!strncmp(r.p, "null", 4)) return r.p += 4, lua_pushnil(L), true;
    char* e = nullptr;
    const double d = strtod(r.p, &e);
    if (e == r.p) return false;
    r.p = e;
    lua_pushnumber(L, d);
    return true;
}
bool decode(lua_State* L, const std::string& s) {  // pushes the value, or nothing and false
    const int top = lua_gettop(L);
    Reader r{s.data(), s.data() + s.size()};
    if (decodeValue(L, r, 0)) return true;
    lua_settop(L, top);
    return false;
}

// ---- top level ---------------------------------------------------------------------------------------------------

int viseLog(lua_State* L) {
    std::string msg = luaL_checkstring(L, 1);
    if (msg.size() > 256) msg.resize(256);
    gameOf(L).log("Luau " + scriptOf(L).name + ": " + msg);
    return 0;
}
int viseOnTick(lua_State* L) {
    Script& s = scriptOf(L);
    if (s.ticks.size() >= 8) return LERR(L, "vise.on_tick: a script has at most 8 tick handlers");
    s.ticks.push_back({ref(L, 1)});
    return 0;
}
int viseOnUnload(lua_State* L) {
    Script& s = scriptOf(L);
    if (s.unloadFns.size() >= 8) return LERR(L, "vise.on_unload: a script has at most 8 unload handlers");
    s.unloadFns.push_back(ref(L, 1));
    return 0;
}
int viseWait(lua_State* L) {
    const double ms = luaL_optnumber(L, 1, 0);
    if (!(ms >= 0 && ms <= 60000)) return LERR(L, "vise.wait: 0 to 60000 ms");
    if (!lua_isyieldable(L)) return LERR(L, "vise.wait works only in a vise.on_tick handler");
    lua_settop(L, 0);
    lua_pushnumber(L, ms);
    return lua_yield(L, 1);
}
int viseJoaat(lua_State* L) { return lua_pushnumber(L, joaat(luaL_checkstring(L, 1), false)), 1; }
int viseJoaatLit(lua_State* L) { return lua_pushnumber(L, joaat(luaL_checkstring(L, 1), true)), 1; }
int viseMm3(lua_State* L) { return pushHex(L, mm3(luaL_checkstring(L, 1))), 1; }
int viseVersion(lua_State* L) {
    const uint32_t v = gameOf(L).version();
    char b[32];
    snprintf(b, sizeof(b), "%u.%u.%u", v >> 16, (v >> 8) & 0xFF, v & 0xFF);
    lua_createtable(L, 0, 4);
    lua_pushstring(L, b), lua_setfield(L, -2, "version");
    lua_pushnumber(L, 1), lua_setfield(L, -2, "abi_major");
    lua_pushnumber(L, 7), lua_setfield(L, -2, "abi_minor");
    lua_pushstring(L, "luau (ViceHook)"), lua_setfield(L, -2, "engine");
    return 1;
}
int visePlatform(lua_State* L) {
    static const bool wine = GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != nullptr;
    return lua_pushstring(L, wine ? "linux" : "windows"), 1;
}
int viseStats(lua_State* L) {
    Host& h = *scriptOf(L).host;
    int listeners = 0, timers = 0, running = 0;
    for (auto& s : h.scripts()) listeners += static_cast<int>(s->subs.size()), timers += static_cast<int>(s->timers.size()), running += s->on;
    lua_createtable(L, 0, 8);
    lua_pushnumber(L, static_cast<double>(GetTickCount64())), lua_setfield(L, -2, "uptime_ms");
    lua_pushnumber(L, 0), lua_setfield(L, -2, "ticks");
    lua_pushnumber(L, running), lua_setfield(L, -2, "scripts_loaded");
    lua_pushnumber(L, listeners), lua_setfield(L, -2, "active_listeners");
    lua_pushnumber(L, timers), lua_setfield(L, -2, "active_timers");
    lua_pushnumber(L, 0), lua_setfield(L, -2, "storage_keys");
    lua_pushnumber(L, 0), lua_setfield(L, -2, "last_tick_us");
    lua_pushnumber(L, 0), lua_setfield(L, -2, "max_tick_us");
    return 1;
}

// ---- perf, hot, exports --------------------------------------------------------------------------------------------

int perfStats(lua_State* L) {
    Host& h = *scriptOf(L).host;
    lua_createtable(L, 0, 5);
    lua_pushnumber(L, 0), lua_setfield(L, -2, "ticks");
    double total = 0;
    lua_createtable(L, static_cast<int>(h.scripts().size()), 0);
    int k = 0;
    for (auto& s : h.scripts()) {
        total += static_cast<double>(s->tickMs);
        lua_createtable(L, 0, 9);
        lua_pushstring(L, s->name.c_str()), lua_setfield(L, -2, "name");
        lua_pushnumber(L, static_cast<double>(s->tickMs)), lua_setfield(L, -2, "total_ms");
        lua_pushnumber(L, static_cast<double>(s->mem) / 1024), lua_setfield(L, -2, "memory_kb");
        lua_pushnumber(L, static_cast<double>(s->subs.size())), lua_setfield(L, -2, "handlers");
        lua_pushnumber(L, static_cast<double>(s->timers.size())), lua_setfield(L, -2, "timers");
        lua_rawseti(L, -2, ++k);
    }
    lua_setfield(L, -2, "scripts");
    lua_pushnumber(L, total), lua_setfield(L, -2, "total_last_ms");
    return 1;
}
int perfReset(lua_State* L) {
    for (auto& s : scriptOf(L).host->scripts()) s->tickMs = 0;
    return 0;
}
int hotKeep(lua_State* L) {  // the provider runs when the script is replaced by a reload; its value goes to the new one
    Script& s = scriptOf(L);
    lua_getfield(L, LUA_REGISTRYINDEX, "vise.hot");
    const int old = lua_isnumber(L, -1) ? static_cast<int>(lua_tonumber(L, -1)) : -1;
    lua_pop(L, 1);
    if (old >= 0) lua_unref(L, old);
    if (lua_isnoneornil(L, 1)) return lua_pushnil(L), lua_setfield(L, LUA_REGISTRYINDEX, "vise.hot"), 0;
    lua_pushnumber(L, ref(L, 1)), lua_setfield(L, LUA_REGISTRYINDEX, "vise.hot");
    (void)s;
    return 0;
}
int hotTake(lua_State* L) {
    auto& kept = scriptOf(L).host->kept();
    auto it = kept.find(scriptOf(L).name);
    if (it == kept.end()) return lua_pushnil(L), 1;
    const std::string json = it->second;
    kept.erase(it);
    if (!decode(L, json)) lua_pushnil(L);
    return 1;
}
int exportsProvide(lua_State* L) {
    Script& s = scriptOf(L);
    const std::string name = luaL_checkstring(L, 1);
    auto& all = s.host->exportsByName();
    auto it = all.find(name);
    if (it != all.end() && it->second.first != &s) return LERR(L, "vise.exports: %s is provided by %s", name.c_str(), it->second.first->name.c_str());
    if (it != all.end()) lua_unref(L, it->second.second);
    all[name] = {&s, ref(L, 2)};
    if (std::find(s.exports.begin(), s.exports.end(), name) == s.exports.end()) s.exports.push_back(name);
    return 0;
}
int exportsRevoke(lua_State* L) {
    Script& s = scriptOf(L);
    auto& all = s.host->exportsByName();
    auto it = all.find(luaL_checkstring(L, 1));
    if (it == all.end() || it->second.first != &s) return lua_pushboolean(L, 0), 1;
    lua_unref(L, it->second.second);
    s.exports.erase(std::remove(s.exports.begin(), s.exports.end(), it->first), s.exports.end());
    all.erase(it);
    return lua_pushboolean(L, 1), 1;
}
int exportsHas(lua_State* L) {
    auto& all = scriptOf(L).host->exportsByName();
    auto it = all.find(luaL_checkstring(L, 1));
    return lua_pushboolean(L, it != all.end() && it->second.first->on), 1;
}
int exportsList(lua_State* L) {
    auto& all = scriptOf(L).host->exportsByName();
    lua_createtable(L, static_cast<int>(all.size()), 0);
    int k = 0;
    for (auto& [name, owner] : all)
        if (owner.first->on) lua_pushstring(L, name.c_str()), lua_rawseti(L, -2, ++k);
    return 1;
}
// The error message on top, without lua_tostring's conversion, which can need memory
static std::string errorText(lua_State* L) {
    if (lua_type(L, -1) == LUA_TSTRING) return lua_tostring(L, -1);
    if (lua_type(L, -1) != LUA_TNUMBER) return "error";
    char b[32];
    snprintf(b, sizeof(b), "%.14g", lua_tonumber(L, -1));
    return b;
}
// One export call inside another, over every script: each has a VM of its own, so none of them sees how deep the calls are.
constexpr int kExportDepth = 32;
struct ExportDepth {
    int& n;
    explicit ExportDepth(int& depth) : n(depth) { ++n; }
    ~ExportDepth() { --n; }
    ExportDepth(const ExportDepth&) = delete;
    ExportDepth& operator=(const ExportDepth&) = delete;
};
// Another script's side of a call: its function, called with ARGS (a JSON list of N values), and what it gives back as JSON.
// WHY says what went wrong.
struct Crossing {
    int fn, n;
    std::string args, results, why;
    int got = 0;
};
int crossOver(lua_State* T) {  // a protected call in that script's state: it can be at its memory cap
    Crossing& c = *static_cast<Crossing*>(lua_touserdata(T, 1));
    lua_settop(T, 0);
    if (!decode(T, c.args)) return c.why = "vise.exports.call: the arguments", 0;
    if (!lua_checkstack(T, c.n + 2)) return c.why = "vise.exports.call: too many arguments", 0;
    lua_getref(T, c.fn);
    for (int k = 1; k <= c.n; k++) lua_rawgeti(T, 1, k);
    lua_call(T, c.n, LUA_MULTRET);
    c.got = lua_gettop(T) - 1;
    c.results = "[";
    for (int k = 1; k <= c.got; k++) {
        if (k > 1) c.results += ',';
        if (std::string why; !encode(T, 1 + k, c.results, 1, &why) || !fits(c.results, &why))
            return c.why = "vise.exports.call: result " + std::to_string(k) + ": " + why, 0;
    }
    c.results += ']';
    return 0;
}
// The arguments and results cross as JSON copies (two VMs share no values)
int exportsCall(lua_State* L) {
    auto& all = scriptOf(L).host->exportsByName();
    auto it = all.find(luaL_checkstring(L, 1));
    if (it == all.end() || !it->second.first->on) return LERR(L, "vise.exports.call: no script provides %s", lua_tostring(L, 1));
    if (scriptOf(L).host->exportDepth() >= kExportDepth)
        return LERR(L, "vise.exports.call: more than %d calls to exports inside each other", kExportDepth);
    const ExportDepth inside(scriptOf(L).host->exportDepth());
    Crossing c{it->second.second, lua_gettop(L) - 1};  // N is not the list's length: a nil at its end or in it counts
    c.args = "[";
    for (int i = 1; i <= c.n; i++) {
        if (i > 1) c.args += ',';
        if (!encode(L, i + 1, c.args, 1, &c.why)) return LERR(L, "vise.exports.call: argument %d: %s", i, c.why.c_str());
    }
    c.args += ']';
    // The call runs on what is left of the caller's instructions, and what it used comes off them. In this order: both can be
    // the same script.
    Script& s = scriptOf(L);
    Script& t = *it->second.first;
    lua_State* T = t.L;
    const int64_t budget = t.budget;
    t.budget = s.budget;
    int st;
    {
        const lh::Running now(t.name.c_str());
        st = lua_cpcall(T, crossOver, &c);
    }
    const int64_t left = t.budget;
    t.budget = budget;
    s.budget = left;
    if (st != LUA_OK) c.why = errorText(T), lua_pop(T, 1);
    if (st != LUA_OK || !c.why.empty()) return LERR(L, "%s", c.why.c_str());
    if (!decode(L, c.results)) return LERR(L, "vise.exports.call: the results can't be copied");
    const int at = lua_gettop(L);
    luaL_checkstack(L, c.got, "too many results");
    for (int k = 1; k <= c.got; k++) lua_rawgeti(L, at, k);
    return c.got;
}

// ---- natives ---------------------------------------------------------------------------------------------------

const LuaNative* findNative(const char* name) {
    auto end = std::end(kLuaNatives);
    auto it = std::lower_bound(std::begin(kLuaNatives), end, name,
                               [](const LuaNative& n, const char* s) { return strcmp(n.name, s) < 0; });
    return it != end && !strcmp(it->name, name) ? it : nullptr;
}
struct Target { uint64_t id = 0; Host::Builtin* builtin = nullptr; };
bool resolve(lua_State* L, const char* name, Target* t) {
    if (name[0] == '0' && (name[1] == 'x' || name[1] == 'X')) return t->id = _strtoui64(name, nullptr, 16), true;
    if (!strncmp(name, "VISE::", 6)) return (t->builtin = scriptOf(L).host->builtin(name)) != nullptr;
    const LuaNative* n = findNative(name);
    return n && (t->id = n->id, true);
}
std::vector<std::string> splitTokens(const std::string& s) {
    std::vector<std::string> out;
    for (size_t at = 0; at < s.size();) {
        size_t c = s.find(',', at);
        if (c == std::string::npos) c = s.size();
        std::string tok = s.substr(at, c - at);
        tok.erase(0, tok.find_first_not_of(' '));
        tok.erase(tok.find_last_not_of(' ') + 1);
        if (!tok.empty()) out.push_back(tok);
        at = c + 1;
    }
    return out;
}
template <typename T> void cell(std::vector<uint64_t>& c, const T& v) {
    uint64_t x = 0;
    memcpy(&x, &v, sizeof(T));
    c.push_back(x);
}
// vise.native.call(target, "<args>-><results>", ...)
int nativeCall(lua_State* L) {
    const char* name = luaL_checkstring(L, 1);
    const std::string sig = luaL_checkstring(L, 2);
    const size_t arrow = sig.find("->");
    if (arrow == std::string::npos) return LERR(L, "vise.native.call: the signature has no ->");
    const auto args = splitTokens(sig.substr(0, arrow)), rets = splitTokens(sig.substr(arrow + 2));
    if (rets.size() > 1) return LERR(L, "vise.native.call: one result at most");
    int want = 0;  // a v3 is three numbers
    for (auto& k : args) want += k == "v3" || k == "vec3" ? 3 : 1;
    if (lua_gettop(L) - 2 != want)
        return LERR(L, "vise.native.call: %s takes %d arguments, not %d", sig.c_str(), want, lua_gettop(L) - 2);
    Target t;
    if (!resolve(L, name, &t)) return LERR(L, "vise.native.call: no native %s here", name);
    std::vector<uint64_t> c;
    struct Struct { std::vector<uint8_t> mem; uint8_t* at; void* buf; size_t n; int past; };
    std::vector<Struct> sbufs;
    sbufs.reserve(args.size());
    for (int i = 0, a = 3; i < static_cast<int>(args.size()); i++, a++) {
        const std::string& k = args[i];
        if (k == "i32") cell(c, static_cast<int32_t>(luaL_checknumber(L, a)));
        else if (k == "u32") cell(c, static_cast<uint32_t>(static_cast<int64_t>(luaL_checknumber(L, a))));
        else if (k == "b" || k == "bool") cell(c, static_cast<int32_t>(lua_isboolean(L, a) ? lua_toboolean(L, a) : luaL_checknumber(L, a) != 0));
        else if (k == "f32") cell(c, static_cast<float>(luaL_checknumber(L, a)));
        else if (k == "i64" || k == "u64") c.push_back(check64(L, a));
        else if (k == "h" || k == "handle") {
            size_t n = 0;
            const char* h = lua_isnil(L, a) ? nullptr : luaL_checklstring(L, a, &n);
            if (h && n != 16) return LERR(L, "vise.native.call: argument %d is a handle: 16 bytes", i + 1);
            uint64_t two[2] = {};
            if (h) memcpy(two, h, 16);
            c.push_back(two[0]), c.push_back(two[1]);
        } else if (k == "v3" || k == "vec3") {
            float four[4] = {static_cast<float>(luaL_checknumber(L, a)), static_cast<float>(luaL_checknumber(L, a + 1)),
                             static_cast<float>(luaL_checknumber(L, a + 2)), 0};
            a += 2;
            uint64_t two[2];
            memcpy(two, four, 16);
            c.push_back(two[0]), c.push_back(two[1]);
        } else if (k == "str" || k == "string") c.push_back(reinterpret_cast<uint64_t>(luaL_checkstring(L, a)));
        else if (k == "buf" || k == "buffer" || k == "sbuf") {
            size_t n = 0;
            void* b = lua_tobuffer(L, a, &n);
            if (!b || !n) return LERR(L, "vise.native.call: argument %d is a buffer that isn't empty", i + 1);
            // The native gets a copy, copied back after the call. A buffer's starts on a 16-byte boundary (some natives
            // store a vector with an aligned move, and Luau's own memory is only 8), a script struct's 8 bytes past one.
            const int past = k == "sbuf" ? 8 : 0;
            auto same = std::find_if(sbufs.begin(), sbufs.end(), [&](const Struct& s) { return s.buf == b && s.past == past; });
            if (same == sbufs.end()) {
                Struct s{std::vector<uint8_t>(n + 32), nullptr, b, n, past};
                s.at = reinterpret_cast<uint8_t*>((reinterpret_cast<uintptr_t>(s.mem.data()) + 15) & ~uintptr_t(15)) + past;
                memcpy(s.at, b, n);
                sbufs.push_back(std::move(s));
                same = sbufs.end() - 1;
            }
            c.push_back(reinterpret_cast<uint64_t>(same->at));
        } else return LERR(L, "vise.native.call: unknown slot \"%s\"", k.c_str());
    }
    uint64_t r[4] = {};
    std::string why;
    const bool ok = t.builtin ? (*t.builtin)(c.data(), static_cast<int>(c.size()), r, &why)
                              : gameOf(L).native(t.id, c.data(), static_cast<int>(c.size()), r, &why);
    for (auto& s : sbufs) memcpy(s.buf, s.at, s.n);
    if (!ok) return LERR(L, "vise.native.call %s: %s", name, why.c_str());
    if (rets.empty()) return 0;
    const std::string& k = rets[0];
    if (k == "b" || k == "bool") return lua_pushboolean(L, static_cast<int32_t>(r[0]) != 0), 1;
    if (k == "i32") return lua_pushnumber(L, static_cast<int32_t>(r[0])), 1;
    if (k == "u32") return lua_pushnumber(L, static_cast<uint32_t>(r[0])), 1;
    if (k == "f32") { float f; memcpy(&f, r, 4); return lua_pushnumber(L, f), 1; }
    if (k == "i64") return lua_pushnumber(L, static_cast<double>(static_cast<int64_t>(r[0]))), 1;
    if (k == "u64") return pushHex(L, r[0]), 1;
    if (k == "h" || k == "handle") return lua_pushlstring(L, reinterpret_cast<const char*>(r), 16), 1;
    if (k == "v3" || k == "vec3") { float f[4]; memcpy(f, r, 16); return lua_pushnumber(L, f[0]), lua_pushnumber(L, f[1]), lua_pushnumber(L, f[2]), 3; }
    if (k == "str" || k == "string") {
        if (!r[0]) return lua_pushnil(L), 1;
        std::string s;
        char b[64];
        for (uint64_t at = r[0]; s.size() < 4096; at += sizeof(b)) {
            if (!gameOf(L).memRead(at, b, sizeof(b))) break;
            const size_t len = strnlen(b, sizeof(b));
            s.append(b, len);
            if (len < sizeof(b)) break;
        }
        return lua_pushlstring(L, s.data(), s.size()), 1;
    }
    return LERR(L, "vise.native.call: unknown result \"%s\"", k.c_str());
}
int nativeAvailable(lua_State* L) { return lua_pushboolean(L, 1), 1; }
int nativeResolve(lua_State* L) {
    const LuaNative* n = findNative(luaL_checkstring(L, 1));
    if (!n) return lua_pushnil(L), 1;
    return pushHex(L, n->id), 1;
}
int nativeHandleValid(lua_State* L) {
    size_t n = 0;
    const char* h = lua_type(L, 1) == LUA_TSTRING ? lua_tolstring(L, 1, &n) : nullptr;
    bool any = false;
    for (size_t i = 0; h && n == 16 && i < 16; i++) any |= h[i] != 0;
    return lua_pushboolean(L, any), 1;
}
int nativeInterface(lua_State* L) { return LERR(L, "vise.native.interface_call: not in ViceHook (a wrong slot crashes the game; plugins can do it in C)"); }

// ---- memory ------------------------------------------------------------------------------------------------------

int memoryRead(lua_State* L) {
    const uint64_t at = check64(L, 1);
    const int n = luaL_checkinteger(L, 2);
    if (n < 1 || n > 4096) return LERR(L, "vise.memory.read: 1 to 4096 bytes");
    std::vector<char> b(n);
    if (!gameOf(L).memRead(at, b.data(), b.size())) return lua_pushnil(L), 1;
    memcpy(lua_newbuffer(L, b.size()), b.data(), b.size());
    return 1;
}
int memoryString(lua_State* L) {
    uint64_t at = check64(L, 1);
    std::string s;
    char b[256];
    while (s.size() < 4096) {
        const size_t n = static_cast<size_t>(std::min<uint64_t>({sizeof(b), 0x1000 - (at & 0xFFF), 4096 - s.size()}));
        if (!gameOf(L).memRead(at, b, n)) return lua_pushnil(L), 1;
        const size_t len = strnlen(b, n);
        s.append(b, len);
        if (len < n) break;
        at += n;
    }
    return lua_pushlstring(L, s.data(), s.size()), 1;
}

// ---- input -------------------------------------------------------------------------------------------------------

int keyArg(lua_State* L, int i) {
    if (lua_type(L, i) == LUA_TNUMBER) {
        const int vk = static_cast<int>(lua_tonumber(L, i));
        return vk > 0 && vk < 256 ? vk : 0;
    }
    return vm::vkFromName(luaL_checkstring(L, i));
}
int inputDown(lua_State* L) {
    const int vk = keyArg(L, 1);
    return lua_pushboolean(L, vk && scriptOf(L).down[vk]), 1;
}
int inputPressed(lua_State* L) {
    const int vk = keyArg(L, 1);
    return lua_pushboolean(L, vk && scriptOf(L).pressed[vk]), 1;
}
struct PadButton { const char* names[3]; WORD bit; int trigger; };  // trigger: 1 left, 2 right
const PadButton kPad[] = {
    {{"A", "CROSS"}, 0x1000}, {{"B", "CIRCLE"}, 0x2000}, {{"X", "SQUARE"}, 0x4000}, {{"Y", "TRIANGLE"}, 0x8000},
    {{"LB", "L1"}, 0x0100}, {{"RB", "R1"}, 0x0200}, {{"BACK", "SELECT", "SHARE"}, 0x0020}, {{"START", "OPTIONS", "MENU"}, 0x0010},
    {{"LS", "L3"}, 0x0040}, {{"RS", "R3"}, 0x0080}, {{"UP", "DPAD_UP"}, 0x0001}, {{"DOWN", "DPAD_DOWN"}, 0x0002},
    {{"LEFT", "DPAD_LEFT"}, 0x0004}, {{"RIGHT", "DPAD_RIGHT"}, 0x0008}, {{"LT", "L2"}, 0, 1}, {{"RT", "R2"}, 0, 2}};
const PadButton* padButton(const char* name) {
    for (auto& b : kPad)
        for (const char* n : b.names)
            if (n && !_stricmp(n, name)) return &b;
    return nullptr;
}
bool padHeld(const VhPad& p, const PadButton& b) {
    if (b.trigger) return (b.trigger == 1 ? p.leftTrigger : p.rightTrigger) > 64;
    return (p.buttons & b.bit) != 0;
}
int padConnected(lua_State* L) { VhPad p{}; return lua_pushboolean(L, gameOf(L).pad(&p)), 1; }
int padDown(lua_State* L) {
    VhPad p{};
    const PadButton* b = padButton(luaL_checkstring(L, 1));
    return lua_pushboolean(L, b && gameOf(L).pad(&p) && padHeld(p, *b)), 1;
}
int padPressed(lua_State* L) {  // a pad button is a key to the keyboard handler too (VK_GAMEPAD_*)
    const PadButton* b = padButton(luaL_checkstring(L, 1));
    static const struct { WORD bit; int vk; } kVk[] = {{0x1000, 0xC3}, {0x2000, 0xC4}, {0x4000, 0xC5}, {0x8000, 0xC6},
        {0x0200, 0xC7}, {0x0100, 0xC8}, {0x0001, 0xCB}, {0x0002, 0xCC}, {0x0004, 0xCD}, {0x0008, 0xCE},
        {0x0010, 0xCF}, {0x0020, 0xD0}, {0x0040, 0xD1}, {0x0080, 0xD2}};
    int vk = 0;
    if (b && b->trigger) vk = b->trigger == 1 ? 0xC9 : 0xCA;
    for (auto& k : kVk)
        if (b && !b->trigger && k.bit == b->bit) vk = k.vk;
    return lua_pushboolean(L, vk && scriptOf(L).pressed[vk]), 1;
}
int padAxis(lua_State* L) {
    VhPad p{};
    const std::string a = luaL_checkstring(L, 1);
    if (!gameOf(L).pad(&p)) return lua_pushnumber(L, 0), 1;
    auto stick = [](SHORT v) { const double d = v < 0 ? v / 32768.0 : v / 32767.0; return std::fabs(d) < 0.15 ? 0.0 : d; };
    double v = 0;
    if (!_stricmp(a.c_str(), "LX")) v = stick(p.thumbLX);
    else if (!_stricmp(a.c_str(), "LY")) v = stick(p.thumbLY);
    else if (!_stricmp(a.c_str(), "RX")) v = stick(p.thumbRX);
    else if (!_stricmp(a.c_str(), "RY")) v = stick(p.thumbRY);
    else if (!_stricmp(a.c_str(), "LT")) v = p.leftTrigger / 255.0;
    else if (!_stricmp(a.c_str(), "RT")) v = p.rightTrigger / 255.0;
    return lua_pushnumber(L, v), 1;
}
int padType(lua_State* L) {
    VhPad p{};
    if (!gameOf(L).pad(&p)) return lua_pushstring(L, "none"), 1;
    const int k = gameOf(L).padKind();
    return lua_pushstring(L, k == 1 ? "xbox" : k == 2 ? "dualsense" : "generic"), 1;
}
int padName(lua_State* L) {
    VhPad p{};
    if (!gameOf(L).pad(&p)) return lua_pushnil(L), 1;
    const int k = gameOf(L).padKind();
    return lua_pushstring(L, k == 1 ? "Xbox controller" : k == 2 ? "PlayStation controller" : "Controller"), 1;
}
int padBackend(lua_State* L) {
    VhPad p{};
    if (!gameOf(L).pad(&p)) return lua_pushstring(L, "none"), 1;
    return lua_pushstring(L, gameOf(L).padKind() == 1 ? "xinput" : "sdl3"), 1;
}
int externalMenuOpen(lua_State* L) { return lua_pushboolean(L, 0), 1; }  // no menu of VISE's here

// ---- events, timers, storage ---------------------------------------------------------------------------------

bool eventName(const char* s) {
    size_t n = 0;
    for (; s[n]; n++)
        if (n >= 128 || !(isalnum(static_cast<unsigned char>(s[n])) || strchr("_:.-", s[n]))) return false;
    return n > 0;
}
int eventsOn(lua_State* L) {
    Script& s = scriptOf(L);
    const char* name = luaL_checkstring(L, 1);
    if (!eventName(name)) return LERR(L, "vise.events.on: \"%s\" is not an event name", name);
    if (s.subs.size() >= 64) return LERR(L, "vise.events.on: a script has at most 64 listeners");
    const int id = s.nextId++;
    s.subs.push_back({id, name, ref(L, 2)});
    return lua_pushnumber(L, id), 1;
}
int eventsOff(lua_State* L) {
    Script& s = scriptOf(L);
    const int id = luaL_checkinteger(L, 1);
    for (auto it = s.subs.begin(); it != s.subs.end(); ++it)
        if (it->id == id) {
            lua_unref(L, it->fn);
            s.subs.erase(it);
            return lua_pushboolean(L, 1), 1;
        }
    return lua_pushboolean(L, 0), 1;
}
int eventsEmit(lua_State* L) {
    const char* name = luaL_checkstring(L, 1);
    if (!eventName(name)) return LERR(L, "vise.events.emit: \"%s\" is not an event name", name);
    std::string json, why;
    if (!encode(L, 2, json, 0, &why)) return LERR(L, "vise.events.emit: %s", why.c_str());
    if (json.size() > 32 * 1024) return LERR(L, "vise.events.emit: the payload is over 32 KiB as JSON");
    Host& h = *scriptOf(L).host;
    int listeners = 0;
    for (auto& s : h.scripts())
        for (auto& sub : s->subs) listeners += s->on && sub.name == name;
    if (h.game().emit(name, json) < 0) h.event(name, json);  // no bus: to the scripts here only
    return lua_pushnumber(L, listeners), 1;
}
int addTimer(lua_State* L, bool every) {
    Script& s = scriptOf(L);
    double ms = luaL_checknumber(L, 1);
    if (!(ms >= 0)) return LERR(L, "the time is 0 ms or more");
    if (every) ms = std::max(ms, 1.0);
    if (s.timers.size() >= 256) return LERR(L, "a script has at most 256 timers");
    const int id = s.nextId++;
    const uint64_t at = s.host->game().ticks() + static_cast<uint64_t>(ms);
    s.timers.push_back({id, at, every ? static_cast<uint64_t>(ms) : 0, ref(L, 2)});
    return lua_pushnumber(L, id), 1;
}
int timerAfter(lua_State* L) { return addTimer(L, false); }
int timerEvery(lua_State* L) { return addTimer(L, true); }
int timerCancel(lua_State* L) {
    Script& s = scriptOf(L);
    const int id = luaL_checkinteger(L, 1);
    for (auto it = s.timers.begin(); it != s.timers.end(); ++it)
        if (it->id == id) {
            lua_unref(L, it->fn);
            s.timers.erase(it);
            return lua_pushboolean(L, 1), 1;
        }
    return lua_pushboolean(L, 0), 1;
}
int timerClear(lua_State* L) {
    Script& s = scriptOf(L);
    for (auto& t : s.timers) lua_unref(L, t.fn);
    const size_t n = s.timers.size();
    s.timers.clear();
    return lua_pushnumber(L, static_cast<double>(n)), 1;
}
std::wstring storePath(Script& s) { return s.host->dir() + L"\\.data\\" + wide(s.name) + L".json"; }
// Pushes the script's store, reading its file the first time. A file that isn't a JSON object is kept as <name>.json.bad
// and the store starts empty. One that is there but can't be read is an error in the script and nothing is kept, so the
// next call reads it again and no save goes over data not yet seen.
void pushStore(lua_State* L) {
    Script& s = scriptOf(L);
    if (s.store < 0) {
        const int top = lua_gettop(L);
        const std::wstring path = storePath(s);
        const std::string file = s.name + ".json";
        std::string text, why;
        bool ok = false;
        vm::FileRead got = vm::readWhole(path, &text, 8u << 20, s.storeBlocked ? 1 : 10, &why);
        if (got == vm::FileRead::Read) {
            ok = decode(L, text) && lua_istable(L, -1);
            if (!ok && MoveFileExW(path.c_str(), (path + L".bad").c_str(), MOVEFILE_REPLACE_EXISTING)) {
                s.host->game().log("Luau " + s.name + ": .data\\" + file + " could not be read (not a JSON object): kept as " +
                                   file + ".bad, the store starts empty");
            } else if (!ok) {
                why = "not a JSON object, and it could not be renamed to " + file + ".bad";
                got = vm::FileRead::Unreadable;
            }
        }
        if (got == vm::FileRead::Unreadable) {
            if (!s.storeBlocked)
                s.host->game().log("Luau " + s.name + ": .data\\" + file + " could not be read (" + why +
                                   "): left as it is, vise.storage gives an error until it can be read");
            s.storeBlocked = true;
            luaL_error(L, "vise.storage: .data\\%s could not be read (%s), so nothing was read or saved", file.c_str(), why.c_str());
        }
        s.storeBlocked = false;
        if (!ok) lua_settop(L, top), lua_newtable(L);
        s.store = lua_ref(L, -1);
        lua_pop(L, 1);
    }
    lua_getref(L, s.store);
}
// Writes the store on top. False: it is over 64 KiB, or the file can't be written. The caller puts the old value back
// then, so a value that was refused can't stop every save after it. SMALLER: a key came out, so an older store that is
// over the limit can shrink one key at a time.
bool saveStore(lua_State* L, bool smaller = false) {
    Script& s = scriptOf(L);
    std::string json, why;
    if (!encode(L, -1, json, 0, &why)) return false;
    if (json == "[]") json = "{}";
    if (json.size() > 64 * 1024 && !smaller) return false;
    CreateDirectoryW((s.host->dir() + L"\\.data").c_str(), nullptr);
    return writeAll(storePath(s), json);
}
const char* storeKey(lua_State* L) {
    size_t n;
    const char* k = luaL_checklstring(L, 1, &n);
    if (n == 0 || n > 256) luaL_error(L, "a storage key is 1 to 256 bytes");
    return k;
}
int storageGet(lua_State* L) {
    const char* k = storeKey(L);
    pushStore(L);
    lua_getfield(L, -1, k);
    if (!lua_istable(L, -1)) return 1;
    std::string json, why;  // a copy: changing it does not change the store
    if (!encode(L, -1, json, 0, &why) || !decode(L, json)) return LERR(L, "vise.storage.get: %s", why.c_str());
    return 1;
}
int storageSet(lua_State* L) {
    const char* k = storeKey(L);
    lua_settop(L, 2);
    std::string json, why;
    if (!encode(L, 2, json, 0, &why)) return LERR(L, "vise.storage.set: %s", why.c_str());
    pushStore(L);          // 3
    lua_getfield(L, 3, k);  // 4: the value before
    if (lua_isnil(L, 2)) lua_pushnil(L);
    else if (!decode(L, json)) return LERR(L, "vise.storage.set: that value can't be saved");  // a copy
    lua_setfield(L, 3, k);
    lua_pushvalue(L, 3);
    const bool ok = saveStore(L);
    if (!ok) lua_pushvalue(L, 4), lua_setfield(L, 3, k);
    return lua_pushboolean(L, ok), 1;
}
int storageRemove(lua_State* L) {
    const char* k = storeKey(L);
    lua_settop(L, 1);
    pushStore(L);          // 2
    lua_getfield(L, 2, k);  // 3: the value before
    const bool had = !lua_isnil(L, 3);
    lua_pushnil(L), lua_setfield(L, 2, k);
    lua_pushvalue(L, 2);
    const bool ok = saveStore(L, true);
    if (!ok) lua_pushvalue(L, 3), lua_setfield(L, 2, k);
    return lua_pushboolean(L, had && ok), 1;
}
int storageClear(lua_State* L) {
    Script& s = scriptOf(L);
    pushStore(L);
    lua_newtable(L);
    const bool ok = saveStore(L);
    if (ok) {
        const int ref = lua_ref(L, -1);
        lua_unref(L, s.store);
        s.store = ref;
    }
    return lua_pushboolean(L, ok), 1;
}
int storageKeys(lua_State* L) {
    pushStore(L);
    std::vector<std::string> keys;
    for (lua_pushnil(L); lua_next(L, -2); lua_pop(L, 1))
        if (lua_type(L, -2) == LUA_TSTRING) keys.push_back(lua_tostring(L, -2));
    std::sort(keys.begin(), keys.end());
    lua_createtable(L, static_cast<int>(keys.size()), 0);
    for (size_t i = 0; i < keys.size(); i++) lua_pushstring(L, keys[i].c_str()), lua_rawseti(L, -2, static_cast<int>(i + 1));
    return 1;
}

// ---- ini ---------------------------------------------------------------------------------------------------------

// A Windows device in any part of a path (con.ini, sub\nul.x.ini): opening one is no file, and can wait for ever
bool namesDevice(const std::string& path) {
    static const char* kDevices[] = {"con", "prn", "aux", "nul", "conin$", "conout$"};
    for (size_t at = 0, end; at <= path.size(); at = end + 1) {
        end = std::min(path.find('\\', at), path.size());
        std::string stem = path.substr(at, end - at);
        stem = stem.substr(0, stem.find('.'));
        stem.erase(stem.find_last_not_of(' ') + 1);
        for (const char* d : kDevices)
            if (_stricmp(stem.c_str(), d) == 0) return true;
        if (_strnicmp(stem.c_str(), "com", 3) != 0 && _strnicmp(stem.c_str(), "lpt", 3) != 0) continue;
        const std::string n = stem.substr(3);  // Windows takes the raised digits for 1 to 3 as well
        if ((n.size() == 1 && n[0] >= '1' && n[0] <= '9') || n == "\xC2\xB9" || n == "\xC2\xB2" || n == "\xC2\xB3") return true;
    }
    return false;
}

// vise.ini.read("name.ini"): {[section] = {[key] = "value"}} of a file in the mod's own folder (a package's folder, or the
// scripts folder for a plain script), read as ViceMenu reads its own. nil and why when it isn't there. No path outside it.
int iniRead(lua_State* L) {
    const Script& s = scriptOf(L);
    std::string rel = luaL_checkstring(L, 1);
    std::replace(rel.begin(), rel.end(), '/', '\\');
    if (rel.rfind("@\\", 0) == 0) rel = rel.substr(2);
    if (rel.size() < 5 || _stricmp(rel.c_str() + rel.size() - 4, ".ini") != 0 || rel[0] == '\\' ||
        rel.find(':') != std::string::npos || rel.find("..") != std::string::npos || namesDevice(rel))
        luaL_error(L, "\"%s\" is not an .ini file in the mod's folder", lua_tostring(L, 1));
    std::string text;
    bool cut = false;
    if (!readAll((s.pkg.empty() ? s.host->dir() : s.pkg) + L"\\" + wide(rel), &text, &cut)) return nilWith(L, "can't read the file");
    if (cut) return nilWith(L, "the file is over 8 MB");
    if (text.rfind("\xEF\xBB\xBF", 0) == 0) text.erase(0, 3);  // Notepad's mark, or the first line isn't a [section]
    const vm::Ini ini = vm::Ini::parse(text);
    lua_newtable(L);
    for (const vm::Ini::Row& r : ini.rows) {
        if (lua_getfield(L, -1, r.section.c_str()) != LUA_TTABLE) {
            lua_pop(L, 1);
            lua_newtable(L);
            lua_pushvalue(L, -1);
            lua_setfield(L, -3, r.section.c_str());
        }
        lua_pushlstring(L, r.value.data(), r.value.size());
        lua_setfield(L, -2, r.key.c_str());
        lua_pop(L, 1);
    }
    return 1;
}

// ---- audio -------------------------------------------------------------------------------------------------------

// A file under the scripts folder: no absolute path, no "..".
std::wstring scriptsFile(lua_State* L, int i) {
    std::string rel = luaL_checkstring(L, i);
    std::replace(rel.begin(), rel.end(), '/', '\\');
    const Script& s = scriptOf(L);
    const bool local = rel.rfind("@\\", 0) == 0 && !s.pkg.empty();  // "@/assets/x.wav": in the package's own folder
    if (local) rel = rel.substr(2);
    if (rel.empty() || rel[0] == '\\' || rel.find(':') != std::string::npos || rel.find("..") != std::string::npos)
        luaL_error(L, "\"%s\" is not a path under the scripts folder", lua_tostring(L, i));
    return (local ? s.pkg : s.host->dir()) + L"\\" + wide(rel);
}
int audioPlay(lua_State* L) {
    Script& s = scriptOf(L);
    std::string why;
    const int id = s.host->game().soundPlay(scriptsFile(L, 1), 1, false, nullptr, 0, &why);
    if (id) s.sounds.push_back(id);
    return lua_pushboolean(L, id != 0), 1;
}
int audioPlayAt(lua_State* L) {
    Script& s = scriptOf(L);
    const Vector3 at{static_cast<float>(luaL_checknumber(L, 2)), static_cast<float>(luaL_checknumber(L, 3)),
                     static_cast<float>(luaL_checknumber(L, 4)), 0};
    float vol = 1, range = 30;
    if (lua_istable(L, 5)) {
        if (lua_getfield(L, 5, "volume") == LUA_TNUMBER) vol = static_cast<float>(std::clamp(lua_tonumber(L, -1), 0.0, 1.0));
        if (lua_getfield(L, 5, "far") == LUA_TNUMBER && lua_tonumber(L, -1) > 0) range = static_cast<float>(lua_tonumber(L, -1));
        lua_pop(L, 2);
    }
    std::string why;
    const int id = s.host->game().soundPlay(scriptsFile(L, 1), vol, false, &at, range, &why);
    if (!id) return lua_pushnil(L), 1;
    s.sounds.push_back(id);
    return lua_pushnumber(L, id), 1;
}
bool ownSound(lua_State* L, int id) {
    auto& v = scriptOf(L).sounds;
    return std::find(v.begin(), v.end(), id) != v.end();
}
int audioMove(lua_State* L) {
    const int id = luaL_checkinteger(L, 1);
    const Vector3 at{static_cast<float>(luaL_checknumber(L, 2)), static_cast<float>(luaL_checknumber(L, 3)),
                     static_cast<float>(luaL_checknumber(L, 4)), 0};
    return lua_pushboolean(L, ownSound(L, id) && gameOf(L).soundMove(id, at)), 1;
}
int audioStop(lua_State* L) {
    const int id = luaL_checkinteger(L, 1);
    if (!ownSound(L, id)) return lua_pushboolean(L, 0), 1;
    auto& v = scriptOf(L).sounds;
    v.erase(std::remove(v.begin(), v.end(), id), v.end());
    return lua_pushboolean(L, gameOf(L).soundStop(id)), 1;
}
int audioPlaying(lua_State* L) {
    const int id = luaL_checkinteger(L, 1);
    return lua_pushboolean(L, ownSound(L, id) && gameOf(L).soundPlaying(id) == 1), 1;
}
int audioListener(lua_State*) { return 0; }  // ViceHook hears from the game camera by itself

// ---- vise.menu: a script's own pages in ViceMenu > Plugins -----------------------------------------------------------

// The text in field KEY of the table at T, as VISE takes it: an id keeps its letters, digits, _ - and . (64 at most), another
// text loses its control characters and the spaces around it and is cut at 80 bytes. Empty when there is none.
std::string menuText(lua_State* L, int t, const char* key, bool id) {
    size_t n = 0;
    std::string out;
    if (lua_getfield(L, t, key) == LUA_TSTRING) {
        const char* s = lua_tolstring(L, -1, &n);
        for (size_t i = 0; i < n; i++) {
            const unsigned char c = static_cast<unsigned char>(s[i]);
            if (id ? c < 0x80 && (isalnum(c) || c == '_' || c == '-' || c == '.') : c >= 0x20 && c != 0x7F) out += s[i];
        }
    }
    lua_pop(L, 1);
    const size_t from = out.find_first_not_of(' '), cap = id ? 64 : 80;
    out = from == std::string::npos ? "" : out.substr(from);
    if (out.size() > cap) {
        size_t end = cap;
        while (end && (out[end] & 0xC0) == 0x80) end--;  // not inside a UTF-8 character
        out.resize(end);
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}
// How long the decoded JSON list at T is, or -1 when it has names or a null between two values: the length stops at a null
int listLength(lua_State* L, int t) {
    const int n = lua_objlen(L, t);
    int values = 0;
    for (lua_pushnil(L); lua_next(L, t); lua_pop(L, 1)) values++;
    return values == n ? n : -1;
}
constexpr const char* kNotList = "menus and items are lists, with no null in them";
// The menus of the decoded JSON at T into OUT; why not, or null
const char* menusOf(lua_State* L, int t, std::vector<Script::Menu>* out) {
    constexpr int kMenus = 64, kItems = 500;
    if (!lua_istable(L, t) || lua_getfield(L, t, "menus") != LUA_TTABLE) return "it needs a list named menus";
    const int list = lua_gettop(L), menus = listLength(L, list);
    if (menus < 0) return kNotList;
    if (menus > kMenus) return "a script has at most 64 menus";
    for (int i = 1; i <= menus; i++) {
        lua_rawgeti(L, list, i);
        const int at = lua_gettop(L);
        if (!lua_istable(L, at)) return "each menu is an object";
        Script::Menu m{menuText(L, at, "id", true), menuText(L, at, "title", false), 0, {}};
        if (m.id.empty() || m.title.empty()) return "each menu needs an id and a title";
        for (auto& o : *out)
            if (o.id == m.id) return "two menus have the same id";
        const int type = lua_getfield(L, at, "items");
        if (type != LUA_TTABLE && type != LUA_TNIL) return "a menu's items are a list";
        const int from = lua_gettop(L), items = type == LUA_TTABLE ? listLength(L, from) : 0;
        if (items < 0) return kNotList;
        if (items > kItems) return "a menu has at most 500 items";
        std::set<std::string> ids;
        for (int k = 1; k <= items; k++) {
            lua_rawgeti(L, from, k);
            const int row = lua_gettop(L);
            if (!lua_istable(L, row)) return "each item is an object";
            const std::string kind = menuText(L, row, "type", true);
            Script::MenuItem it{menuText(L, row, "id", true), menuText(L, row, "label", false), kind == "toggle", false};
            if (it.id.empty() || it.label.empty()) return "each item needs an id and a label";
            if (!it.toggle && kind != "action") return "an item's type is toggle or action";
            if (!ids.insert(it.id).second) return "two items of a menu have the same id";
            lua_getfield(L, row, "value"), it.value = it.toggle && lua_toboolean(L, -1);
            m.items.push_back(std::move(it));
            lua_settop(L, from);
        }
        out->push_back(std::move(m));
        lua_settop(L, list);
    }
    return nullptr;
}
int menuRefuse(lua_State* L, const char* why) {  // false and why; the log has it too, since few scripts look
    Script& s = scriptOf(L);
    if (s.menuWhy != why) s.menuWhy = why, gameOf(L).log("Luau " + s.name + ": vise.menu.sync: " + why);
    return failWith(L, why);
}
// Makes the script's pages what the JSON says. A page that is the same stays as it is, so the player keeps their place.
int menuSync(lua_State* L) {
    size_t n;
    const char* json = luaL_checklstring(L, 1, &n);
    if (n > 256 * 1024) return menuRefuse(L, "over 256 KiB");
    lua_settop(L, 1);
    std::vector<Script::Menu> want;
    if (!decode(L, std::string(json, n))) return menuRefuse(L, "that isn't JSON");
    if (const char* why = menusOf(L, 2, &want)) return menuRefuse(L, why);
    Script& s = scriptOf(L);
    lh::Game& g = gameOf(L);
    s.host->takeMenuClicks();
    for (size_t i = s.menus.size(); i-- > 0;)  // gone, or with another title
        if (std::none_of(want.begin(), want.end(), [&](const Script::Menu& m) { return m.id == s.menus[i].id && m.title == s.menus[i].title; }))
            g.menuPageRemove(s.menus[i].page), s.menus.erase(s.menus.begin() + static_cast<ptrdiff_t>(i));
    for (auto& m : want) {
        auto has = std::find_if(s.menus.begin(), s.menus.end(), [&](const Script::Menu& o) { return o.id == m.id; });
        if (has == s.menus.end()) {
            const int page = g.menuPageAdd(m.title.c_str());
            if (page <= 0) return menuRefuse(L, page < 0 ? kOlder : "ViceHook has no room for another page");
            has = s.menus.insert(s.menus.end(), {m.id, m.title, page, {}});
        }
        auto& now = has->items;
        if (s.clickMenu == m.id)  // a switch the player just used, and the script hasn't read it: what the player did counts
            for (auto& it : m.items)
                for (auto& o : now)
                    if (it.toggle && o.toggle && it.id == s.clickItem && o.id == it.id) it.value = o.value;
        const auto same = [](const Script::MenuItem& a, const Script::MenuItem& b) { return a.id == b.id && a.label == b.label && a.toggle == b.toggle; };
        if (std::equal(now.begin(), now.end(), m.items.begin(), m.items.end(), same)) {
            for (size_t i = 0; i < now.size(); i++)
                if (now[i].value != m.items[i].value) g.menuItemSet(has->page, static_cast<int>(i), now[i].value = m.items[i].value);
            continue;
        }
        if (!now.empty()) g.menuPageClear(has->page), now.clear();
        for (auto& it : m.items) {
            if (g.menuItemAdd(has->page, it.label.c_str(), it.toggle, it.value) < 0) return menuRefuse(L, "ViceHook took no more items");
            now.push_back(it);
        }
    }
    s.menuWhy.clear();
    return lua_pushboolean(L, 1), 1;
}
// The last click as JSON, the same text until the next one, or nil
int menuPoll(lua_State* L) {
    Script& s = scriptOf(L);
    if (s.menuClick.empty()) return lua_pushnil(L), 1;
    s.clickMenu.clear(), s.clickItem.clear();
    return lua_pushlstring(L, s.menuClick.data(), s.menuClick.size()), 1;
}

// ---- vise.ui: pixels, colours 0..1 ----------------------------------------------------------------------------------

Ui& ui(lua_State* L) { return scriptOf(L).host->ui(); }
uint32_t rgba(lua_State* L, int i) {
    auto c = [&](int k) { const double v = luaL_optnumber(L, i + k, k == 3 ? 1 : 0); return static_cast<uint32_t>(std::clamp(v, 0.0, 1.0) * 255 + 0.5); };
    return c(0) << 24 | c(1) << 16 | c(2) << 8 | c(3);
}
float fx(lua_State* L, double px) { return static_cast<float>(px / ui(L).w); }
float fy(lua_State* L, double px) { return static_cast<float>(px / ui(L).h); }
constexpr double kText = 16;  // text height in pixels
int uiAvailable(lua_State* L) { return lua_pushboolean(L, 1), 1; }
int uiOnHud(lua_State* L) { return scriptOf(L).uiFns.push_back({ref(L, 1), false}), 0; }
int uiOnMenu(lua_State* L) { return scriptOf(L).uiFns.push_back({ref(L, 1), true}), 0; }
int uiDrawRect(lua_State* L) {
    gameOf(L).drawRect(fx(L, luaL_checknumber(L, 1)), fy(L, luaL_checknumber(L, 2)), fx(L, luaL_checknumber(L, 3)),
                       fy(L, luaL_checknumber(L, 4)), rgba(L, 5));
    return 0;
}
int uiDrawOutline(lua_State* L) {
    const double x = luaL_checknumber(L, 1), y = luaL_checknumber(L, 2), w = luaL_checknumber(L, 3), h = luaL_checknumber(L, 4);
    const uint32_t c = rgba(L, 5);
    const double t = luaL_optnumber(L, 10, 1);
    auto& g = gameOf(L);
    g.drawRect(fx(L, x), fy(L, y), fx(L, w), fy(L, t), c);
    g.drawRect(fx(L, x), fy(L, y + h - t), fx(L, w), fy(L, t), c);
    g.drawRect(fx(L, x), fy(L, y), fx(L, t), fy(L, h), c);
    g.drawRect(fx(L, x + w - t), fy(L, y), fx(L, t), fy(L, h), c);
    return 0;
}
int uiDrawText(lua_State* L) {
    const int font = static_cast<int>(luaL_optnumber(L, 8, 0));
    gameOf(L).drawText(luaL_checkstring(L, 3), fx(L, luaL_checknumber(L, 1)), fy(L, luaL_checknumber(L, 2)), fy(L, kText),
                       rgba(L, 4), 0, font >= 64 ? font : 0);
    return 0;
}
int uiDrawLine(lua_State* L) {
    gameOf(L).drawLine(fx(L, luaL_checknumber(L, 1)), fy(L, luaL_checknumber(L, 2)), fx(L, luaL_checknumber(L, 3)),
                       fy(L, luaL_checknumber(L, 4)), fy(L, luaL_optnumber(L, 9, 1)), rgba(L, 5));
    return 0;
}
int uiDrawImage(lua_State* L) {
    const int tex = gameOf(L).texture(scriptsFile(L, 1));
    if (tex < 0) return lua_pushboolean(L, 0), 1;
    gameOf(L).drawImage(tex, fx(L, luaL_checknumber(L, 2)), fy(L, luaL_checknumber(L, 3)), fx(L, luaL_checknumber(L, 4)),
                        fy(L, luaL_checknumber(L, 5)), static_cast<float>(luaL_optnumber(L, 9, 1)));
    return lua_pushboolean(L, 1), 1;
}
int uiLoadFont(lua_State* L) {
    const int id = gameOf(L).font(narrow(scriptsFile(L, 1)), 0, false);
    if (id < 0) return lua_pushnil(L), 1;
    return lua_pushnumber(L, id), 1;
}
int uiMeasure(lua_State* L) {
    const char* s = luaL_checkstring(L, 1);
    return lua_pushnumber(L, gameOf(L).textWidth(s, fy(L, kText)) * ui(L).w), lua_pushnumber(L, kText), 2;
}
int uiViewport(lua_State* L) { return lua_pushnumber(L, ui(L).w), lua_pushnumber(L, ui(L).h), 2; }
Ui::Rect uiCut(const Ui& u, Ui::Rect r) {  // R as far as the clip box in force shows it
    if (u.clips.empty()) return r;
    const Ui::Rect& c = u.clips.back();
    return {std::max(r.x0, c.x0), std::max(r.y0, c.y0), std::min(r.x1, c.x1), std::min(r.y1, c.y1)};
}
int uiClip(lua_State* L) {
    constexpr int kGrid = 512;
    auto px = [&](double v, int whole) {
        return v > 0 ? static_cast<int>(std::min(v / whole, 1.0) * kGrid + 0.5) : 0;  // not a number is 0 too
    };
    const double x = luaL_checknumber(L, 1), y = luaL_checknumber(L, 2), w = luaL_checknumber(L, 3), h = luaL_checknumber(L, 4);
    const int x0 = px(x, ui(L).w), y0 = px(y, ui(L).h), x1 = px(x + w, ui(L).w), y1 = px(y + h, ui(L).h);
    std::vector<uint8_t> grid(kGrid * kGrid, 0);
    for (int r = y0; r < y1; r++) memset(grid.data() + r * kGrid + x0, 255, static_cast<size_t>(std::max(0, x1 - x0)));
    gameOf(L).mask(grid.data(), kGrid, kGrid);
    ui(L).clips.push_back(uiCut(ui(L), {x, y, x + w, y + h}));  // what is hidden doesn't click either
    return 0;
}
int uiUnclip(lua_State* L) {
    if (ui(L).clips.empty()) return 0;
    ui(L).clips.pop_back();
    return gameOf(L).mask(nullptr, 0, 0), 0;
}
// A window of rows: text, buttons, checkboxes and sliders, used with the mouse.
constexpr double kRow = 26, kGap = 8;
uint32_t uiColor(lua_State* L, int slot, uint32_t def) { return ui(L).colors[slot] ? ui(L).colors[slot] : def; }
// The window's place in this frame's list, under its id of the last frame. It is known again by its title, or by its
// number and place when the title changed (a count in it).
size_t uiBox(Ui& u, const std::string& script, const std::string& title, double x, double y, double w) {
    int nth = 0, twin = 0;
    for (auto& b : u.boxes)
        if (b.script == script) nth++, twin += b.title == title;
    Ui::Box* was = nullptr;
    for (auto& b : u.last)
        if (!was && b.script == script && b.title == title && twin-- == 0) was = &b;
    if (!was)
        for (auto& b : u.last)
            if (b.script == script && b.nth == nth && b.x == x && b.y == y) was = &b;
    if (was && was->matched) was = nullptr;
    if (was) was->matched = true;
    u.boxes.push_back({was ? was->id : u.nextId++, script, title, nth, x, y, uiCut(u, {x, y, x + w, y + kRow})});
    return u.boxes.size() - 1;
}
int uiWindow(lua_State* L) {
    const char* title = luaL_checkstring(L, 1);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    Ui& u = ui(L);
    double x = 40, y = 40, w = 320;
    bool placed = false;
    if (lua_istable(L, 3)) {
        if (lua_getfield(L, 3, "x") == LUA_TNUMBER) x = lua_tonumber(L, -1), placed = true;
        if (lua_getfield(L, 3, "y") == LUA_TNUMBER) y = lua_tonumber(L, -1);
        if (lua_getfield(L, 3, "w") == LUA_TNUMBER) w = lua_tonumber(L, -1);
        lua_pop(L, 3);
    }
    if (u.beside && !placed) x = std::max(0.0, u.w - w - 40);
    gameOf(L).drawRect(fx(L, x), fy(L, y), fx(L, w), fy(L, kRow), uiColor(L, 5, 0x1E2530FF));
    gameOf(L).drawText(title, fx(L, x + kGap), fy(L, y + 5), fy(L, kText), uiColor(L, 1, 0xF2F2F7FF), 0, 0);
    const Ui::Layout outer = u.at;
    u.at = {x, y + kRow, w};
    u.at.open = true;
    u.at.box = uiBox(u, scriptOf(L).name, title, x, y, w);
    lua_pushvalue(L, 2);
    const int st = lua_pcall(L, 0, 0, 0);
    u.at = outer;
    if (st != LUA_OK) lua_error(L);
    return 0;
}
// Where the next widget goes: a row of its own, or with same_line after the last one if WIDTH pixels are left there.
struct Place { double x, y; };
Place uiPlace(lua_State* L, double width) {
    Ui& u = ui(L);
    Ui::Layout& at = u.at;
    if (!at.open) luaL_error(L, "vise.ui widgets go inside vise.ui.window");
    const bool same = at.same && at.row > 0 && at.end + kGap + width <= at.x + at.width - 4;
    at.same = false;
    if (same) return {at.end + kGap, at.y + (at.row - 1) * kRow};
    const double y = at.y + at.row++ * kRow;
    gameOf(L).drawRect(fx(L, at.x), fy(L, y), fx(L, at.width), fy(L, kRow), uiColor(L, 0, 0x101418E8));
    Ui::Box& box = u.boxes[at.box];
    box.r.y1 = std::max(box.r.y1, uiCut(u, {at.x, y, at.x + at.width, y + kRow}).y1);  // a clipped row hides none above it
    return {at.x + 4, y};
}
double uiTextWidth(lua_State* L, const char* s) { return gameOf(L).textWidth(s, fy(L, kText)) * ui(L).w; }
void uiLabel(lua_State* L, const char* s, double x, double y) {
    gameOf(L).drawText(s, fx(L, x), fy(L, y + 5), fy(L, kText), uiColor(L, 1, 0xF2F2F7FF), 0, 0);
}
// Whether this frame's press is on R of the window being built. One widget gets it, and it is gone.
bool uiClicked(lua_State* L, const Ui::Rect& r) {
    Ui& u = ui(L);
    Ui::Box& box = u.boxes[u.at.box];
    box.live = true;
    if (!u.press || u.press != box.id || !uiCut(u, r).has(u.mx, u.my)) return false;
    return u.press = 0, true;
}
int uiText(lua_State* L) {
    const char* s = luaL_checkstring(L, 1);
    const double w = uiTextWidth(L, s);
    const Place p = uiPlace(L, w);
    uiLabel(L, s, p.x + 4, p.y);
    ui(L).at.end = p.x + 4 + w;
    return 0;
}
int uiButton(lua_State* L) {
    const char* s = luaL_checkstring(L, 1);
    const double w = std::min(uiTextWidth(L, s) + 2 * kGap, std::max(ui(L).at.width - 8, 0.0));
    const Place p = uiPlace(L, w);
    gameOf(L).drawRect(fx(L, p.x), fy(L, p.y + 2), fx(L, w), fy(L, kRow - 4), uiColor(L, 2, 0x303840FF));
    uiLabel(L, s, p.x + kGap, p.y);
    ui(L).at.end = p.x + w;
    return lua_pushboolean(L, uiClicked(L, {p.x, p.y + 2, p.x + w, p.y + kRow - 2})), 1;
}
int uiCheckbox(lua_State* L) {
    const char* label = luaL_checkstring(L, 1);
    bool on = lua_toboolean(L, 2) != 0;
    const double w = std::min(4 + 22 + uiTextWidth(L, label), std::max(ui(L).at.width - 8, 0.0));
    const Place p = uiPlace(L, w);
    const bool changed = uiClicked(L, {p.x, p.y + 2, p.x + w, p.y + kRow - 2});
    if (changed) on = !on;
    gameOf(L).drawRect(fx(L, p.x + 4), fy(L, p.y + 6), fx(L, 14), fy(L, 14), on ? 0x3E9AFFFF : 0x303840FF);
    uiLabel(L, label, p.x + 4 + 22, p.y);
    ui(L).at.end = p.x + w;
    return lua_pushboolean(L, on), lua_pushboolean(L, changed), 2;
}
// A slider takes the rest of its row. It follows the mouse from a press on it until the button goes up, past its ends too.
int uiSlider(lua_State* L, bool whole) {
    const char* label = luaL_checkstring(L, 1);
    double v = luaL_checknumber(L, 2);
    const double lo = luaL_checknumber(L, 3), hi = luaL_checknumber(L, 4);
    const Place p = uiPlace(L, 120);
    Ui& u = ui(L);
    const double left = p.x - 4, right = u.at.x + u.at.width, x0 = left + (right - left) * 0.45, x1 = right - kGap;
    u.at.end = right;
    const int nth = u.at.sliders++;
    const uint64_t win = u.boxes[u.at.box].id;
    if (uiClicked(L, {x0, p.y + 2, x1, p.y + kRow - 2})) u.slide = win, u.slider = nth;
    bool changed = false;
    if (u.slide == win && u.slider == nth && hi > lo && x1 > x0) {
        double nv = lo + std::clamp((u.mx - x0) / (x1 - x0), 0.0, 1.0) * (hi - lo);
        if (whole) nv = std::round(nv);
        changed = nv != v, v = nv;
    }
    if (hi > lo) v = std::clamp(v, lo, hi);
    uiLabel(L, label, left + kGap, p.y);
    gameOf(L).drawRect(fx(L, x0), fy(L, p.y + kRow * 0.45), fx(L, x1 - x0), fy(L, kRow * 0.1), 0x303840FF);
    gameOf(L).drawRect(fx(L, x0), fy(L, p.y + kRow * 0.45), fx(L, (x1 - x0) * (hi > lo ? (v - lo) / (hi - lo) : 0)), fy(L, kRow * 0.1), 0x3E9AFFFF);
    return lua_pushnumber(L, v), lua_pushboolean(L, changed), 2;
}
int uiSliderFloat(lua_State* L) { return uiSlider(L, false); }
int uiSliderInt(lua_State* L) { return uiSlider(L, true); }
int uiSeparator(lua_State* L) {
    const Place p = uiPlace(L, 20);
    Ui::Layout& at = ui(L).at;
    at.end = at.x + at.width;
    gameOf(L).drawRect(fx(L, p.x + 4), fy(L, p.y + kRow / 2), fx(L, at.end - kGap - p.x - 4), fy(L, 1), 0x303840FF);
    return 0;
}
int uiSameLine(lua_State* L) { return ui(L).at.same = true, 0; }
int uiPushColor(lua_State* L) {
    static const char* const kTargets[] = {"window_bg", "text", "button", "button_hover", "border", "title_bg"};
    int slot = -1;
    if (lua_type(L, 1) == LUA_TNUMBER) slot = static_cast<int>(lua_tonumber(L, 1));
    else
        for (int i = 0; i < 6; i++)
            if (!strcmp(kTargets[i], luaL_checkstring(L, 1))) slot = i;
    if (slot < 0 || slot > 5) return LERR(L, "vise.ui.push_color: an unknown target");
    Ui& u = ui(L);
    u.pushed.push_back({slot, u.colors[slot]});
    u.colors[slot] = rgba(L, 2);
    return 0;
}
int uiPopColor(lua_State* L) {
    Ui& u = ui(L);
    for (int n = luaL_optinteger(L, 1, 1); n > 0 && !u.pushed.empty(); n--) {
        u.colors[u.pushed.back().first] = u.pushed.back().second;
        u.pushed.pop_back();
    }
    return 0;
}
int uiCanvasCreate(lua_State* L) {
    const int w = luaL_checkinteger(L, 1), h = luaL_checkinteger(L, 2);
    if (w < 1 || h < 1 || w > 4096 || h > 4096) return lua_pushnil(L), 1;
    const int id = scriptOf(L).host->canvas(w, h);
    if (id < 0) return lua_pushnil(L), 1;
    scriptOf(L).canvases[id] = {w, h};
    return lua_pushnumber(L, id), 1;
}
// RGBA8 rows of the canvas's own size, STRIDE bytes apart (none: no gap). False for a canvas of another script or a
// buffer too small for it.
int uiCanvasUpdate(lua_State* L) {
    const int id = luaL_checkinteger(L, 1);
    size_t n = 0;
    const auto* b = static_cast<const uint8_t*>(lua_tobuffer(L, 2, &n));
    if (!b) return LERR(L, "vise.ui.canvas_update: a buffer of RGBA8 pixels");
    const int given = luaL_optinteger(L, 3, 0);
    const auto it = scriptOf(L).canvases.find(id);
    if (it == scriptOf(L).canvases.end() || given < 0) return lua_pushboolean(L, 0), 1;
    const size_t w = it->second.first, h = it->second.second, stride = given ? given : w * 4;
    if (stride < w * 4 || n < stride * (h - 1) + w * 4) return lua_pushboolean(L, 0), 1;
    std::vector<uint32_t> px(w * h);
    for (size_t r = 0; r < h; r++)
        for (size_t c = 0; c < w; c++) {
            const uint8_t* p = b + r * stride + c * 4;
            const uint32_t a = p[3];  // premultiplied BGRA for ViceHook
            px[r * w + c] = a << 24 | (p[0] * a / 255) << 16 | (p[1] * a / 255) << 8 | (p[2] * a / 255);
        }
    return lua_pushboolean(L, gameOf(L).pixels(id, px.data(), it->second.first, it->second.second) >= 0), 1;
}
int uiCanvasDraw(lua_State* L) {  // id, x, y, w, h, r, g, b, a: only A is used, ViceHook has no tint for an image
    const int id = luaL_checkinteger(L, 1);
    const float x = fx(L, luaL_checknumber(L, 2)), y = fy(L, luaL_checknumber(L, 3));
    const float w = fx(L, luaL_checknumber(L, 4)), h = fy(L, luaL_checknumber(L, 5));
    const double a = std::clamp(luaL_optnumber(L, 9, 1), 0.0, 1.0);
    if (!scriptOf(L).canvases.count(id)) return lua_pushboolean(L, 0), 1;
    gameOf(L).drawImage(id, x, y, w, h, static_cast<float>(a));
    return lua_pushboolean(L, 1), 1;
}
int uiCanvasDestroy(lua_State* L) {
    const int id = luaL_checkinteger(L, 1);
    if (!scriptOf(L).canvases.erase(id)) return lua_pushboolean(L, 0), 1;
    return scriptOf(L).host->dropCanvas(id), lua_pushboolean(L, 1), 1;
}
// draw_rect_gradient(x, y, w, h, r0, g0, b0, a0, r1, g1, b1, a1, direction?): 0 left to right, 1 top to bottom
int uiGradient(lua_State* L) {
    const float x = fx(L, luaL_checknumber(L, 1)), y = fy(L, luaL_checknumber(L, 2));
    const float w = fx(L, luaL_checknumber(L, 3)), h = fy(L, luaL_checknumber(L, 4));
    const bool down = luaL_optnumber(L, 13, 0) == 1;
    return lua_pushboolean(L, w > 0 && h > 0 && gameOf(L).drawGradient(x, y, w, h, rgba(L, 5), rgba(L, 9), !down, 0, 0)), 1;
}
bool textSize(lua_State* L, int i, double* px) { return *px = luaL_checknumber(L, i), *px > 0 && *px <= 4096; }
int textWeight(lua_State* L, int i) { return scriptOf(L).host->weight(static_cast<int>(luaL_optnumber(L, i, 0))); }
int uiDrawTextPx(lua_State* L) {  // x, y, text, size_px, r, g, b, a, weight?, align? (0 left, 1 centre, 2 right of x)
    const float x = fx(L, luaL_checknumber(L, 1)), y = fy(L, luaL_checknumber(L, 2));
    const char* s = luaL_checkstring(L, 3);
    double px = 0;
    if (!textSize(L, 4, &px)) return lua_pushboolean(L, 0), 1;
    const int align = static_cast<int>(luaL_optnumber(L, 10, 0));
    gameOf(L).drawText(s, x, y, fy(L, px), rgba(L, 5), align == 1 || align == 2 ? align : 0, textWeight(L, 9));
    return lua_pushboolean(L, 1), 1;
}
int uiMeasurePx(lua_State* L) {  // text, size_px, weight?: its width and height in pixels, 0 and 0 when it can't be measured
    const char* s = luaL_checkstring(L, 1);
    double px = 0;
    if (!textSize(L, 2, &px) || !*s) return lua_pushnumber(L, 0), lua_pushnumber(L, 0), 2;
    const int font = textWeight(L, 3);
    const double w = gameOf(L).textWidthFont(s, fy(L, px), font) * ui(L).w;
    const double h = gameOf(L).textHeight(s, fy(L, px), font) * ui(L).h;
    if (!(w > 0)) return lua_pushnumber(L, 0), lua_pushnumber(L, 0), 2;
    return lua_pushnumber(L, w), lua_pushnumber(L, h > 0 ? h : px), 2;
}
int uiDrawAtlas(lua_State* L) {  // x, y, w, h, u0, v0, u1, v1, r?, g?, b?, a? (1 each): a part of vise.gameui.game_atlas
    double n[8];
    for (int i = 0; i < 8; i++) n[i] = luaL_checknumber(L, i + 1);
    uint32_t c = 0;
    for (int i = 0; i < 4; i++) c = c << 8 | static_cast<uint32_t>(std::clamp(luaL_optnumber(L, 9 + i, 1), 0.0, 1.0) * 255 + 0.5);
    GameAtlas& a = scriptOf(L).host->atlas();
    if (a.ask(gameOf(L)) != 1 || !(n[2] > 0 && n[3] > 0)) return lua_pushboolean(L, 0), 1;
    a.draw(gameOf(L), fx(L, n[0]), fy(L, n[1]), fx(L, n[2]), fy(L, n[3]), n[4], n[5], n[6], n[7], c);
    return lua_pushboolean(L, 1), 1;
}
int uiPushFont(lua_State* L) { return lua_pushboolean(L, 0), 1; }
int uiPopFont(lua_State*) { return 0; }

// ---- vise.gameui, vise.story, vise.subtitle, vise.wardrobe, vise.shop, vise.spawn ----------------------------------

int gameuiGeneration(lua_State* L) { return lua_pushnumber(L, 1), 1; }
int gameuiStatus(lua_State* L) { return lua_pushstring(L, "ready"), 1; }
int noticeKind(lua_State* L, int i) {
    if (lua_type(L, i) == LUA_TNUMBER) return static_cast<int>(lua_tonumber(L, i));
    const std::string k = luaL_checkstring(L, i);
    return k == "toast" ? 11 : 4;  // tip, and the rest as a tip
}
// Choices: a prompt per choice on A, B, X and Y (hudPromptFor), at most four. PREFIX goes before each text.
constexpr uint32_t kChoiceButtons[] = {0x5181713D, 0x3B24C470, 0xE3BF959B, 0xD51B784F};  // INPUT_CONTEXT_A, _B, _X, _Y
bool makeChoices(lua_State* L, int list, const std::string& prefix, std::vector<int>* prompts) {
    const int n = lua_objlen(L, list);
    for (int i = 1; i <= n && i <= 4; i++) {
        lua_rawgeti(L, list, i);
        const std::string t = prefix + (lua_isstring(L, -1) ? lua_tostring(L, -1) : "");
        lua_pop(L, 1);
        const int id = gameOf(L).promptFor(t, kChoiceButtons[i - 1]);
        if (!id) {
            for (int p : *prompts) gameOf(L).hudClear(200, p);
            return prompts->clear(), false;
        }
        prompts->push_back(id);
    }
    return n > 0;
}
void dropChoice(lua_State* L, int id, bool notice) {
    auto& all = scriptOf(L).choices;
    for (auto it = all.begin(); it != all.end(); ++it)
        if (it->id == id && it->notice == notice) {
            for (int p : it->prompts) gameOf(L).hudClear(200, p);
            all.erase(it);
            return;
        }
}
// The choice pressed (1-based) closes the choices; 0 while none is; -1 when there are none by that id.
int pollChoice(lua_State* L, int id, bool notice) {
    for (auto& c : scriptOf(L).choices)
        if (c.id == id && c.notice == notice) {
            for (size_t i = 0; i < c.prompts.size(); i++)
                if (gameOf(L).hudPromptPressed(c.prompts[i])) return dropChoice(L, id, notice), static_cast<int>(i + 1);
            return 0;
        }
    return -1;
}
// A notice or HUD message; with ANSWERS (argument 6), a prompt per answer that hud_poll reads.
int showWithAnswers(lua_State* L, int kind, const char* none) {
    const int id = gameOf(L).hudShow(kind, luaL_optstring(L, 2, ""), luaL_optstring(L, 3, ""), static_cast<float>(luaL_optnumber(L, 5, 5)));
    if (!id) return failWith(L, none);
    if (lua_istable(L, 6)) {
        Script::Choice c{id, {}, true};
        if (makeChoices(L, 6, "", &c.prompts)) scriptOf(L).choices.push_back(c);
    }
    return lua_pushnumber(L, id), 1;
}
int gameuiNotice(lua_State* L) { return showWithAnswers(L, noticeKind(L, 1) == 11 ? 11 : 4, "the game took no notice"); }
int gameuiHud(lua_State* L) { return showWithAnswers(L, luaL_checkinteger(L, 1), "the game took no message"); }
int gameuiHudPoll(lua_State* L) {
    const int r = pollChoice(L, luaL_checkinteger(L, 1), true);
    return lua_pushnumber(L, r < 0 ? 0 : r), 1;  // a notice with no answers never has one
}
int gameuiCancel(lua_State* L) {
    const int id = luaL_checkinteger(L, 1);
    gameOf(L).hudClear(4, id);
    dropChoice(L, id, true);
    return lua_pushboolean(L, 1), 1;
}
int gameuiGroup(lua_State* L) {
    const std::string heading = luaL_optstring(L, 1, "");
    luaL_checktype(L, 2, LUA_TTABLE);
    if (lua_objlen(L, 2) > 4) return failWith(L, "at most 4 choices (A, B, X and Y)");
    Script& s = scriptOf(L);
    Script::Choice c{s.nextId++, {}, false};
    if (!makeChoices(L, 2, heading.empty() ? heading : heading + " ", &c.prompts)) return failWith(L, "the game took no prompt");
    s.choices.push_back(c);
    return lua_pushnumber(L, c.id), 1;
}
int gameuiGroupPoll(lua_State* L) {
    const int r = pollChoice(L, luaL_checkinteger(L, 1), false);
    if (r < 0) return failWith(L, "no group by that id");
    return lua_pushnumber(L, r), 1;
}
int gameuiGroupClose(lua_State* L) { dropChoice(L, luaL_checkinteger(L, 1), false); return lua_pushboolean(L, 1), 1; }
int gameuiPrompt(lua_State* L) {
    const int id = gameOf(L).hudShow(200, "", luaL_checkstring(L, 1), 0);
    if (!id) return failWith(L, "the game took no prompt");
    scriptOf(L).prompts.push_back(id);
    return lua_pushnumber(L, id), 1;
}
int gameuiPromptPressed(lua_State* L) { return lua_pushboolean(L, gameOf(L).hudPromptPressed(luaL_checkinteger(L, 1))), 1; }
int gameuiPromptHide(lua_State* L) {
    const int id = luaL_checkinteger(L, 1);
    gameOf(L).hudClear(200, id);
    auto& mine = scriptOf(L).prompts;
    mine.erase(std::remove(mine.begin(), mine.end(), id), mine.end());
    return lua_pushboolean(L, 1), 1;
}
int gameuiMissionFlag(lua_State* L) {
    VhFlow f{};
    if (!gameOf(L).flowState(&f)) return nilWith(L, "the story flow can't be read");
    return lua_pushboolean(L, !f.ticking), 1;
}
// A function ViceHook doesn't have yet (addFns gives it its full name): the log says so once, for a script that
// doesn't look at the answer.
void logMissing(lua_State* L, const char* name) {
    Script& s = scriptOf(L);
    if (name && s.missing.insert(name).second)
        gameOf(L).log("Luau " + s.name + ": " + name + " isn't in ViceHook yet, so it does nothing (logged once)");
}
int notYet(lua_State* L) { return logMissing(L, lua_tostring(L, lua_upvalueindex(1))), failWith(L, kNotYet); }
int notYetNil(lua_State* L) { return logMissing(L, lua_tostring(L, lua_upvalueindex(1))), nilWith(L, kNotYet); }
int returnFalse(lua_State* L) { return lua_pushboolean(L, 0), 1; }
int returnZero(lua_State* L) { return lua_pushnumber(L, 0), 1; }
int returnNil(lua_State* L) { return lua_pushnil(L), 1; }
int returnEmpty(lua_State* L) { return lua_newtable(L), 1; }
void setNumber(lua_State* L, const char* key, double v) { lua_pushnumber(L, v), lua_setfield(L, -2, key); }
void setFlag(lua_State* L, const char* key, bool v) { lua_pushboolean(L, v), lua_setfield(L, -2, key); }
void setText(lua_State* L, const char* key, const std::string& v) { lua_pushlstring(L, v.data(), v.size()), lua_setfield(L, -2, key); }
int gameuiAtlas(lua_State* L) {  // the page GameAtlas lays out, in VISE's shape
    GameAtlas& a = scriptOf(L).host->atlas();
    const int st = a.ask(gameOf(L));
    if (!st) return nilWith(L, "building");
    if (st < 0) return nilWith(L, a.error().c_str());
    constexpr const char* kName = "vicehook_game_atlas";
    lua_createtable(L, 0, 8);
    pushHex(L, mm3(kName)), lua_setfield(L, -2, "key");
    setText(L, "name", kName);
    setNumber(L, "hash", joaat(kName, false));
    setNumber(L, "width", GameAtlas::kWidth);
    setNumber(L, "height", a.height());
    lua_newtable(L);
    int n = 0;
    for (const auto& f : a.fonts()) {
        lua_createtable(L, 0, 9);
        setText(L, "face", f.name);
        setNumber(L, "size", a.em()), setNumber(L, "line", f.line), setNumber(L, "ascent", f.ascent), setNumber(L, "descent", f.descent);
        setNumber(L, "pad", f.pad), setNumber(L, "cap", f.cap), setNumber(L, "cap_top", f.ascent - f.cap);
        lua_createtable(L, static_cast<int>(f.glyphs.size() * 7), 0);
        int k = 0;
        for (const auto& g : f.glyphs)
            for (const double v : {double(g.code), double(g.x), double(g.y), double(g.w), double(g.h), double(g.xoff), double(g.advance)})
                lua_pushnumber(L, v), lua_rawseti(L, -2, ++k);
        lua_setfield(L, -2, "glyphs");
        lua_rawseti(L, -2, ++n);
    }
    lua_setfield(L, -2, "fonts");
    lua_newtable(L), lua_setfield(L, -2, "shapes");
    lua_newtable(L);
    for (const auto& i : a.icons()) {
        lua_createtable(L, 4, 0);
        int k = 0;
        for (const int v : {i.x, i.y, i.w, i.h}) lua_pushnumber(L, v), lua_rawseti(L, -2, ++k);
        lua_setfield(L, -2, i.name.c_str());
    }
    lua_setfield(L, -2, "icons");
    return 1;
}

// vise.gameui.page: the game's alert page (alertOpen). A handle is a string; only the script that opened it can use it.
constexpr const char* kNoPage = "no such page";
constexpr const char* kNewer = "needs a newer ViceHook";
int pageArg(lua_State* L) {  // the page's id, or 0 when it isn't one of this script's
    const uint64_t v = check64(L, 1);
    const auto& all = scriptOf(L).alerts;
    return v < 0x7FFFFFFF && std::find(all.begin(), all.end(), static_cast<int>(v)) != all.end() ? static_cast<int>(v) : 0;
}
void pageForget(lua_State* L, int id) {
    auto& all = scriptOf(L).alerts;
    all.erase(std::remove(all.begin(), all.end(), id), all.end());
}
bool pageText(lua_State* L, int i, size_t most, std::string* out) {
    size_t n = 0;
    const char* s = luaL_checklstring(L, i, &n);
    return out->assign(s, n), n && n <= most && strlen(s) == n;
}
bool pageButtons(lua_State* L, int i, std::string* out, const char** why) {
    luaL_checktype(L, i, LUA_TTABLE);
    const int n = lua_objlen(L, i);
    if (n < 1 || n > 4) return *why = "a page has 1 to 4 buttons", false;
    for (int k = 1; k <= n; k++) {
        lua_rawgeti(L, i, k);
        size_t len = 0;
        const char* s = lua_type(L, -1) == LUA_TSTRING ? lua_tolstring(L, -1, &len) : nullptr;
        const bool ok = s && len && len <= 63 && strlen(s) == len && !memchr(s, '\n', len);
        if (ok) out->append(k > 1 ? "\n" : "").append(s, len);
        lua_pop(L, 1);
        if (!ok) return *why = "a button is a text of 1 to 63 bytes, on one line", false;
    }
    return true;
}
int gameuiPage(lua_State* L) {  // title, body, buttons (1 to 4), priority and background (both unused)
    Script& s = scriptOf(L);
    std::string title, body, buttons;
    const char* why = nullptr;
    if (!pageText(L, 1, 127, &title)) return failWith(L, "the title is 1 to 127 bytes");
    if (!pageText(L, 2, 4095, &body)) return failWith(L, "the body is 1 to 4095 bytes");
    if (!pageButtons(L, 3, &buttons, &why)) return failWith(L, why);
    auto& game = gameOf(L);
    s.alerts.erase(std::remove_if(s.alerts.begin(), s.alerts.end(), [&](int id) { return game.alertState(id) == -1; }), s.alerts.end());
    if (s.alerts.size() >= 4) return failWith(L, "a script has 4 pages at most: close one first");  // ViceHook has 8 for every mod
    const int id = game.alertOpen(title.c_str(), body.c_str(), buttons.c_str());
    if (id <= 0) return failWith(L, id == -2 ? "alert pages are off (ViceHook.log says why)" : id ? kNewer : "the page didn't open: ViceHook.log says why");
    s.alerts.push_back(id);
    return pushHex(L, static_cast<uint64_t>(id)), 1;
}
int gameuiPageUpdate(lua_State* L) {  // handle, title?, body, buttons?: shows a page again that a press closed
    const int id = pageArg(L);
    std::string title, body, buttons;
    const char* why = nullptr;
    const bool named = !lua_isnoneornil(L, 2), pressed = !lua_isnoneornil(L, 4);
    if (named && !pageText(L, 2, 127, &title)) return failWith(L, "the title is 1 to 127 bytes");
    if (!pageText(L, 3, 4095, &body)) return failWith(L, "the body is 1 to 4095 bytes");
    if (pressed && !pageButtons(L, 4, &buttons, &why)) return failWith(L, why);
    if (!id) return failWith(L, kNoPage);
    const int r = gameOf(L).alertUpdate(id, named ? title.c_str() : nullptr, body.c_str(), pressed ? buttons.c_str() : nullptr);
    if (r == 1) return lua_pushboolean(L, 1), 1;
    return failWith(L, r ? kNewer : "the page didn't change: ViceHook.log says why");
}
int gameuiPagePoll(lua_State* L) {  // the button pressed since the last call (1 to 4), or 0
    const int id = pageArg(L), n = id ? gameOf(L).alertPoll(id) : -1;
    if (n >= 0) return lua_pushnumber(L, n), 1;
    if (id) pageForget(L, id);
    return failWith(L, n == -2 ? kNewer : kNoPage);
}
int gameuiPageClose(lua_State* L) {
    const int id = pageArg(L);
    if (!id) return failWith(L, kNoPage);
    pageForget(L, id);
    return lua_pushboolean(L, gameOf(L).alertClose(id)), 1;
}
// Text labels (ViceHook's textLabelSet): by hash, or a key made for a text of the script's own
int textSet(lua_State* L) {
    Script& s = scriptOf(L);
    const uint32_t id = static_cast<uint32_t>(check64(L, 1));
    if (!id || !s.host->game().labelSet(id, luaL_checkstring(L, 2))) return failWith(L, "the label was not set");
    if (std::find(s.labels.begin(), s.labels.end(), id) == s.labels.end()) s.labels.push_back(id);
    return lua_pushboolean(L, 1), 1;
}
int textClear(lua_State* L) {
    Script& s = scriptOf(L);
    const uint32_t id = static_cast<uint32_t>(check64(L, 1));
    s.host->game().labelClear(id);
    s.labels.erase(std::remove(s.labels.begin(), s.labels.end(), id), s.labels.end());
    return lua_pushboolean(L, 1), 1;
}
int textKey(lua_State* L) {  // a label hash of our own for TEXT: the script's name and the text, hashed
    Script& s = scriptOf(L);
    const char* text = luaL_checkstring(L, 1);
    const uint32_t id = joaat(("vh_luau_" + s.name + "_" + text).c_str(), false) | 0x80000000u;
    if (!s.host->game().labelSet(id, text)) return failWith(L, "the label was not set");
    if (std::find(s.labels.begin(), s.labels.end(), id) == s.labels.end()) s.labels.push_back(id);
    return lua_pushnumber(L, id), 1;
}
// ---- vise.gameui.radio: stations with a name and a tile, and no sound of their own

int radioStationAdd(lua_State* L) {
    Script& s = scriptOf(L);
    lh::Game& g = gameOf(L);
    const std::string name = luaL_checkstring(L, 1);
    const uint64_t icon = lua_isnoneornil(L, 2) ? 0 : check64(L, 2);
    if (name.empty()) return failWith(L, "a station needs a name");
    const std::string id = "vh_luau_" + s.name + "_" + name;
    uint32_t station = joaat(id.c_str(), false);  // radioStationAdd's number for it
    const bool there = std::any_of(s.host->scripts().begin(), s.host->scripts().end(), [&](const auto& o) { return o->stations.count(station); });
    if (!there) {
        const int64_t r = g.radioAdd(id, name, L"");
        if (r <= 0) return failWith(L, r < 0 ? kOlder : "the radio took no station, see ViceHook.log");
        station = static_cast<uint32_t>(r);
    }
    s.host->own(s, &Script::stations, station);
    if (icon) g.radioIcon(station, icon);
    return lua_pushnumber(L, station), 1;
}
int radioStationRemove(lua_State* L) {
    const auto station = static_cast<uint32_t>(luaL_checknumber(L, 1));
    if (!scriptOf(L).stations.erase(station)) return failWith(L, "not_found");
    gameOf(L).radioRemove(station);
    return lua_pushboolean(L, 1), 1;
}
int radioTileSet(lua_State* L) {
    const auto station = static_cast<uint32_t>(luaL_checknumber(L, 1));
    const uint64_t icon = check64(L, 2);
    if (!scriptOf(L).stations.count(station)) return failWith(L, "not_found");
    if (!icon) return failWith(L, "invalid_arg");
    const int r = gameOf(L).radioIcon(station, icon);
    if (r <= 0) return failWith(L, r < 0 ? kOlder : "the tile was not changed, see ViceHook.log");
    return lua_pushboolean(L, 1), 1;
}

// ---- vise.gameui.picture_*: a picture for the game's UI from a file or from pixels. Its key is the name's hash, as text.

int pictureMade(lua_State* L, int r, uint64_t key) {
    if (r <= 0) return failWith(L, r < 0 ? kOlder : "the picture was not loaded, see ViceHook.log");
    scriptOf(L).host->own(scriptOf(L), &Script::pictures, key);
    return pushHex(L, key), 1;
}
int pictureLoad(lua_State* L) {
    const std::wstring path = scriptsFile(L, 1);
    const Script& s = scriptOf(L);
    const std::string name = lua_isnoneornil(L, 2) ? s.name + "/" + lua_tostring(L, 1) : luaL_checkstring(L, 2);
    if (name.empty()) return failWith(L, "a picture needs a name");
    const DWORD at = GetFileAttributesW(path.c_str());
    if (at == INVALID_FILE_ATTRIBUTES || (at & FILE_ATTRIBUTE_DIRECTORY)) return failWith(L, "no such file");
    uint64_t key = 0;
    const int r = gameOf(L).pictureLoad(path, name, &key);
    return pictureMade(L, r, key);
}
int pictureRgba(lua_State* L) {  // name, w, h, RGBA8 pixels in a buffer or a string
    const std::string name = luaL_checkstring(L, 1);
    const int w = luaL_checkinteger(L, 2), h = luaL_checkinteger(L, 3);
    size_t n = 0;
    const void* px = lua_isbuffer(L, 4) ? lua_tobuffer(L, 4, &n) : luaL_checklstring(L, 4, &n);
    if (name.empty()) return failWith(L, "a picture needs a name");
    if (w < 1 || h < 1 || w > 4096 || h > 4096) return failWith(L, "a side is 1 to 4096 pixels");
    if (n != static_cast<size_t>(w) * h * 4) return failWith(L, "the pixels are 4 bytes each, width x height of them");
    uint64_t key = 0;
    const int r = gameOf(L).picturePixels(name, w, h, px, &key);
    return pictureMade(L, r, key);
}
int pictureRelease(lua_State* L) {
    const uint64_t key = check64(L, 1);
    if (!scriptOf(L).pictures.erase(key)) return failWith(L, "no such picture");
    gameOf(L).pictureRelease(key);
    return lua_pushboolean(L, 1), 1;
}
int pictureBind(lua_State* L) {  // a picture of the game's, and one of this script's to show there (nil: the game's again)
    Script& s = scriptOf(L);
    const uint64_t key = check64(L, 1), picture = lua_isnoneornil(L, 2) ? 0 : check64(L, 2);
    if (!picture) {
        if (!s.binds.erase(key)) return failWith(L, "no picture of yours is there");
        gameOf(L).pictureBind(key, 0);
        return lua_pushboolean(L, 1), 1;
    }
    if (!s.pictures.count(picture)) return failWith(L, "no such picture");
    const int r = gameOf(L).pictureBind(key, picture);
    if (r <= 0) return failWith(L, r < 0 ? kOlder : "the game's picture was not changed");
    s.host->own(s, &Script::binds, key);
    return lua_pushboolean(L, 1), 1;
}
int phoneAppAdd(lua_State* L) {
    const uint32_t id = joaat(luaL_checkstring(L, 1), false);
    const uint64_t icon = lua_isnoneornil(L, 3) ? 0 : check64(L, 3);
    if (!gameOf(L).phoneAdd(id, icon)) return failWith(L, "the phone took no tile");
    return lua_pushnumber(L, id), 1;
}
int phoneAppRemove(lua_State* L) {
    return lua_pushboolean(L, gameOf(L).phoneRemove(static_cast<uint32_t>(luaL_checknumber(L, 1)))), 1;
}
int phoneAppPoll(lua_State* L) {
    const int n = gameOf(L).phoneShown(static_cast<uint32_t>(luaL_checknumber(L, 1)));
    if (n < 0) return failWith(L, "no such tile");
    return lua_pushnumber(L, n), 1;
}

int storyRun(lua_State* L) {
    std::string node;
    if (lua_type(L, 1) == LUA_TSTRING) node = lua_tostring(L, 1);
    else { char b[16]; snprintf(b, sizeof(b), "0x%08X", static_cast<uint32_t>(luaL_checknumber(L, 1))); node = b; }
    std::string out;
    const int ok = gameOf(L).flowRun("launch " + node, &out);
    if (!ok) return nilWith(L, out.c_str());
    return lua_pushboolean(L, 1), 1;
}
int storyFlow(lua_State* L, int what) {
    VhFlow f{};
    if (!gameOf(L).flowState(&f)) return nilWith(L, "the story flow can't be read");
    if (what == 0) return lua_pushboolean(L, !f.ticking), 1;
    if (what == 1) return lua_pushboolean(L, f.running), 1;
    if (what == 2) return lua_pushnumber(L, f.activeNodes), 1;
    lua_createtable(L, 0, 4);
    lua_pushboolean(L, f.running), lua_setfield(L, -2, "running");
    lua_pushboolean(L, f.ticking), lua_setfield(L, -2, "ticking");
    lua_pushboolean(L, f.busy), lua_setfield(L, -2, "busy");
    lua_pushnumber(L, f.activeNodes), lua_setfield(L, -2, "active");
    return 1;
}
int storyMissionActive(lua_State* L) { return storyFlow(L, 0); }
int storyIsRunning(lua_State* L) { return storyFlow(L, 1); }
int storyActiveCount(lua_State* L) { return storyFlow(L, 2); }
int storyStatus(lua_State* L) { return storyFlow(L, 3); }
int storyActiveNode(lua_State* L) {
    std::vector<uint32_t> ids;
    if (gameOf(L).flowActive(&ids) < 0) return nilWith(L, "the story flow can't be read");
    const int i = luaL_checkinteger(L, 1);
    if (i < 0 || i >= static_cast<int>(ids.size())) return nilWith(L, "no such node");
    return lua_pushnumber(L, ids[i]), 1;
}
int storyRefresh(lua_State* L) { return lua_pushboolean(L, 1), 1; }
int storyPass(lua_State* L) {
    char b[48];
    snprintf(b, sizeof(b), "pass 0x%08X", static_cast<uint32_t>(luaL_checknumber(L, 1)));
    std::string out;
    if (!gameOf(L).flowRun(b, &out)) return nilWith(L, out.c_str());
    return lua_pushboolean(L, 1), 1;
}
int storyList(lua_State* L) {
    const auto list = gameOf(L).missions();
    lua_createtable(L, static_cast<int>(list.size()), 0);
    for (size_t i = 0; i < list.size(); i++) {
        lua_createtable(L, 0, 4);
        lua_pushnumber(L, list[i].node), lua_setfield(L, -2, "hash");
        lua_pushstring(L, list[i].title.c_str()), lua_setfield(L, -2, "name");
        lua_pushstring(L, list[i].id.c_str()), lua_setfield(L, -2, "id");
        lua_pushnumber(L, list[i].chapter), lua_setfield(L, -2, "chapter");
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    return 1;
}
int subtitleShow(lua_State* L) {
    const int id = gameOf(L).hudShow(100, "", luaL_checkstring(L, 1), static_cast<float>(luaL_optnumber(L, 2, 4000) / 1000));
    if (!id) return nilWith(L, "the game took no subtitle");
    return lua_pushnumber(L, id), 1;
}
int subtitleClear(lua_State* L) { gameOf(L).hudClear(100, static_cast<int>(luaL_optnumber(L, 1, 0))); return lua_pushboolean(L, 1), 1; }

// vise.anim: a clip on a ped, the same way ViceHook's vh.anim plays one (menu/luahost.cpp)
bool callN(lua_State* L, const char* name, std::vector<uint64_t> cells, uint64_t* ret = nullptr) {
    const LuaNative* n = findNative(name);
    uint64_t r[4] = {};
    std::string why;
    const bool ok = n && gameOf(L).native(n->id, cells.data(), static_cast<int>(cells.size()), r, &why);
    if (ret) *ret = r[0];
    return ok;
}
Entity handleArg(lua_State* L, int i) {
    size_t n = 0;
    const char* h = luaL_checklstring(L, i, &n);
    if (n != 16) luaL_error(L, "a handle is 16 bytes");
    Entity e;
    memcpy(&e, h, 16);
    return e;
}
uint64_t animHash(lua_State* L, int i) { return hashArg(L, i); }
int animHashL(lua_State* L) { return lua_pushnumber(L, hashArg(L, 1)), 1; }
bool loaded(lua_State* L, uint64_t d) { uint64_t r = 0; return callN(L, "STREAMING::HAS_ANIM_DICT_LOADED", {d}, &r) && static_cast<uint32_t>(r); }
int animExists(lua_State* L) { uint64_t r = 0; return lua_pushboolean(L, callN(L, "STREAMING::DOES_ANIM_DICT_EXIST", {animHash(L, 1)}, &r) && static_cast<uint32_t>(r)), 1; }
int animRequest(lua_State* L) { const uint64_t d = animHash(L, 1); callN(L, "STREAMING::REQUEST_ANIM_DICT", {d}); return lua_pushboolean(L, loaded(L, d)), 1; }
int animLoaded(lua_State* L) { return lua_pushboolean(L, loaded(L, animHash(L, 1))), 1; }
int animRelease(lua_State* L) { return lua_pushboolean(L, callN(L, "STREAMING::REMOVE_ANIM_DICT", {animHash(L, 1)})), 1; }
int animPlay(lua_State* L) {
    const Entity e = handleArg(L, 1);
    const uint64_t d = animHash(L, 2), c = animHash(L, 3);
    bool loop = false;
    if (lua_istable(L, 4)) lua_getfield(L, 4, "loop"), loop = lua_toboolean(L, -1), lua_pop(L, 1);
    callN(L, "STREAMING::REQUEST_ANIM_DICT", {d});
    lua_createtable(L, 0, 2);
    if (!loaded(L, d)) return lua_pushboolean(L, 0), lua_setfield(L, -2, "ok"), lua_pushstring(L, "loading"), lua_setfield(L, -2, "status"), 1;
    alignas(16) uint8_t b[0x100] = {};
    auto put = [&](int at, const void* v, size_t n) { memcpy(b + 8 + at, v, n); };
    const uint32_t ids[] = {static_cast<uint32_t>(d), static_cast<uint32_t>(c)};
    const float one = 1.f, blend = 0.125f, minusOne = -1.f;
    const int32_t forever = -1;
    const uint64_t flags[] = {loop ? 1u : 0u, 1, 0x8000};
    put(0, ids, 8), put(12, &one, 4), put(16, &one, 4), put(24, &blend, 4), put(28, &blend, 4), put(32, &forever, 4);
    put(48, flags, 24), put(72, &minusOne, 4);
    const bool ok = callN(L, "TASK::CLEAR_PED_TASKS", {e.a, e.b, 1, 0}) &&
                    callN(L, "TASK::PLAY_ENTITY_SCRIPTED_ANIM", {e.a, e.b, reinterpret_cast<uint64_t>(b)});
    lua_pushboolean(L, ok), lua_setfield(L, -2, "ok");
    lua_pushstring(L, ok ? "playing" : "not in this game"), lua_setfield(L, -2, "status");
    return 1;
}
int animStop(lua_State* L) {
    const Entity e = handleArg(L, 1);
    if (lua_isnoneornil(L, 2)) return lua_pushboolean(L, callN(L, "TASK::CLEAR_PED_TASKS", {e.a, e.b, 1, 0})), 1;
    float blend = static_cast<float>(luaL_optnumber(L, 4, 1));
    uint64_t f = 0;
    memcpy(&f, &blend, 4);
    return lua_pushboolean(L, callN(L, "TASK::STOP_ANIM_TASK", {e.a, e.b, animHash(L, 2), animHash(L, 3), f})), 1;
}
int animPlaying(lua_State* L) {
    const Entity e = handleArg(L, 1);
    uint64_t r = 0;
    return lua_pushboolean(L, callN(L, "ENTITY::IS_ENTITY_PLAYING_ANIM", {e.a, e.b, animHash(L, 2), animHash(L, 3),
                                                                           static_cast<uint64_t>(luaL_optinteger(L, 4, 3))}, &r) &&
                                  static_cast<uint32_t>(r)), 1;
}

// ---- the phone, the wardrobe, shops, weapons, add-on cars, pause and settings rows, bone poses ------------------------

// Any native through GAME, without a Lua state (what a script leaves is cleared after its state may be gone)
bool nativeOn(lh::Game& g, const char* name, std::vector<uint64_t> cells, uint64_t (&r)[4]) {
    const LuaNative* n = findNative(name);
    std::string why;
    return n && g.native(n->id, cells.data(), static_cast<int>(cells.size()), r, &why);
}
bool playerPed(lh::Game& g, Entity* e) {
    uint64_t r[4] = {};
    if (!nativeOn(g, "PLAYER::PLAYER_PED_ID", {}, r)) return false;
    return e->a = r[0], e->b = r[1], r[0] || r[1];
}
bool hexDigits(const char* s, int n, uint64_t* out) {
    *out = 0;
    for (int i = 0; i < n; i++) {
        const int ch = tolower(static_cast<uint8_t>(s[i]));
        if (!isxdigit(ch)) return false;
        *out = *out << 4 | static_cast<uint64_t>(ch <= '9' ? ch - '0' : ch - 'a' + 10);
    }
    return true;
}
// A ped as VISE takes one: the 16 bytes a native gives, 32 hex digits (lo, then hi) or {lo =, hi =}. A number is an
// address there; ViceHook takes none, so that is false.
bool pedArg(lua_State* L, int i, Entity* e) {
    if (lua_istable(L, i)) {
        const int top = lua_gettop(L);
        lua_getfield(L, i, "lo"), lua_getfield(L, i, "hi");
        const bool ok = !lua_isnil(L, -1) && !lua_isnil(L, -2);
        if (ok) e->a = check64(L, top + 1), e->b = check64(L, top + 2);
        return lua_settop(L, top), ok && (e->a || e->b);
    }
    if (lua_type(L, i) != LUA_TSTRING) return false;
    size_t n = 0;
    const char* s = lua_tolstring(L, i, &n);
    if (n == 16) return memcpy(e, s, 16), e->a || e->b;
    if (n == 34 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2, n -= 2;
    uint64_t lo = 0, hi = 0;
    if (n != 32 || !hexDigits(s, 16, &lo) || !hexDigits(s + 16, 16, &hi)) return false;
    return e->a = lo, e->b = hi, lo || hi;
}
bool noPed(lua_State* L, int i) { return lua_isnoneornil(L, i) || (lua_type(L, i) == LUA_TNUMBER && lua_tonumber(L, i) == 0); }
const char* kNoPedHere = "give the ped as its 16-byte handle";

// The phone, read only. The game's own tiles; a tile a mod added isn't in its list.
void pushPhoneApp(lua_State* L, uint32_t id, int slot) {
    lua_createtable(L, 0, 6);
    setNumber(L, "id", id), setNumber(L, "tile_id", id), setNumber(L, "label_hash", 0), setNumber(L, "slot", slot);
    setFlag(L, "custom", gameOf(L).phoneShown(id) >= 0), setFlag(L, "locked", false);
}
int phoneHomeApps(lua_State* L) {
    std::vector<uint32_t> ids;
    const int r = gameOf(L).phoneHome(&ids);
    if (r <= 0) return failWith(L, r < 0 ? kOlder : "the phone's home screen has not been open yet");
    lua_createtable(L, static_cast<int>(ids.size()), 0);
    for (size_t i = 0; i < ids.size(); i++) pushPhoneApp(L, ids[i], static_cast<int>(i)), lua_rawseti(L, -2, static_cast<int>(i + 1));
    return 1;
}
int phoneSlot(lh::Game& g, uint32_t id) {  // from 0, or -1
    std::vector<uint32_t> ids;
    if (!id || g.phoneHome(&ids) <= 0) return -1;
    const auto it = std::find(ids.begin(), ids.end(), id);
    return it == ids.end() ? -1 : static_cast<int>(it - ids.begin());
}
int phoneSelected(lua_State* L) {
    uint32_t id = 0;
    const int r = gameOf(L).phoneFocused(&id);
    if (r < 0) return failWith(L, kOlder);
    if (!r || !id) return failWith(L, "not_found");
    return pushPhoneApp(L, id, phoneSlot(gameOf(L), id)), 1;
}
int phoneMessageList(lua_State* L) {
    lh::Game& g = gameOf(L);
    std::vector<std::array<uint32_t, 4>> threads;
    const int r = g.phoneThreads(&threads);
    if (r <= 0) return failWith(L, r < 0 ? kOlder : "the phone's messages can't be read here");
    lua_newtable(L);
    int n = 0;
    std::vector<uint32_t> keys;
    for (const auto& t : threads) {
        if (g.phoneMessages(t[0], &keys) <= 0) continue;
        for (uint32_t key : keys) {
            uint32_t flags = 0;
            if (g.phoneMessageState(key, &flags) <= 0) flags = 0;
            lua_createtable(L, 0, 4);
            setNumber(L, "slot", n), setNumber(L, "message_hash", key), setNumber(L, "thread_hash", t[0]), setNumber(L, "state", flags);
            lua_rawseti(L, -2, ++n);
        }
    }
    return 1;
}
int phoneIsOpen(lua_State* L) { return lua_pushboolean(L, gameOf(L).phoneOpen() > 0), 1; }
int phoneReminders(lua_State* L) { return failWith(L, "not_supported"); }
int phoneAppDot(lua_State* L) {
    const int r = gameOf(L).phoneBadge(static_cast<uint32_t>(luaL_checknumber(L, 1)), lua_toboolean(L, 2));
    if (r <= 0) return failWith(L, r < 0 ? kOlder : "no such tile");
    return lua_pushboolean(L, 1), 1;
}
int phoneOverlaySet(lua_State* L) {  // token, on or off, a label: the claim screen_state shows. Nothing is drawn
    Host::Overlay& o = scriptOf(L).host->overlay();
    const double token = luaL_optnumber(L, 1, 0);
    if (!lua_toboolean(L, 2)) {
        if (o.by && token != 0 && token != o.token) return failWith(L, "not_found");
        o = {};
        return lua_pushboolean(L, 1), 1;
    }
    if (token == 0) return failWith(L, "invalid_arg");
    const int open = gameOf(L).phoneOpen();
    if (open <= 0) return failWith(L, open < 0 ? kOlder : "the phone isn't open");
    std::string label = luaL_optstring(L, 3, "");
    if (label.size() > 63) {
        size_t n = 63;
        while (n && (label[n] & 0xC0) == 0x80) n--;  // not through a letter
        label.resize(n);
    }
    o = {&scriptOf(L), token, label};
    return lua_pushboolean(L, 1), 1;
}
int phoneScreenState(lua_State* L) {
    lh::Game& g = gameOf(L);
    int gen = 0;
    uint32_t focus = 0;
    const int open = g.phoneOpen();
    if (open < 0 || g.phoneGeneration(&gen) < 0 || g.phoneFocused(&focus) < 0) return failWith(L, kOlder);
    const int slot = phoneSlot(g, focus);
    const bool ours = focus && slot < 0 && g.phoneShown(focus) >= 0;
    if (slot < 0 && !ours) focus = 0;
    lua_createtable(L, 0, 12);
    setFlag(L, "home_active", open > 0), setFlag(L, "home_fill_active", false), setFlag(L, "native_overlay_busy", false);
    setNumber(L, "focused_app_id", focus), setNumber(L, "focused_tile_id", focus), setNumber(L, "focused_slot", slot);
    setText(L, "focused_app_kind", ours ? "vise_app" : focus ? "stock_app" : "none");
    for (const char* k : {"home_fill_generation", "home_clear_generation", "home_change_generation"}) setNumber(L, k, gen);
    const Host::Overlay& o = scriptOf(L).host->overlay();
    setNumber(L, "overlay_token", o.token), setText(L, "overlay_label", o.label);
    return 1;
}
int phoneCallState(lua_State* L) {
    VhPhoneCall c{};
    const int r = gameOf(L).phoneCall(&c);
    if (r < 0) return failWith(L, "the phone's call can't be read here");
    const bool on = c.state >= VH_CALL_RINGING && c.state <= VH_CALL_TALKING;
    lua_createtable(L, 0, 6);
    setText(L, "state", c.state == VH_CALL_TALKING ? "connected" : on ? "ringing" : c.state == VH_CALL_ENDED ? "ended" : "idle");
    setNumber(L, "active_id", on ? c.handle : 0);
    setFlag(L, "screen_registered", false), setFlag(L, "applied", false);
    setFlag(L, "is_on_call", c.state == VH_CALL_TALKING), setFlag(L, "can_launch", false);
    return 1;
}

// vise.gameui.texture_set: a texture dictionary of the game's, held for as long as a script wants it. True when it is
// loaded, false while it loads.
bool txd(lh::Game& g, const char* native, uint64_t key, bool* yes) {
    uint64_t r[4] = {};
    if (!nativeOn(g, native, {key}, r)) return false;
    return *yes = (r[0] & 0xFF) != 0, true;
}
bool textureHeld(Host& h, uint64_t key) {
    return std::any_of(h.scripts().begin(), h.scripts().end(), [&](const auto& o) { return o->textures.count(key); });
}
bool textureKey(lua_State* L, uint64_t* key) {  // no error for one that isn't a key
    *key = 0;
    if (lua_type(L, 1) == LUA_TNUMBER) {
        const double d = lua_tonumber(L, 1);
        if (d >= 1 && d < 18446744073709551616.0) *key = static_cast<uint64_t>(d);
    } else if (lua_type(L, 1) == LUA_TSTRING) {
        const char* s = lua_tostring(L, 1);
        char* end = nullptr;
        if (isdigit(static_cast<uint8_t>(*s))) *key = _strtoui64(s, &end, s[0] == '0' && (s[1] == 'x' || s[1] == 'X') ? 16 : 10);
        if (!end || *end) *key = 0;
    }
    return *key != 0;
}
int textureSet(lua_State* L) {
    constexpr size_t kMost = 32;
    Script& s = scriptOf(L);
    lh::Game& g = gameOf(L);
    uint64_t key = 0;
    if (!textureKey(L, &key)) return nilWith(L, "invalid_arg");
    std::set<uint64_t> held;
    for (auto& o : s.host->scripts()) {
        held.insert(o->textures.begin(), o->textures.end());
        if (o->pictures.count(key)) return nilWith(L, "invalid_arg");  // a picture is loaded already
    }
    bool there = false, loaded = false;
    if (!txd(g, "TXD::DOES_STREAMED_TXD_EXIST", key, &there)) return nilWith(L, "not_supported");
    if (!there) return nilWith(L, "not_found");
    if (!txd(g, "TXD::HAS_STREAMED_TXD_LOADED", key, &loaded)) return nilWith(L, "not_supported");
    if (!held.count(key)) {
        if (loaded) return lua_pushboolean(L, 1), 1;  // the game has it: not held, as scripts made for VISE expect
        if (held.size() >= kMost) return nilWith(L, "out_of_memory");
        uint64_t r[4] = {};
        if (!nativeOn(g, "TXD::REQUEST_STREAMED_TXD", {key, 0}, r)) return nilWith(L, "not_supported");
    }
    s.textures.insert(key);
    return lua_pushboolean(L, loaded), 1;
}
void textureLetGo(lh::Game& g, Host& h, uint64_t key) {  // out of its script's list already
    uint64_t r[4] = {};
    if (!textureHeld(h, key)) nativeOn(g, "TXD::SET_STREAMED_TXD_AS_NO_LONGER_NEEDED", {key}, r);
}
int textureRelease(lua_State* L) {
    uint64_t key = 0;
    if (!textureKey(L, &key)) return failWith(L, "invalid_arg");
    if (!scriptOf(L).textures.erase(key)) return failWith(L, "not_found");
    textureLetGo(gameOf(L), *scriptOf(L).host, key);
    return lua_pushboolean(L, 1), 1;
}

// vise.anim.graph's values: a ped's blackboard, which its animation graphs read. False when the ped isn't one.
bool boardArgs(lua_State* L, std::vector<uint64_t>* cells) {
    Entity e{};
    uint64_t r[4] = {};
    if (!pedArg(L, 1, &e) || !nativeOn(gameOf(L), "ENTITY::DOES_ENTITY_EXIST", {e.a, e.b}, r) || !static_cast<uint32_t>(r[0])) return false;
    return *cells = {e.a, e.b, hashArg(L, 2)}, true;
}
int boardSet(lua_State* L, const char* native, uint64_t value) {
    const auto scope = static_cast<uint32_t>(static_cast<int32_t>(luaL_optnumber(L, 4, -1)));
    std::vector<uint64_t> c;
    uint64_t r[4] = {};
    if (!boardArgs(L, &c)) return returnFalse(L);
    c.push_back(value), c.push_back(scope);
    return lua_pushboolean(L, nativeOn(gameOf(L), native, c, r)), 1;
}
bool boardGet(lua_State* L, const char* native, uint32_t* out) {
    std::vector<uint64_t> c;
    uint64_t r[4] = {};
    if (!boardArgs(L, &c) || !nativeOn(gameOf(L), native, c, r)) return false;
    return *out = static_cast<uint32_t>(r[0]), true;
}
int graphSetBool(lua_State* L) { return boardSet(L, "PED::_SET_PED_BLACKBOARD_BOOL", lua_toboolean(L, 3)); }
int graphSetFloat(lua_State* L) {
    const float v = static_cast<float>(luaL_checknumber(L, 3));
    uint32_t bits = 0;
    memcpy(&bits, &v, 4);
    return boardSet(L, "PED::_SET_PED_BLACKBOARD_FLOAT", bits);
}
int graphSetInt(lua_State* L) {
    return boardSet(L, "PED::_SET_PED_BLACKBOARD_INT", static_cast<uint32_t>(static_cast<int64_t>(luaL_checknumber(L, 3))));
}
int graphSetHash(lua_State* L) { return boardSet(L, "PED::_SET_PED_BLACKBOARD_HASH", hashArg(L, 3)); }
int graphGetBool(lua_State* L) {
    uint32_t v = 0;
    return lua_pushboolean(L, boardGet(L, "PED::GET_PED_BLACKBOARD_SCRIPT_BOOL", &v) && (v & 0xFF)), 1;
}
int graphGetFloat(lua_State* L) {
    uint32_t v = 0;
    float f = 0;
    if (!boardGet(L, "PED::GET_PED_BLACKBOARD_SCRIPT_FLOAT", &v)) return returnFalse(L);
    return memcpy(&f, &v, 4), lua_pushnumber(L, f), 1;
}
int graphGetInt(lua_State* L) {
    uint32_t v = 0;
    if (!boardGet(L, "PED::GET_PED_BLACKBOARD_SCRIPT_INT", &v)) return returnFalse(L);
    return lua_pushnumber(L, static_cast<int32_t>(v)), 1;
}
int graphGetHash(lua_State* L) {
    uint32_t v = 0;
    if (!boardGet(L, "PED::VI_GET_PED_BLACKBOARD_SCRIPT_HASH", &v)) return returnFalse(L);
    return lua_pushnumber(L, v), 1;
}
int graphInfo(lua_State* L) { return luaL_checkstring(L, 1), returnNil(L); }  // no graph a mod added is known here

// The wardrobe, read only
bool wardrobeOf(lua_State* L, int pedAt, std::vector<uint32_t>* out, const char** why) {
    lh::Game& g = gameOf(L);
    Entity e{};
    if (noPed(L, pedAt)) {
        if (!playerPed(g, &e)) return *why = "there is no player yet", false;
    } else if (!pedArg(L, pedAt, &e)) return *why = kNoPedHere, false;
    const int r = g.wardrobeItems(e, out);
    if (r <= 0) *why = r < 0 ? kOlder : "that wardrobe can't be read";
    return r > 0;
}
int wardrobeCount(lua_State* L) {
    std::vector<uint32_t> v;
    const char* why = "";
    if (!wardrobeOf(L, 1, &v, &why)) return nilWith(L, why);
    return lua_pushnumber(L, static_cast<double>(v.size())), 1;
}
int wardrobeGet(lua_State* L) {  // index, or ped and index; from 0
    const bool two = !lua_isnoneornil(L, 2);
    const double at = luaL_checknumber(L, two ? 2 : 1);
    std::vector<uint32_t> v;
    const char* why = "";
    if (!wardrobeOf(L, two ? 1 : 3, &v, &why)) return nilWith(L, why);
    if (!(at >= 0 && at < static_cast<double>(v.size()))) return nilWith(L, "no item at that index");
    return lua_pushnumber(L, v[static_cast<size_t>(at)]), 1;
}
int wardrobeHas(lua_State* L) {
    const uint32_t item = hashArg(L, 1);
    std::vector<uint32_t> v;
    const char* why = "";
    if (!wardrobeOf(L, 2, &v, &why)) return nilWith(L, why);
    return lua_pushboolean(L, std::find(v.begin(), v.end(), item) != v.end()), 1;
}

// The clip dictionaries a mod added or replaced through the mod loader. Their clips aren't read: CLIPS is empty.
int animCustom(lua_State* L) {
    lh::Game& g = gameOf(L);
    constexpr uint32_t kClips = 67;
    std::vector<VhStreamFile> files;
    int n = g.streamFiles(kClips, nullptr, 0);
    if (n > 0) files.resize(static_cast<size_t>(n)), n = std::min(n, g.streamFiles(kClips, files.data(), n));
    lua_newtable(L);
    for (int i = 0; i < n; i++) {
        const VhStreamFile& f = files[static_cast<size_t>(i)];
        const std::string path(f.name, strnlen(f.name, sizeof(f.name)));
        std::string name = path.substr(path.find_last_of("/\\") + 1);
        name = name.substr(0, name.find('.'));
        lua_createtable(L, 0, 7);
        setText(L, "kind", "clip_dictionary"), setText(L, "name", name), setText(L, "path", path);
        setNumber(L, "hash32", f.hash ? f.hash : joaat(name.c_str(), false)), setNumber(L, "str_index", f.index), setFlag(L, "addon", f.flags & 2);
        lua_newtable(L), lua_setfield(L, -2, "clips");
        lua_rawseti(L, -2, i + 1);
    }
    return 1;
}

// A list of the game's catalogue: {key, id, name} of each row. 1, or catalogGet's own answer below 0 with WHY.
struct CatalogRow { std::string key, id, name; };
int catalogRows(lua_State* L, const char* kind, std::vector<CatalogRow>* out, std::string* why) {
    std::string json;
    const int r = gameOf(L).catalog(kind, &json, why);
    if (r == -2) *why = "the list is being made: ask again in a few seconds";
    if (r == -3) *why = kOlder;
    if (r != 1) return r;
    const int top = lua_gettop(L);
    if (!decode(L, json) || !lua_istable(L, -1)) return lua_settop(L, top), *why = "the list can't be read", -1;
    const int n = lua_objlen(L, -1);
    for (int i = 1; i <= n; i++) {
        lua_rawgeti(L, top + 1, i);
        if (lua_istable(L, -1)) {
            auto text = [&](const char* k) {
                lua_getfield(L, top + 2, k);
                std::string s = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "";
                return lua_pop(L, 1), s;
            };
            out->push_back({text("key"), text("id"), text("name")});
        }
        lua_settop(L, top + 1);
    }
    return lua_settop(L, top), 1;
}
int addonCarList(lua_State* L) {
    std::vector<CatalogRow> rows;
    std::string why;
    catalogRows(L, "addon-vehicle", &rows, &why);
    lua_createtable(L, static_cast<int>(rows.size()), 0);
    int n = 0;
    for (const auto& r : rows) {
        lua_createtable(L, 0, 7);
        setText(L, "id", r.id), setText(L, "name", r.name.empty() ? r.id : r.name), setText(L, "model", r.id), setText(L, "hash", r.key);
        setText(L, "maker", ""), setText(L, "category", ""), setText(L, "path", "");
        lua_rawseti(L, -2, ++n);
    }
    return 1;
}
int addonCarHas(lua_State* L) {  // the model's name, the name it shows, its 16 hex digits (0x or not), or the hash as a number
    std::vector<CatalogRow> rows;
    std::string why;
    uint64_t key = 0;
    const bool number = lua_type(L, 1) == LUA_TNUMBER;
    const std::string s = number ? "" : luaL_checkstring(L, 1);
    const bool x = s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X');
    bool hex = false;
    if (number) hex = lua_tonumber(L, 1) >= 1 && lua_tonumber(L, 1) <= 9007199254740992.0, key = hex ? static_cast<uint64_t>(lua_tonumber(L, 1)) : 0;
    else if (x) hex = s.size() <= 18 && hexDigits(s.c_str() + 2, static_cast<int>(s.size()) - 2, &key);
    else if (s.size() == 16) hex = hexDigits(s.c_str(), 16, &key);
    bool found = false;
    catalogRows(L, "addon-vehicle", &rows, &why);
    for (const auto& r : rows) {
        uint64_t k = 0;
        if (!s.empty() && (!_stricmp(r.id.c_str(), s.c_str()) || !_stricmp(r.name.c_str(), s.c_str()))) found = true;
        if (hex && r.key.size() == 16 && hexDigits(r.key.c_str(), 16, &k) && k == key) found = true;
    }
    return lua_pushboolean(L, found), 1;
}

// The weapons the game has. The list comes from its files; the group and the ammo are asked of the game.
const std::vector<Host::Weapon>* weaponsOf(lua_State* L, std::string* why) {
    auto& all = scriptOf(L).host->weapons();
    if (!all.empty()) return &all;
    std::vector<CatalogRow> rows;
    if (catalogRows(L, "weapon", &rows, why) != 1) return nullptr;
    bool asked = false;
    for (const auto& r : rows) {
        uint64_t key = 0, group = 0, ammo = 0;
        if (r.key.size() != 8 || !hexDigits(r.key.c_str(), 8, &key) || !key) continue;
        callN(L, "WEAPON::GET_WEAPONTYPE_GROUP", {key}, &group);
        callN(L, "WEAPON::_GET_AMMO_RECOMMENDED_TYPE_FOR_WEAPON", {key}, &ammo);
        asked |= static_cast<uint32_t>(group) != 0;
        all.push_back({static_cast<uint32_t>(key), static_cast<uint32_t>(group), static_cast<uint32_t>(ammo)});
    }
    if (all.empty()) return *why = "the game's list of weapons is empty", nullptr;
    if (asked) return &all;
    static thread_local std::vector<Host::Weapon> once;  // the game gave no group yet: ask again next time
    return once.swap(all), all.clear(), &once;
}
void pushWeapon(lua_State* L, const Host::Weapon& w) {
    lua_createtable(L, 0, 4);
    setNumber(L, "hash", w.hash), setNumber(L, "group_hash", w.group), setNumber(L, "default_ammo", w.ammo);
    lua_newtable(L), lua_setfield(L, -2, "ammo_slots");
}
int weaponAvailable(lua_State* L) { std::string why; return lua_pushboolean(L, weaponsOf(L, &why) != nullptr), 1; }
int weaponCatalog(lua_State* L) {
    std::string why;
    const auto* all = weaponsOf(L, &why);
    const int n = all ? static_cast<int>(all->size()) : 0;
    lua_createtable(L, 0, 4);
    setFlag(L, "available", all != nullptr), setNumber(L, "count", n), setNumber(L, "capacity", n);
    lua_createtable(L, n, 0);
    for (int i = 0; i < n; i++) pushWeapon(L, (*all)[static_cast<size_t>(i)]), lua_rawseti(L, -2, i + 1);
    lua_setfield(L, -2, "weapons");
    if (all) return 1;
    return lua_pushlstring(L, why.data(), why.size()), 2;
}
const Host::Weapon* weaponBy(lua_State* L, std::string* why) {
    const uint32_t hash = hashArg(L, 1);
    const auto* all = weaponsOf(L, why);
    if (!all) return nullptr;
    for (const auto& w : *all) if (w.hash == hash) return &w;
    return *why = "no such weapon", nullptr;
}
int weaponFind(lua_State* L) {
    std::string why;
    const Host::Weapon* w = weaponBy(L, &why);
    if (!w) return nilWith(L, why.c_str());
    return pushWeapon(L, *w), 1;
}
int weaponDefaultAmmo(lua_State* L) {
    std::string why;
    const Host::Weapon* w = weaponBy(L, &why);
    if (!w) return nilWith(L, why.c_str());
    return lua_pushnumber(L, w->ammo), 1;
}
int weaponAmmoCatalog(lua_State* L) {
    lua_createtable(L, 0, 4);
    setFlag(L, "available", false), setNumber(L, "count", 0), setNumber(L, "capacity", 0);
    lua_newtable(L), lua_setfield(L, -2, "ammo");
    logMissing(L, "vise.weapon.ammo_catalog");
    return lua_pushstring(L, kNotYet), 2;
}

// Items in the gun counter's list. A script takes out only what it put in.
constexpr uint32_t kGunCounter = 0x15812A9B;
bool inShop(const std::vector<uint32_t>& list, uint32_t item, uint32_t category) {  // CATEGORY 0: under any
    for (size_t i = 0; i + 1 < list.size(); i += 2)
        if (list[i] == item && (!category || list[i + 1] == category)) return true;
    return false;
}
int shopAvailable(lua_State* L) { std::vector<uint32_t> list; return lua_pushboolean(L, gameOf(L).shopItems(kGunCounter, &list) >= 0), 1; }
int shopAddItem(lua_State* L) {
    lh::Game& g = gameOf(L);
    const uint32_t item = hashArg(L, 1);
    uint32_t category = 0;
    if (!item) return failWith(L, "an item is a name or a hash that isn't 0");
    if (lua_istable(L, 2)) {
        lua_getfield(L, 2, "category");
        if (!lua_isnil(L, -1)) category = hashArg(L, lua_gettop(L));
        lua_getfield(L, 2, "price");
        if (lua_type(L, -1) == LUA_TNUMBER && lua_tonumber(L, -1) >= 0) return failWith(L, "a price can't be set here: leave it out");
        lua_getfield(L, 2, "filter_mask");
        if (lua_type(L, -1) == LUA_TNUMBER && lua_tonumber(L, -1) != 0) return failWith(L, "a filter can't be set here: leave it out");
        lua_pop(L, 3);
    }
    std::vector<uint32_t> list;
    if (g.shopItems(kGunCounter, &list) < 0) return failWith(L, "the shop's list isn't loaded yet");
    if (inShop(list, item, category)) return lua_pushboolean(L, 1), 1;  // there already: nothing of ours to take out
    if (!category) return failWith(L, "give the category: ViceHook lists an item under one");
    if (!g.shopAdd(kGunCounter, item, category)) return failWith(L, "the shop took no item");
    scriptOf(L).shop.push_back({item, category});
    return lua_pushboolean(L, 1), 1;
}
int shopRemoveItem(lua_State* L) {
    const uint32_t item = hashArg(L, 1);
    auto& mine = scriptOf(L).shop;
    bool any = false;
    for (size_t i = mine.size(); i-- > 0;)
        if (mine[i].first == item) gameOf(L).shopRemove(kGunCounter, item, mine[i].second), mine.erase(mine.begin() + static_cast<ptrdiff_t>(i)), any = true;
    if (!any) return failWith(L, "this script put no such item in");
    return lua_pushboolean(L, 1), 1;
}
void shopGiveBack(lh::Game& g, Script& s) {
    for (size_t i = s.shop.size(); i-- > 0;) g.shopRemove(kGunCounter, s.shop[i].first, s.shop[i].second);
    s.shop.clear();
}
int shopClear(lua_State* L) { return shopGiveBack(gameOf(L), scriptOf(L)), lua_pushboolean(L, 1), 1; }

// A row in the pause menu (a pick opens a page with its label), and tabs and rows in Settings
int rowId(lua_State* L, const std::vector<int>& mine) {  // the id in the first argument, or 0 when it isn't this script's
    const double d = luaL_checknumber(L, 1);
    const int id = d >= 1 && d <= 0x7FFFFFFF ? static_cast<int>(d) : 0;
    return std::find(mine.begin(), mine.end(), id) == mine.end() ? 0 : id;
}
int pauseAdd(lua_State* L) {
    Script& s = scriptOf(L);
    const int id = gameOf(L).pauseRowAdd(s.uid, luaL_checkstring(L, 1), "");
    if (id <= 0) return failWith(L, id == -2 ? "pause rows are off (ViceHook.log says why)" : id < 0 ? kOlder : "the pause menu took no row (ViceHook.log says why)");
    s.pauseRows.push_back(id);
    return lua_pushnumber(L, id), 1;
}
int pauseRemove(lua_State* L) {
    auto& mine = scriptOf(L).pauseRows;
    const int id = rowId(L, mine);
    if (!id) return failWith(L, "no such row");
    mine.erase(std::find(mine.begin(), mine.end(), id));
    return lua_pushboolean(L, gameOf(L).pauseRowRemove(id)), 1;
}
int settingsTabAdd(lua_State* L) {
    const int id = gameOf(L).settingsSectionAdd(luaL_checkstring(L, 1));
    if (id <= 0) return failWith(L, id < 0 ? kOlder : "Settings took no tab (ViceHook.log says why)");
    scriptOf(L).settingsTabs.push_back(id);
    return lua_pushnumber(L, id), 1;
}
int settingsTabRemove(lua_State* L) {
    Script& s = scriptOf(L);
    const int id = rowId(L, s.settingsTabs);
    if (!id) return failWith(L, "no such section");
    s.settingsTabs.erase(std::find(s.settingsTabs.begin(), s.settingsTabs.end(), id));
    for (size_t i = s.settingsRows.size(); i-- > 0;)  // its rows go with it
        if (s.settingsRows[i].tab == id) {
            if (s.settingsRows[i].fn) lua_unref(L, s.settingsRows[i].fn);
            s.settingsRows.erase(s.settingsRows.begin() + static_cast<ptrdiff_t>(i));
        }
    return lua_pushboolean(L, gameOf(L).settingsSectionRemove(id)), 1;
}
int settingsAdd(lua_State* L) {  // section, label, "bool" or 0, value, on_change(value)
    Script& s = scriptOf(L);
    const int tab = rowId(L, s.settingsTabs);
    const char* label = luaL_checkstring(L, 2);
    if (!tab) return failWith(L, "no such section");
    const bool boolean = lua_isnoneornil(L, 3) || (lua_type(L, 3) == LUA_TNUMBER ? lua_tonumber(L, 3) == 0 : !strcmp(luaL_checkstring(L, 3), "bool"));
    if (!boolean) return failWith(L, "a row is \"bool\" (0)");
    const bool value = lua_type(L, 4) == LUA_TNUMBER ? lua_tonumber(L, 4) != 0 : lua_toboolean(L, 4) != 0;
    if (!lua_isnoneornil(L, 5)) luaL_checktype(L, 5, LUA_TFUNCTION);
    const int id = gameOf(L).settingsRowAdd(s.uid, tab, label);
    if (id <= 0) return failWith(L, id < 0 ? kOlder : "Settings took no row (ViceHook.log says why)");
    s.settingsRows.push_back({id, tab, lua_isnoneornil(L, 5) ? 0 : ref(L, 5), value});
    return lua_pushnumber(L, id), 1;
}
int settingsRemove(lua_State* L) {
    auto& rows = scriptOf(L).settingsRows;
    const double id = luaL_checknumber(L, 1);
    for (size_t i = 0; i < rows.size(); i++)
        if (rows[i].id == id) {
            if (rows[i].fn) lua_unref(L, rows[i].fn);
            const int gone = rows[i].id;
            rows.erase(rows.begin() + static_cast<ptrdiff_t>(i));
            return lua_pushboolean(L, gameOf(L).settingsRowRemove(gone)), 1;
        }
    return failWith(L, "no such row");
}

// vise.anim.pose: a bone's turn, place and size on top of its animation (ViceHook's pedBonesSet)
constexpr int kBones = 512;  // what ViceHook has room for
int boneTag(const char* name) {  // the ElfHash of the upper-case name, % 0xFE8F, + 0x170
    uint32_t h = 0;
    for (const char* p = name; *p; p++) {
        h = (h << 4) + static_cast<uint8_t>(toupper(static_cast<uint8_t>(*p)));
        const uint32_t top = h & 0xF0000000u;
        h ^= top >> 24;
        h &= ~top;
    }
    return static_cast<int>(h % 0xFE8F + 0x170);
}
// The bone at I on PED into TAG; why not, or null
const char* boneAt(lua_State* L, int i, const Entity& ped, int* tag) {
    if (lua_type(L, i) == LUA_TNUMBER)
        return *tag = 0, lua_tonumber(L, i) == 0 ? nullptr : "a bone by its number isn't in ViceHook: give its name, such as \"skel_head\"";
    if (lua_type(L, i) != LUA_TSTRING) return "a bone is a name, such as \"skel_head\"";
    *tag = boneTag(lua_tostring(L, i));
    uint64_t r = 0;
    return callN(L, "PED::GET_PED_BONE_INDEX", {ped.a, ped.b, static_cast<uint64_t>(*tag)}, &r) && static_cast<int32_t>(r) == -1 ? "bone_not_found" : nullptr;
}
float axis(lua_State* L, int t, const char* k, float none) {
    lua_getfield(L, t, k);
    const float v = static_cast<float>(luaL_optnumber(L, -1, none));
    return lua_pop(L, 1), v;
}
void vec3At(lua_State* L, int t, float none, float (&v)[3]) {  // {x =, y =, z =} or a vector
    if (const float* p = lua_tovector(L, t)) { v[0] = p[0], v[1] = p[1], v[2] = p[2]; return; }
    luaL_checktype(L, t, LUA_TTABLE);
    v[0] = axis(L, t, "x", none), v[1] = axis(L, t, "y", none), v[2] = axis(L, t, "z", none);
}
// What a whole call shares: weight, additive and ttl, from the shared options and any row
struct PoseShared { double weight = 1, ttl = 0; bool additive = true, hasWeight = false, hasTtl = false, hasAdd = false; };
bool poseShared(lua_State* L, int t, PoseShared* p) {  // false when T says something else than what is there already
    bool ok = true;
    auto number = [&](const char* k, double* v, bool* has) {
        lua_getfield(L, t, k);
        if (!lua_isnil(L, -1)) {
            const double d = luaL_checknumber(L, -1);
            ok = ok && (!*has || *v == d), *v = d, *has = true;
        }
        lua_pop(L, 1);
    };
    number("weight", &p->weight, &p->hasWeight), number("ttl", &p->ttl, &p->hasTtl), number("ttl_ms", &p->ttl, &p->hasTtl);
    lua_getfield(L, t, "additive");
    if (!lua_isnil(L, -1)) {
        const bool b = lua_toboolean(L, -1);
        ok = ok && (!p->hasAdd || p->additive == b), p->additive = b, p->hasAdd = true;
    }
    return lua_pop(L, 1), ok;
}
struct PoseRow { int tag, flags; float q[4], pos[3], scale[3]; };
const char* poseRow(lua_State* L, int t, PoseRow* r) {  // T's rot, pos and scale; why not, or null
    r->flags = 0;
    r->q[0] = r->q[1] = r->q[2] = 0, r->q[3] = 1;
    for (int k = 0; k < 3; k++) r->pos[k] = 0, r->scale[k] = 1;
    lua_getfield(L, t, "rot");
    const int at = lua_gettop(L);
    if (!lua_isnil(L, at)) {
        luaL_checktype(L, at, LUA_TTABLE);
        const char* k[] = {"x", "y", "z", "w"};
        float len = 0;
        for (int i = 0; i < 4; i++) r->q[i] = axis(L, at, k[i], i == 3 ? 1.f : 0.f), len += r->q[i] * r->q[i];
        len = std::sqrt(len);
        if (!(len > 1e-6f && len < 1e6f)) return "a rot is a quaternion {x, y, z, w} that isn't 0";
        for (float& v : r->q) v /= len;
        r->flags |= VH_BONE_ROTATION;
    }
    lua_getfield(L, t, "pos");
    if (!lua_isnil(L, at + 1)) vec3At(L, at + 1, 0, r->pos), r->flags |= VH_BONE_TRANSFORM;
    lua_getfield(L, t, "scale");
    if (lua_type(L, at + 2) == LUA_TNUMBER) r->scale[0] = r->scale[1] = r->scale[2] = static_cast<float>(lua_tonumber(L, at + 2)), r->flags |= VH_BONE_TRANSFORM;
    else if (!lua_isnil(L, at + 2)) vec3At(L, at + 2, 1, r->scale), r->flags |= VH_BONE_TRANSFORM;
    lua_settop(L, at - 1);
    for (float v : r->pos) if (!(std::fabs(v) <= 1)) return "a pos is at most 1 m each way";
    for (float v : r->scale) if (!(v >= 0.1f && v <= 4)) return "a scale is 0.1 to 4";
    return r->flags ? nullptr : "a bone needs rot, pos or scale";
}
// Q's turn, WEIGHT of the way, as X, then Y, then Z degrees about the bone's own axes
void poseEuler(const float (&in)[4], double weight, float (&deg)[3]) {
    double q[4] = {in[0], in[1], in[2], in[3]};
    if (q[3] < 0) for (double& v : q) v = -v;  // the short way round
    const double half = std::acos(std::min(1.0, q[3])), s = std::sin(half), k = s > 1e-9 ? std::sin(half * weight) / s : weight;
    const double x = q[0] * k, y = q[1] * k, z = q[2] * k, w = std::cos(half * weight), out = 180 / 3.14159265358979323846;
    const double sinY = std::clamp(2 * (x * z + w * y), -1.0, 1.0);
    double a = std::atan2(2 * (w * x - y * z), 1 - 2 * (x * x + y * y)), c = std::atan2(2 * (w * z - x * y), 1 - 2 * (y * y + z * z));
    if (std::fabs(sinY) > 0.999999) a = std::atan2(2 * (y * z + w * x), 1 - 2 * (x * x + z * z)), c = 0;
    deg[0] = static_cast<float>(a * out), deg[1] = static_cast<float>(std::asin(sinY) * out), deg[2] = static_cast<float>(c * out);
}
int posePut(lua_State* L, const Entity& ped, const std::vector<PoseRow>& rows, const PoseShared& p) {
    if (!p.additive) return failWith(L, "a pose goes on top of the animation here: additive = false isn't in ViceHook");
    if (!(p.weight >= 0 && p.weight <= 1)) return failWith(L, "a weight is 0 to 1");
    if (!(p.ttl >= 0 && p.ttl <= 86400000)) return failWith(L, "a ttl is 0 to 86400000 ms");
    Script& s = scriptOf(L);
    std::vector<VhBonePose> b;
    auto held = [&](int tag) { return std::find_if(s.bones.begin(), s.bones.end(), [&](const Script::Bone& o) { return o.ped.a == ped.a && o.ped.b == ped.b && o.tag == tag; }); };
    for (const PoseRow& r : rows) {
        VhBonePose o{};
        o.tag = r.tag, o.flags = held(r.tag) == s.bones.end() ? r.flags : VH_BONE_ROTATION | VH_BONE_TRANSFORM;  // the new pose replaces all of the old one
        poseEuler(r.q, p.weight, o.rot);
        for (int k = 0; k < 3; k++) o.pos[k] = static_cast<float>(r.pos[k] * p.weight), o.scale[k] = static_cast<float>(1 + (r.scale[k] - 1) * p.weight);
        b.push_back(o);
    }
    if (s.host->game().bonesSet(ped, b.data(), static_cast<int>(b.size())) < 0) return failWith(L, "anim pose service unavailable");
    const uint64_t until = p.ttl > 0 ? s.host->game().ticks() + static_cast<uint64_t>(p.ttl) : 0;
    bool all = true;
    for (const VhBonePose& o : b) {
        if (o.result != 1) { all = false; continue; }
        const auto it = held(o.tag);
        if (it != s.bones.end()) it->until = until;
        else s.bones.push_back({ped, o.tag, until});
    }
    if (!all) return failWith(L, "the ped took not every bone");
    return lua_pushboolean(L, 1), 1;
}
int poseSet(lua_State* L) {
    Entity ped{};
    if (!pedArg(L, 1, &ped)) return failWith(L, kNoPedHere);
    luaL_checktype(L, 3, LUA_TTABLE);
    PoseRow r{};
    PoseShared p;
    int tag = 0;
    if (const char* why = boneAt(L, 2, ped, &tag)) return failWith(L, why);
    if (const char* why = poseRow(L, 3, &r)) return failWith(L, why);
    if (!poseShared(L, 3, &p)) return failWith(L, "pose_option_conflict");
    r.tag = tag;
    return posePut(L, ped, {r}, p);
}
int poseSetMany(lua_State* L) {  // {[bone] = {...}} or {{bone =, ...}, ...}; a row that has `bone` is a list row
    Entity ped{};
    if (!pedArg(L, 1, &ped)) return failWith(L, kNoPedHere);
    luaL_checktype(L, 2, LUA_TTABLE);
    lua_settop(L, 3);
    std::vector<PoseRow> rows;
    PoseShared p, shared;
    lua_pushnil(L);
    while (lua_next(L, 2)) {  // 4 the key, 5 the row
        luaL_checktype(L, 5, LUA_TTABLE);
        lua_getfield(L, 5, "bone");
        if (lua_isnil(L, 6)) lua_pop(L, 1), lua_pushvalue(L, 4);
        PoseRow r{};
        int tag = 0;
        if (const char* why = boneAt(L, 6, ped, &tag)) return failWith(L, why);
        if (const char* why = poseRow(L, 5, &r)) return failWith(L, why);
        if (!poseShared(L, 5, &p)) return failWith(L, "pose_option_conflict");
        r.tag = tag;
        const auto same = std::find_if(rows.begin(), rows.end(), [&](const PoseRow& o) { return o.tag == tag; });
        if (same != rows.end()) *same = r;
        else rows.push_back(r);
        if (rows.size() > kBones) return failWith(L, "a call takes at most 512 bones");
        lua_settop(L, 4);
    }
    if (rows.empty()) return failWith(L, "pose batch is empty");
    if (lua_istable(L, 3)) {
        if (!poseShared(L, 3, &shared)) return failWith(L, "pose_option_conflict");
        if (!p.hasWeight) p.weight = shared.weight;
        if (!p.hasTtl) p.ttl = shared.ttl;
        if (!p.hasAdd) p.additive = shared.additive;
    }
    return posePut(L, ped, rows, p);
}
// Gives back S's bones WHICH says yes to. A handle can be a new ped's by now, so only on a ped that is there.
template <class F>
int poseGiveBack(lh::Game& g, Script& s, F which) {
    int n = 0;
    for (size_t i = s.bones.size(); i-- > 0;) {
        const Script::Bone o = s.bones[i];
        if (!which(o)) continue;
        uint64_t r[4] = {};
        VhBonePose b{};
        b.tag = o.tag, b.flags = VH_BONE_CLEAR;
        if (nativeOn(g, "ENTITY::DOES_ENTITY_EXIST", {o.ped.a, o.ped.b}, r) && static_cast<uint32_t>(r[0])) g.bonesSet(o.ped, &b, 1);
        s.bones.erase(s.bones.begin() + static_cast<ptrdiff_t>(i)), n++;
    }
    return n;
}
int poseClear(lua_State* L) {
    Entity ped{};
    if (!pedArg(L, 1, &ped)) return failWith(L, kNoPedHere);
    const bool one = !lua_isnoneornil(L, 2);
    int tag = 0;
    if (one)
        if (const char* why = boneAt(L, 2, ped, &tag)) return failWith(L, why);
    poseGiveBack(gameOf(L), scriptOf(L), [&](const Script::Bone& o) { return o.ped.a == ped.a && o.ped.b == ped.b && (!one || o.tag == tag); });
    return lua_pushboolean(L, 1), 1;
}
int poseClearAll(lua_State* L) { return poseGiveBack(gameOf(L), scriptOf(L), [](const Script::Bone&) { return true; }), lua_pushboolean(L, 1), 1; }
int poseAvailable(lua_State* L) { return lua_pushboolean(L, gameOf(L).bonesSet(Entity{}, nullptr, 0) >= 0), 1; }

// ---- require: scripts\lib\<name>.luau only ---------------------------------------------------------------------------

bool compileInto(lua_State* L, const std::string& source, const std::string& chunk, std::string* why) {
    lua_CompileOptions opts{};
    opts.optimizationLevel = 1;
    opts.debugLevel = 1;
    size_t n = 0;
    char* bc = luau_compile(source.data(), source.size(), &opts, &n);
    const int st = luau_load(L, chunk.c_str(), bc, n, 0);
    free(bc);
    if (st != 0) return *why = lua_tostring(L, -1) ? lua_tostring(L, -1) : "load failed", lua_pop(L, 1), false;
    return true;
}
int viseRequire(lua_State* L) {
    std::string name = luaL_checkstring(L, 1);
    // "@/x" in a package entry: <package>\scripts\lib\x.luau (VISE's package-local form); anything else: scripts\lib
    const Script& sc = scriptOf(L);
    const bool local = name.rfind("@/", 0) == 0 && !sc.pkg.empty();
    const std::string key = name;
    if (local) name = name.substr(2);
    for (char c : name)
        if (!(isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-' || c == '.'))
            return LERR(L, "require: \"%s\" is not a module name (scripts/lib/<name>.luau)", name.c_str());
    if (name.find("..") != std::string::npos) return LERR(L, "require: \"%s\" is not a module name", name.c_str());
    lua_getfield(L, LUA_REGISTRYINDEX, "vise.modules");
    lua_getfield(L, -1, key.c_str());
    if (!lua_isnil(L, -1)) return 1;
    lua_pop(L, 1);
    std::string rel = name;
    std::replace(rel.begin(), rel.end(), '.', '\\');
    std::string text, why;
    const std::wstring base = local ? sc.pkg + L"\\scripts\\lib\\" : sc.host->dir() + L"\\lib\\";
    if (!readAll(base + wide(rel) + L".luau", &text))
        return LERR(L, local ? "require: no scripts/lib/%s.luau in the package" : "require: no scripts/lib/%s.luau", name.c_str());
    lua_pushboolean(L, 1), lua_setfield(L, -2, key.c_str());  // a module that requires itself gets true, not a loop
    if (!compileInto(L, text, "=lib/" + name, &why)) return LERR(L, "%s", why.c_str());
    // its own environment, reading the script's globals
    lua_newtable(L);
    lua_newtable(L);
    lua_pushvalue(L, LUA_GLOBALSINDEX);
    lua_setfield(L, -2, "__index");
    lua_setmetatable(L, -2);
    lua_setfenv(L, -2);
    lua_call(L, 0, 1);
    if (lua_isnil(L, -1)) lua_pop(L, 1), lua_pushboolean(L, 1);
    lua_pushvalue(L, -1);
    lua_setfield(L, -3, key.c_str());
    return 1;
}

// ---- the vise table ----------------------------------------------------------------------------------------------

// Puts FNS in the table on top. PATH is that table's name in a script, for the log line of a missing function.
void addFns(lua_State* L, const std::string& path, const luaL_Reg* fns) {
    for (; fns->name; fns++) {
        const bool missing = fns->func == notYet || fns->func == notYetNil;
        if (missing) lua_pushstring(L, (path + "." + fns->name).c_str());
        lua_pushcclosure(L, fns->func, fns->name, missing ? 1 : 0);
        lua_setfield(L, -2, fns->name);
    }
}
void lib(lua_State* L, const char* name, const luaL_Reg* fns, const char* parent = "vise") {
    lua_newtable(L);
    addFns(L, std::string(parent) + "." + name, fns);
    lua_setfield(L, -2, name);
}
void openVise(lua_State* L) {
    lua_newtable(L);
    static const luaL_Reg top[] = {
        {"log", viseLog}, {"on_tick", viseOnTick}, {"on_unload", viseOnUnload}, {"wait", viseWait}, {"joaat", viseJoaat},
        {"joaat_lit", viseJoaatLit}, {"mm3_64", viseMm3}, {"version", viseVersion}, {"platform", visePlatform},
        {"stats", viseStats}, {nullptr, nullptr}};
    for (const luaL_Reg* f = top; f->name; f++) lua_pushcfunction(L, f->func, f->name), lua_setfield(L, -2, f->name);
    static const luaL_Reg perf[] = {{"stats", perfStats}, {"reset", perfReset}, {nullptr, nullptr}};
    lib(L, "perf", perf);
    static const luaL_Reg hot[] = {{"keep", hotKeep}, {"take", hotTake}, {nullptr, nullptr}};
    lib(L, "hot", hot);
    static const luaL_Reg exp[] = {{"provide", exportsProvide}, {"revoke", exportsRevoke}, {"has", exportsHas},
                                   {"call", exportsCall}, {"list", exportsList}, {nullptr, nullptr}};
    lib(L, "exports", exp);
    static const luaL_Reg nat[] = {{"available", nativeAvailable}, {"resolve", nativeResolve}, {"handle_valid", nativeHandleValid},
                                   {"call", nativeCall}, {"interface_call", nativeInterface}, {nullptr, nullptr}};
    lib(L, "native", nat);
    static const luaL_Reg mem[] = {{"read", memoryRead}, {"read_string", memoryString}, {nullptr, nullptr}};
    lib(L, "memory", mem);
    static const luaL_Reg in[] = {{"is_key_down", inputDown}, {"is_down", inputDown}, {"just_pressed", inputPressed},
        {"pad_connected", padConnected}, {"pad_is_down", padDown}, {"pad_just_pressed", padPressed}, {"pad_axis", padAxis},
        {"pad_type", padType}, {"pad_name", padName}, {"pad_backend", padBackend}, {"external_menu_open", externalMenuOpen},
        {nullptr, nullptr}};
    lib(L, "input", in);
    static const luaL_Reg ev[] = {{"on", eventsOn}, {"off", eventsOff}, {"emit", eventsEmit}, {nullptr, nullptr}};
    lib(L, "events", ev);
    static const luaL_Reg tm[] = {{"after", timerAfter}, {"every", timerEvery}, {"cancel", timerCancel}, {"clear", timerClear}, {nullptr, nullptr}};
    lib(L, "timer", tm);
    static const luaL_Reg st[] = {{"get", storageGet}, {"set", storageSet}, {"remove", storageRemove}, {"clear", storageClear},
                                  {"keys", storageKeys}, {nullptr, nullptr}};
    lib(L, "storage", st);
    static const luaL_Reg ini[] = {{"read", iniRead}, {nullptr, nullptr}};
    lib(L, "ini", ini);
    static const luaL_Reg au[] = {{"play", audioPlay}, {"play_at", audioPlayAt}, {"move", audioMove}, {"stop", audioStop},
                                  {"playing", audioPlaying}, {"listener", audioListener}, {nullptr, nullptr}};
    lib(L, "audio", au);
    static const luaL_Reg mn[] = {{"sync", menuSync}, {"poll_cmd", menuPoll}, {nullptr, nullptr}};
    lib(L, "menu", mn);
    static const luaL_Reg u[] = {{"available", uiAvailable}, {"on_menu", uiOnMenu}, {"on_hud", uiOnHud}, {"window", uiWindow},
        {"text", uiText}, {"button", uiButton}, {"checkbox", uiCheckbox}, {"slider_float", uiSliderFloat},
        {"slider_int", uiSliderInt}, {"separator", uiSeparator}, {"same_line", uiSameLine}, {"push_color", uiPushColor},
        {"pop_color", uiPopColor}, {"draw_rect", uiDrawRect}, {"draw_text", uiDrawText}, {"draw_line", uiDrawLine},
        {"draw_image", uiDrawImage}, {"load_font", uiLoadFont}, {"push_font", uiPushFont}, {"pop_font", uiPopFont},
        {"measure_text", uiMeasure}, {"canvas_create", uiCanvasCreate}, {"canvas_update", uiCanvasUpdate},
        {"canvas_draw", uiCanvasDraw}, {"canvas_destroy", uiCanvasDestroy}, {"viewport_size", uiViewport},
        {"push_clip_rect", uiClip}, {"pop_clip_rect", uiUnclip}, {"draw_rect_outline", uiDrawOutline},
        {"draw_rect_gradient", uiGradient}, {"draw_text_px", uiDrawTextPx}, {"measure_text_px", uiMeasurePx},
        {"draw_game_atlas", uiDrawAtlas}, {nullptr, nullptr}};
    lib(L, "ui", u);
    // vise.gameui: the HUD parts ViceHook has; the rest answer false and "not in ViceHook yet"
    lua_newtable(L);
    static const luaL_Reg gu[] = {{"generation", gameuiGeneration}, {"available", uiAvailable}, {"status", gameuiStatus},
        {"notice", gameuiNotice}, {"cancel", gameuiCancel}, {"hud", gameuiHud}, {"hud_poll", gameuiHudPoll}, {"prompt", gameuiPrompt},
        {"prompt_pressed", gameuiPromptPressed}, {"prompt_hide", gameuiPromptHide}, {"group", gameuiGroup}, {"group_poll", gameuiGroupPoll},
        {"group_close", gameuiGroupClose}, {"page", gameuiPage}, {"page_update", gameuiPageUpdate}, {"page_poll", gameuiPagePoll},
        {"page_close", gameuiPageClose},
        {"picture_load", pictureLoad}, {"picture_rgba", pictureRgba}, {"picture_release", pictureRelease}, {"picture_bind", pictureBind},
        {"mission_flag", gameuiMissionFlag}, {"save_get", notYet}, {"save_set", notYet}, {"game_atlas", gameuiAtlas},
        {"need_text", notYet}, {"glyph_atlas", notYetNil}, {"save_reset", notYet}, {"text_override", textSet},
        {"texture_set", textureSet}, {"texture_set_release", textureRelease}, {"phone_contact_add", notYet},
        {"phone_contact_remove", notYet}, {"phone_contact_poll", notYet}, {"text_key", textKey}, {"text_key_release", textClear},
        {"text_set", textSet}, {"text_clear", textClear}, {nullptr, nullptr}};
    addFns(L, "vise.gameui", gu);
    static const luaL_Reg phone[] = {{"app_add", phoneAppAdd}, {"app_remove", phoneAppRemove}, {"app_poll", phoneAppPoll},
        {"home_apps", phoneHomeApps}, {"unlocked_apps", phoneHomeApps}, {"home_status", notYet}, {"threads", notYet}, {"message_state", notYet}, {"selected_app", phoneSelected},
        {"open_app", notYet}, {"messages", phoneMessageList}, {"reminders", phoneReminders}, {"app_lock", notYet}, {"app_dot", phoneAppDot}, {"label_watch", notYet},
        {"label_show", notYet}, {"label_rows", notYet}, {"reminder_add", notYet}, {"message_send", notYet},
        {"feed_post", notYet}, {"wallpaper_set", notYet}, {"picture_set", notYet}, {"is_open", phoneIsOpen},
        {"screen_rect", returnNil}, {"set_screen_rect", notYet}, {"call_show", notYet}, {"call_update", notYet},
        {"call_end", notYet}, {"call_state", phoneCallState}, {"screen_state", phoneScreenState}, {"overlay_set", phoneOverlaySet},
        {"select_watch", notYet}, {"select_poll", notYet}, {"contact_add", notYet}, {"contact_remove", notYet},
        {"contact_clear", notYet}, {"contact_poll", notYetNil}, {"contact_choose", notYet}, {nullptr, nullptr}};
    lib(L, "phone", phone, "vise.gameui");
    static const luaL_Reg pause[] = {{"row_add", pauseAdd}, {"row_remove", pauseRemove}, {nullptr, nullptr}};
    lib(L, "pause", pause, "vise.gameui");
    static const luaL_Reg sets[] = {{"section_add", settingsTabAdd}, {"section_remove", settingsTabRemove}, {"row_add", settingsAdd},
                                    {"row_remove", settingsRemove}, {nullptr, nullptr}};
    lib(L, "settings", sets, "vise.gameui");
    static const luaL_Reg radio[] = {{"station_add", radioStationAdd}, {"station_remove", radioStationRemove}, {"tile_set", radioTileSet}, {nullptr, nullptr}};
    lib(L, "radio", radio, "vise.gameui");
    static const luaL_Reg map[] = {{"style_add", notYet}, {"style_remove", notYet}, {"sprite_add", notYet}, {"sprite_remove", notYet},
                                   {"sprite_swap", notYet}, {"row_add", notYet}, {"row_remove", notYet}, {nullptr, nullptr}};
    lib(L, "map", map, "vise.gameui");
    lua_setfield(L, -2, "gameui");
    static const luaL_Reg story[] = {{"run_flow", storyRun}, {"is_mission_active", storyMissionActive}, {"list_missions", storyList},
        {"flow_status", storyStatus}, {"flow_is_running", storyIsRunning}, {"flow_active_count", storyActiveCount},
        {"flow_active_node", storyActiveNode}, {"flow_refresh", storyRefresh}, {"flow_pass_node", storyPass}, {nullptr, nullptr}};
    lib(L, "story", story);
    static const luaL_Reg sub[] = {{"show", subtitleShow}, {"clear", subtitleClear}, {nullptr, nullptr}};
    lib(L, "subtitle", sub);
    static const luaL_Reg ward[] = {{"count", wardrobeCount}, {"get", wardrobeGet}, {"has", wardrobeHas}, {"add", notYetNil}, {nullptr, nullptr}};
    lib(L, "wardrobe", ward);
    lua_newtable(L);
    static const luaL_Reg anim[] = {{"hash", animHashL}, {"dict_exists", animExists}, {"request_dict", animRequest},
        {"has_dict_loaded", animLoaded}, {"release_dict", animRelease}, {"play", animPlay}, {"stop", animStop},
        {"is_playing", animPlaying}, {"list_custom", animCustom}, {nullptr, nullptr}};
    for (const luaL_Reg* f = anim; f->name; f++) lua_pushcfunction(L, f->func, f->name), lua_setfield(L, -2, f->name);
    static const luaL_Reg pose[] = {{"set", poseSet}, {"set_many", poseSetMany}, {"clear", poseClear}, {"clear_all", poseClearAll},
                                    {"is_available", poseAvailable}, {nullptr, nullptr}};
    lib(L, "pose", pose);
    static const luaL_Reg graph[] = {{"list", returnEmpty}, {"info", graphInfo}, {"has", returnFalse}, {"send_signal", returnFalse},
        {"trigger_event", returnFalse}, {"set_bool", graphSetBool}, {"set_float", graphSetFloat}, {"set_int", graphSetInt},
        {"set_hash", graphSetHash}, {"get_bool", graphGetBool}, {"get_float", graphGetFloat}, {"get_int", graphGetInt},
        {"get_hash", graphGetHash}, {"request_transition", returnFalse}, {nullptr, nullptr}};
    lib(L, "graph", graph);
    lua_newtable(L), lua_setfield(L, -2, "flags");
    lua_newtable(L), lua_setfield(L, -2, "ik_flags");
    lua_setfield(L, -2, "anim");
    static const luaL_Reg shop[] = {{"is_available", shopAvailable}, {"add_item", shopAddItem}, {"remove_item", shopRemoveItem},
                                    {"clear", shopClear}, {"observed_count", returnZero}, {"observed_collections", returnEmpty}, {nullptr, nullptr}};
    lib(L, "shop", shop);
    static const luaL_Reg weapon[] = {{"is_available", weaponAvailable}, {"catalog", weaponCatalog}, {"find", weaponFind},
        {"default_ammo", weaponDefaultAmmo}, {"ammo_catalog", weaponAmmoCatalog}, {"can_register", returnFalse}, {"register", notYet},
        {"is_registered", returnFalse}, {"registered_count", returnZero}, {"list_registered", returnEmpty}, {nullptr, nullptr}};
    lib(L, "weapon", weapon);
    static const luaL_Reg addonCars[] = {{"list", addonCarList}, {"has", addonCarHas}, {nullptr, nullptr}};
    lib(L, "vehicle_addons", addonCars);
    static const luaL_Reg spawn[] = {{"available", returnFalse}, {"is_enabled", returnFalse}, {"set_enabled", returnFalse},
        {"stats", returnNil}, {"add_rule", notYet}, {"on_ped", notYet}, {"on_vehicle", notYet}, {"on_spawn", notYet},
        {"remove", returnFalse}, {"clear", returnZero}, {nullptr, nullptr}};
    lib(L, "spawn", spawn);
    lua_setglobal(L, "vise");
    lua_pushcfunction(L, viseWait, "WAIT"), lua_setglobal(L, "WAIT");
    lua_pushcfunction(L, viseRequire, "require"), lua_setglobal(L, "require");
}
// Written in Luau: vise.time over os, and vise.perf.now_ms
const char* kPrelude = R"(
local os = os
vise.time = {
  now = function(fields) return os.time(fields) end,
  date = function(format, t) return os.date(format, t) end,
  clock = function() return os.clock() end,
  diff = function(a, b) return os.difftime(a, b) end,
}
vise.perf.now_ms = function() return os.clock() * 1000 end
)";

void* alloc(void* ud, void* ptr, size_t osize, size_t nsize) {
    auto* s = static_cast<Script*>(ud);
    if (nsize == 0) {
        free(ptr);
        s->mem -= osize;
        return nullptr;
    }
    if (nsize > osize && s->mem + (nsize - osize) > Host::kMemCap) return nullptr;
    void* p = realloc(ptr, nsize);
    if (p) s->mem = s->mem - osize + nsize;
    return p;
}
void interrupt(lua_State* L, int gc) {
    if (gc >= 0) return;
    Script& s = scriptOf(L);
    if (--s.budget < 0) luaL_error(L, "the call ran too long (an endless loop?)");  // again at each one: a pcall doesn't end it
}

}  // namespace

// ---- Host ----------------------------------------------------------------------------------------------------------

Host::~Host() { close(); }

// VISE::_SET_TEXT_LABEL "u32,str->b", _CLEAR_TEXT_LABEL "u32->b", _GET_TEXT_LABEL "u32->str"
void Host::builtinDefaults() {
    builtins_["VISE::_SET_TEXT_LABEL"] = [this](const uint64_t* c, int n, uint64_t* r, std::string* why) {
        if (n != 2 || !c[1]) return *why = "takes a label and a text", false;
        return r[0] = game_.labelSet(static_cast<uint32_t>(c[0]), reinterpret_cast<const char*>(c[1])), true;
    };
    builtins_["VISE::_CLEAR_TEXT_LABEL"] = [this](const uint64_t* c, int n, uint64_t* r, std::string* why) {
        if (n != 1) return *why = "takes a label", false;
        return game_.labelClear(static_cast<uint32_t>(c[0])), r[0] = 1, true;
    };
    builtins_["VISE::_GET_TEXT_LABEL"] = [this](const uint64_t* c, int n, uint64_t* r, std::string* why) {
        if (n != 1) return *why = "takes a label", false;
        r[0] = game_.labelGet(static_cast<uint32_t>(c[0]), &labelOut_) ? reinterpret_cast<uint64_t>(labelOut_.c_str()) : 0;
        return true;
    };
    // Time-cycle variables (ViceHook's timecycleVarSet/Clear/Get, W6). _GET gives this frame's value, so while a
    // variable is held it reads the held value, where VISE gives the game's own from under it.
    builtins_["VISE::_SET_TIMECYCLE_VAR_OVERRIDE"] = [this](const uint64_t* c, int n, uint64_t* r, std::string* why) {
        if (n != 2) return *why = "takes a variable and a value", false;
        float v;
        memcpy(&v, &c[1], 4);
        const uint32_t var = static_cast<uint32_t>(c[0]);
        r[0] = var && game_.timecycleVarSet(var, v);
        if (r[0]) held_.insert(var);
        return true;
    };
    builtins_["VISE::_CLEAR_TIMECYCLE_VAR_OVERRIDE"] = [this](const uint64_t* c, int n, uint64_t* r, std::string* why) {
        if (n != 1) return *why = "takes a variable", false;
        const uint32_t var = static_cast<uint32_t>(c[0]);
        r[0] = var && held_.erase(var) > 0;  // 0 would clear every variable, other mods' too
        if (r[0]) game_.timecycleVarClear(var);
        return true;
    };
    builtins_["VISE::_GET_TIMECYCLE_VAR"] = [this](const uint64_t* c, int n, uint64_t* r, std::string* why) {
        if (n != 1) return *why = "takes a variable", false;
        float v = NAN;
        if (!game_.timecycleVarGet(static_cast<uint32_t>(c[0]), &v)) v = NAN;
        uint64_t x = 0;
        memcpy(&x, &v, 4);
        return r[0] = x, true;
    };
}

Script* Host::find(const std::string& name) {
    for (auto& s : scripts_)
        if (s->name == name) return s.get();
    return nullptr;
}

// A script at its memory cap: any call that makes a string, a table or a thread can fail, and a Luau error outside a
// protected call ends the game. So what the host makes in a script's state goes through refSafe() or lua_cpcall.
template <class F>
struct Making { F* make; int ref; };
template <class F>
static int makeRef(lua_State* L) {
    auto* c = static_cast<Making<F>*>(lua_touserdata(L, 1));
    (*c->make)(L);
    c->ref = lua_ref(L, -1);
    return 0;
}
// A registry ref to the one value that MAKE pushes, or -1 with why.
template <class F>
static int refSafe(lua_State* L, std::string* why, F make) {
    Making<F> c{&make, -1};
    if (lua_cpcall(L, makeRef<F>, &c) == LUA_OK) return c.ref;
    *why = errorText(L);
    lua_pop(L, 1);
    return -1;
}
template <class F>
static bool pushSafe(lua_State* L, std::string* why, F make) {
    const int ref = refSafe(L, why, make);
    if (ref < 0) return false;
    lua_getref(L, ref);
    lua_unref(L, ref);
    return true;
}

bool Host::run(Script& s, lua_State* L, int nargs) {
    s.budget = kBudget;
    const uint64_t t0 = GetTickCount64();
    int st;
    {
        const lh::Running now(s.name.c_str());
        st = lua_pcall(L, nargs, 0, 0);
    }
    s.tickMs += GetTickCount64() - t0;
    uiDone();
    if (st != LUA_OK) {
        const std::string why = errorText(L);
        lua_pop(L, 1);
        fail(s, why);
        return false;
    }
    return true;
}

void Host::dropGameThings(Script& s) {
    for (int id : s.sounds) game_.soundStop(id);
    for (uint32_t id : s.labels) game_.labelClear(id);
    for (int id : s.prompts) game_.hudClear(200, id);
    for (auto& c : s.choices)
        for (int p : c.prompts) game_.hudClear(200, p);
    for (int id : s.alerts) game_.alertClose(id);
    for (auto& c : s.canvases) dropCanvas(c.first);
    for (int id : s.pauseRows) game_.pauseRowRemove(id);
    for (int id : s.settingsTabs) game_.settingsSectionRemove(id);  // with its rows
    for (auto& m : s.menus) game_.menuPageRemove(m.page);
    for (uint64_t station : s.stations) game_.radioRemove(static_cast<uint32_t>(station));
    s.stations.clear();
    const std::set<uint64_t> textures = std::move(s.textures);
    s.textures.clear();
    for (uint64_t key : textures) textureLetGo(game_, *this, key);
    if (overlay_.by == &s) overlay_ = {};
    for (uint64_t key : s.binds) game_.pictureBind(key, 0);
    for (uint64_t key : s.pictures) game_.pictureRelease(key);
    s.binds.clear(), s.pictures.clear();
    shopGiveBack(game_, s);
    poseGiveBack(game_, s, [](const Script::Bone&) { return true; });
    s.pauseRows.clear(), s.settingsTabs.clear(), s.settingsRows.clear(), s.menus.clear();
    s.sounds.clear(), s.labels.clear(), s.prompts.clear(), s.choices.clear(), s.alerts.clear(), s.canvases.clear();
}

void Host::own(Script& s, std::set<uint64_t> Script::*set, uint64_t key) {
    for (auto& other : scripts_) ((*other).*set).erase(key);
    (s.*set).insert(key);
}

Host::Overlay& Host::overlay() {
    if (overlay_.by && game_.phoneOpen() <= 0) overlay_ = {};
    return overlay_;
}

int Host::canvas(int w, int h) {
    const std::vector<uint32_t> px(static_cast<size_t>(w) * h, 0);
    if (!freeCanvases_.empty() && game_.pixels(freeCanvases_.back(), px.data(), w, h) >= 0) {
        const int id = freeCanvases_.back();
        return freeCanvases_.pop_back(), id;
    }
    return game_.pixels(-1, px.data(), w, h);
}

int Host::weight(int w) {
    w = std::clamp(w, 0, 2);
    if (w == 1) return 0;  // ViceHook's own font is the semibold one
    if (weights_[w] < 0) weights_[w] = std::max(0, game_.font("Segoe UI", w ? 700 : 400, false));
    return weights_[w];
}

void Host::dropCanvas(int id) {
    const uint32_t none = 0;
    game_.pixels(id, &none, 1, 1);
    freeCanvases_.push_back(id);
}

Ui& Host::ui() {
    if (!ui_.sized) {
        int w = 0, h = 0;
        if (game_.screen(&w, &h) && w > 0 && h > 0) ui_.w = w, ui_.h = h;
        else if (!ui_.w) ui_.w = 1280, ui_.h = 720;
        ui_.sized = true;
    }
    return ui_;
}

void Host::uiFrame(int menu) {
    ui_.sized = false;
    ui_.last.swap(ui_.boxes), ui_.boxes.clear();
    Ui& u = ui_.last.empty() ? ui_ : ui();  // finding the window's size isn't free
    float x = 0, y = 0;
    bool inside = false;
    int buttons = 0;
    const bool there = game_.mouse(&x, &y, &inside, &buttons);
    const bool down = !there || (buttons & 1);  // no mouse counts as held: the click that brings the game back isn't one
    const bool click = down && !u.down;
    u.down = down, u.press = 0;
    u.mx = static_cast<double>(x) * u.w, u.my = static_cast<double>(y) * u.h;
    if (!there || !down) u.held = false, u.slide = 0;
    if (!there) return;
    // larp's keyboard and mouse hide the cursor and pin it to the middle of the window for the camera. Nobody aims it
    // then, so a window there gets no clicks and takes none from the game. An open menu has a pointer again.
    if (!menu && game_.cursorPinned()) inside = false;
    bool block = u.held;
    if (inside)
        for (auto& b : u.last)
            if (b.r.has(u.mx, u.my)) {
                block |= b.live;
                if (click) u.press = b.id, u.held |= b.live;
            }
    if (block) game_.block(4, 0);  // VH_BLOCK_MOUSE: a click on a window isn't the game's too
}

void Host::uiDone() {
    for (; !ui_.clips.empty(); ui_.clips.pop_back()) game_.mask(nullptr, 0, 0);
    memset(ui_.colors, 0, sizeof(ui_.colors));
    ui_.pushed.clear();
    ui_.at = {};
}

void Host::fail(Script& s, const std::string& why) {
    if (!s.on) return;
    s.on = false;
    s.error = why;
    dropGameThings(s);
    s.ticks.clear(), s.timers.clear(), s.subs.clear(), s.uiFns.clear();
    for (auto it = exports_.begin(); it != exports_.end();) it = it->second.first == &s ? exports_.erase(it) : std::next(it);
    s.exports.clear();
    game_.log("Luau script " + s.name + " turned off: " + why);
    game_.notify("Luau script " + s.name + " turned off: " + why.substr(0, why.find('\n')));
}

bool Host::load(Script& s) {
    std::string text, why;
    s.stamp = fileStamp(s.path);
    s.uid = ++uids_;
    if (!readAll(s.path, &text)) return s.error = "can't read the file", false;
    if (text.size() > 256 * 1024) return s.error = "over the 256 KiB source limit", false;
    s.mem = 0;
    lua_State* L = lua_newstate(alloc, &s);
    if (!L) return s.error = "no memory for a VM", false;
    s.L = L;
    lua_callbacks(L)->userdata = &s;
    lua_callbacks(L)->interrupt = interrupt;
    luaL_openlibs(L);
    openVise(L);
    if (!s.pkg.empty()) {  // vise.mod, in package entries only (sandboxed below with the rest of vise)
        lua_getglobal(L, "vise");
        lua_createtable(L, 0, 4);
        lua_pushstring(L, s.name.c_str()), lua_setfield(L, -2, "id");
        lua_pushstring(L, s.modName.c_str()), lua_setfield(L, -2, "name");
        lua_pushstring(L, s.modVersion.c_str()), lua_setfield(L, -2, "version");
        lua_pushstring(L, s.modEntry.c_str()), lua_setfield(L, -2, "entry");
        lua_setfield(L, -2, "mod");
        lua_pop(L, 1);
    }
    lua_newtable(L), lua_setfield(L, LUA_REGISTRYINDEX, "vise.modules");
    s.budget = kBudget;
    if (!compileInto(L, kPrelude, "=prelude", &why)) return s.error = "prelude: " + why, false;
    if (lua_pcall(L, 0, 0, 0) != LUA_OK) return s.error = std::string("prelude: ") + (lua_tostring(L, -1) ? lua_tostring(L, -1) : "error"), false;
    luaL_sandbox(L);  // the libraries and vise read-only; the script's own globals in its thread
    lua_State* T = lua_newthread(L);
    lua_ref(L, -1);
    lua_pop(L, 1);
    luaL_sandboxthread(T);
    if (!compileInto(T, text, "=" + s.name + ".luau", &why)) return s.error = why, false;
    s.on = true;
    s.budget = kBudget;
    int st;
    {
        const lh::Running now(s.name.c_str());
        st = lua_pcall(T, 0, 0, 0);
    }
    uiDone();
    if (st != LUA_OK) {
        s.error = errorText(T);
        s.on = false;
        dropGameThings(s);  // what it put in before the error
        return false;
    }
    return s.on;
}

void Host::unload(Script& s, const char* reason) {
    if (s.on && s.L) {
        if (reason) {
            for (auto it = s.unloadFns.rbegin(); it != s.unloadFns.rend() && s.on; ++it) {
                lua_getref(s.L, *it);
                std::string why;
                if (pushSafe(s.L, &why, [&](lua_State* L) { lua_pushstring(L, reason); })) run(s, s.L, 1);
                else lua_pop(s.L, 1), fail(s, why);
            }
            if (!strcmp(reason, "reload") && s.on) {  // vise.hot.keep's provider: its value for the next load
                s.budget = kBudget;
                std::string json;
                const lh::Running now(s.name.c_str());
                lua_cpcall(s.L, [](lua_State* L) {
                    lua_getfield(L, LUA_REGISTRYINDEX, "vise.hot");
                    if (!lua_isnumber(L, -1)) return 0;
                    lua_getref(L, static_cast<int>(lua_tonumber(L, -1)));
                    lua_call(L, 0, 1);
                    std::string text, why;
                    if (encode(L, -1, text, 0, &why)) *static_cast<std::string*>(lua_touserdata(L, 1)) = text;
                    return 0;
                }, &json);
                if (!json.empty()) kept_[s.name] = json;
            }
            lua_settop(s.L, 0);
        }
    }
    dropGameThings(s);
    for (auto it = exports_.begin(); it != exports_.end();) it = it->second.first == &s ? exports_.erase(it) : std::next(it);
    s.on = false;
    if (s.L) lua_close(s.L);
    s.L = nullptr;
}

void Host::close(const char* reason) {
    for (auto& s : scripts_) unload(*s, reason);
    scripts_.clear();
    for (uint32_t var : held_) game_.timecycleVarClear(var);
    held_.clear();
}

// One field of a decoded JSON object at the top of L's stack: a string (or DEF when absent), or "" when it's another type.
std::string jsonString(lua_State* L, const char* key, const std::string& def, bool* bad) {
    lua_getfield(L, -1, key);
    std::string v = def;
    if (lua_isstring(L, -1) && lua_type(L, -1) == LUA_TSTRING) v = lua_tostring(L, -1);
    else if (!lua_isnil(L, -1)) *bad = true;
    lua_pop(L, 1);
    return v;
}
// VISE's rule for a package id (docs/modding-guide.md, "One-folder packages"): [A-Za-z0-9][A-Za-z0-9._-]{0,63}, not
// lib, examples, .data or .disabled, not a Windows device name, no "..", not ending in ".".
bool packageId(const std::string& id) {
    if (id.empty() || id.size() > 64 || !isalnum(static_cast<unsigned char>(id[0])) || id.back() == '.' ||
        id.find("..") != std::string::npos)
        return false;
    for (char c : id)
        if (!(isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '_' || c == '-')) return false;
    std::string low = id;
    for (char& c : low) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    const std::string stem = low.substr(0, low.find('.'));
    static const char* kNo[] = {"lib", "examples", "con", "prn", "aux", "nul"};
    for (const char* n : kNo)
        if (low == n || stem == n) return false;
    if (stem.size() == 4 && (stem.rfind("com", 0) == 0 || stem.rfind("lpt", 0) == 0) && stem[3] >= '1' && stem[3] <= '9') return false;
    return true;
}

std::vector<std::unique_ptr<Script>> Host::packages(const std::wstring& dir) {
    std::vector<std::pair<double, std::unique_ptr<Script>>> found;
    const std::wstring root = dir.substr(0, dir.find_last_of(L'\\')) + L"\\packages";
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((root + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            const std::wstring folder = fd.cFileName;
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || folder[0] == L'.') continue;  // .disabled too
            const std::wstring at = root + L"\\" + folder;
            std::string text, why;
            if (!readAll(at + L"\\vise.mod.json", &text)) continue;  // not a package
            lua_State* L = luaL_newstate();
            bool bad = false;
            double order = 0;
            auto s = std::make_unique<Script>();
            if (!L) why = "no memory";
            else if (!decode(L, text) || !lua_istable(L, -1)) why = "vise.mod.json is not a JSON object";
            else {
                const std::string schema = jsonString(L, "schema", "", &bad);
                s->name = jsonString(L, "id", "", &bad);
                s->modName = jsonString(L, "name", s->name, &bad);
                s->modVersion = jsonString(L, "version", "", &bad);
                s->modEntry = jsonString(L, "entry", "", &bad);
                lua_getfield(L, -1, "load_order");
                if (lua_isnumber(L, -1)) order = lua_tonumber(L, -1);
                lua_pop(L, 1);
                std::string e = s->modEntry;
                std::replace(e.begin(), e.end(), '/', '\\');
                if (schema != "vise.mod.v1") why = "its schema is not vise.mod.v1";
                else if (bad) why = "a field that should be text isn't";
                else if (!packageId(s->name)) why = "its id isn't one VISE takes";
                else if (wide(s->name) != folder) why = "its id isn't its folder's name";
                else if (e.size() < 6 || e.compare(e.size() - 5, 5, ".luau") || e[0] == '\\' ||
                         e.find(':') != std::string::npos || e.find("..") != std::string::npos)
                    why = "its entry isn't a .luau file in the package";
                else s->path = at + L"\\" + wide(e), s->pkg = at;
            }
            if (L) lua_close(L);
            if (!why.empty()) game_.log("Luau package " + narrow(folder) + " not loaded: " + why);
            else found.emplace_back(order, std::move(s));
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) {
        return a.first != b.first ? a.first < b.first : a.second->name < b.second->name;
    });
    std::vector<std::unique_ptr<Script>> out;
    for (auto& f : found) out.push_back(std::move(f.second));
    return out;
}

int Host::loadAll(const std::wstring& dir) {
    close(scripts_.empty() ? nullptr : "reload");
    dir_ = dir;
    std::vector<std::wstring> files;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*.luau").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) files.push_back(fd.cFileName);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    std::sort(files.begin(), files.end());
    std::vector<std::unique_ptr<Script>> todo;
    for (auto& f : files) {
        auto s = std::make_unique<Script>();
        s->name = narrow(f.substr(0, f.size() - 5));
        s->path = dir + L"\\" + f;
        todo.push_back(std::move(s));
    }
    for (auto& p : packages(dir)) todo.push_back(std::move(p));  // after the plain scripts, as VISE loads them
    int running = 0;
    for (auto& s : todo) {
        s->host = this;
        scripts_.push_back(std::move(s));
        Script& sc = *scripts_.back();
        if (load(sc)) running++;
        else game_.log("Luau script " + sc.name + " not loaded: " + sc.error);
    }
    char line[96];
    snprintf(line, sizeof(line), "Luau scripts: %d of %d running", running, static_cast<int>(scripts_.size()));
    game_.log(line);
    return running;
}

// An edit: the new version loads beside the old, which gives way only when it loaded (an edit that fails changes
// nothing). The old one's vise.on_unload("reload") and vise.hot.keep run first.
bool Host::reload(size_t i) {
    Script& old = *scripts_[i];
    auto fresh = std::make_unique<Script>();
    fresh->name = old.name, fresh->path = old.path, fresh->host = this;
    unload(old, "reload");
    const bool ok = load(*fresh);
    if (!ok) game_.log("Luau script " + fresh->name + " not reloaded: " + fresh->error);
    else game_.log("Luau script " + fresh->name + " reloaded");
    scripts_[i] = std::move(fresh);
    return ok;
}

void Host::key(int vk, bool down) {
    if (vk <= 0 || vk >= 256) return;
    down_[vk] = down;
    for (auto& s : scripts_) {
        s->down[vk] = down;
        if (down) s->pressed[vk] = true;
    }
}

void Host::event(const std::string& name, const std::string& json) {
    if (events_.size() < 1024) events_.push_back({name, json});
}

void Host::resumeTick(Script& s, Script::Tick& t, double dt) {
    int nargs = 0;
    if (!t.co) {
        std::string why;
        t.coRef = refSafe(s.L, &why, [&](lua_State* L) { t.co = lua_newthread(L); });
        if (t.coRef < 0) {
            t.co = nullptr;
            return fail(s, why);
        }
        lua_getref(t.co, t.fn);
        lua_pushnumber(t.co, dt);
        nargs = 1;
    }
    s.budget = kBudget;
    const uint64_t t0 = GetTickCount64();
    int st;
    {
        const lh::Running now(s.name.c_str());
        st = lua_resume(t.co, nullptr, nargs);
    }
    s.tickMs += GetTickCount64() - t0;
    uiDone();
    if (st == LUA_YIELD) {
        const double ms = lua_gettop(t.co) > 0 ? lua_tonumber(t.co, -1) : 0;
        lua_settop(t.co, 0);
        t.due = game_.ticks() + static_cast<uint64_t>(ms);
        return;
    }
    if (st != LUA_OK) {
        const std::string why = errorText(t.co);
        lua_unref(s.L, t.coRef), t.co = nullptr;
        return fail(s, why);
    }
    lua_unref(s.L, t.coRef);
    t.co = nullptr;
}

// What the player used on the scripts' pages in ViceMenu, for vise.menu.poll_cmd. A click names an item by its place, so this runs
// before a script can change its page: at the start of a frame and in menuSync.
void Host::takeMenuClicks() {
    std::vector<lh::MenuClick> clicks;
    game_.menuClicks(&clicks);
    for (auto& c : clicks)
        for (auto& sp : scripts_)
            for (auto& m : sp->menus) {
                if (m.page != c.page || c.item < 0 || c.item >= static_cast<int>(m.items.size())) continue;
                auto& it = m.items[static_cast<size_t>(c.item)];
                if (it.toggle) it.value = c.value != 0;
                if (!menuSession_) menuSession_ = std::max<uint64_t>(game_.ticks(), 1);
                sp->clickMenu = m.id, sp->clickItem = it.id;
                sp->menuClick = "{\"session\":\"" + std::to_string(menuSession_) + "\",\"seq\":" + std::to_string(++menuSeq_) + ",\"menu_id\":\"" + m.id +
                                "\",\"item_id\":\"" + it.id + "\",\"type\":\"" + (it.toggle ? "toggle" : "action") + "\",\"value\":" +
                                (it.toggle && it.value ? "true}" : "false}");
            }
}
void Host::frame() {
    lh::Running::name = nullptr;  // as in menu/luahost.cpp: a fault that ViceHook caught can leave one behind
    const uint64_t now = game_.ticks();
    const double dt = lastFrame_ ? (now - lastFrame_) / 1000.0 : 0;
    lastFrame_ = now;
    takeMenuClicks();
    const int menu = game_.inputOwnerTop();
    uiFrame(menu);
    overlay();  // a phone closed and opened again between a script's looks has none
    if (now - watchedAt_ >= 500) {  // edited files reload, one script at a time
        watchedAt_ = now;
        for (size_t i = 0; i < scripts_.size(); i++)
            if (fileStamp(scripts_[i]->path) != scripts_[i]->stamp && fileStamp(scripts_[i]->path)) reload(i);
    }
    std::vector<std::pair<std::string, std::string>> evs;
    evs.swap(events_);
    for (auto& [name, json] : evs)
        for (auto& sp : scripts_) {
            Script& s = *sp;
            for (size_t k = 0; s.on && k < s.subs.size(); k++)
                if (s.subs[k].name == name) {
                    lua_getref(s.L, s.subs[k].fn);
                    std::string why;
                    if (pushSafe(s.L, &why, [&](lua_State* L) { if (!decode(L, json)) lua_pushnil(L); })) run(s, s.L, 1);
                    else lua_pop(s.L, 1), fail(s, why);
                }
        }
    std::vector<std::pair<int, int>> picks;  // rows picked in Settings
    game_.settingsRowFires(&picks);
    for (auto& [uid, id] : picks)
        for (auto& sp : scripts_) {
            Script& s = *sp;
            if (!s.on || s.uid != uid) continue;
            for (auto& row : s.settingsRows)
                if (row.id == id) {
                    row.value = !row.value;
                    if (row.fn) lua_getref(s.L, row.fn), lua_pushboolean(s.L, row.value), run(s, s.L, 1);
                    break;  // the call may have changed the list
                }
        }
    for (auto& sp : scripts_)
        if (sp->on && !sp->bones.empty()) poseGiveBack(game_, *sp, [&](const Script::Bone& o) { return o.until && now >= o.until; });
    for (auto& sp : scripts_) {
        Script& s = *sp;
        const int newer = s.nextId;  // a timer one of these starts is for the next frame
        for (size_t k = 0; s.on && k < s.timers.size(); k++) {
            if (s.timers[k].due > now || s.timers[k].id >= newer) continue;
            const int fn = s.timers[k].fn;
            const bool once = !s.timers[k].every;
            if (!once) s.timers[k].due = now + s.timers[k].every;
            else s.timers.erase(s.timers.begin() + static_cast<long>(k--));
            lua_getref(s.L, fn);
            if (once) lua_unref(s.L, fn);
            run(s, s.L, 0);
        }
        for (size_t k = 0; s.on && k < s.ticks.size(); k++)
            if (!s.ticks[k].co || now >= s.ticks[k].due) resumeTick(s, s.ticks[k], dt);
        for (size_t k = 0; s.on && k < s.uiFns.size(); k++) {
            const Script::UiFn f = s.uiFns[k];
            if (f.menu && !menu) continue;
            ui_.beside = f.menu;
            lua_getref(s.L, f.fn);
            run(s, s.L, 0);
            ui_.beside = false;
        }
        memset(s.pressed, 0, sizeof(s.pressed));
    }
}

}  // namespace lu

const char* vicehookRunningMod() { return lh::Running::name; }
