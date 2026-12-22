// B64: the file with the mod data of one story save (savedata.h). The game's own files are never touched.
#include "savedata.h"

#include <windows.h>

#include <cstring>

namespace {

constexpr char kMagic[4] = {'V', 'H', 'S', 'D'};
constexpr uint32_t kVersion = 1;
constexpr size_t kFileMax = 1u << 20;  // the limits allow about a quarter of it

template <class T>
void put(std::string* to, T v) { to->append(reinterpret_cast<const char*>(&v), sizeof(v)); }
void putText(std::string* to, const std::string& s) {
    put(to, static_cast<uint32_t>(s.size()));
    *to += s;
}

uint64_t checksum(const char* p, size_t n) {  // FNV-1a: finds damage, it is no protection
    uint64_t h = 0xCBF29CE484222325ull;
    for (size_t i = 0; i < n; i++) h = (h ^ static_cast<uint8_t>(p[i])) * 0x100000001B3ull;
    return h;
}

struct Reader {
    const char* p;
    size_t left;
    bool bytes(void* to, size_t n) {
        if (n > left) return false;
        memcpy(to, p, n);
        p += n;
        left -= n;
        return true;
    }
    bool text(std::string* to) {
        uint32_t n;
        if (!bytes(&n, 4) || n > left) return false;
        to->assign(p, n);
        p += n;
        left -= n;
        return true;
    }
};

std::string failed(const char* what) { return std::string(what) + " (error " + std::to_string(GetLastError()) + ")"; }

}  // namespace

std::string saveDataEncode(const SaveKey& key, const std::string& slot, const SaveSession::Set& set) {
    std::string out(kMagic, sizeof(kMagic));
    put(&out, kVersion);
    out.append(reinterpret_cast<const char*>(key.tag), sizeof(key.tag));
    put(&out, key.time);
    put(&out, key.length);
    putText(&out, slot);
    put(&out, static_cast<uint32_t>(set.size()));
    for (auto& [name, data] : set) {
        putText(&out, name);
        putText(&out, data);
    }
    put(&out, checksum(out.data(), out.size()));
    return out;
}

std::string saveDataDecode(const std::string& bytes, const SaveKey& key, SaveSession::Set* out) {
    out->clear();
    Reader r{bytes.data(), bytes.size()};
    char magic[4];
    uint32_t version, count;
    if (!r.bytes(magic, 4) || memcmp(magic, kMagic, 4) != 0 || !r.bytes(&version, 4)) return "it isn't a save data file";
    if (version != kVersion) return "it is from a newer ViceHook (version " + std::to_string(version) + ")";
    uint64_t sum;
    if (r.left < sizeof(sum)) return "it is damaged";
    r.left -= sizeof(sum);
    memcpy(&sum, r.p + r.left, sizeof(sum));
    if (sum != checksum(bytes.data(), bytes.size() - sizeof(sum))) return "it is damaged";
    SaveKey of;
    if (!r.bytes(of.tag, sizeof(of.tag)) || !r.bytes(&of.time, 8) || !r.bytes(&of.length, 4)) return "it is damaged";
    if (!(of == key)) return "it belongs to another save";
    std::string slot;
    SaveSession::Set set;
    if (!r.text(&slot) || !r.bytes(&count, 4)) return "it is damaged";
    for (uint32_t i = 0; i < count; i++) {
        std::string name, data;
        if (!r.text(&name) || !r.text(&data)) return "it is damaged";
        set[name] = std::move(data);
    }
    if (r.left) return "it is damaged";
    *out = std::move(set);
    return "";
}

std::wstring saveDataPath(const std::wstring& dir, const SaveKey& key) {
    std::wstring p = dir + L"\\";
    for (int i = 0; i < 16; i++) {
        p += L"0123456789abcdef"[key.tag[i] >> 4];
        p += L"0123456789abcdef"[key.tag[i] & 15];
    }
    return p + L".vhsave";
}

namespace {

// A virus scanner or a backup can hold a file for a moment: ONCE again, up to 5 times in 0.4 s. On the file thread only.
// A game that exits in that time loses the write.
template <class Once>
std::string tries(Once once) {
    for (int i = 1;; i++) {
        SetLastError(0);
        DWORD e = 0;
        const std::string why = once(&e);
        if (why.empty() || i == 5 || (e != ERROR_SHARING_VIOLATION && e != ERROR_LOCK_VIOLATION && e != ERROR_ACCESS_DENIED)) return why;
        Sleep(100);
    }
}

std::string failed(const char* what, DWORD* e) {
    *e = GetLastError();
    return failed(what);
}

}  // namespace

std::string saveDataWrite(const std::wstring& dir, const SaveKey& key, const std::string& slot, const SaveSession::Set& set) {
    CreateDirectoryW(dir.substr(0, dir.find_last_of(L'\\')).c_str(), nullptr);
    CreateDirectoryW(dir.c_str(), nullptr);  // no folder shows as the error below
    const std::wstring path = saveDataPath(dir, key), tmp = path + L".tmp";
    const std::string bytes = saveDataEncode(key, slot, set);
    return tries([&](DWORD* e) -> std::string {
        HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f == INVALID_HANDLE_VALUE) return failed("the file can't be made", e);
        DWORD n = 0;
        std::string why;
        if (!WriteFile(f, bytes.data(), static_cast<DWORD>(bytes.size()), &n, nullptr) || n != bytes.size() || !FlushFileBuffers(f))
            why = failed("the file can't be written", e);
        CloseHandle(f);
        if (why.empty() && !MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            why = failed("the file can't be put in place", e);
        if (!why.empty()) DeleteFileW(tmp.c_str());
        return why;
    });
}

std::string saveDataRead(const std::wstring& dir, const SaveKey& key, SaveSession::Set* out) {
    return tries([&](DWORD* err) -> std::string {
        out->clear();
        HANDLE f = CreateFileW(saveDataPath(dir, key).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (f == INVALID_HANDLE_VALUE) {
            const DWORD e = GetLastError();
            return e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND ? "" : failed("it can't be opened", err);
        }
        LARGE_INTEGER size{};
        std::string bytes, why;
        DWORD n = 0;
        if (!GetFileSizeEx(f, &size)) why = failed("it can't be read", err);
        else if (size.QuadPart > static_cast<LONGLONG>(kFileMax)) why = "it is too big";
        else {
            bytes.resize(static_cast<size_t>(size.QuadPart));
            if (!ReadFile(f, bytes.data(), static_cast<DWORD>(bytes.size()), &n, nullptr) || n != bytes.size()) why = failed("it can't be read", err);
        }
        CloseHandle(f);
        return why.empty() ? saveDataDecode(bytes, key, out) : why;
    });
}
