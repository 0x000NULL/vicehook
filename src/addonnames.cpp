// The names mods give the cars and peds they add. A mod's vicerpf-mod.json may have
//   "cars": [{"name": "my_car", "shown": "My Car"}], "peds": [{"name": "my_ped", "shown": "My Ped"}]
// with "shown" optional. vicerpf keeps the whole vicerpf-mod.json of every installed mod in <mods>\vicerpf\mods.json, in load
// order, the first with the lowest priority. That file is all this reads. A folder left in vicerpf\packages is no installed
// mod, and only mods.json tells. It is read again when its time or size has changed.
#include "addonnames.h"

#include <windows.h>

#include <cstdio>
#include <cstring>
#include <mutex>
#include <new>

#include "core.h"
#include "minijson.h"
#include "ttpf.h"

namespace {
constexpr size_t kMaxFile = 16u << 20;  // mods.json lists every file of every mod
constexpr size_t kMaxName = 63;         // as the names from the game
constexpr int kMaxShown = 60;           // characters

struct Read {
    uint64_t time = 0, size = 0;  // the file's; both 0: no file
    std::shared_ptr<const PackModels> cars = std::make_shared<PackModels>(), peds = std::make_shared<PackModels>();
};

bool readAll(const std::wstring& path, std::string* out) {
    FILE* f = _wfsopen(path.c_str(), L"rb", _SH_DENYNO);
    if (!f) return false;
    char buf[65536];
    for (size_t n; out->size() <= kMaxFile && (n = fread(buf, 1, sizeof(buf), f)) > 0;) out->append(buf, n);
    const bool ok = !ferror(f);
    fclose(f);
    return ok;
}

bool plainName(const std::string& s) {
    if (s.empty() || s.size() > kMaxName) return false;
    for (char c : s)
        if (c < 0x21 || c > 0x7E) return false;
    return true;
}

// S as a list can show it: no spaces around it, at most kMaxShown characters. Empty when it has a control character or isn't
// UTF-8. (minijson has made a "?" of a \u escape.)
std::string shownName(const std::string& s) {
    const size_t from = s.find_first_not_of(' ');
    if (from == std::string::npos) return "";
    std::string t = s.substr(from);
    int chars = 0;
    for (size_t i = 0; i < t.size(); i++) {
        const auto c = static_cast<unsigned char>(t[i]);
        if (c < 0x20 || c == 0x7F) return "";
        if ((c & 0xC0) != 0x80 && ++chars > kMaxShown) t.resize(i);  // before a character, never in one
    }
    t.resize(t.find_last_not_of(' ') + 1);
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, t.data(), static_cast<int>(t.size()), nullptr, 0) > 0 ? t : "";
}

// Names in lower case, so an ID made from one stays the same when a mod's next version writes it differently.
std::string lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return s;
}

std::shared_ptr<const PackModels> modelsOf(const minijson::Json& mods, const char* list) {
    auto all = std::make_shared<PackModels>();
    for (const minijson::Json& mod : mods.arr)
        for (const minijson::Json& m : mod[list].arr)
            if (const std::string& name = m["name"].str; plainName(name)) (*all)[ttpf::name64(name)] = {lower(name), shownName(m["shown"].str)};
    return all;
}
}  // namespace

std::shared_ptr<const PackModels> packModels(const char* list) {
    static std::mutex lock;
    static Read last;
    const std::wstring path = vhDir() + L"\\vicerpf\\mods.json";
    WIN32_FILE_ATTRIBUTE_DATA file{};
    Read now;
    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &file) && !(file.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
        now.time = static_cast<uint64_t>(file.ftLastWriteTime.dwHighDateTime) << 32 | file.ftLastWriteTime.dwLowDateTime;
        now.size = static_cast<uint64_t>(file.nFileSizeHigh) << 32 | file.nFileSizeLow;
    }
    const bool cars = !strcmp(list, "cars");
    {
        std::lock_guard<std::mutex> l(lock);
        if (now.time == last.time && now.size == last.size) return cars ? last.cars : last.peds;
    }
    if (now.time || now.size) {
        std::string text;
        minijson::Json all;
        if (!readAll(path, &text)) {  // vicerpf is writing it: the next call tries again
            std::lock_guard<std::mutex> l(lock);
            return cars ? last.cars : last.peds;
        }
        bool read = false;
        try {
            if (text.size() <= kMaxFile && minijson::Parser(text.data(), text.size()).value(all) && all["mods"].kind == minijson::Json::Arr) {
                now.cars = modelsOf(all["mods"], "cars"), now.peds = modelsOf(all["mods"], "peds");
                read = true;
            }
        } catch (const std::bad_alloc&) {  // stored as a file without names, so it isn't tried again on each call
            now.cars = now.peds = std::make_shared<PackModels>();
        }
        if (!read)
            vhLog("add-on names: vicerpf\\mods.json can't be read, so add-on cars and peds have no shown names");
    }
    std::lock_guard<std::mutex> l(lock);
    last = now;
    return cars ? now.cars : now.peds;
}
