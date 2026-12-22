// ViceMenu's Mods page: what it checks before it installs a zip, and the version answers it reads. Pure helpers, so
// tests/settingstest.cpp checks them without the game. The rules match installer/install.ps1's (docs/PACKAGE.md).
#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace vm {

// A JSON object's string field KEY, or "" (a flat object such as vicemod.json; \" and \\ undone, other escapes kept).
inline std::string jsonField(const std::string& text, const std::string& key) {
    const std::string k = "\"" + key + "\"";
    for (size_t at = text.find(k); at != std::string::npos; at = text.find(k, at + 1)) {
        size_t p = at + k.size();
        while (p < text.size() && isspace(static_cast<unsigned char>(text[p]))) p++;
        if (p >= text.size() || text[p] != ':') continue;
        p++;
        while (p < text.size() && isspace(static_cast<unsigned char>(text[p]))) p++;
        if (p >= text.size() || text[p] != '"') return "";
        std::string out;
        for (p++; p < text.size() && text[p] != '"'; p++) {
            if (text[p] == '\\' && p + 1 < text.size() && (text[p + 1] == '"' || text[p + 1] == '\\')) p++;
            out += text[p];
        }
        return out;
    }
    return "";
}

// The first a.b.c in S ("v1.2.0", "garage-1.2.0") as 0xAABBCC, or 0 when there is none.
inline uint32_t versionIn(const std::string& s) {
    for (size_t i = 0; i < s.size(); i++) {
        unsigned a, b, c;
        int used = 0;
        if (isdigit(static_cast<unsigned char>(s[i])) && (i == 0 || !isdigit(static_cast<unsigned char>(s[i - 1]))) &&
            sscanf_s(s.c_str() + i, "%u.%u.%u%n", &a, &b, &c, &used) == 3 && a < 256 && b < 256 && c < 256)
            return (a << 16) | (b << 8) | c;
    }
    return 0;
}

inline bool plainId(const std::string& id) {
    if (id.empty() || id.size() > 64) return false;
    for (char c : id)
        if (!isalnum(static_cast<unsigned char>(c)) && c != '-' && c != '_') return false;
    return true;
}

// One part of a path in a zip: true when Windows keeps the name as it is written. Get-BadName in installer/install.ps1
// and Test-PartName in tools/vh.ps1 are the same rule.
inline bool plainPart(const std::string& s) {
    if (s.empty() || s.back() == '.' || s.back() == ' ') return false;  // "." and ".." too
    for (char c : s)
        if (static_cast<unsigned char>(c) < 0x20 || strchr("\\:*?\"<>|", c)) return false;
    std::string stem = s.substr(0, s.find('.'));
    const std::string ext = stem.size() == s.size() ? "" : s.substr(stem.size() + 1);
    const size_t tilde = stem.find('~');  // a short name, ABCDEF~1.EXT: up to 6 characters, however many bytes each takes
    if (tilde != std::string::npos && tilde > 0 && tilde + 1 < stem.size() && stem.size() - tilde <= 7 &&
        stem.find_first_not_of("0123456789", tilde + 1) == std::string::npos && ext.find('.') == std::string::npos) {
        auto chars = [](const std::string& t) {
            return std::count_if(t.begin(), t.end(), [](char c) { return (c & 0xC0) != 0x80; });
        };
        if (chars(stem.substr(0, tilde)) <= 6 && chars(ext) <= 3) return false;
    }
    while (!stem.empty() && stem.back() == ' ') stem.pop_back();  // names Windows keeps for devices
    for (const char* dev : {"con", "prn", "aux", "nul", "conin$", "conout$"})
        if (_stricmp(stem.c_str(), dev) == 0) return false;
    if (_strnicmp(stem.c_str(), "com", 3) == 0 || _strnicmp(stem.c_str(), "lpt", 3) == 0) {
        const std::string n = stem.substr(3);
        if ((n.size() == 1 && isdigit(static_cast<unsigned char>(n[0]))) || n == "\xC2\xB9" || n == "\xC2\xB2" || n == "\xC2\xB3")
            return false;
    }
    return true;
}

// FILE is an .asi or .dll a package may have in asi/: not a file of ViceHook's or a loader's. $NotInPackage in
// installer/install.ps1 and tools/vh.ps1, and tools/vicemod.ps1, have the same list.
inline bool pluginFile(const std::string& file) {
    const std::string ext = file.size() < 4 ? "" : file.substr(file.size() - 4);
    if (_stricmp(ext.c_str(), ".asi") != 0 && _stricmp(ext.c_str(), ".dll") != 0) return false;
    for (const char* never : {
            "ViceHook.dll", "ViceMenu.asi", "ViceLua.asi", "ViceLuau.asi", "ViceModSdk.asi", "ViceJS.asi",
            "vicerpf_mods.dll", "xinput1_1.dll", "xinput1_2.dll", "xinput1_3.dll", "xinput1_4.dll",
            "xinput9_1_0.dll", "version.dll", "winmm.dll", "dinput8.dll", "dxgi.dll", "dsound.dll", "winhttp.dll",
            "wininet.dll", "d3d9.dll", "d3d10.dll", "d3d11.dll", "d3d12.dll", "bink2w64.dll"})
        if (_stricmp(file.c_str(), never) == 0) return false;
    return true;
}

// True when BYTES start as a zip file does.
inline bool zipStart(const std::string& bytes) { return bytes.compare(0, 4, "PK\x03\x04") == 0; }

// What a zip would put in the mods folder, from its entry names (as tar -tf lists them, '/' between parts; folders end
// in '/') and, for a mod package, its vicemod.json. OK false with WHY when ViceMenu won't install it.
struct ZipPlan {
    bool ok = false;
    std::string why, id, name, version;
    bool package = false, scripts = false, data = false;
    std::vector<std::string> asi;  // file names under asi/
};

inline ZipPlan planZip(const std::vector<std::string>& entries, const std::string& vicemodJson) {
    ZipPlan p;
    std::vector<std::string> names;
    for (auto& e : entries) {
        const bool folder = !e.empty() && e.back() == '/';
        const std::string path = folder ? e.substr(0, e.size() - 1) : e;
        for (size_t a = 0; a <= path.size();) {
            const size_t b = std::min(path.find('/', a), path.size());
            if (!plainPart(path.substr(a, b - a))) {
                p.why = "a file name that doesn't belong in a mod: ";
                for (char c : e) p.why += static_cast<unsigned char>(c) < 0x20 ? '?' : c;
                return p;
            }
            a = b + 1;
        }
        if (!folder) names.push_back(e);
    }
    auto has = [&](const std::string& n) { return std::find(names.begin(), names.end(), n) != names.end(); };
    if (has("vicemod.json")) {
        p.package = true;
        p.id = jsonField(vicemodJson, "id"), p.name = jsonField(vicemodJson, "name"), p.version = jsonField(vicemodJson, "version");
        if (!plainId(p.id) || p.name.empty() || p.version.empty()) {
            p.why = "vicemod.json needs an id (letters, digits, - and _), a name and a version";
            return p;
        }
        const std::string sp = "scripts/" + p.id + "/";
        for (auto& n : names) {
            if (n == "vicemod.json") continue;
            if (n.rfind("asi/", 0) == 0 && n.find('/', 4) == std::string::npos) {
                const std::string f = n.substr(4);
                if (!pluginFile(f)) {
                    p.why = "asi/" + f + " doesn't belong in a package: only a mod's own .asi and .dll files go there";
                    return p;
                }
                p.asi.push_back(f);
            } else if (n.rfind(sp, 0) == 0) {
                p.scripts = true;
            } else if (n.rfind("data/", 0) == 0) {
                p.data = true;
            } else {
                p.why = n + " is outside asi/, " + sp + " and data/";
                return p;
            }
        }
        if (p.scripts && !has(sp + "main.lua")) return p.why = sp + " has no main.lua", p;
        if (!p.scripts && p.asi.empty() && !p.data) return p.why = "the package has nothing in asi/, " + sp + " or data/", p;
    } else {
        for (auto& n : names) {
            const size_t slash = n.find('/', 8);
            const std::string id = n.rfind("scripts/", 0) == 0 && slash != std::string::npos ? n.substr(8, slash - 8) : "";
            if (!plainId(id) || (!p.id.empty() && id != p.id)) {
                p.why = "not a Lua mod zip (every file under scripts/<id>/) nor a mod package (vicemod.json on top)";
                return p;
            }
            p.id = id;
        }
        if (p.id.empty() || !has("scripts/" + p.id + "/main.lua")) {
            p.why = "not a Lua mod zip (scripts/<id>/main.lua) nor a mod package (vicemod.json on top)";
            return p;
        }
        p.scripts = true;
        p.name = p.id;
    }
    p.ok = true;
    return p;
}

}  // namespace vm
