// ViceMenu's update check for plugins (B34): which plugins can be checked, and what GitHub's answer says. A plugin's
// manifest (MyPlugin.manifest.ini beside MyPlugin.asi, B33) names its release:
//   [plugin]
//   version = 1.2.0          the version this file is
//   github = owner/repo      where its releases are
//   asset = MyPlugin-        the start of the release file's name (the first file that starts so, not a .sha256)
// The answer of GET /repos/OWNER/REPO/releases/latest gives the latest tag and each file's SHA-256 ("digest"), which the
// Updates page shows, so the file can be checked before it is installed. No file is downloaded here.
#pragma once
#include <windows.h>

#include <string>
#include <vector>

namespace vm {

// "v1.2.3" or "1.2.3" as 0x010203; -1 when it isn't one
inline int versionOf(const std::string& s) {
    unsigned a = 0, b = 0, c = 0;
    const char* p = s.c_str() + (!s.empty() && (s[0] == 'v' || s[0] == 'V') ? 1 : 0);
    if (sscanf_s(p, "%u.%u.%u", &a, &b, &c) != 3 || a > 255 || b > 255 || c > 255) return -1;
    return static_cast<int>(a << 16 | b << 8 | c);
}

struct Release {
    std::string tag;
    int version = -1;
    std::vector<std::pair<std::string, std::string>> files;  // name, SHA-256 (64 hex digits; "" when GitHub gave none)
};

// A JSON string's value after "KEY": from AT; "" when there is none
inline std::string jsonString(const std::string& body, const char* key, size_t at, size_t* end = nullptr) {
    const std::string k = std::string("\"") + key + "\"";
    size_t p = body.find(k, at);
    if (p == std::string::npos) return "";
    p = body.find(':', p + k.size());
    if (p == std::string::npos) return "";
    p = body.find_first_not_of(" \t\r\n", p + 1);
    if (p == std::string::npos || body[p] != '"') return "";
    const size_t q = body.find('"', p + 1);
    if (q == std::string::npos) return "";
    if (end) *end = q + 1;
    return body.substr(p + 1, q - p - 1);
}

// GitHub's latest-release answer: its tag, and in "assets" each file's name and digest ("sha256:..."), in order
inline Release parseRelease(const std::string& body) {
    Release r;
    r.tag = jsonString(body, "tag_name", 0);
    r.version = versionOf(r.tag);
    size_t at = body.find("\"assets\"");
    if (at == std::string::npos) return r;
    for (;;) {
        size_t end = 0;
        const size_t nameAt = body.find("\"name\"", at);
        if (nameAt == std::string::npos) break;
        const std::string name = jsonString(body, "name", nameAt, &end);
        if (end == 0) break;
        const size_t next = body.find("\"name\"", end);
        const size_t digestAt = body.find("\"digest\"", end);
        std::string sha;
        if (digestAt != std::string::npos && (next == std::string::npos || digestAt < next)) {
            const std::string d = jsonString(body, "digest", digestAt);
            if (d.rfind("sha256:", 0) == 0 && d.size() == 7 + 64) sha = d.substr(7);
        }
        r.files.push_back({name, sha});
        at = end;
    }
    return r;
}

struct PluginRelease {
    std::string file;     // MyPlugin.asi
    std::string version;  // its manifest's
    std::string github;   // owner/repo
    std::string asset;    // the start of its release file's name
};

// The plugins in DIR whose manifest names a version and a GitHub repo (owner/repo, letters, digits, - _ . only)
inline std::vector<PluginRelease> pluginReleases(const std::wstring& dir) {
    std::vector<PluginRelease> out;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*.manifest.ini").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        const std::wstring ini = dir + L"\\" + fd.cFileName;
        std::wstring asi = fd.cFileName;
        asi = asi.substr(0, asi.size() - wcslen(L".manifest.ini")) + L".asi";
        if (GetFileAttributesW((dir + L"\\" + asi).c_str()) == INVALID_FILE_ATTRIBUTES) continue;
        auto get = [&](const wchar_t* key) {
            wchar_t w[512] = L"";
            GetPrivateProfileStringW(L"plugin", key, L"", w, 512, ini.c_str());
            char u[1024] = "";
            WideCharToMultiByte(CP_UTF8, 0, w, -1, u, sizeof(u), nullptr, nullptr);
            return std::string(u);
        };
        PluginRelease p;
        char a[MAX_PATH] = "";
        WideCharToMultiByte(CP_UTF8, 0, asi.c_str(), -1, a, sizeof(a), nullptr, nullptr);
        p.file = a, p.version = get(L"version"), p.github = get(L"github"), p.asset = get(L"asset");
        const size_t slash = p.github.find('/');
        bool ok = versionOf(p.version) >= 0 && slash != std::string::npos && slash > 0 && slash + 1 < p.github.size() &&
                  p.github.find('/', slash + 1) == std::string::npos;
        for (char c : p.github) ok = ok && (isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || c == '.' || c == '/');
        if (ok) out.push_back(p);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return out;
}

// The release file for PLUGIN: the first whose name starts with its asset and isn't a .sha256; null for none
inline const std::pair<std::string, std::string>* releaseFile(const Release& r, const std::string& asset) {
    for (const auto& f : r.files) {
        const bool sum = f.first.size() > 7 && f.first.compare(f.first.size() - 7, 7, ".sha256") == 0;
        if (!sum && f.first.rfind(asset, 0) == 0) return &f;
    }
    return nullptr;
}

}  // namespace vm
