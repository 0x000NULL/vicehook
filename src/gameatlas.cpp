// The game's font glyphs and button icons as one picture with their places (gameAtlas, docs/PLUGINS.md). The first
// call starts it on a thread of its own: vicerpf.exe copies the two Scaleform movies out of the player's data.rpf into
// %LOCALAPPDATA%\ViceHook\cache\gameatlas, gameatlas.h draws them, and the picture becomes a texture
// (createTextureFromPixels). It stays for the session; plugin reloads keep it, as it changes nothing in the game.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"
#include "gameatlas.h"
#include "gamepictures.h"

#include <windows.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr float kEm = 32.f;  // the glyphs' size, pixels to the em
// The two movies by their entries' hashes, so no name list is needed (a plain install has none): data.rpf's
// data/ui/scaleform/scaleform_fontlib.rpf holds gfxfontlib_efigs.gfx, and scaleform_platform_xbsx.rpf input_icons.gfx.
const wchar_t* const kMovies[2][2] = {{L"data.rpf/3684a0e01062e673.rpf", L"59491bd4a284bc97.gfx"},
                                      {L"data.rpf/0da2a1bf8b5ab21e.rpf", L"12b1b22302df9d6f.gfx"}};
const char* const kMovieNames[2] = {"gfxfontlib_efigs.gfx", "input_icons.gfx"};

std::atomic<int> g_state{-2};  // -2 not asked, 0 being made, 1 ready, -1 failed
std::mutex g_lock;             // guards the rest once g_state is 1 or -1
gameatlas::Atlas g_atlas;      // places only once ready: the pixels go to the texture
int g_texture = -1;
std::string g_error;

bool readFile(const std::wstring& path, std::vector<uint8_t>& out) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"rb") || !f) return false;
    out.clear();
    uint8_t buf[65536];
    for (size_t n; (n = fread(buf, 1, sizeof(buf), f)) > 0;) out.insert(out.end(), buf, buf + n);
    fclose(f);
    return !out.empty();
}

void fail(const std::string& why) {
    vhLog("gameAtlas: %s", why.c_str());
    std::lock_guard<std::mutex> g(g_lock);
    g_error = why;
    g_state = -1;
}

void make() {
    std::wstring dir = gamepic::env(L"LOCALAPPDATA");
    dir = (dir.empty() ? vhDir() : dir + L"\\ViceHook") + L"\\cache\\gameatlas";
    for (size_t at = dir.find(L'\\', 3); at != std::wstring::npos; at = dir.find(L'\\', at + 1))
        CreateDirectoryW(dir.substr(0, at).c_str(), nullptr);
    CreateDirectoryW(dir.c_str(), nullptr);
    std::vector<uint8_t> movies[2];
    for (int i = 0; i < 2; i++) {
        std::string out;
        std::wstring game;
        vicerpfRunNow({}, &out, &game);  // only finds the game
        if (game.empty()) return fail("the game's folder wasn't found (ViceHook.ini [vicerpf] game=)");
        const std::wstring noNames = dir + L"\\no-names.txt";  // an empty list: entries keep their hashes as names
        if (FILE* f = nullptr; !_wfopen_s(&f, noNames.c_str(), L"wb") && f) fclose(f);
        const int code = vicerpfRunNow({L"extract", game + L"\\" + kMovies[i][0], L"-p", kMovies[i][1], L"-o", dir, L"--names", noNames},
                                       &out, &game);
        std::wstring path = dir + L"\\" + kMovies[i][0] + L"\\" + kMovies[i][1];
        for (wchar_t& c : path)
            if (c == L'/') c = L'\\';
        if (code != 0 || !readFile(path, movies[i])) {
            while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
            return fail(std::string("vicerpf couldn't copy out ") + kMovieNames[i] +
                        (out.empty() ? "" : ": " + out.substr(out.size() > 300 ? out.size() - 300 : 0)));
        }
    }
    gameatlas::Atlas a;
    std::string why;
    if (!gameatlas::build(movies[0], movies[1], kEm, 1.f, a, &why)) return fail(why);
    const int tex = createTextureFromPixels(a.px.data(), a.w, a.h);
    if (tex < 0) return fail("the picture couldn't be made a texture");
    size_t glyphs = 0;
    for (const auto& f : a.fonts) glyphs += f.glyphs.size();
    vhLog("gameAtlas: %d x %d, %zu fonts, %zu glyphs, %zu icons (texture %d)", a.w, a.h, a.fonts.size(), glyphs, a.icons.size(), tex);
    a.px.clear();
    a.px.shrink_to_fit();
    std::lock_guard<std::mutex> g(g_lock);
    g_atlas = std::move(a);
    g_texture = tex;
    g_state = 1;
}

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

}  // namespace

VH_API int gameAtlas(int* texture, int* width, int* height, float* em) {
    int expected = -2;
    if (g_state.compare_exchange_strong(expected, 0)) std::thread(make).detach();
    if (g_state != 1) return g_state == -1 ? -1 : 0;
    std::lock_guard<std::mutex> g(g_lock);
    if (texture) *texture = g_texture;
    if (width) *width = g_atlas.w;
    if (height) *height = g_atlas.h;
    if (em) *em = g_atlas.em;
    return 1;
}

VH_API int gameAtlasError(char* out, int cap) {
    if (g_state != -1) return 0;
    std::lock_guard<std::mutex> g(g_lock);
    copyName(g_error, out, cap);
    return static_cast<int>(g_error.size());
}

VH_API BOOL gameAtlasFont(int index, char* name, int cap, float* ascent, float* descent) {
    if (g_state != 1) return FALSE;
    std::lock_guard<std::mutex> g(g_lock);
    if (index < 0 || index >= static_cast<int>(g_atlas.fonts.size())) return FALSE;
    const gameatlas::Font& f = g_atlas.fonts[index];
    copyName(f.name, name, cap);
    if (ascent) *ascent = f.ascent;
    if (descent) *descent = f.descent;
    return TRUE;
}

VH_API BOOL gameAtlasGlyph(const char* font, uint32_t code, VhAtlasPlace* out) {
    if (g_state != 1 || !font) return FALSE;
    std::lock_guard<std::mutex> g(g_lock);
    for (const gameatlas::Font& f : g_atlas.fonts) {
        if (_stricmp(f.name.c_str(), font) != 0) continue;
        auto it = f.glyphs.find(code);
        if (it == f.glyphs.end()) return FALSE;
        toPlace(it->second, out);
        return TRUE;
    }
    return FALSE;
}

VH_API BOOL gameAtlasIcon(const char* name, VhAtlasPlace* out) {
    if (g_state != 1 || !name) return FALSE;
    std::lock_guard<std::mutex> g(g_lock);
    auto it = g_atlas.icons.find(name);
    if (it == g_atlas.icons.end()) return FALSE;
    toPlace(it->second, out);
    return TRUE;
}

VH_API BOOL gameAtlasIconName(int index, char* name, int cap) {
    if (g_state != 1) return FALSE;
    std::lock_guard<std::mutex> g(g_lock);
    if (index < 0 || index >= static_cast<int>(g_atlas.icons.size())) return FALSE;
    auto it = g_atlas.icons.begin();
    std::advance(it, index);
    return copyName(it->first, name, cap);
}
