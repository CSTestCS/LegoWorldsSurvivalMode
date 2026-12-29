// The sample world of a biome as something to look at: a block of land, cut off at the sides so its layers show, with the water in it.
#pragma once
#include "biome.h"

namespace studio {
struct Land { Mesh ground, water; float low = 0, high = 0, across = 0; std::vector<std::string> strange; };  // strange: bricks the app doesn't know
// What a kind of brick looks like. The game mixes two shades of every material.
struct Shades {
    const std::vector<sm::Material>& all; std::map<std::string, int> known;
    int find(const std::string& id) { auto it = known.find(id); if (it != known.end()) return it->second; int i = sm::findMaterial(all, id); if (i < 0) if (const char* like = sm::soundsLike(id)) i = sm::findMaterial(all, like); return known[id] = i; }
    void of(const std::string& id, uint32_t dice, uint8_t* c) { const int i = find(id); static const float none[3] = {.6f, .6f, .6f}; const float *a = i < 0 ? none : all[size_t(i)].rgb, *b = i < 0 ? none : all[size_t(i)].rgb2, t = float(dice % 97) / 97; for (int k = 0; k < 3; k++) c[k] = uint8_t(std::clamp(a[k] + (b[k] - a[k]) * t, 0.f, 1.f) * 255 + .5f); c[3] = 255; }
};
// Units: one stud is 1 wide, one plate .4 high; the middle is at 0 and the water at height 0. step: only every so many studs, for a small picture.
inline Land landOf(const biome::Sample& s, const std::vector<sm::Material>& materials, int step = 1) {
    Land o; Shades look{materials, {}}; const int n = s.side / step; const float half = float(n * step) / 2, plate = biome::kPlate / biome::kCell; o.across = float(n * step);
    int low = 1 << 30, high = -(1 << 30); for (auto& c : s.v) { low = std::min(low, c.top); high = std::max(high, c.top); } const int floor = std::max(-400, std::min(low, 0) - 26); o.low = float(floor) * plate; o.high = float(std::max(high, 0)) * plate;
    auto dice = [](int x, int y, int z) { uint32_t h = uint32_t(x) * 73856093u ^ uint32_t(y) * 19349663u ^ uint32_t(z) * 83492791u; h ^= h >> 13; h *= 0x5bd1e995u; return h ^ h >> 15; };
    auto quad = [](Mesh& m, Vec a, Vec b, Vec c, Vec d, Vec nrm, const uint8_t* rgb) { for (const Vec& p : {a, b, c, a, c, d}) { Vertex v{p, nrm}; std::copy_n(rgb, 4, v.c); m.push_back(v); } };
    auto at = [&](int x, int z) -> const biome::Column& { return s.at(x * step, z * step); };
    // The bricks of a column from its top down to "to", as pieces of one material.
    auto pieces = [&](const biome::Column& c, int to, auto&& each) { int y = c.top; for (auto& p : c.layers) { if (y <= to) return; const int e = std::max(to, y - p.plates); each(p.brick, y, e); y = e; } if (y > to) each((const biome::Brick*)nullptr, y, to); };
    auto color = [&](const biome::Brick* b, int x, int y, int z, uint8_t* c) { const uint32_t d = dice(x, y, z); if (b && b->colored) { for (int k = 0; k < 3; k++) c[k] = uint8_t((b->rgb[0][k] + (b->rgb[1][k] - b->rgb[0][k]) * float(d % 97) / 97) * 255 + .5f); c[3] = 255; } else look.of(b ? b->type : s.rest.empty() ? "Stone" : s.rest, d, c); };
    o.ground.reserve(size_t(n) * size_t(n) * 14); uint8_t wet[4]; look.of(s.water, 0, wet);
    for (int z = 0; z < n; z++) for (int x = 0; x < n; x++) {
        const biome::Column& c = at(x, z); const float x0 = float(x * step) - half, x1 = x0 + float(step), z0 = float(z * step) - half, z1 = z0 + float(step), y = float(c.top) * plate; uint8_t rgb[4];
        color(c.layers.empty() ? nullptr : c.layers[0].brick, x, 0, z, rgb); quad(o.ground, {x0, y, z0}, {x0, y, z1}, {x1, y, z1}, {x1, y, z0}, {0, 1, 0}, rgb);
        const struct { int dx, dz; Vec a, b, n; } side[4] = {{1, 0, {x1, 0, z1}, {x1, 0, z0}, {1, 0, 0}}, {-1, 0, {x0, 0, z0}, {x0, 0, z1}, {-1, 0, 0}}, {0, 1, {x0, 0, z1}, {x1, 0, z1}, {0, 0, 1}}, {0, -1, {x1, 0, z0}, {x0, 0, z0}, {0, 0, -1}}};
        for (auto& w : side) {
            const int nx = x + w.dx, nz = z + w.dz; const bool edge = nx < 0 || nz < 0 || nx >= n || nz >= n; const int to = edge ? floor : at(nx, nz).top;
            if (to < c.top) pieces(c, to, [&](const biome::Brick* b, int from, int down) {
                uint8_t q[4]; const int tall = edge ? 9 : 3; for (int top = from; top > down; top -= tall) { const int end = std::max(down, top - tall); color(b, x * 4 + w.dx, top, z * 4 + w.dz, q); const Vec up{0, float(top) * plate, 0}, dn{0, float(end) * plate, 0}; quad(o.ground, w.a + up, w.a + dn, w.b + dn, w.b + up, w.n, q); }
            });
            if (edge && c.top < 0) { const Vec dn{0, y, 0}; quad(o.water, w.a, w.a + dn, w.b + dn, w.b, w.n, wet); }
        }
        if (c.top < 0) quad(o.water, {x0, 0, z0}, {x0, 0, z1}, {x1, 0, z1}, {x1, 0, z0}, {0, 1, 0}, wet);
    }
    auto odd = [&](const std::string& id) { if (!id.empty() && look.find(id) < 0 && std::find(o.strange.begin(), o.strange.end(), id) == o.strange.end()) o.strange.push_back(id); };
    for (auto* g : {&s.ground, &s.sea}) { for (auto* list : {&g->all, &g->steep}) for (auto& b : *list) for (auto& l : b.layers) for (auto& r : l.bricks) odd(r.type); }
    return o;
}
}  // namespace studio
