// The game's font glyphs and button icons as one picture with their places (gameAtlas, docs/PLUGINS.md). The first
// call starts it on a thread of its own: rpfread.h reads the two Scaleform movies out of the player's data.rpf,
// gameatlas.h draws them, and the picture becomes a texture (createTextureFromPixels). When a movie can't be read that
// way, vicerpf.exe copies it out into %LOCALAPPDATA%\ViceHook\cache\gameatlas; the log says which it was. The atlas
// stays for the session; plugin reloads keep it, as it changes nothing in the game.
// gameAtlasAt makes more of them, each at its own size and of all the fonts or one alone (W16): each movie is read once,
// the first time an atlas needs it, and each atlas is drawn on a thread of its own the first time it is asked for.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"
#include "gameatlas.h"
#include "gamepictures.h"
#include "rpfread.h"

#include <windows.h>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr float kEm = 32.f;  // the default atlas' glyphs, pixels to the em
// The two movies by their entries' hashes, so no name list is needed (a plain install has none): data.rpf's
// data/ui/scaleform/scaleform_fontlib.rpf holds gfxfontlib_efigs.gfx, and scaleform_platform_xbsx.rpf input_icons.gfx.
// The icons are only needed for an atlas that has them, so a font works without that movie.
struct Movie {
    uint64_t rpf, file;
    const char* name;
    bool tried = false;
    std::string error;
    std::vector<uint8_t> bytes;
};
Movie g_movies[2] = {{0x3684a0e01062e673, 0x59491bd4a284bc97, "gfxfontlib_efigs.gfx"}, {0x0da2a1bf8b5ab21e, 0x12b1b22302df9d6f, "input_icons.gfx"}};

// One atlas: of every font and the icons (font empty) or of one font alone, at EM pixels to the em.
struct Entry {
    std::string font;  // as asked, lower case
    float em = 0;
    float spread = 0;           // over 0: a distance field atlas (gameAtlasSdf)
    std::atomic<int> state{0};  // 0 being made, 1 ready, -1 failed
    gameatlas::Atlas atlas;     // places only once ready: the pixels go to the texture
    int texture = -1;
    std::string error;
};
std::mutex g_lock;                          // guards the list and each entry's fields once its state is 1 or -1
std::deque<std::unique_ptr<Entry>> g_entries;
std::mutex g_movieLock;                     // each movie is read once

bool readFile(const std::wstring& path, std::vector<uint8_t>& out) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"rb") || !f) return false;
    out.clear();
    uint8_t buf[65536];
    for (size_t n; (n = fread(buf, 1, sizeof(buf), f)) > 0;) out.insert(out.end(), buf, buf + n);
    fclose(f);
    return !out.empty();
}

rpfread::Source source(HANDLE f) {
    LARGE_INTEGER size{};
    if (f != INVALID_HANDLE_VALUE) GetFileSizeEx(f, &size);
    return {static_cast<uint64_t>(size.QuadPart), [f](uint64_t at, void* out, size_t n) {
                OVERLAPPED o{};
                o.Offset = static_cast<DWORD>(at), o.OffsetHigh = static_cast<DWORD>(at >> 32);
                DWORD got = 0;
                return ReadFile(f, out, static_cast<DWORD>(n), &got, &o) && got == n;
            }};
}

// Movie M straight from the files in the folder GAME.
bool readMovie(const std::wstring& game, const Movie& m, std::vector<uint8_t>& out, std::string& why) {
    auto open = [&](const wchar_t* name) {
        return CreateFileW((game + name).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    };
    const HANDLE exe = open(L"\\game_scarlett_master.exe"), rpf = open(L"\\data.rpf");
    bool ok = false;
    try {
        rpfread::Keys keys;
        ok = rpfread::readKeys(source(exe), keys, &why) && rpfread::readNested(source(rpf), keys, m.rpf, m.file, out, &why);
        if (ok && !gameatlas::wholeMovie(out)) ok = false, why = "what came out isn't a whole movie";
    } catch (const std::bad_alloc&) {
        why = "out of memory";
    }
    if (exe != INVALID_HANDLE_VALUE) CloseHandle(exe);
    if (rpf != INVALID_HANDLE_VALUE) CloseHandle(rpf);
    if (!ok) out.clear();
    return ok;
}

// Movie M copied out of the folder GAME by vicerpf.exe, for a game file readMovie can't read.
bool copyMovie(const std::wstring& game, const Movie& m, std::vector<uint8_t>& bytes, std::string& out) {
    std::wstring dir = gamepic::env(L"LOCALAPPDATA");
    dir = (dir.empty() ? vhDir() : dir + L"\\ViceHook") + L"\\cache\\gameatlas";
    for (size_t at = dir.find(L'\\', 3); at != std::wstring::npos; at = dir.find(L'\\', at + 1))
        CreateDirectoryW(dir.substr(0, at).c_str(), nullptr);
    CreateDirectoryW(dir.c_str(), nullptr);
    const std::wstring noNames = dir + L"\\no-names.txt";  // an empty list: entries keep their hashes as names
    if (FILE* f = nullptr; !_wfopen_s(&f, noNames.c_str(), L"wb") && f) fclose(f);
    wchar_t rpf[40], file[40];
    swprintf_s(rpf, L"%016llx.rpf", static_cast<unsigned long long>(m.rpf));
    swprintf_s(file, L"%016llx.gfx", static_cast<unsigned long long>(m.file));
    const std::wstring copy = dir + L"\\data.rpf\\" + rpf + L"\\" + file;
    DeleteFileW(copy.c_str());  // one from before a game update: vicerpf 0.16.0 stops at a file with other contents
    std::wstring found;
    const int code = vicerpfRunNow({L"extract", game + L"\\data.rpf/" + rpf, L"-p", file, L"-o", dir, L"--names", noNames}, &out, &found);
    if (code == 0 && readFile(copy, bytes)) return true;
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
    if (out.size() > 300) out.erase(0, out.size() - 300);
    return false;
}

// Gets movie I the first time it is needed; "" or why it isn't there.
std::string loadMovie(int i) {
    Movie& m = g_movies[i];
    std::lock_guard<std::mutex> g(g_movieLock);
    if (m.tried) return m.error;
    m.tried = true;
    std::string why, out;
    std::wstring game;
    vicerpfRunNow({}, &out, &game);  // only finds the game
    if (game.empty()) return m.error = "the game's folder wasn't found (ViceHook.ini [vicerpf] game=)";
    if (readMovie(game, m, m.bytes, why))
        vhLog("gameAtlas: read %s from the game's files", m.name);
    else if (copyMovie(game, m, m.bytes, out))
        vhLog("gameAtlas: vicerpf.exe copied out %s, as ViceHook couldn't read it: %s", m.name, why.c_str());
    else
        m.error = std::string("couldn't read ") + m.name + " from the game's files: " + why + "; vicerpf couldn't copy it out" +
                  (out.empty() ? "" : ": " + out);
    return m.error;
}

void make(Entry* e) {
    auto fail = [&](const std::string& why) {
        vhLog("gameAtlas%s: %s", e->font.empty() && e->em == kEm ? "" : "At", why.c_str());
        std::lock_guard<std::mutex> g(g_lock);
        e->error = why;
        e->state = -1;
    };
    std::string why = loadMovie(0);
    if (why.empty() && e->font.empty() && e->spread <= 0) why = loadMovie(1);
    if (!why.empty()) return fail(why);
    gameatlas::Atlas a;
    if (!gameatlas::build(g_movies[0].bytes, g_movies[1].bytes, e->em, e->em / kEm, a, &why, e->font.empty() ? nullptr : e->font.c_str(), e->spread))
        return fail(why);
    const int tex = createTextureFromPixels(a.px.data(), a.w, a.h);
    if (tex < 0) return fail("the picture couldn't be made a texture");
    size_t glyphs = 0;
    for (const auto& f : a.fonts) glyphs += f.glyphs.size();
    vhLog("gameAtlas: %s at %.0f px%s: %d x %d, %zu fonts, %zu glyphs, %zu icons (texture %d)", e->font.empty() ? "every font" : e->font.c_str(),
          e->em, e->spread > 0 ? " as a distance field" : "", a.w, a.h, a.fonts.size(), glyphs, a.icons.size(), tex);
    a.px.clear();
    a.px.shrink_to_fit();
    std::lock_guard<std::mutex> g(g_lock);
    e->atlas = std::move(a);
    e->texture = tex;
    e->state = 1;
}

// The atlas for FONT (null or "": every font) at EM, made on first ask; null for an EM out of range.
Entry* entry(const char* font, float em, float spread = 0) {
    if (!(em >= 8.f && em <= 512.f)) return nullptr;
    std::string key = font ? font : "";
    for (char& c : key) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    std::lock_guard<std::mutex> g(g_lock);
    for (auto& e : g_entries)
        if (e->font == key && e->em == em && e->spread == spread) return e.get();
    g_entries.push_back(std::make_unique<Entry>());
    Entry* e = g_entries.back().get();
    e->font = key, e->em = em, e->spread = spread;
    std::thread(make, e).detach();
    return e;
}
Entry* defaultEntry() { return entry(nullptr, kEm); }
// The distance field atlases: every font at 32 px to the em with a 4 px reach, or one font alone at 48 with 6.
Entry* sdfEntry(const char* font) { return font && *font ? entry(font, 48.f, 6.f) : entry(nullptr, 32.f, 4.f); }

bool copyName(const std::string& s, char* out, int cap) {
    if (!out || cap <= 0) return false;
    const size_t n = std::min(s.size(), static_cast<size_t>(cap - 1));
    std::memcpy(out, s.data(), n);
    out[n] = 0;
    return true;
}
void toPlace(const gameatlas::Place& p, VhAtlasPlace* out) {
    if (out) *out = VhAtlasPlace{p.x, p.y, p.w, p.h, p.originX, p.originY, p.advance};
}
int stateOf(Entry* e, int* texture, int* width, int* height, float* em) {
    if (!e) return -1;
    if (e->state != 1) return e->state == -1 ? -1 : 0;
    std::lock_guard<std::mutex> g(g_lock);
    if (texture) *texture = e->texture;
    if (width) *width = e->atlas.w;
    if (height) *height = e->atlas.h;
    if (em) *em = e->atlas.em;
    return 1;
}
BOOL glyphOf(Entry* e, const char* font, uint32_t code, VhAtlasPlace* out) {
    if (!e || e->state != 1 || !font) return FALSE;
    std::lock_guard<std::mutex> g(g_lock);
    for (const gameatlas::Font& f : e->atlas.fonts) {
        if (_stricmp(f.name.c_str(), font) != 0) continue;
        auto it = f.glyphs.find(code);
        if (it == f.glyphs.end()) return FALSE;
        toPlace(it->second, out);
        return TRUE;
    }
    return FALSE;
}
BOOL iconOf(Entry* e, const char* name, VhAtlasPlace* out) {
    if (!e || e->state != 1 || !name) return FALSE;
    std::lock_guard<std::mutex> g(g_lock);
    auto it = e->atlas.icons.find(name);
    if (it == e->atlas.icons.end()) return FALSE;
    toPlace(it->second, out);
    return TRUE;
}

}  // namespace

VH_API int gameAtlas(int* texture, int* width, int* height, float* em) { return stateOf(defaultEntry(), texture, width, height, em); }

VH_API int gameAtlasError(char* out, int cap) {
    Entry* e = defaultEntry();
    if (e->state != -1) return 0;
    std::lock_guard<std::mutex> g(g_lock);
    copyName(e->error, out, cap);
    return static_cast<int>(e->error.size());
}

VH_API BOOL gameAtlasFont(int index, char* name, int cap, float* ascent, float* descent) {
    Entry* e = defaultEntry();
    if (e->state != 1) return FALSE;
    std::lock_guard<std::mutex> g(g_lock);
    if (index < 0 || index >= static_cast<int>(e->atlas.fonts.size())) return FALSE;
    const gameatlas::Font& f = e->atlas.fonts[index];
    copyName(f.name, name, cap);
    if (ascent) *ascent = f.ascent;
    if (descent) *descent = f.descent;
    return TRUE;
}

VH_API BOOL gameAtlasGlyph(const char* font, uint32_t code, VhAtlasPlace* out) { return glyphOf(defaultEntry(), font, code, out); }

VH_API BOOL gameAtlasIcon(const char* name, VhAtlasPlace* out) { return iconOf(defaultEntry(), name, out); }

VH_API BOOL gameAtlasIconName(int index, char* name, int cap) {
    Entry* e = defaultEntry();
    if (e->state != 1) return FALSE;
    std::lock_guard<std::mutex> g(g_lock);
    if (index < 0 || index >= static_cast<int>(e->atlas.icons.size())) return FALSE;
    auto it = e->atlas.icons.begin();
    std::advance(it, index);
    return copyName(it->first, name, cap);
}

VH_API int gameAtlasAt(const char* font, float em, int* texture, int* width, int* height) {
    return stateOf(entry(font, em), texture, width, height, nullptr);
}

VH_API int gameAtlasAtError(const char* font, float em, char* out, int cap) {
    Entry* e = entry(font, em);
    if (!e) return copyName("the size is out of range (8 to 512 pixels to the em)", out, cap), -1;
    if (e->state != -1) return 0;
    std::lock_guard<std::mutex> g(g_lock);
    copyName(e->error, out, cap);
    return static_cast<int>(e->error.size());
}

VH_API BOOL gameAtlasAtGlyph(const char* atlasFont, float em, const char* font, uint32_t code, VhAtlasPlace* out) {
    return glyphOf(entry(atlasFont, em), font, code, out);
}

VH_API BOOL gameAtlasAtIcon(float em, const char* name, VhAtlasPlace* out) { return iconOf(entry(nullptr, em), name, out); }

VH_API int gameAtlasSdf(const char* font, int* texture, int* width, int* height, float* em, float* spread) {
    Entry* e = sdfEntry(font);
    const int state = stateOf(e, texture, width, height, em);
    if (state == 1 && spread) *spread = e->spread;
    return state;
}

VH_API int gameAtlasSdfError(const char* font, char* out, int cap) {
    Entry* e = sdfEntry(font);
    if (e->state != -1) return 0;
    std::lock_guard<std::mutex> g(g_lock);
    copyName(e->error, out, cap);
    return static_cast<int>(e->error.size());
}

VH_API BOOL gameAtlasSdfGlyph(const char* atlasFont, const char* font, uint32_t code, VhAtlasPlace* out) {
    return glyphOf(sdfEntry(atlasFont), font, code, out);
}
