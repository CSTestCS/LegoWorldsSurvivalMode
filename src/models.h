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

// A fingerprint of a texture: its size plus the first 64 bytes of the image.
inline uint64_t fingerprint(uint32_t w, uint32_t h, const uint8_t* p) { uint64_t f = 0xcbf29ce484222325ull ^ (uint64_t(w) << 32 | h); for (int i = 0; i < 64; i++) f = (f ^ p[i]) * 0x100000001b3ull; return f ? f : 1; }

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
}  // namespace models
