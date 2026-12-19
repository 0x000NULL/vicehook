// catalogGet: the game's catalogues as JSON, with keys that stay the same across runs and builds (docs/PLUGINS.md).
// vicerpf (0.7.0 or newer) reads them from the player's own game files once per game build, with `vicerpf catalog
// export`, into %LOCALAPPDATA%\ViceHook\cache\catalog\<build>; ViceHook keeps them in memory from then on. Each name is
// read from the game's own text, in the language the game shows, when the entry has a text label; vicerpf's name
// (English) stays when the game has no text for it, and parts have none.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"
#include "gamepictures.h"
#include "minijson.h"

#include <windows.h>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {
const char* const kKinds[] = {"weapon", "vehicle", "ped", "clothing", "kit", "part", "paint", "shopitem"};

struct Entry {
    std::string key, id, label, name, slot;
};
std::mutex g_lock;
int g_state;  // 0 not asked, 1 making, 2 ready, -1 failed
std::string g_error;
std::map<std::string, std::vector<Entry>> g_kinds;

bool knownKind(const char* k) {
    for (const char* x : kKinds)
        if (k && !strcmp(k, x)) return true;
    return false;
}

bool readText(const std::wstring& path, std::string* out) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"rb") || !f) return false;
    out->clear();
    char buf[65536];
    for (size_t n; (n = fread(buf, 1, sizeof(buf), f)) > 0;) out->append(buf, n);
    fclose(f);
    return !out->empty();
}

// One kind's file: a JSON array of {"kind","key","id","label","name"[,"slot"]}. False when it isn't one.
bool parseKind(const std::string& text, std::vector<Entry>* out) {
    minijson::Json j;
    if (!minijson::Parser(text.data(), text.size()).value(j) || j.kind != minijson::Json::Arr) return false;
    out->clear();
    for (auto& o : j.arr) {
        if (o.kind != minijson::Json::Obj || o["key"].kind != minijson::Json::Str) return false;
        out->push_back({o["key"].str, o["id"].str, o["label"].str, o["name"].str, o["slot"].str});
    }
    return true;
}

void make() {
    auto fail = [](const std::string& why) {
        vhLog("catalogGet: %s", why.c_str());
        std::lock_guard<std::mutex> g(g_lock);
        g_error = why, g_state = -1;
    };
    std::wstring dir = gamepic::env(L"LOCALAPPDATA");
    dir = (dir.empty() ? vhDir() : dir + L"\\ViceHook") + L"\\cache\\catalog\\" + std::to_wstring(getGameVersion());
    for (size_t at = dir.find(L'\\', 3); at != std::wstring::npos; at = dir.find(L'\\', at + 1)) CreateDirectoryW(dir.substr(0, at).c_str(), nullptr);
    CreateDirectoryW(dir.c_str(), nullptr);
    std::map<std::string, std::vector<Entry>> kinds;
    auto loadAll = [&]() {
        for (const char* k : kKinds) {
            std::string text;
            std::vector<Entry> v;
            if (!readText(dir + L"\\" + std::wstring(k, k + strlen(k)) + L".json", &text) || !parseKind(text, &v)) return false;
            kinds[k] = std::move(v);
        }
        return true;
    };
    if (!loadAll()) {  // not made yet for this build (or a file broken): vicerpf makes them all again
        std::string out;
        std::wstring game;
        vicerpfRunNow({}, &out, &game);  // only finds the game
        if (game.empty()) return fail("the game's folder wasn't found (ViceHook.ini [vicerpf] game=)");
        const int code = vicerpfRunNow({L"catalog", L"export", game, L"-o", dir}, &out, &game);
        while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
        if (code != 0) {
            // an older vicerpf doesn't know the command at all
            const bool old = out.find("unrecognized subcommand") != std::string::npos || out.find("invalid value 'export'") != std::string::npos;
            return fail(std::string("vicerpf couldn't write the catalogues") + (old ? " (it needs vicerpf 0.7.0 or newer)" : "") +
                        (out.empty() ? std::string() : ": " + out.substr(out.size() > 300 ? out.size() - 300 : 0)));
        }
        kinds.clear();
        if (!loadAll()) return fail("vicerpf's catalogue files didn't read");
    }
    size_t total = 0;
    for (auto& [k, v] : kinds) total += v.size();
    vhLog("catalogGet: %zu entries in %zu kinds, from %ls", total, kinds.size(), dir.c_str());
    std::lock_guard<std::mutex> g(g_lock);
    g_kinds = std::move(kinds), g_state = 2;
}

void esc(std::string& o, const std::string& s) {
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') o += '\\', o += static_cast<char>(c);
        else if (c < 0x20) {
            char b[8];
            snprintf(b, sizeof(b), "\\u%04x", c);
            o += b;
        } else o += static_cast<char>(c);
    }
}
}  // namespace

// The JSON array of KIND's entries: its length in bytes (without the 0), written into OUT when CAP holds it and the 0;
// 0 while vicerpf makes the files (the first call starts it); -1 for an unknown kind or when making them failed
// (catalogGetError says why).
VH_API int catalogGet(const char* kind, char* out, int cap) {
    if (!knownKind(kind)) return -1;
    std::vector<Entry> v;
    {
        std::lock_guard<std::mutex> g(g_lock);
        if (g_state == 0) {
            g_state = 1;
            std::thread(make).detach();
        }
        if (g_state != 2) return g_state == -1 ? -1 : 0;
        v = g_kinds[kind];
    }
    std::string o = "[";
    char name[512];
    for (size_t i = 0; i < v.size(); i++) {
        const Entry& e = v[i];
        // the game's own text for the label, in its current language
        std::string nm = e.name;
        if (!e.label.empty() && strcmp(kind, "part") && strcmp(kind, "paint")) {
            const uint32_t label = static_cast<uint32_t>(strtoul(e.label.c_str(), nullptr, 16));
            if (label && textLabelGet(label, name, sizeof(name)) > 0) nm = name;
        }
        o += i ? ",{\"kind\":\"" : "{\"kind\":\"";
        o += kind;
        o += "\",\"key\":\"", esc(o, e.key), o += "\",\"id\":\"", esc(o, e.id), o += "\",\"label\":\"", esc(o, e.label);
        o += "\",\"name\":\"", esc(o, nm), o += "\"";
        if (!e.slot.empty()) o += ",\"slot\":\"", esc(o, e.slot), o += "\"";
        o += "}";
    }
    o += "]";
    if (o.size() > 0x7FFFFFF0) return -1;
    if (out && cap > static_cast<int>(o.size())) memcpy(out, o.c_str(), o.size() + 1);
    return static_cast<int>(o.size());
}

VH_API int catalogGetError(char* out, int cap) {
    std::lock_guard<std::mutex> g(g_lock);
    if (g_state != -1 || !out || cap <= 0) return g_state == -1 ? static_cast<int>(g_error.size()) : 0;
    snprintf(out, cap, "%s", g_error.c_str());
    return static_cast<int>(g_error.size());
}
