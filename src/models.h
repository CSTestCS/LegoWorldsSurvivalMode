// The armor, weapon and tool models as they appear in the game. Forge writes them, the in-game mod shows them.
#pragma once
#include <cstring>
#include "gsc.h"
#include "rules.h"

namespace models {
enum Piece { HEAD, TORSO, LEG_RIGHT, HAND, LEG_LEFT, PIECES, LOOSE = PIECES };  // LOOSE: armor lying around or in the backpack
inline constexpr int kPieceSlot[PIECES] = {sm::HEAD, sm::TORSO, sm::LEGS, sm::WEAPON, sm::LEGS};
inline const char* const kPieceIds[PIECES + 1] = {"helmet", "chest", "leg_r", "weapon", "leg_l", "item"};

// Written into the first pixels of the textures Forge makes, so the in-game mod can recognise them. The number (1 to 65535) is
// the one in standins.txt.
inline constexpr int kPicture = 128;  // how wide and high the pictures in the backpack are
inline constexpr int kSkin = 256;     // and the pictures on the models
inline void mark(int number, uint8_t out[16]) { for (int i = 0; i < 16; i += 8) { const uint8_t m[8] = {'L', 'W', 'S', 'M', uint8_t(number), uint8_t(number >> 8), uint8_t(0x5A + i / 8), 0xC3}; memcpy(out + i, m, 8); } }
inline int findMark(const uint8_t* p) { return !memcmp(p, "LWSM", 4) && p[6] == 0x5A && p[7] == 0xC3 ? p[4] | p[5] << 8 : 0; }


struct Place { uint8_t stream = 0, offset = 0, type = 0; };  // where a corner's position, direction or picture coordinates are; type as in the game's files
struct Mesh { uint32_t verts = 0, stride[2] = {}; std::vector<uint8_t> data[2]; std::vector<uint16_t> idx; Place pos, normal, uv; };
inline std::string toFile(const Mesh& m) {
    std::string o = "LWSMMSH2"; auto u = [&](uint32_t v) { o.append((const char*)&v, 4); };
    u(m.verts); u(uint32_t(m.idx.size())); u(m.stride[0]); u(m.stride[1]); for (auto& p : {m.pos, m.normal, m.uv}) { const char q[4] = {char(p.stream), char(p.offset), char(p.type), 0}; o.append(q, 4); }
    for (auto& d : m.data) o.append((const char*)d.data(), d.size());
    o.append((const char*)m.idx.data(), m.idx.size() * 2); return o;
}
inline bool fromFile(const std::string& s, Mesh& m) {
    if (s.size() < 36 || s.compare(0, 8, "LWSMMSH2")) return false;
    uint32_t v[4]; memcpy(v, s.data() + 8, 16); if (!v[0] || v[0] > 65535 || !v[1] || v[1] > 3000000 || !v[2] || v[2] > 64 || v[3] > 64) return false;
    size_t a = size_t(v[0]) * v[2], b = size_t(v[0]) * v[3]; if (s.size() != 36 + a + b + size_t(v[1]) * 2) return false;
    int at = 24; for (auto* q : {&m.pos, &m.normal, &m.uv}) { *q = {uint8_t(s[size_t(at)]), uint8_t(s[size_t(at) + 1]), uint8_t(s[size_t(at) + 2])}; at += 4; if (q->stream > 1) return false; }
    m.verts = v[0]; m.stride[0] = v[2]; m.stride[1] = v[3]; const uint8_t* p = (const uint8_t*)s.data() + 36;
    m.data[0].assign(p, p + a); m.data[1].assign(p + a, p + a + b); m.idx.resize(v[1]); memcpy(m.idx.data(), p + a + b, size_t(v[1]) * 2);
    for (uint16_t i : m.idx) if (i >= m.verts) return false;
    return true;
}
inline Mesh pack(const gsc::Mesh& g, const std::vector<gsc::Stream>& s) {
    Mesh m; if (s.empty() || s.size() > 2) return m;
    m.verts = uint32_t(g.verts.size()); for (size_t i = 0; i < s.size(); i++) { m.stride[i] = uint32_t(s[i].stride); m.data[i] = gsc::packStream(g, s[i]); for (auto& a : s[i].attrs) if (a.use == 0 || a.use == 1 || a.use == 5) (a.use == 0 ? m.pos : a.use == 1 ? m.normal : m.uv) = {uint8_t(i), a.offset, a.type}; }
    for (uint32_t i : g.idx) m.idx.push_back(uint16_t(i));
    return m;
}

// The look of an item in a material: the item's own picture gives the shape's light and dark, the material its colors, which blend
// the way they do on the ground. How much of a spot is the material goes into the see-through channel: 255 none, kAll all of it.
// The shaders in look.h read that, and add the light, shine and movement the material has in the game.
inline constexpr int kAll = 160;
inline tex::Image skin(const tex::Image* base, const sm::Material& mat, float amount) {
    int side = 128; if (base && base->w > 0) while (side < 512 && side < std::max(base->w, base->h)) side *= 2;
    tex::Image o, b; o.w = o.h = side; o.px.resize(size_t(side) * size_t(side) * 4); if (base && base->w > 0) b = tex::resize(*base, side, side);
    double all = 0; size_t n = 0; for (size_t i = 0; i + 3 < b.px.size(); i += 4) if (b.px[i + 3] > 127) { all += b.px[i] * .3 + b.px[i + 1] * .59 + b.px[i + 2] * .11; n++; }
    const float usual = n ? std::max(24.f, float(all / double(n))) : 255; const float bright = sm::glowOf(mat) > 0 ? .55f : .3f;
    auto noise = [](int x, int y) { uint32_t v = uint32_t(x & 7) * 374761393u + uint32_t(y & 7) * 668265263u; v = (v ^ (v >> 13)) * 1274126177u; return float((v ^ (v >> 16)) & 1023) / 1023; };
    auto smooth = [&](float x, float y) { int X = int(x), Y = int(y); float fx = x - float(X), fy = y - float(Y); fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy); return (noise(X, Y) * (1 - fx) + noise(X + 1, Y) * fx) * (1 - fy) + (noise(X, Y + 1) * (1 - fx) + noise(X + 1, Y + 1) * fx) * fy; };
    for (int y = 0; y < side; y++) for (int x = 0; x < side; x++) {
        const size_t i = (size_t(y) * size_t(side) + size_t(x)) * 4; float own[3] = {.75f, .75f, .75f}, shade = 1;
        if (b.w) { for (size_t k = 0; k < 3; k++) own[k] = b.px[i + k] / 255.f; float l = b.px[i] * .3f + b.px[i + 1] * .59f + b.px[i + 2] * .11f; shade = std::clamp(bright + (1 - bright) * l / usual, bright, 1.15f); }
        const float mix = mat.flows ? .5f : std::clamp((smooth(float(x) * 8 / float(side), float(y) * 8 / float(side)) - .5f) * 1.6f + .5f, 0.f, 1.f);
        for (size_t k = 0; k < 3; k++) { float c = (mat.rgb[k] + (mat.rgb2[k] - mat.rgb[k]) * mix) * shade; o.px[i + k] = uint8_t(std::clamp(own[k] + (c - own[k]) * amount, 0.f, 1.f) * 255 + .5f); }
        o.px[i + 3] = uint8_t(255.f - float(255 - kAll) * amount * std::min(1.f, shade) + .5f);
    }
    return o;
}

// --- Items of several pieces ---------------------------------------------------------------------------------------------------
// The pieces share one picture, each with a square of its own and a rim around it, so every one can have its own material.
inline constexpr float kRim = 1 / 32.f;
inline void intoSquare(float& u, float& v, size_t piece, int side) { const auto in = [&](float x, size_t at) { return (float(at) + kRim + std::clamp(x, 0.f, 1.f) * (1 - 2 * kRim)) / float(side); }; u = in(u, piece % size_t(side)); v = in(v, piece / size_t(side)); }
inline tex::Image joined(const std::vector<tex::Image>& all) {  // light grey where a piece has no picture
    if (all.size() == 1) return all[0];
    const int n = sm::sideOf(all.size()); int side = 64; for (auto& p : all) while (side < (n > 2 ? 256 : 512) && side < std::max(p.w, p.h)) side *= 2;
    tex::Image o; o.w = o.h = side * n; o.px.assign(size_t(o.w) * size_t(o.h) * 4, 200); for (size_t i = 3; i < o.px.size(); i += 4) o.px[i] = 255;
    const int rim = int(float(side) * kRim), in = side - 2 * rim;
    for (size_t k = 0; k < all.size(); k++) if (all[k].w > 0) { const tex::Image p = tex::resize(all[k], in, in); const int x0 = int(k) % n * side, y0 = int(k) / n * side; for (int y = 0; y < side; y++) for (int x = 0; x < side; x++) memcpy(&o.px[(size_t(y0 + y) * size_t(o.w) + size_t(x0 + x)) * 4], &p.px[(size_t(std::clamp(y - rim, 0, in - 1)) * size_t(in) + size_t(std::clamp(x - rim, 0, in - 1))) * 4], 4); }
    return o;
}
inline sm::Material plainColor(const float* c) { sm::Material m; for (int i = 0; i < 3; i++) m.rgb[i] = m.rgb2[i] = c[i]; m.glows = m.metal = m.flows = false; return m; }
// What each piece is made of when the item is of this material.
inline std::vector<int> materialsOf(const std::vector<sm::Extra>& extras, int material) { std::vector<int> v{material}; for (auto& e : extras) { const int own = e.look == sm::Extra::MATERIAL ? sm::findMaterial(e.material) : -1; v.push_back(own >= 0 ? own : material); } return v; }
// One of the extras with its look. picture may be null. gear: false for parts of a character, where nothing but the picture says what they are made of.
inline tex::Image skin(const tex::Image* picture, const sm::Extra& e, const std::vector<sm::Material>& all, int material, float amount, bool gear) {
    tex::Image o; const int own = e.look == sm::Extra::MATERIAL ? sm::findMaterial(all, e.material) : -1;
    if (e.look == sm::Extra::COLOR) o = skin(picture, plainColor(e.color), 1); else if (own >= 0) o = skin(picture, all[size_t(own)], 1); else if (e.look == sm::Extra::SAME && gear) o = skin(picture, all[size_t(material)], amount); else o = skin(picture, all[size_t(material)], 0);
    if (!gear || (own < 0 && e.look != sm::Extra::SAME)) for (size_t i = 3; i < o.px.size(); i += 4) o.px[i] = 255;
    return o;
}
// The picture of a whole item in a material. pictures: the item's own, then those of its extras; none is as good as an empty one.
inline tex::Image dressed(const sm::ItemDef& d, const std::vector<tex::Image>& pictures, const std::vector<sm::Material>& all, int material) {
    auto at = [&](size_t i) { return i < pictures.size() && pictures[i].w > 0 ? &pictures[i] : nullptr; }; std::vector<tex::Image> v{skin(at(0), all[size_t(material)], d.materialTint)};
    for (size_t i = 0; i < d.extras.size(); i++) v.push_back(skin(at(i + 1), d.extras[i], all, material, d.materialTint, true));
    return joined(v);
}
// The same for its picture in the backpack: which spot belongs to which piece is in where, one number for each.
inline tex::Image dressedIcon(const sm::ItemDef& d, const tex::Image& grey, const std::string& where, const std::vector<sm::Material>& all, int material) {
    std::vector<tex::Image> v; const size_t n = size_t(grey.w) * size_t(grey.h); const bool known = where.size() == n;
    for (size_t k = 0; k <= (known ? d.extras.size() : 0); k++) {
        tex::Image own = grey; if (known) for (size_t i = 0; i < n; i++) if (size_t(uint8_t(where[i])) != k) own.px[i * 4 + 3] = 0;
        tex::Image im = k ? skin(&own, d.extras[k - 1], all, material, d.materialTint, true) : skin(&own, all[size_t(material)], d.materialTint);
        const int m = k ? materialsOf(d.extras, material)[k] : material; const float up = 1 + .25f * std::min(1.f, sm::glowOf(all[size_t(m)])); if (!k || d.extras[k - 1].look == sm::Extra::MATERIAL || d.extras[k - 1].look == sm::Extra::SAME) for (size_t i = 0; i < im.px.size(); i++) if (i % 4 < 3) im.px[i] = uint8_t(std::min(255.f, float(im.px[i]) * up));
        v.push_back(std::move(im));
    }
    tex::Image o = v[0]; const tex::Image big = tex::resize(grey, o.w, o.h);
    for (int y = 0; y < o.h; y++) for (int x = 0; x < o.w; x++) { const size_t i = (size_t(y) * size_t(o.w) + size_t(x)) * 4, from = size_t(y * grey.h / o.h) * size_t(grey.w) + size_t(x * grey.w / o.w), k = known ? std::min(size_t(uint8_t(where[from])), v.size() - 1) : 0; if (k) memcpy(&o.px[i], &v[k].px[i], 3); o.px[i + 3] = big.px[i + 3]; }
    return o;
}
}  // namespace models
