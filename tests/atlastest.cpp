// src/gameatlas.h on its own: a small movie made here (a font of two glyphs, a shape, a sprite placing it twice, an
// export) is read and drawn, and the places checked. With the two game movies given (gfxfontlib_efigs.gfx and
// input_icons.gfx, from the player's own files), it builds the real atlas and writes it to atlastest.png to look at.
// src/rpfread.h too, the reader that gets those movies out of the game's archives: on an exe and archives made here with
// keys made up here, whole, cut off and with every byte of their tables changed. With the game's folder and the two
// movies as vicerpf copied them out, it reads them from the real archives and compares them byte for byte.
// build/Release/atlastest.exe [[game folder] fonts.gfx icons.gfx]
#include "../src/gameatlas.h"
#include "../src/rpfread.h"

#include <cstdio>
#include <fstream>
#include <iterator>

namespace {
int g_fail;
void check(const char* what, bool ok) {
    printf("%s: %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) g_fail++;
}

struct BitW {
    std::vector<uint8_t> b;
    int bit = 0;
    void u(uint32_t v, int k) {
        for (int i = k - 1; i >= 0; i--) {
            if (!bit) b.push_back(0);
            b.back() |= ((v >> i) & 1) << (7 - bit);
            bit = (bit + 1) & 7;
        }
    }
    void s(int32_t v, int k) { u(static_cast<uint32_t>(v) & ((1u << k) - 1), k); }
    void align() { bit = 0; }
    void u8(int v) { align(); b.push_back(static_cast<uint8_t>(v)); }
    void u16(int v) { u8(v & 255); u8(v >> 8 & 255); }
    void bytes(const std::vector<uint8_t>& o) { align(); b.insert(b.end(), o.begin(), o.end()); }
};
// A closed box from (x0,y0) to (x1,y1), twips, filled with style F on its left (fill1), as shape records.
void box(BitW& w, int x0, int y0, int x1, int y1, int fillBits, int f) {
    w.u(0, 1); w.u(0x01 | 0x04, 5);  // a style change: move to, fill1
    w.u(15, 5); w.s(x0, 15); w.s(y0, 15);
    w.u(f, fillBits);
    const int pts[4][2] = {{x1, y0}, {x1, y1}, {x0, y1}, {x0, y0}};
    int x = x0, y = y0;
    for (auto& p : pts) {
        w.u(1, 1); w.u(1, 1); w.u(13, 4);  // edge, straight, 15 bits
        w.u(1, 1); w.s(p[0] - x, 15); w.s(p[1] - y, 15);
        x = p[0], y = p[1];
    }
}
void tag(std::vector<uint8_t>& out, int code, const std::vector<uint8_t>& body) {
    const uint16_t h = static_cast<uint16_t>(code << 6 | 0x3F);
    out.push_back(h & 255), out.push_back(h >> 8);
    for (int i = 0; i < 4; i++) out.push_back(static_cast<uint8_t>(body.size() >> (8 * i)));
    out.insert(out.end(), body.begin(), body.end());
}
std::vector<uint8_t> movie(const std::vector<uint8_t>& tags) {
    std::vector<uint8_t> m = {'G', 'F', 'X', 10, 0, 0, 0, 0};
    BitW r;
    r.u(1, 5); r.u(0, 4);  // an empty RECT of 1-bit fields
    m.insert(m.end(), r.b.begin(), r.b.end());
    m.push_back(0), m.push_back(24), m.push_back(1), m.push_back(0);  // frame rate, frames
    m.insert(m.end(), tags.begin(), tags.end());
    m.push_back(0), m.push_back(0);  // End
    m[4] = static_cast<uint8_t>(m.size()), m[5] = static_cast<uint8_t>(m.size() >> 8);  // how long it is
    return m;
}

// The font: "A" a box 0..10240 wide, -14336..0 tall (above the baseline), advance 12288; " " empty, advance 6144.
std::vector<uint8_t> fontMovie() {
    std::vector<BitW> glyphs(2);
    glyphs[0].u(1, 4); glyphs[0].u(0, 4);
    box(glyphs[0], 0, -14336, 10240, 0, 1, 1);
    glyphs[0].u(0, 1); glyphs[0].u(0, 5);
    glyphs[1].u(1, 4); glyphs[1].u(0, 4); glyphs[1].u(0, 1); glyphs[1].u(0, 5);
    BitW f;
    f.u16(1); f.u8(0x80 | 0x04); f.u8(1);
    const char name[] = "testfont";
    f.u8(sizeof(name));
    for (char c : name) f.u8(c);
    f.u16(2);
    const int table = 2 * 3;  // three 16-bit offsets: two glyphs and the code table
    f.u16(table);
    f.u16(table + static_cast<int>(glyphs[0].b.size()));
    f.u16(table + static_cast<int>(glyphs[0].b.size() + glyphs[1].b.size()));
    f.bytes(glyphs[0].b);
    f.bytes(glyphs[1].b);
    f.u16('A'); f.u16(' ');
    f.u16(18432); f.u16(4096); f.u16(0);  // ascent, descent, leading
    f.u16(12288); f.u16(6144);
    f.u16(0);  // no bounds read: an empty kerning count stands in
    std::vector<uint8_t> tags;
    tag(tags, 75, f.b);
    return movie(tags);
}
// The icons: shape 1 a red box 0..400 x 0..200 twips (20 x 10 px); sprite 2 places it at depth 1 and again at depth 2
// moved 400 twips right; exported as "pkg.Main_Button_1".
std::vector<uint8_t> iconMovie() {
    BitW s;
    s.u16(1);
    s.u(15, 5); s.s(0, 15); s.s(400, 15); s.s(0, 15); s.s(200, 15);
    s.u8(1); s.u8(0); s.u8(255); s.u8(0); s.u8(0); s.u8(255);  // one solid fill, RGBA red
    s.u8(0);                                                   // no lines
    s.align(); s.u(1, 4); s.u(0, 4);
    box(s, 0, 0, 400, 200, 1, 1);
    s.u(0, 1); s.u(0, 5);
    BitW sp;
    sp.u16(2); sp.u16(1);
    std::vector<uint8_t> inner;
    BitW p1; p1.u8(0x02); p1.u16(1); p1.u16(1);
    tag(inner, 26, p1.b);
    BitW p2; p2.u8(0x02 | 0x04); p2.u16(2); p2.u16(1);
    p2.align(); p2.u(0, 1); p2.u(0, 1); p2.u(10, 5); p2.s(400, 10); p2.s(0, 10);
    tag(inner, 26, p2.b);
    inner.push_back(0x40), inner.push_back(0);  // ShowFrame
    inner.push_back(0), inner.push_back(0);     // End
    sp.bytes(inner);
    BitW ex;
    ex.u16(1); ex.u16(2);
    for (char c : std::string("pkg.Main_Button_1")) ex.u8(c);
    ex.u8(0);
    std::vector<uint8_t> tags;
    tag(tags, 32, s.b);
    tag(tags, 39, sp.b);
    tag(tags, 56, ex.b);
    return movie(tags);
}

uint32_t crc(const uint8_t* d, size_t n, uint32_t c = 0xFFFFFFFF) {
    for (size_t i = 0; i < n; i++) {
        c ^= d[i];
        for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >> 1) : c >> 1;
    }
    return c;
}
// An RGBA PNG with stored (uncompressed) deflate blocks: big, but no zlib needed.
void writePng(const char* path, const gameatlas::Atlas& a) {
    std::vector<uint8_t> raw;
    for (int y = 0; y < a.h; y++) {
        raw.push_back(0);
        for (int x = 0; x < a.w; x++) {
            const uint32_t p = a.px[static_cast<size_t>(y) * a.w + x];
            const uint32_t al = p >> 24;
            auto un = [&](int sh) { return static_cast<uint8_t>(al ? std::min<uint32_t>(255, ((p >> sh) & 255) * 255 / al) : 0); };
            raw.push_back(un(16)), raw.push_back(un(8)), raw.push_back(un(0)), raw.push_back(static_cast<uint8_t>(al));
        }
    }
    std::vector<uint8_t> z = {0x78, 0x01};
    uint32_t s1 = 1, s2 = 0;
    for (uint8_t c : raw) s1 = (s1 + c) % 65521, s2 = (s2 + s1) % 65521;
    for (size_t at = 0; at < raw.size() || at == 0;) {
        const size_t n = std::min<size_t>(65535, raw.size() - at);
        z.push_back(at + n == raw.size()), z.push_back(n & 255), z.push_back(n >> 8 & 255);
        z.push_back(~n & 255), z.push_back(~n >> 8 & 255);
        z.insert(z.end(), raw.begin() + at, raw.begin() + at + n);
        at += n;
        if (at == raw.size()) break;
    }
    const uint32_t ad = s2 << 16 | s1;
    for (int i = 3; i >= 0; i--) z.push_back(static_cast<uint8_t>(ad >> (8 * i)));
    std::ofstream o(path, std::ios::binary);
    auto be = [&](uint32_t v) { for (int i = 3; i >= 0; i--) o.put(static_cast<char>(v >> (8 * i))); };
    auto chunk = [&](const char* t, const std::vector<uint8_t>& d) {
        be(static_cast<uint32_t>(d.size()));
        std::vector<uint8_t> td(t, t + 4);
        td.insert(td.end(), d.begin(), d.end());
        o.write(reinterpret_cast<const char*>(td.data()), td.size());
        be(crc(td.data(), td.size()) ^ 0xFFFFFFFF);
    };
    o.write("\x89PNG\r\n\x1a\n", 8);
    std::vector<uint8_t> ih;
    for (uint32_t v : {uint32_t(a.w), uint32_t(a.h)}) for (int i = 3; i >= 0; i--) ih.push_back(static_cast<uint8_t>(v >> (8 * i)));
    ih.insert(ih.end(), {8, 6, 0, 0, 0});
    chunk("IHDR", ih);
    chunk("IDAT", z);
    chunk("IEND", {});
}

std::vector<uint8_t> readAll(const char* p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}

// --- archives made here, for src/rpfread.h ---
using Bytes = std::vector<uint8_t>;
using rpfread::detail::Block;

template <class T> void put(Bytes& b, size_t at, T v) {
    if (b.size() < at + sizeof(T)) b.resize(at + sizeof(T));
    memcpy(b.data() + at, &v, sizeof(T));
}
void add(Bytes& b, const Bytes& o) { b.insert(b.end(), o.begin(), o.end()); }
void pad16(Bytes& b) { b.resize((b.size() + 15) / 16 * 16); }

uint8_t mul(int a, int b) {
    int r = 0;
    for (; b; b >>= 1, a = a << 1 ^ (a & 0x80 ? 0x11B : 0))
        if (b & 1) r ^= a;
    return static_cast<uint8_t>(r);
}
// AES-256 as FIPS 197 writes it, to encrypt with, and the tables the game's form of it has.
struct Aes {
    static const uint8_t* sbox() {
        static uint8_t s[256];
        if (!s[0])
            for (int x = 0; x < 256; x++) {
                int inv = 0;
                while (x && mul(x, inv) != 1) inv++;
                int v = 0x63;
                for (int k = 0; k < 5; k++) v ^= (inv << k | inv >> (8 - k)) & 255;
                s[x] = static_cast<uint8_t>(v);
            }
        return s;
    }
    uint8_t w[60][4];
    explicit Aes(const uint8_t* key) {
        memcpy(w, key, 32);
        for (int i = 8, rcon = 1; i < 60; i++) {
            uint8_t t[4];
            memcpy(t, w[i - 1], 4);
            if (i % 8 == 0) {
                const uint8_t f = t[0];
                for (int k = 0; k < 4; k++) t[k] = sbox()[k < 3 ? t[k + 1] : f];
                t[0] ^= rcon, rcon = mul(rcon, 2);
            } else if (i % 8 == 4) {
                for (uint8_t& b : t) b = sbox()[b];
            }
            for (int k = 0; k < 4; k++) w[i][k] = w[i - 8][k] ^ t[k];
        }
    }
    Block encrypt(Block s) const {
        for (int i = 0; i < 16; i++) s[i] ^= w[i / 4][i % 4];
        for (int round = 1; round <= 14; round++) {
            Block t;
            for (int i = 0; i < 16; i++) t[i] = sbox()[s[(i + 4 * (i % 4)) % 16]];
            for (int c = 0; c < 4; c++)
                for (int i = 0; i < 4; i++) {
                    const uint8_t* const a = t.data() + 4 * c;
                    s[4 * c + i] = w[4 * round + c][i] ^ (round == 14 ? a[i] : mul(a[i], 2) ^ mul(a[(i + 1) % 4], 3) ^ a[(i + 2) % 4] ^ a[(i + 3) % 4]);
                }
        }
        return s;
    }
    // the key as the game's exe has it: what it is for, the round words, the last round's tables
    Bytes blob(bool dec) const {
        Bytes b;
        put<uint32_t>(b, 0, dec ? 0x4E3B9B8E : 0x2718CE5D);
        for (int i = 0; i < 60; i++) {
            const uint8_t* const k = w[dec ? 4 * (14 - i / 4) + i % 4 : i];
            uint32_t v = 0;
            for (int r = 0; r < 4; r++)
                v = v << 8 | (dec && i >= 4 && i < 56 ? mul(k[r], 14) ^ mul(k[(r + 1) % 4], 11) ^ mul(k[(r + 2) % 4], 13) ^ mul(k[(r + 3) % 4], 9) : k[r]);
            put(b, b.size(), v);
        }
        const size_t at = b.size();
        b.resize(at + 16 * 256);
        for (int i = 0; i < 16; i++)
            for (int x = 0; x < 256; x++) {
                const uint8_t last = w[(dec ? 0 : 56) + i / 4][i % 4];
                if (dec) b[at + i * 256 + sbox()[x]] = static_cast<uint8_t>(x ^ last);
                else b[at + i * 256 + x] = sbox()[x] ^ last;
            }
        return b;
    }
    static Bytes tables(bool dec) {
        Bytes b;
        for (int i = 0; i < 16 * 256; i++) b.push_back(static_cast<uint8_t>(i));
        const size_t at = b.size();
        for (int x = 0; x < 256; x++) {
            const int in = dec ? sbox()[x] : x, s = dec ? x : sbox()[x];
            uint32_t v = dec ? mul(s, 14) << 24 | mul(s, 9) << 16 | mul(s, 13) << 8 | mul(s, 11) : mul(s, 2) << 24 | s << 16 | s << 8 | mul(s, 3);
            for (int r = 0; r < 4; r++, v = v >> 8 | v << 24)
                for (int c = 0; c < 4; c++) put(b, at + ((4 * c + (dec ? 13 : 5) * r) % 16 * 256 + in) * 4, v);
        }
        return b;
    }
};

// Made-up keys and IVs: bytes that count up from N.
template <class T> T counting(int n) {
    T t{};
    for (uint8_t& b : t) b = static_cast<uint8_t>(n++ * 7);
    return t;
}
using Key = std::array<uint8_t, 32>;
const Key kRootKey = counting<Key>(3), kTableKey = counting<Key>(50), kFileKey = counting<Key>(90);
const Block kRootIv = counting<Block>(140), kTableIv = counting<Block>(160), kFileIv = counting<Block>(180);
constexpr size_t kRecords = 0x1000, kRecordsEnd = 0x1060;  // where the test's exe has its key records

Bytes makeExe(uint32_t fileKeyId = 9) {
    Bytes d(0x60), h(0x1000);
    d.insert(d.end(), kRootIv.begin(), kRootIv.end());
    const struct { uint32_t id; Bytes blob; } keys[] = {
        {0x10000001, Aes(kRootKey.data()).blob(true)}, {7, Aes(kTableKey.data()).blob(true)}, {fileKeyId, Aes(kFileKey.data()).blob(false)}};
    size_t rec = 0;
    for (const auto& k : keys) {
        put<uint64_t>(d, rec, uint64_t(k.id) << 32 | 0x02000000), put<uint64_t>(d, rec + 8, 0x140002000 + d.size()), put<uint64_t>(d, rec + 16, k.blob.size());
        rec += 24;
        add(d, k.blob), pad16(d);
    }
    add(d, Aes::tables(true)), add(d, Aes::tables(false));
    h[0] = 'M', h[1] = 'Z', h[0x3C] = 0x80;
    memcpy(h.data() + 0x80, "PE\0\0", 4);
    put<uint16_t>(h, 0x86, 1), put<uint16_t>(h, 0x94, 240), put<uint64_t>(h, 0xB0, 0x140000000);
    memcpy(h.data() + 0x188, ".rdata", 6);
    put<uint32_t>(h, 0x194, 0x2000), put<uint32_t>(h, 0x198, static_cast<uint32_t>(d.size())), put<uint32_t>(h, 0x19C, 0x1000);
    add(h, d);
    return h;
}

struct File {
    uint64_t name;
    Bytes stored;
    uint64_t size;
    bool encrypted = false, small = false;  // small: placed by the column of 15 bytes
    int format = 0;                         // of its chunks
    std::vector<uint64_t> chunks;
};

// An RPF9 archive of FILES, the last one at its very end. W: how wide its index is.
Bytes makeRpf(const std::vector<File>& files, bool encrypted, int w) {
    struct Column { uint64_t hash; uint16_t stride; bool tail; };
    const Column cols[] = {{0x33F70DFAF2C50989, 24, false}, {0x4EAA16DD829995BC, 15, false}, {0x73BCB72DCE74F11F, 8, false},
                           {0x286030A358A789FB, 0x38, false}, {0xE0C12D7A5D4884C5, 8, true}};
    Bytes t;
    for (int pass = 0; pass < 2; pass++) {  // the first only finds how big the table is
        uint64_t at = t.size();
        const size_t n = files.size();
        Bytes desc, index(4 * n * w, 0xFF), tailIndex(n * w, 0xFF), data, tail;
        for (int j = 0; j < 5; j++) {
            Bytes& to = cols[j].tail ? tail : data;
            put<uint64_t>(desc, j * 24, cols[j].hash), put<uint32_t>(desc, j * 24 + 12, static_cast<uint32_t>(to.size())), put<uint64_t>(desc, j * 24 + 16, cols[j].stride);
            uint64_t place = at;
            int used = 0;
            size_t later = n * 8;  // where the chunks' entries go, behind the column
            for (size_t i = 0; i < n; i++) {
                const File& f = files[i];
                Bytes v(cols[j].stride);
                if (j == 0) put<uint64_t>(v, 0, place / 16), put<uint64_t>(v, 8, f.stored.size() / 16), put<uint64_t>(v, 16, f.size);
                if (j == 1) put<uint32_t>(v, 0, static_cast<uint32_t>(f.stored.size() / 16)), put<uint32_t>(v, 4, static_cast<uint32_t>(place / 16)), put<uint32_t>(v, 8, static_cast<uint32_t>(f.size));
                if (j == 2) put<uint64_t>(v, 0, f.name);
                if (j == 3) {
                    put<uint32_t>(v, 0, 9), put<uint16_t>(v, 4, 0x11);
                    memcpy(v.data() + 6, kFileIv.data(), 16);
                    const uint64_t stripes[] = {40, 24, 72, 33};
                    memcpy(v.data() + 0x18, stripes, 32);
                }
                place += f.stored.size();
                if (j == 0 && f.small || j == 1 && !f.small || j == 3 && !f.encrypted || j == 4 && f.chunks.empty()) continue;
                if (j == 4) {
                    put<uint32_t>(v, 0, static_cast<uint32_t>(later - used * 8)), put<uint16_t>(v, 4, static_cast<uint16_t>(f.chunks.size()));
                    v[7] = static_cast<uint8_t>(f.format);
                    for (uint64_t c : f.chunks) put(to, later, c), later += 8;
                    memcpy(to.data() + used * 8, v.data(), 8);
                } else {
                    add(to, v);
                }
                const uint32_t row = used++;
                memcpy(cols[j].tail ? tailIndex.data() + i * w : index.data() + (i * 4 + j) * w, &row, w);
            }
            to.resize((to.size() + 7) / 8 * 8);
        }
        t.assign(0x50, 0);
        memcpy(t.data(), "9FPR", 4);
        t[0x19] = 'z', t[0x1A] = 2, t[0x1C] = 0x40, t[0x20] = 5, t[0x22] = 1, t[0x2C] = static_cast<uint8_t>(w), t[0x2D] = 1, t[0x30] = 0x10;
        put<uint32_t>(t, 0x24, static_cast<uint32_t>(n));
        t[0x40] = 1, t[0x48] = 2, t[0x4C] = 24;
        put<uint32_t>(t, 0x50, 7);
        put<uint16_t>(t, 0x54, 0x11);
        t.insert(t.end(), kTableIv.begin(), kTableIv.end());
        t.resize(0x90);
        add(t, desc), add(t, index);
        t.resize((t.size() + 7) / 8 * 8);
        add(t, data), pad16(t);
        const size_t end = t.size();
        add(t, tailIndex);
        t.resize((t.size() + 7) / 8 * 8);
        add(t, tail), pad16(t);
        put<uint32_t>(t, 4, static_cast<uint32_t>(t.size())), put<uint32_t>(t, 8, static_cast<uint32_t>(end));
        if (!encrypted || !pass) continue;
        t[0x2E] = 9;
        const Aes root(kRootKey.data()), rest(kTableKey.data());
        auto cbc = [&](const Aes& a, Block iv, size_t from, size_t to) {
            for (; from < to; from += 16) {
                for (int i = 0; i < 16; i++) iv[i] ^= t[from + i];
                iv = a.encrypt(iv);
                memcpy(t.data() + from, iv.data(), 16);
            }
        };
        cbc(root, kRootIv, 0x40, 0x80), cbc(rest, kTableIv, 0x80, end), cbc(rest, kTableIv, end, t.size());
    }
    for (const File& f : files) add(t, f.stored);
    return t;
}

// D from FROM on, encrypted as the archives' files are: a stream of blocks counted up from the IV, on some of the bytes.
void encryptFile(Bytes& d, size_t from) {
    const Aes a(kFileKey.data());
    const size_t len = d.size() - from, end = len > 73 ? len - 33 : 40;
    for (size_t i = 0; i < len; i++) {
        if (i >= 40 && i < end && (i - 40) % 96 >= 24) continue;
        Block c = kFileIv;
        size_t carry = i / 16;
        for (int b = 15; b >= 0; b--) carry += c[b], c[b] = static_cast<uint8_t>(carry), carry >>= 8;
        d[from + i] ^= a.encrypt(c)[i % 16];
    }
}

Bytes zlibStored(const uint8_t* p, size_t n) {
    Bytes z = {0x78, 0x01, 1, static_cast<uint8_t>(n), static_cast<uint8_t>(n >> 8), static_cast<uint8_t>(~n), static_cast<uint8_t>(~n >> 8)};
    z.insert(z.end(), p, p + n);
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < n; i++) a = (a + p[i]) % 65521, b = (b + a) % 65521;
    for (uint32_t v : {b >> 8, b, a >> 8, a}) z.push_back(static_cast<uint8_t>(v));
    return z;
}

// TEXT in two chunks, the first a zlib stream and the second as it is, with FORMAT's descriptors.
File chunked(uint64_t name, const Bytes& text, int format, bool encrypted) {
    File f{name, Bytes(16), text.size(), encrypted, false, format, {}};  // 16 bytes before the chunks, which are at the end
    const size_t half = text.size() / 32 * 16;
    for (int i = 0; i < 2; i++) {
        const Bytes part(text.begin() + (i ? half : 0), i ? text.end() : text.begin() + half);
        Bytes z = i ? part : zlibStored(part.data(), part.size());
        const uint64_t stored = z.size(), codec = i ? 0 : 3, size = part.size();
        pad16(z);
        const uint64_t total = z.size(), pad = total - stored;
        f.chunks.push_back(format == 2   ? size >> 4 | total << 28 | pad << 58 | codec << 62
                           : format == 3 ? ((0x10000 - stored) & 0xFFFF) << 16 | ((0x10000 - size) & 0xFFFF) | codec << 60
                                         : size | total << 24 | pad << 52 | codec << 56);
        add(f.stored, z);
    }
    if (encrypted) encryptFile(f.stored, 16);
    return f;
}

// 1 + 258 * 40 times 'a' as one deflate stream behind two blocks of zeros.
constexpr size_t kLong = 1 + 258 * 40;
File deflated(uint64_t name, bool encrypted) {
    Bytes z;
    int bit = 0;
    auto bits = [&](uint32_t v, int n) {  // Huffman codes go in from their top bit
        for (int i = n - 1; i >= 0; i--, bit++) {
            if (bit % 8 == 0) z.push_back(0);
            z.back() |= (v >> i & 1) << bit % 8;
        }
    };
    bits(1, 1), bits(2, 2), bits(0x30 + 'a', 8);  // the last block, with the fixed codes
    for (int i = 0; i < 40; i++) bits(0xC5, 8), bits(0, 5);  // 258 bytes from 1 back
    bits(0, 7);
    pad16(z);
    if (encrypted) encryptFile(z, 0);
    File f{name, Bytes(32), kLong, encrypted, true, 0, {}};
    add(f.stored, z);
    return f;
}

rpfread::Source from(const Bytes& b, size_t size) {
    return {size, [&b](uint64_t at, void* out, size_t n) { return memcpy(out, b.data() + at, n), true; }};
}
rpfread::Source fromFile(std::ifstream& f) {
    f.seekg(0, std::ios::end);
    return {static_cast<uint64_t>(f.tellg()), [&f](uint64_t at, void* out, size_t n) {
                f.seekg(static_cast<std::streamoff>(at));
                return static_cast<bool>(f.read(static_cast<char*>(out), static_cast<std::streamsize>(n)));
            }};
}

void archiveTests() {
    using namespace rpfread;
    std::string why;
    Bytes out;
    {
        Key key;
        Block plain;
        for (int i = 0; i < 32; i++) key[i] = static_cast<uint8_t>(i);
        for (int i = 0; i < 16; i++) plain[i] = static_cast<uint8_t>(i * 0x11);
        const Block want = {0x8e, 0xa2, 0xb7, 0xca, 0x51, 0x67, 0x45, 0xbf, 0xea, 0xfc, 0x49, 0x90, 0x4b, 0x49, 0x60, 0x89};  // FIPS 197 C.3
        const Aes a(key.data());
        check("the cipher gives the standard's own example, both ways",
              a.encrypt(plain) == want && detail::rounds(plain, a.blob(false).data(), Aes::tables(false).data(), false) == want &&
                  detail::rounds(want, a.blob(true).data(), Aes::tables(true).data(), true) == plain);
    }
    const Bytes exe = makeExe();
    Keys keys;
    const bool have = readKeys(from(exe, exe.size()), keys, &why);
    check(("the keys and tables are found by their shape: " + why).c_str(), have && keys.at.size() == 3 && keys.sets.size() == 2);
    if (!have) return;

    Bytes text;
    for (int i = 0; i < 400; i++) text.push_back(static_cast<uint8_t>(i * i >> 3));
    const Bytes a(kLong, 'a');
    // each kind of file, then a chunked one that ends the archive; an archive with a plain table and one with an encrypted one
    Bytes rpf[2];
    for (int e = 0; e < 2; e++) {
        File asIs{0x11, text, 397};
        const File inner{0x77, makeRpf({asIs, deflated(0x12, false), deflated(0x13, true), chunked(0x22, text, 2, true), chunked(0x23, text, 3, true),
                                        chunked(0x24, text, 4, false), chunked(0x25, text, 4, true)}, e == 1, 2), 0};
        File archive = inner;
        archive.size = archive.stored.size();
        rpf[e] = makeRpf({{0x01, Bytes(32, 5), 32}, archive}, e == 1, 1);
        const char* const table = e ? "encrypted" : "plain";
        auto reads = [&](uint64_t name, const Bytes& want) {
            Keys k = keys;
            why.clear();
            return readNested(from(rpf[e], rpf[e].size()), k, 0x77, name, out, &why) && out == want;
        };
        const Bytes cut(text.begin(), text.begin() + 397);
        const struct { uint64_t name; const char* what; const Bytes& want; } files[] = {
            {0x11, "a file stored as it is", cut}, {0x12, "a deflated file", a}, {0x13, "a deflated and encrypted file", a},
            {0x22, "an encrypted file in chunks, form 2", text}, {0x23, "an encrypted file in chunks, form 3", text},
            {0x24, "a file in chunks, form 4", text}, {0x25, "an encrypted file in chunks, form 4", text}};
        for (const auto& f : files) {
            const bool ok = reads(f.name, f.want);
            check((std::string(f.what) + ", " + table + " tables " + why).c_str(), ok);
        }
        check("a file or an archive that isn't there gives a reason", !reads(0x99, text) && !why.empty() &&
                                                                          !readNested(from(rpf[e], rpf[e].size()), keys, 0x78, 0x11, out, &(why = "")) && !why.empty());
    }
    {  // the archive can't tell a wrong size in its table, the movie's own length can
        Bytes m = fontMovie();
        const uint64_t n = m.size();
        pad16(m);
        const File inner{0x77, makeRpf({{0x31, m, n}, {0x32, m, n - 1}, {0x33, m, 0}, {0x34, text, 397}}, true, 2), 0};
        File archive = inner;
        archive.size = archive.stored.size();
        const Bytes r = makeRpf({{0x01, Bytes(32, 5), 32}, archive}, true, 1);
        auto whole = [&](uint64_t name) {
            Keys k = keys;
            return readNested(from(r, r.size()), k, 0x77, name, out, &why) && gameatlas::wholeMovie(out);
        };
        check("a whole movie is taken; one byte short, empty or another kind of file isn't", whole(0x31) && !whole(0x32) && !whole(0x33) && !whole(0x34));
    }
    // broken input: never a crash, and a reason whenever there is no file
    int bad = 0, tries = 0, right = 0;
    auto attempt = [&](const Bytes& b, size_t size, Keys& k, uint64_t name, bool mustFail) {
        why.clear(), tries++;
        const bool ok = readNested(from(b, size), k, 0x77, name, out, &why);
        right += ok;
        if (ok ? mustFail : why.empty()) bad++;
    };
    for (const Bytes& b : rpf)
        for (size_t n = 0; n < b.size(); n++) attempt(b, n, keys, 0x25, true);
    printf("  archives cut off at each of their %d lengths\n", tries);
    check("an archive cut off anywhere is refused with a reason", !bad);
    tries = right = 0;
    for (const Bytes& b : rpf) {
        Bytes m = b;
        for (size_t i = 0; i < m.size(); i++) {
            const uint8_t was = m[i];
            for (int v : {0x00, 0xFF, was ^ 0x80, was ^ 1}) {
                m[i] = static_cast<uint8_t>(v);
                attempt(m, m.size(), keys, i % 2 ? 0x13 : 0x23, false);
            }
            m[i] = was;
        }
    }
    printf("  each byte of the archives changed: %d tries, %d still gave a file\n", tries, right);
    check("a changed archive gives a file or a reason", !bad && right < tries);
    auto withExe = [&](const Bytes& x, size_t size) {
        Keys k;
        why.clear();
        if (!readKeys(from(x, size), k, &why)) return bad += why.empty(), false;
        return readNested(from(rpf[1], rpf[1].size()), k, 0x77, 0x25, out, &why) && out == text;
    };
    check("the game exe's keys open the encrypted archive", withExe(exe, exe.size()));
    check("without the file's key it is refused with a reason", !withExe(makeExe(10), exe.size()) && why.find("key") != std::string::npos);
    Bytes x = exe;
    x[kRecordsEnd + 16 + 40] ^= 1;  // the first key's round words
    check("with a wrong key for the tables it is refused with a reason", !withExe(x, x.size()) && !why.empty());
    x = exe;
    x[kRecordsEnd + 16 + 2 * 4352 + 40] ^= 1;  // the third's
    check("with a wrong key for the file it is refused with a reason", !withExe(x, x.size()) && !why.empty());
    for (size_t n = 0; n < exe.size(); n += n < 0x1100 ? 1 : 509)
        if (withExe(exe, n)) bad++;
    for (size_t i = 0; i < exe.size(); i += i < 0x200 || i >= kRecords && i < kRecordsEnd ? 1 : 211) {
        x = exe;
        for (int v : {0x00, 0xFF, exe[i] ^ 0x80}) x[i] = static_cast<uint8_t>(v), withExe(x, x.size());
    }
    check("an exe cut off or changed anywhere gives no crash, and a reason when it has no keys", !bad);
}

// The two movies from the archives in the folder GAME, against FONTS and ICONS.
void realTests(const std::string& game, const Bytes& fonts, const Bytes& icons) {
    std::ifstream exe(game + "/game_scarlett_master.exe", std::ios::binary), rpf(game + "/data.rpf", std::ios::binary);
    rpfread::Keys k;
    std::string why;
    Bytes out;
    check("the game exe's keys and tables", rpfread::readKeys(fromFile(exe), k, &why));
    check("the font movie is the same byte for byte",
          rpfread::readNested(fromFile(rpf), k, 0x3684a0e01062e673, 0x59491bd4a284bc97, out, &why) && gameatlas::wholeMovie(out) && out == fonts);
    check("the icon movie is the same byte for byte",
          rpfread::readNested(fromFile(rpf), k, 0x0da2a1bf8b5ab21e, 0x12b1b22302df9d6f, out, &why) && gameatlas::wholeMovie(out) && out == icons);
    if (!why.empty()) printf("  %s\n", why.c_str());
}
}  // namespace

int main(int argc, char** argv) {
    using namespace gameatlas;
    Atlas a;
    std::string why;
    const bool ok = build(fontMovie(), iconMovie(), 20.48f, 1.f, a, &why);  // em 20.48 px: 1000 twips to 1 px
    check(("the made-up movies build: " + why).c_str(), ok);
    if (ok) {
        check("one font, named testfont, with A and space", a.fonts.size() == 1 && a.fonts[0].name == "testfont" &&
                                                              a.fonts[0].glyphs.count('A') && a.fonts[0].glyphs.count(' '));
        const Place& A = a.fonts[0].glyphs['A'];
        printf("  A: %d,%d %dx%d origin %.1f,%.1f advance %.2f; ascent %.2f\n", A.x, A.y, A.w, A.h, A.originX, A.originY,
               A.advance, a.fonts[0].ascent);
        check("A is about 10 x 14 px, its pen point at its bottom left, advance 12.3 px",
              A.w >= 10 && A.w <= 12 && A.h >= 14 && A.h <= 16 && A.originX == 0 && A.originY >= 14 && std::fabs(A.advance - 12.288f) < 0.01f &&
                  std::fabs(a.fonts[0].ascent - 18.432f) < 0.01f);
        const uint32_t mid = a.px[static_cast<size_t>(A.y + A.h / 2) * a.w + A.x + A.w / 2];
        check("A's middle is opaque white", mid == 0xFFFFFFFFu);
        check("space has no pixels and advances 6 px", a.fonts[0].glyphs[' '].w == 0 && std::fabs(a.fonts[0].glyphs[' '].advance - 6.144f) < 0.01f);
        const bool has = a.icons.count("Main_Button_1");
        check("the export is an icon by its short name", has);
        if (has) {
            const Place& I = a.icons["Main_Button_1"];
            printf("  icon: %d,%d %dx%d\n", I.x, I.y, I.w, I.h);
            check("the icon is the two placed boxes: about 40 x 10 px", I.w >= 40 && I.w <= 42 && I.h >= 10 && I.h <= 12);
            const uint32_t l = a.px[static_cast<size_t>(I.y + 5) * a.w + I.x + 5], r = a.px[static_cast<size_t>(I.y + 5) * a.w + I.x + 35];
            check("both halves are opaque red", l == 0xFFFF0000u && r == 0xFFFF0000u);
        }
    }
    {  // one font alone at twice the size: no icons, places twice as big
        Atlas one;
        std::string w;
        const bool okOne = build(fontMovie(), iconMovie(), 40.96f, 2.f, one, &w, "TESTFONT");
        const Place& A2 = okOne && one.fonts.size() == 1 ? one.fonts[0].glyphs['A'] : Place{};
        printf("  testfont alone at 40.96: A %dx%d advance %.2f; %zu icons\n", A2.w, A2.h, A2.advance, one.icons.size());
        check("one font alone (its name in any case): only it, no icons, glyphs twice the size at twice the em",
              okOne && one.fonts.size() == 1 && one.icons.empty() && A2.w >= 20 && A2.w <= 23 && fabsf(A2.advance - 24.576f) < 0.02f);
        check("a font the movie hasn't is refused", !build(fontMovie(), iconMovie(), 32.f, 1.f, one, &w, "nofont") && w.find("nofont") != std::string::npos);
    }
    {  // a distance field: inside 1, outside 0, 0.5 on the outline, SPREAD pixels of padding each side; no icons
        Atlas f;
        std::string w;
        const bool okF = build(fontMovie(), iconMovie(), 40.96f, 1.f, f, &w, nullptr, 4.f);  // A is 20 x 28 px here
        const Place& A = okF ? f.fonts[0].glyphs['A'] : Place{};
        auto at = [&](int x, int y) { return f.px[static_cast<size_t>(A.y + y) * f.w + A.x + x] >> 24; };
        const unsigned mid = at(A.w / 2, A.h / 2), corner = at(0, 0), edge = at(4, A.h / 2);  // x 4: the left outline
        printf("  field: A %dx%d origin %.0f,%.0f; middle %u, corner %u, on the left edge %u; %zu icons\n", A.w, A.h, A.originX, A.originY, mid, corner,
               edge, f.icons.size());
        check("a distance field: 255 well inside, 0 outside, about 128 on the outline, the pen point moved by the padding, no icons",
              okF && mid == 255 && corner == 0 && edge > 90 && edge < 170 && A.originX == 4 && f.icons.empty() && f.spread == 4.f);
    }
    {
        Atlas n;
        std::string w;
        check("without the icon movie: one font and a distance field build, an atlas with icons is refused",
              build(fontMovie(), {}, 20.f, 1.f, n, &w, "testfont") && build(fontMovie(), {}, 20.f, 1.f, n, &w, nullptr, 4.f) &&
                  !build(fontMovie(), {}, 20.f, 1.f, n, &w) && !w.empty());
    }
    archiveTests();
    if (argc == 4) realTests(argv[1], readAll(argv[2]), readAll(argv[3]));
    std::vector<uint8_t> junk = {'G', 'F', 'X', 10, 0, 0};
    check("a cut-off movie is refused", !build(junk, iconMovie(), 20.f, 1.f, a, &why) && !why.empty());
    if (argc == 3) {
        Atlas g;
        const bool built = build(readAll(argv[1]), readAll(argv[2]), 32.f, 1.f, g, &why);
        check(("the game's movies build: " + why).c_str(), built);
        if (built) {
            size_t glyphs = 0;
            for (const Font& f : g.fonts) glyphs += f.glyphs.size();
            printf("  %d x %d, %zu fonts, %zu glyphs, %zu icons\n", g.w, g.h, g.fonts.size(), glyphs, g.icons.size());
            for (const auto& [n, p] : g.icons) printf("  %s %dx%d\n", n.c_str(), p.w, p.h);
            writePng("atlastest.png", g);
            Atlas big, all64;
            const bool b1 = build(readAll(argv[1]), readAll(argv[2]), 180.f, 1.f, big, &why, "pricedown");
            const bool b2 = build(readAll(argv[1]), readAll(argv[2]), 64.f, 2.f, all64, &why);
            printf("  pricedown alone at 180: %d x %d; every font at 64: %d x %d\n", big.w, big.h, all64.w, all64.h);
            check("the game's pricedown alone at 180 px and every font at 64 px build", b1 && b2);
            if (b1) writePng("atlastest-pricedown180.png", big);
            Atlas field;
            const bool b3 = build(readAll(argv[1]), readAll(argv[2]), 48.f, 1.f, field, &why, nullptr, 6.f);
            printf("  every font as a distance field at 48, spread 6: %d x %d\n", field.w, field.h);
            check("the game's fonts as distance fields build", b3);
            if (b3) writePng("atlastest-sdf.png", field);
        }
    }
    printf(g_fail ? "%d FAILED\n" : "all passed\n", g_fail);
    return g_fail ? 1 : 0;
}
