// visedraw.h. A picture on screen is never changed in place: the overlay draws a list by texture id a little later, so
// new pixels go into another texture while the old one may still be in a list. A texture let go is made 1 pixel big and
// used again, since the overlay's texture ids are never given back.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "visedraw.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>
#include <vector>

namespace visedraw {
namespace {

constexpr uint64_t kFramesShown = 3;  // a texture drawn this many frames ago is in no list any more
constexpr size_t kMaxTints = 4;       // tinted copies kept for one canvas

struct Picture {
    int texture = -1;
    size_t bytes = 0;
    uint64_t drawn = 0;  // the owner's frame it was last drawn in, 0: never
};
struct Tint {
    uint32_t rgb;
    Picture pic;
};
struct Canvas {
    uint32_t w = 0, h = 0;
    std::vector<uint32_t> px;  // premultiplied BGRA, to make the tinted copies from
    Picture pic;
    std::vector<Tint> tints;
};
struct Owner {
    uint64_t frame = 1;
    size_t bytes = 0;  // every picture below
    std::map<uint32_t, Canvas> canvases;
    std::vector<Picture> leaving;
};

std::mutex g_lock;
std::map<const void*, Owner> g_owners;
std::vector<int> g_free;  // textures of 1 pixel, for the next picture
uint32_t g_nextId = 1;

bool sizeOk(uint32_t w, uint32_t h) { return w && h && w <= kMaxSide && h <= kMaxSide; }
bool sizeOk(const void* pixels, uint32_t w, uint32_t h, uint32_t stride) {
    return pixels && sizeOk(w, h) && (!stride || stride >= w * 4);
}
size_t bytesOf(uint32_t w, uint32_t h) { return size_t(w) * h * 4; }

std::vector<uint32_t> premultiplied(const void* pixels, uint32_t w, uint32_t h, uint32_t stride) {
    std::vector<uint32_t> out(size_t(w) * h);
    const size_t step = stride ? stride : size_t(w) * 4;
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t* p = static_cast<const uint8_t*>(pixels) + step * y;
        for (uint32_t x = 0; x < w; x++, p += 4) {
            const uint32_t a = p[3];
            auto c = [a](uint32_t v) { return (v * a + 127) / 255; };
            out[size_t(y) * w + x] = a << 24 | c(p[0]) << 16 | c(p[1]) << 8 | c(p[2]);
        }
    }
    return out;
}
std::vector<uint32_t> tinted(const std::vector<uint32_t>& px, uint32_t rgb) {
    std::vector<uint32_t> out(px.size());
    const uint32_t r = rgb >> 16 & 255, g = rgb >> 8 & 255, b = rgb & 255;
    for (size_t i = 0; i < px.size(); i++) {
        const uint32_t p = px[i];
        out[i] = (p & 0xFF000000) | ((p >> 16 & 255) * r + 127) / 255 << 16 | ((p >> 8 & 255) * g + 127) / 255 << 8 |
                 ((p & 255) * b + 127) / 255;
    }
    return out;
}

// ---- With g_lock held ----
int newTexture(const std::vector<uint32_t>& px, uint32_t w, uint32_t h) {
    if (!g_free.empty() && setTexturePixels(g_free.back(), px.data(), static_cast<int>(w), static_cast<int>(h))) {
        const int t = g_free.back();
        g_free.pop_back();
        return t;
    }
    return createTextureFromPixels(px.data(), static_cast<int>(w), static_cast<int>(h));
}
void letGo(int texture) {
    const uint32_t none = 0;
    setTexturePixels(texture, &none, 1, 1);
    releaseTexture(texture);  // its bitmap too
    g_free.push_back(texture);
}
bool onScreen(const Owner& o, const Picture& p) { return p.drawn && o.frame - p.drawn < kFramesShown; }
void retire(Owner& o, const Picture& p) {
    if (onScreen(o, p)) return o.leaving.push_back(p);
    o.bytes -= p.bytes;
    letGo(p.texture);
}
void retireTints(Owner& o, Canvas& c) {
    for (const Tint& t : c.tints) retire(o, t.pic);
    c.tints.clear();
}
// The tinted copies not drawn lately go first when there is no room
bool makeRoom(Owner& o, size_t bytes) {
    for (auto& [id, c] : o.canvases) {
        if (o.bytes + bytes <= kMaxBytes) return true;
        c.tints.erase(std::remove_if(c.tints.begin(), c.tints.end(), [&](const Tint& t) {
            if (onScreen(o, t.pic)) return false;
            retire(o, t.pic);
            return true;
        }), c.tints.end());
    }
    return o.bytes + bytes <= kMaxBytes;
}
Canvas* find(const void* owner, uint32_t id, Owner** o) {
    const auto it = g_owners.find(owner);
    if (it == g_owners.end()) return nullptr;
    *o = &it->second;
    const auto c = it->second.canvases.find(id);
    return c == it->second.canvases.end() ? nullptr : &c->second;
}
Result canAdd(const void* owner, size_t bytes) {
    const auto it = g_owners.find(owner);
    if (it == g_owners.end()) return bytes <= kMaxBytes ? Result::Ok : Result::NoRoom;
    return it->second.canvases.size() < kMaxCanvases && makeRoom(it->second, bytes) ? Result::Ok : Result::NoRoom;
}

// A new canvas. PIXELS null: see-through. Takes g_lock itself.
Result create(const void* owner, const void* pixels, uint32_t w, uint32_t h, uint32_t stride, uint32_t* id) {
    const size_t bytes = bytesOf(w, h);
    {
        std::lock_guard<std::mutex> lock(g_lock);
        if (const Result r = canAdd(owner, bytes); r != Result::Ok) return r;
    }
    std::vector<uint32_t> px = pixels ? premultiplied(pixels, w, h, stride) : std::vector<uint32_t>(size_t(w) * h);
    std::lock_guard<std::mutex> lock(g_lock);
    if (const Result r = canAdd(owner, bytes); r != Result::Ok) return r;  // another thread of the plugin's meanwhile
    const int texture = newTexture(px, w, h);
    if (texture < 0) return Result::NoRoom;
    Owner& o = g_owners[owner];
    o.bytes += bytes;
    Canvas& c = o.canvases[*id = g_nextId++];
    c.w = w, c.h = h, c.px = std::move(px), c.pic = {texture, bytes, 0};
    return Result::Ok;
}

}  // namespace

Result canvasCreate(const void* owner, const void* pixels, uint32_t w, uint32_t h, uint32_t stride, uint32_t* id) {
    return owner && id && sizeOk(pixels, w, h, stride) ? create(owner, pixels, w, h, stride, id) : Result::BadArg;
}
Result canvasCreate(const void* owner, uint32_t w, uint32_t h, uint32_t* id) {
    return owner && id && sizeOk(w, h) ? create(owner, nullptr, w, h, 0, id) : Result::BadArg;
}

Result canvasUpdate(const void* owner, uint32_t id, const void* pixels, uint32_t w, uint32_t h, uint32_t stride) {
    if (!sizeOk(pixels, w, h, stride)) return Result::BadArg;
    Owner* o = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        if (!find(owner, id, &o)) return Result::NotFound;
    }
    std::vector<uint32_t> px = premultiplied(pixels, w, h, stride);
    std::lock_guard<std::mutex> lock(g_lock);
    Canvas* c = find(owner, id, &o);
    if (!c) return Result::NotFound;
    const size_t bytes = bytesOf(w, h);
    const bool shown = onScreen(*o, c->pic);
    if (!makeRoom(*o, shown ? bytes : bytes - std::min(bytes, c->pic.bytes))) return Result::NoRoom;
    if (shown) {
        const int texture = newTexture(px, w, h);
        if (texture < 0) return Result::NoRoom;
        retire(*o, c->pic);
        o->bytes += bytes;
        c->pic = {texture, bytes, 0};
    } else {
        if (!setTexturePixels(c->pic.texture, px.data(), static_cast<int>(w), static_cast<int>(h))) return Result::NoRoom;
        o->bytes = o->bytes - c->pic.bytes + bytes;
        c->pic.bytes = bytes;
    }
    retireTints(*o, *c);
    c->w = w, c->h = h, c->px = std::move(px);
    return Result::Ok;
}

Result canvasUpdate(const void* owner, uint32_t id, const void* pixels, size_t bytes, uint32_t stride) {
    uint32_t w = 0, h = 0;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        Owner* o = nullptr;
        const Canvas* c = find(owner, id, &o);
        if (!c) return Result::NotFound;
        w = c->w, h = c->h;
    }
    const size_t row = size_t(w) * 4, step = stride ? stride : row;
    if (bytes < step * (h - 1) + row) return Result::BadArg;  // the last row needs no gap after it
    return canvasUpdate(owner, id, pixels, w, h, stride);
}

Result canvasDraw(const void* owner, uint32_t id, float x, float y, float w, float h, uint32_t tint) {
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(w) || !std::isfinite(h) || !(w > 0) || !(h > 0))
        return Result::BadArg;
    std::lock_guard<std::mutex> lock(g_lock);
    Owner* o = nullptr;
    Canvas* c = find(owner, id, &o);
    if (!c) return Result::NotFound;
    if (!(tint & 255)) return Result::Ok;  // nothing to see
    Picture* pic = &c->pic;
    if (const uint32_t rgb = tint >> 8; rgb != 0xFFFFFF) {
        auto t = std::find_if(c->tints.begin(), c->tints.end(), [&](const Tint& k) { return k.rgb == rgb; });
        if (t == c->tints.end()) {
            if (c->tints.size() >= kMaxTints) {
                t = std::min_element(c->tints.begin(), c->tints.end(), [](const Tint& a, const Tint& b) { return a.pic.drawn < b.pic.drawn; });
                retire(*o, t->pic);
                c->tints.erase(t);
            }
            const size_t bytes = bytesOf(c->w, c->h);
            if (!makeRoom(*o, bytes)) return Result::NoRoom;
            const int texture = newTexture(tinted(c->px, rgb), c->w, c->h);
            if (texture < 0) return Result::NoRoom;
            o->bytes += bytes;
            c->tints.push_back({rgb, {texture, bytes, 0}});
            t = c->tints.end() - 1;
        }
        pic = &t->pic;
    }
    pic->drawn = o->frame;
    drawImage(pic->texture, x, y, w, h, static_cast<float>(tint & 255) / 255.f);
    return Result::Ok;
}

Result canvasDestroy(const void* owner, uint32_t id) {
    std::lock_guard<std::mutex> lock(g_lock);
    Owner* o = nullptr;
    Canvas* c = find(owner, id, &o);
    if (!c) return Result::NotFound;
    retireTints(*o, *c);
    retire(*o, c->pic);
    o->canvases.erase(id);
    return Result::Ok;
}

void canvasDropAll(const void* owner) {
    std::lock_guard<std::mutex> lock(g_lock);
    const auto it = g_owners.find(owner);
    if (it == g_owners.end()) return;
    for (const auto& [id, c] : it->second.canvases) {
        for (const Tint& t : c.tints) letGo(t.pic.texture);
        letGo(c.pic.texture);
    }
    for (const Picture& p : it->second.leaving) letGo(p.texture);
    g_owners.erase(it);
}

void canvasFrame(const void* owner) {
    std::lock_guard<std::mutex> lock(g_lock);
    const auto it = g_owners.find(owner);
    if (it == g_owners.end()) return;
    Owner& o = it->second;
    ++o.frame;
    o.leaving.erase(std::remove_if(o.leaving.begin(), o.leaving.end(), [&](const Picture& p) {
        if (onScreen(o, p)) return false;
        o.bytes -= p.bytes;
        letGo(p.texture);
        return true;
    }), o.leaving.end());
}

bool Clips::push(float x, float y, float w, float h) {
    // Refused ones are on top of the open ones: once one was refused, the next are too, so each pop finds its own
    if (refused_ || open_ >= kMaxOpen || !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(w) || !std::isfinite(h))
        return ++refused_, false;
    clipBegin(x, y, std::max(0.f, w), std::max(0.f, h));
    return ++open_, true;
}
bool Clips::pop() {
    if (refused_) return --refused_, true;
    if (!open_) return false;
    clipEnd();
    return --open_, true;
}
void Clips::closeAll() {
    for (refused_ = 0; open_; --open_) clipEnd();
}

}  // namespace visedraw
