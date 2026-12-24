// Reads one file out of an archive inside one of the game's archives (RPF9), for gameatlas.cpp: the game's fonts
// without vicerpf.exe. Only reading, and only what those files use: entries stored as they are, deflated whole, or in
// zlib chunks. The format is written down in vicerpf's docs/FORMAT.md, and this follows its core/src/exe.rs, crypto.rs
// and rpf.rs.
//
// The archives are encrypted. The keys and tables are found by their shape in the player's own game exe each time and
// are kept only while a file is read: none are in this source, in a log or on disk.
//
// Every offset and length comes from a file that may be damaged or changed, so each is checked before it is used. A bad
// one gives false and a reason.
#pragma once
#include "ttpf.h"  // inflateRaw

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace rpfread {

// Where bytes come from: a file, or a test's own.
struct Source {
    uint64_t size = 0;
    std::function<bool(uint64_t at, void* out, size_t n)> read;
};

namespace detail {

using Block = std::array<uint8_t, 16>;
constexpr uint32_t kDecrypts = 0x4E3B9B8E, kEncrypts = 0x2718CE5D;  // what a key record starts with
constexpr size_t kKeyBytes = 4 + 240 + 16 * 256;                    // that, 60 round words, the last round's tables
constexpr size_t kInBytes = 16 * 256, kSetBytes = kInBytes + 16 * 1024;
constexpr uint64_t kMaxFile = 64u << 20;                            // more than any file read here
constexpr uint64_t kCipher = 0x286030A358A789FB, kPlace = 0x33F70DFAF2C50989, kPlaceResource = 0xBA180AFB232D1B4B,
                   kPlaceSmall = 0x4EAA16DD829995BC, kName = 0x73BCB72DCE74F11F, kChunks = 0xE0C12D7A5D4884C5;  // columns

inline bool no(std::string* why, const std::string& what) {
    if (why) *why = what;
    return false;
}
inline bool within(uint64_t at, uint64_t n, uint64_t size) { return n <= size && at <= size - n; }
// The number at AT, 0 when it would be past the end: the callers check first, this is the net under them.
template <class T> T num(const std::vector<uint8_t>& b, uint64_t at) {
    T v{};
    if (within(at, sizeof(T), b.size())) std::memcpy(&v, b.data() + at, sizeof(T));
    return v;
}
inline uint64_t align(uint64_t x, uint64_t a) { return (x + a - 1) / a * a; }
inline bool take(const Source& s, uint64_t at, uint64_t n, std::vector<uint8_t>& out) {
    if (!within(at, n, s.size)) return false;
    out.resize(static_cast<size_t>(n));
    return !n || s.read(at, out.data(), out.size());
}

}  // namespace detail

// What the exe holds for the archives. Filled by readKeys in a few ms; about 9 MB, so it isn't kept.
struct Keys {
    std::vector<uint8_t> rdata;
    std::map<uint32_t, size_t> at;  // key id -> its record in rdata
    std::vector<size_t> sets;       // the cipher's table sets in rdata
    int dec = -1, enc = -1;         // which set decrypts and which encrypts, once known
};

namespace detail {

// One block through the game's table form of AES-256.
inline Block rounds(const Block& in, const uint8_t* key, const uint8_t* set, bool dec) {
    uint32_t rk[60], s[4], n[4];
    std::memcpy(rk, key + 4, sizeof(rk));
    const uint8_t* const fin = key + 4 + sizeof(rk);
    const uint8_t* const tables = set + kInBytes;
    const int mul = dec ? 13 : 5, sign = dec ? 3 : 1;
    for (int w = 0; w < 4; w++) {
        s[w] = rk[w];
        for (int r = 0; r < 4; r++) s[w] ^= uint32_t(set[(4 * w + r) * 256 + in[4 * w + r]]) << (24 - 8 * r);
    }
    int k = 4;
    for (int round = 0; round < 13; round++, k += 4) {
        for (int c = 0; c < 4; c++) {
            n[c] = rk[k + c];
            for (int r = 0; r < 4; r++) {
                uint32_t t;
                std::memcpy(&t, tables + ((4 * c + mul * r) % 16) * 1024 + ((s[(c + sign * r) % 4] >> (24 - 8 * r)) & 0xFF) * 4, 4);
                n[c] ^= t;
            }
        }
        std::memcpy(s, n, sizeof(s));
    }
    Block out;
    for (int i = 0; i < 16; i++) out[i] = fin[i * 256 + ((s[(i / 4 + sign * (i % 4)) % 4] >> (24 - 8 * (i % 4))) & 0xFF)];
    return out;
}

// N bytes (whole blocks) at P, decrypted in place.
inline void cbc(uint8_t* p, size_t n, const uint8_t* key, const uint8_t* set, Block iv) {
    for (size_t at = 0; at + 16 <= n; at += 16) {
        Block c;
        std::memcpy(c.data(), p + at, 16);
        const Block d = rounds(c, key, set, true);
        for (int i = 0; i < 16; i++) p[at + i] = d[i] ^ iv[i];
        iv = c;
    }
}

struct Stripes { uint64_t head, enc, skip, tail; };  // encrypted at the start, then ENC of every ENC + SKIP, then at the end

inline void ctr(uint8_t* p, uint64_t len, const uint8_t* key, const uint8_t* set, const Block& iv, const Stripes& st) {
    uint64_t have = ~0ull;
    Block stream{};
    auto span = [&](uint64_t from, uint64_t to) {
        for (uint64_t i = from; i < to; i++) {
            if (i / 16 != have) {
                have = i / 16;
                Block c = iv;  // the counter: IV + the block's number, big-endian
                uint64_t carry = have;
                for (int b = 15; b >= 0 && carry; b--) {
                    carry += c[b];
                    c[b] = static_cast<uint8_t>(carry);
                    carry >>= 8;
                }
                stream = rounds(c, key, set, false);
            }
            p[i] ^= stream[i % 16];
        }
    };
    const uint64_t head = std::min(st.head, len), end = std::max(len - std::min(st.tail, len), head);
    span(0, head);
    for (uint64_t pos = head; st.enc && pos < end;) {
        const uint64_t to = pos + std::min(st.enc, end - pos);
        span(pos, to);
        if (st.skip >= end - to) break;
        pos = to + st.skip;
    }
    span(end, len);
}

inline const uint8_t* key(const Keys& k, uint32_t id, uint32_t use) {
    const auto it = k.at.find(id);
    return it != k.at.end() && num<uint32_t>(k.rdata, it->second) == use ? k.rdata.data() + it->second : nullptr;
}

// A zlib stream (RFC 1950) of exactly SIZE bytes; its checksum is checked.
inline bool unzlib(const uint8_t* p, size_t n, uint8_t* out, size_t size) {
    if (n < 6 || (p[0] & 15) != 8 || (p[0] << 8 | p[1]) % 31 || p[1] & 0x20) return false;
    if (size && !ttpf::inflateRaw(p + 2, n - 6, out, size, nullptr)) return false;
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < size; i++) a = (a + out[i]) % 65521, b = (b + a) % 65521;
    return (uint32_t(p[n - 4]) << 24 | p[n - 3] << 16 | p[n - 2] << 8 | p[n - 1]) == (b << 16 | a);
}

struct Chunk { uint32_t stored, pad, size, codec; };
struct Entry {
    uint64_t at = 0, stored = 0, size = 0;
    bool resource = false, encrypted = false;
    uint32_t key = 0;
    Block iv{};
    Stripes stripes{};
    std::vector<Chunk> chunks;
};

inline bool chunk(uint64_t d, int format, Chunk& c) {
    const uint32_t lo = static_cast<uint32_t>(d), hi = static_cast<uint32_t>(d >> 32), top = hi >> 24;
    uint32_t total;
    switch (format) {
        case 2: c.pad = hi >> 26 & 15, total = static_cast<uint32_t>(d >> 28) & 0xFFFFFF0, c.size = (lo & 0xFFFFFF) << 4, c.codec = top >> 6; break;
        case 3: c = {0x10000 - (lo >> 16), lo >> 16 & 15, 0x10000 - (lo & 0xFFFF), top >> 4 & 3}; return true;
        case 4: c.pad = hi >> 20 & 15, total = static_cast<uint32_t>(d >> 24) & 0xFFFFFF0, c.size = lo & 0xFFFFFFF, c.codec = top & 3; break;
        default: return false;
    }
    c.stored = total - c.pad;
    return total >= c.pad;
}

// The archive's table of contents: the archive starts at BASE of S and is LEN bytes.
inline bool readToc(const Source& s, Keys& k, uint64_t base, uint64_t len, std::vector<uint8_t>& t, std::string* why) {
    if (!within(base, len, s.size) || len < 0x50 || !take(s, base, 0x40, t)) return no(why, "it can't be read");
    if (std::memcmp(t.data(), "9FPR", 4) != 0) return no(why, "it isn't an RPF9 archive");
    if (t[0x18] != 0 || t[0x19] != 'z') return no(why, "it isn't an archive of the Xbox Series game");
    const uint64_t size = num<uint32_t>(t, 4), end = num<uint32_t>(t, 8);
    if (size < 0x50 || size >= 1u << 28 || size > len || end > size) return no(why, "its table's size is wrong");
    const int crypt = t[0x2E];
    if (!take(s, base, size, t)) return no(why, "its table can't be read");
    if (!crypt) return true;
    if (crypt != 9) return no(why, "its table has a cipher that isn't known");  // key 0x10000001, one stream
    const uint8_t* const root = key(k, 0x10000001, kDecrypts);
    if (!root) return no(why, "the game exe doesn't have the archives' key where it was");
    const uint64_t dirEnd = 0x40 + align(num<uint16_t>(t, 0x1A) * 8ull, 16), digest = num<uint32_t>(t, 0x30);
    uint64_t first = dirEnd + num<uint32_t>(t, 0x1C);
    if (first < digest || (first -= digest) < dirEnd || first > end || (first - 0x40) % 16) return no(why, "its table's parts are out of range");
    // The first stream's IV isn't marked in the exe: it's the 16 bytes that turn the first block into two chunk entries
    Block c, iv{};
    std::memcpy(c.data(), t.data() + 0x40, 16);
    bool found = false;
    for (size_t i = 0; i < k.sets.size() && !found; i++) {
        if (k.dec >= 0 && static_cast<int>(i) != k.dec) continue;
        const Block d = rounds(c, root, k.rdata.data() + k.sets[i], true);
        for (size_t at = 0; at + 16 <= k.rdata.size() && !found; at += 16) {
            uint8_t p[16];
            for (int b = 0; b < 16; b++) p[b] = d[b] ^ k.rdata[at + b];
            uint32_t offset;
            std::memcpy(&offset, p + 12, 4);
            if (p[0] < 1 || p[0] > 32 || p[8] < 1 || p[8] > 32 || p[1] | p[2] | p[3] | p[4] | p[5] | p[6] | p[7] | p[9] | p[10] | p[11] ||
                !offset || offset >= 0x1000 || offset % 8) continue;
            std::memcpy(iv.data(), k.rdata.data() + at, 16);
            k.dec = static_cast<int>(i);
            found = true;
        }
    }
    if (!found) return no(why, "its table doesn't decrypt with this game exe");
    const uint8_t* const set = k.rdata.data() + k.sets[k.dec];
    cbc(t.data() + 0x40, static_cast<size_t>(first - 0x40), root, set, iv);
    for (uint64_t i = 0x40; i + 8 <= dirEnd; i += 8) {
        if (num<uint16_t>(t, i) != 1) continue;  // chunk 1: the key and IV of the rest, which is two streams
        const uint64_t at = dirEnd + num<uint32_t>(t, i + 4);
        if (!within(at, 22, t.size()) || (end - first) % 16 || (size - end) % 16) return no(why, "its table's key is out of range");
        const uint8_t* const rest = key(k, num<uint32_t>(t, at), kDecrypts);
        if (!rest) return no(why, "its table's key isn't in the game exe");
        std::memcpy(iv.data(), t.data() + at + 6, 16);
        cbc(t.data() + first, static_cast<size_t>(end - first), rest, set, iv);
        cbc(t.data() + end, static_cast<size_t>(size - end), rest, set, iv);
        break;
    }
    return true;
}

// The entry called NAME in the table T.
inline bool findEntry(const std::vector<uint8_t>& t, uint64_t name, Entry& e, std::string* why) {
    const uint64_t cols = num<uint16_t>(t, 0x20), tail = num<uint16_t>(t, 0x22), count = num<uint32_t>(t, 0x24), end = num<uint32_t>(t, 8);
    const uint64_t w = t.size() > 0x2D ? t[0x2C] : 0;
    if ((w != 1 && w != 2 && w != 4) || tail > cols || !cols || !(t[0x2D] & 1)) return no(why, "its table has a layout that isn't known");
    // all of these fit 64 bits: cols < 2^16, count < 2^32, w <= 4
    const uint64_t main = cols - tail;
    const uint64_t desc = align(0x40 + align(num<uint16_t>(t, 0x1A) * 8ull, 16) + num<uint32_t>(t, 0x1C), 16);
    const uint64_t index = align(desc + cols * 24, w), data = align(index + main * count * w, 8);
    const uint64_t tailIndex = align(end, w), tailData = align(tailIndex + tail * count * w, 8);
    if (data > end || tailData > t.size()) return no(why, "its table's parts are out of range");
    // where entry E keeps its value of the column HASH, of at least LEAST bytes; 0: it has none
    auto value = [&](uint64_t row, uint64_t hash, uint64_t least) -> uint64_t {
        for (uint64_t j = 0; j < cols; j++) {
            if (num<uint64_t>(t, desc + j * 24) != hash) continue;
            const uint64_t stride = num<uint16_t>(t, desc + j * 24 + 16);
            const uint64_t from = j < main ? index + (row * main + j) * w : tailIndex + (row * tail + j - main) * w;
            const uint64_t i = w == 1 ? num<uint8_t>(t, from) : w == 2 ? num<uint16_t>(t, from) : num<uint32_t>(t, from);
            const uint64_t at = (j < main ? data : tailData) + num<uint32_t>(t, desc + j * 24 + 12) + i * stride;
            return i == (1ull << 8 * w) - 1 || stride < least || !within(at, stride, t.size()) ? 0 : at;
        }
        return 0;
    };
    for (uint64_t row = 0; row < count; row++) {
        const uint64_t n = value(row, kName, 8);
        if (!n || num<uint64_t>(t, n) != name) continue;
        constexpr uint64_t k40 = (1ull << 40) - 1;
        if (value(row, kPlaceResource, 0x11)) {
            e.resource = true;
        } else if (const uint64_t at = value(row, kPlace, 24)) {
            e.at = (num<uint64_t>(t, at) & k40) << 4, e.stored = (num<uint64_t>(t, at + 8) & k40) << 4;
            e.size = num<uint64_t>(t, at + 16) & ((1ull << 44) - 1);
        } else if (const uint64_t small = value(row, kPlaceSmall, 0xF)) {
            e.at = num<uint32_t>(t, small + 4) * 16ull, e.stored = num<uint32_t>(t, small) * 16ull;
            uint64_t size = 0;
            std::memcpy(&size, t.data() + small + 8, 6);
            e.size = size;
        } else {
            return no(why, "the file has no place in it");
        }
        if (const uint64_t at = value(row, kCipher, 0x38)) {
            if (num<uint16_t>(t, at + 4) != 0x11) return no(why, "the file has a cipher that isn't known");
            e.encrypted = true;
            e.key = num<uint32_t>(t, at);
            std::memcpy(e.iv.data(), t.data() + at + 6, 16);
            std::memcpy(&e.stripes, t.data() + at + 0x18, sizeof(e.stripes));
        }
        if (const uint64_t at = value(row, kChunks, 8)) {
            const uint64_t from = at + num<uint32_t>(t, at), chunks = num<uint16_t>(t, at + 4);
            if (!within(from, chunks * 8, t.size())) return no(why, "the file's chunks are out of range");
            for (uint64_t i = 0; i < chunks; i++) {
                Chunk c{};
                if (!chunk(num<uint64_t>(t, from + i * 8), t[at + 7], c)) return no(why, "the file's chunks have a form that isn't known");
                e.chunks.push_back(c);
            }
        }
        return true;
    }
    return no(why, "the file isn't in it");
}

// What entry E holds, from its STORED bytes, with the cipher's table set SET.
inline bool unpack(std::vector<uint8_t> d, const Entry& e, const uint8_t* key, const uint8_t* set, std::vector<uint8_t>& out) {
    uint64_t pos = 0, used = 0;
    for (const Chunk& c : e.chunks) used += uint64_t(c.stored) + c.pad;
    if (used > d.size()) return false;
    if (e.chunks.empty()) {  // whole blocks of zeros can lead: before a deflate stream, or as far as the bytes are too many
        uint64_t lead = e.size > d.size() ? d.size() : (d.size() - e.size) / 16 * 16;
        while (pos + 16 <= lead && std::all_of(d.begin() + pos, d.begin() + pos + 16, [](uint8_t b) { return !b; })) pos += 16;
    } else {
        pos = d.size() - used;  // the chunks are at the end
    }
    if (key) ctr(d.data() + pos, d.size() - pos, key, set, e.iv, e.stripes);
    out.clear();
    if (e.chunks.empty()) {
        if (e.size <= d.size() - pos) return out.assign(d.begin() + pos, d.begin() + pos + static_cast<size_t>(e.size)), true;
        if (e.size > d.size() * 1032ull + 64) return false;  // more than deflate can hold
        out.resize(static_cast<size_t>(e.size));
        return ttpf::inflateRaw(d.data() + pos, d.size() - pos, out.data(), out.size(), nullptr);
    }
    for (const Chunk& c : e.chunks) {
        const uint8_t* const p = d.data() + pos;
        const size_t had = out.size();
        if (c.codec == 0) {
            out.insert(out.end(), p, p + std::min(c.size, c.stored));
        } else {
            if (c.codec != 3 || c.size > c.stored * 1032ull + 64 || had + uint64_t(c.size) > e.size) return false;
            out.resize(had + c.size);
            if (!unzlib(p, c.stored, out.data() + had, c.size)) return false;
        }
        pos += uint64_t(c.stored) + c.pad;
    }
    return out.size() == e.size;
}

}  // namespace detail

// The archives' keys and tables from the game's EXE.
inline bool readKeys(const Source& exe, Keys& k, std::string* why) {
    using namespace detail;
    k = Keys{};
    std::vector<uint8_t> h;
    if (!exe.size) return no(why, "the game exe can't be opened");
    if (!take(exe, 0, 0x1000, h) || h[0] != 'M' || h[1] != 'Z') return no(why, "the game exe isn't a program");
    const uint64_t pe = num<uint32_t>(h, 0x3C);
    if (!within(pe, 0x200, h.size()) || std::memcmp(h.data() + pe, "PE\0\0", 4) != 0) return no(why, "the game exe isn't a program");
    const uint64_t sections = num<uint16_t>(h, pe + 6), table = pe + 24 + num<uint16_t>(h, pe + 20);
    uint64_t start = 0;
    for (uint64_t i = 0; i < sections && within(table + i * 40, 40, h.size()); i++) {
        const uint64_t s = table + i * 40;
        if (std::memcmp(h.data() + s, ".rdata\0\0", 8) != 0) continue;
        const uint64_t size = num<uint32_t>(h, s + 16);
        if (size > 512u << 20 || !take(exe, num<uint32_t>(h, s + 20), size, k.rdata)) return no(why, "the game exe is cut off");
        start = num<uint64_t>(h, pe + 48) + num<uint32_t>(h, s + 12);
        break;
    }
    const std::vector<uint8_t>& d = k.rdata;
    // a key's record: u64 its id in the high half and 2 in the byte below, u64 where its bytes are, u64 how many
    for (uint64_t o = 0; o + 24 <= d.size(); o += 8) {
        const uint64_t tag = num<uint64_t>(d, o);
        if ((tag & 0xFFFFFFFF) != 0x02000000 || num<uint64_t>(d, o + 16) != kKeyBytes) continue;
        const uint64_t at = num<uint64_t>(d, o + 8) - start;
        if (!within(at, kKeyBytes, d.size())) continue;
        const uint32_t use = num<uint32_t>(d, at);
        if (use == kDecrypts || use == kEncrypts) k.at[static_cast<uint32_t>(tag >> 32)] = static_cast<size_t>(at);
    }
    // a table set: 16 rows that each hold every byte once, then 16 tables of 256 words
    auto isSet = [&](size_t o) {
        for (int row = 0; row < 16; row++) {
            bool seen[256] = {};
            for (int i = 0; i < 256; i++) {
                bool& b = seen[d[o + row * 256 + i]];
                if (b) return false;
                b = true;
            }
        }
        return true;
    };
    for (size_t o = 0; o + kSetBytes <= d.size();) {
        const bool set = isSet(o);
        if (set) k.sets.push_back(o);
        o += set ? kInBytes : 16;
    }
    if (k.at.empty() || k.sets.size() < 2) return no(why, "the game exe doesn't have the archives' keys where they were");
    return true;
}

// The file called FILE (its name's hash) in the archive called INNER inside RPF.
inline bool readNested(const Source& rpf, Keys& k, uint64_t inner, uint64_t file, std::vector<uint8_t>& out, std::string* why) {
    using namespace detail;
    std::vector<uint8_t> t, d;
    std::string w;
    Entry in, e;
    if (!readToc(rpf, k, 0, rpf.size, t, &w) || !findEntry(t, inner, in, &w)) return no(why, "the archive: " + w);
    if (in.resource || in.encrypted || !in.chunks.empty() || !within(in.at, in.stored, rpf.size))
        return no(why, "the archive: the one inside it isn't stored as it is");
    if (!readToc(rpf, k, in.at, in.stored, t, &w) || !findEntry(t, file, e, &w)) return no(why, "the archive inside: " + w);
    if (e.resource || e.size > kMaxFile || e.stored > kMaxFile) return no(why, "the file is of another kind");
    if (!within(e.at, e.stored, in.stored) || !take(rpf, in.at + e.at, e.stored, d)) return no(why, "the file runs past its archive");
    if (!e.encrypted) return unpack(std::move(d), e, nullptr, nullptr, out) || no(why, "the file doesn't unpack");
    const uint8_t* const by = key(k, e.key, kEncrypts);
    if (!by) return no(why, "the file's key isn't in the game exe");
    // Which set encrypts isn't marked: the one that makes the file unpack. In the exe it follows the decrypting one.
    for (size_t i = 0; i < k.sets.size(); i++) {
        const size_t set = (i + (k.dec < 0 ? 0 : k.dec) + 1) % k.sets.size();
        if (k.enc >= 0 && static_cast<size_t>(k.enc) != set) continue;
        if (!unpack(d, e, by, k.rdata.data() + k.sets[set], out)) continue;
        k.enc = static_cast<int>(set);
        return true;
    }
    out.clear();
    return no(why, "the file doesn't decrypt or unpack");
}

}  // namespace rpfread
