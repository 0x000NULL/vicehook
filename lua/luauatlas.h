// The game's fonts and button icons for vise.gameui.game_atlas and vise.ui.draw_game_atlas: one page of places, each
// glyph in a cell as high as its font's line. ViceHook keeps the glyphs (a distance field, so they take any colour) and
// the icons in two pictures, so the page itself is no picture: draw() finds the cells under a part of the page and
// draws what they stand for.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "../menu/luahost.h"

namespace lu {

class GameAtlas {
public:
    struct Glyph { uint32_t code; int x, y, w, h; float xoff, advance; };
    struct Font {
        std::string name;
        float ascent = 0, descent = 0, cap = 0;
        int line = 0, pad = 0;
        std::vector<Glyph> glyphs;
    };
    struct Icon { std::string name; int x, y, w, h; };
    static constexpr int kWidth = 2048;

    // 1 ready, 0 being made (ask again on a later frame), -1 failed: error() says why
    int ask(lh::Game& g) {
        int w = 0, h = 0;
        float em = 0;
        const int glyphs = g.atlasSdf("", &sdf_, &w, &h, &em_, &spread_);
        const int icons = g.atlas(&picture_, &w, &h, &em);
        if (glyphs < 0 || icons < 0) {
            error_ = glyphs < 0 ? g.atlasSdfError("") : g.atlasError();
            if (error_.empty()) error_ = "the game's fonts can't be read";
            return -1;
        }
        if (!glyphs || !icons) return 0;
        if (cells_.empty()) build(g);
        if (!cells_.empty()) return 1;
        error_ = "the game's fonts are empty";
        return -1;
    }
    const std::string& error() const { return error_; }
    const std::vector<Font>& fonts() const { return fonts_; }
    const std::vector<Icon>& icons() const { return icons_; }
    int height() const { return height_; }
    float em() const { return em_; }

    // The part u0, v0 to u1, v1 of the page (0 to 1) over x, y, w, h (fractions of the window). A glyph takes RGBA, an
    // icon keeps its colours and takes only the opacity.
    void draw(lh::Game& g, float x, float y, float w, float h, double u0, double v0, double u1, double v1, uint32_t rgba) const {
        const double ax = u0 * kWidth, ay = v0 * height_, bx = u1 * kWidth, by = v1 * height_;
        if (!(bx > ax && by > ay)) return;
        const double sx = w / (bx - ax), sy = h / (by - ay);
        for (const Row& r : rows_) {
            if (r.y >= by) break;
            if (r.y + r.h <= ay) continue;
            for (size_t i = r.first; i < r.end; i++) {
                const Cell& c = cells_[i];
                if (c.x >= bx) break;
                const double x0 = std::max<double>(ax, c.x), x1 = std::min<double>(bx, c.x + c.w);
                const double y0 = std::max<double>(ay, c.y), y1 = std::min<double>(by, c.y + c.h);
                if (!(x1 > x0 && y1 > y0)) continue;
                const float px = static_cast<float>(c.px + (x0 - c.x)), py = static_cast<float>(c.py + (y0 - c.y));
                const float pw = static_cast<float>(x1 - x0), ph = static_cast<float>(y1 - y0);
                const float dx = static_cast<float>(x + (x0 - ax) * sx), dy = static_cast<float>(y + (y0 - ay) * sy);
                const float dw = static_cast<float>(pw * sx), dh = static_cast<float>(ph * sy);
                if (c.icon) g.drawImagePart(picture_, px, py, pw, ph, dx, dy, dw, dh, static_cast<float>(rgba & 255) / 255);
                else g.drawImagePartSdf(sdf_, px, py, pw, ph, dx, dy, dw, dh, rgba, spread_);
            }
        }
    }

private:
    struct Cell { double x, y, w, h; int px, py; bool icon; };  // on the page, and its corner in the real picture
    struct Row { int y, h; size_t first, end; };

    void build(lh::Game& g) {
        std::string name;
        float ascent = 0, descent = 0;
        for (int i = 0; i < 256 && g.atlasFont(i, &name, &ascent, &descent); i++) {
            Font f;
            f.name = name, f.ascent = ascent, f.descent = descent;
            f.line = static_cast<int>(std::ceil(ascent + descent));
            std::vector<std::pair<uint32_t, VhAtlasPlace>> places;
            float over = spread_;  // how far a glyph reaches past its line, above or below
            auto take = [&](uint32_t from, uint32_t to) {
                for (uint32_t code = from; code <= to; code++) {
                    VhAtlasPlace p{};
                    if (!g.atlasSdfGlyph("", name, code, &p)) continue;
                    if (p.w > kWidth / 2 || p.w < 0 || p.h < 0) continue;
                    places.emplace_back(code, p);
                    if (p.w && p.h) over = std::max({over, p.originY - ascent, static_cast<float>(p.h) - p.originY - descent});
                    if (code == 'H') f.cap = p.originY - spread_;
                }
            };
            take(0x20, 0x17F), take(0x2010, 0x2044), take(0x20AC, 0x20AC), take(0x2122, 0x2122);
            if (places.empty()) continue;
            f.pad = static_cast<int>(std::ceil(over));
            const int high = f.line + 2 * f.pad;
            newRow(high);
            for (const auto& [code, p] : places) {
                const int x = place(p.w, high);
                f.glyphs.push_back({code, x, rows_.back().y, p.w, high, -p.originX, p.advance});
                if (p.w && p.h) cells_.push_back({double(x), rows_.back().y + f.pad + double(ascent) - p.originY, double(p.w), double(p.h), p.x, p.y, false});
                rows_.back().end = cells_.size();
            }
            fonts_.push_back(std::move(f));
        }
        std::vector<std::pair<std::string, VhAtlasPlace>> icons;
        for (int i = 0; i < 1024 && g.atlasIconName(i, &name); i++) {
            VhAtlasPlace p{};
            if (g.atlasIcon(name, &p) && p.w > 0 && p.h > 0 && p.w <= kWidth) icons.emplace_back(name, p);
        }
        std::stable_sort(icons.begin(), icons.end(), [](const auto& a, const auto& b) { return a.second.h > b.second.h; });
        if (!icons.empty()) newRow(icons[0].second.h);
        for (const auto& [icon, p] : icons) {
            const int x = place(p.w, p.h);
            icons_.push_back({icon, x, rows_.back().y, p.w, p.h});
            cells_.push_back({double(x), double(rows_.back().y), double(p.w), double(p.h), p.x, p.y, true});
            rows_.back().end = cells_.size();
        }
        if (!rows_.empty()) height_ = rows_.back().y + rows_.back().h + 1;
    }
    void newRow(int h) {
        const int y = rows_.empty() ? 1 : rows_.back().y + rows_.back().h + 1;
        rows_.push_back({y, h, cells_.size(), cells_.size()});
        at_ = 1;
    }
    int place(int w, int h) {  // the x of the next W pixels, in a new row of H when this one is full
        if (at_ + w + 1 > kWidth) newRow(h);
        const int x = at_;
        return at_ += w + 1, x;
    }

    int sdf_ = -1, picture_ = -1, height_ = 0, at_ = 1;
    float em_ = 32, spread_ = 4;
    std::string error_;
    std::vector<Font> fonts_;
    std::vector<Icon> icons_;
    std::vector<Cell> cells_;
    std::vector<Row> rows_;
};

}  // namespace lu
