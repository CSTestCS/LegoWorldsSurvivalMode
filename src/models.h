// The armor, weapon and tool models as they appear in the game. Forge writes them, the in-game mod shows them.
#pragma once
#include <cstring>
#include "gsc.h"
#include "rules.h"

namespace models {
enum Piece { HEAD, TORSO, LEG_RIGHT, HAND, LEG_LEFT, PIECES };
inline constexpr int kPieceSlot[PIECES] = {sm::HEAD, sm::TORSO, sm::LEGS, sm::WEAPON, sm::LEGS};
inline const char* const kPieceIds[PIECES] = {"helmet", "chest", "leg_r", "weapon", "leg_l"};

// Written into the first pixels of each armor texture so the in-game mod can recognise it.
inline void mark(int piece, uint8_t out[16]) { for (int i = 0; i < 16; i += 8) { const uint8_t m[8] = {'L', 'W', 'S', 'M', uint8_t(piece + 1), uint8_t(0xA0 + i / 8), 0x5A, 0xC3}; memcpy(out + i, m, 8); } }
inline int findMark(const uint8_t* p) { return !memcmp(p, "LWSM", 4) && p[5] == 0xA0 && p[6] == 0x5A && p[7] == 0xC3 && p[4] >= 1 && p[4] <= PIECES ? p[4] - 1 : -1; }

// A fingerprint of a texture: its size plus the first 64 bytes of the image.
inline uint64_t fingerprint(uint32_t w, uint32_t h, const uint8_t* p) { uint64_t f = 0xcbf29ce484222325ull ^ (uint64_t(w) << 32 | h); for (int i = 0; i < 64; i++) f = (f ^ p[i]) * 0x100000001b3ull; return f ? f : 1; }

struct Mesh { uint32_t verts = 0, stride[2] = {}; std::vector<uint8_t> data[2]; std::vector<uint16_t> idx; };
inline std::string toFile(const Mesh& m) {
    std::string o = "LWSMMESH"; auto u = [&](uint32_t v) { o.append((const char*)&v, 4); };
    u(m.verts); u(uint32_t(m.idx.size())); u(m.stride[0]); u(m.stride[1]);
    for (auto& d : m.data) o.append((const char*)d.data(), d.size());
    o.append((const char*)m.idx.data(), m.idx.size() * 2); return o;
}
inline bool fromFile(const std::string& s, Mesh& m) {
    if (s.size() < 24 || s.compare(0, 8, "LWSMMESH")) return false;
    uint32_t v[4]; memcpy(v, s.data() + 8, 16); if (!v[0] || v[0] > 65535 || !v[1] || v[1] > 3000000 || !v[2] || v[2] > 64 || v[3] > 64) return false;
    size_t a = size_t(v[0]) * v[2], b = size_t(v[0]) * v[3]; if (s.size() != 24 + a + b + size_t(v[1]) * 2) return false;
    m.verts = v[0]; m.stride[0] = v[2]; m.stride[1] = v[3]; const uint8_t* p = (const uint8_t*)s.data() + 24;
    m.data[0].assign(p, p + a); m.data[1].assign(p + a, p + a + b); m.idx.resize(v[1]); memcpy(m.idx.data(), p + a + b, size_t(v[1]) * 2);
    for (uint16_t i : m.idx) if (i >= m.verts) return false;
    return true;
}
inline Mesh pack(const gsc::Mesh& g, const std::vector<gsc::Stream>& s) {
    Mesh m; if (s.empty() || s.size() > 2) return m;
    m.verts = uint32_t(g.verts.size()); for (size_t i = 0; i < s.size(); i++) { m.stride[i] = uint32_t(s[i].stride); m.data[i] = gsc::packStream(g, s[i]); }
    for (uint32_t i : g.idx) m.idx.push_back(uint16_t(i));
    return m;
}

inline constexpr int kFrames = 8;  // of the animated glint
inline bool animated(const sm::Material& m) { return m.look == sm::GOLDEN || m.look == sm::GEM || m.look == sm::MOLTEN || m.look == sm::NEON || m.look == sm::LIQUID; }
// The look of an item in a material: the item's own picture (or plain), the material's color, grain and light effect.
inline tex::Image skin(const tex::Image* base, const sm::Material& mat, float tint, int frame) {
    tex::Image o; o.w = o.h = 128; o.px.resize(128 * 128 * 4);
    tex::Image b; if (base && base->w > 0) { int s = 128; while (s < 512 && s < std::max(base->w, base->h)) s *= 2; b = tex::resize(*base, s, s); o.w = o.h = s; o.px.resize(size_t(s) * s * 4); }
    const float* c = mat.rgb; float t = float(frame) / kFrames;
    auto noise = [](int x, int y) { uint32_t n = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u; n = (n ^ (n >> 13)) * 1274126177u; return float((n ^ (n >> 16)) & 1023) / 1023; };
    auto smooth = [&](float x, float y, int wrap) { int X = int(std::floor(x)), Y = int(std::floor(y)); float fx = x - X, fy = y - Y; auto n = [&](int i, int j) { return noise(((i % wrap) + wrap) % wrap, ((j % wrap) + wrap) % wrap); }; return (n(X, Y) * (1 - fx) + n(X + 1, Y) * fx) * (1 - fy) + (n(X, Y + 1) * (1 - fx) + n(X + 1, Y + 1) * fx) * fy; };
    for (int y = 0; y < o.h; y++) for (int x = 0; x < o.w; x++) {
        float u = float(x) / o.w, v = float(y) / o.h, rgb[3] = {.75f, .75f, .75f}, a = 1;
        if (b.w) { const uint8_t* p = &b.px[(size_t(y) * b.w + x) * 4]; for (int k = 0; k < 3; k++) rgb[k] = p[k] / 255.f; a = p[3] / 255.f; }
        float lum = rgb[0] * .3f + rgb[1] * .59f + rgb[2] * .11f, grain = 0, glow = 0, light[3] = {1, 1, 1};
        switch (mat.look) {
            case sm::WOODEN: grain = (smooth(u * 4 + smooth(u * 8, v * 2, 8) * .6f, v * 32, 32) - .5f) * .45f; break;                                       // rings
            case sm::LEAFY: { float f = smooth(u * 32, v * 8, 32); grain = (f - .5f) * .6f + (noise(x / 3, y / 5) - .5f) * .25f; break; }                 // blades
            case sm::EARTH: grain = (smooth(u * 8, v * 8, 8) - .5f) * .4f + (noise(x / 4, y / 4) - .5f) * .25f; break;                                    // clods
            case sm::SANDY: grain = (smooth(u * 2 + smooth(u * 4, v * 4, 4) * .4f, v * 16, 16) - .5f) * .15f + (noise(x, y) - .5f) * .2f; break;          // ripples and grains
            case sm::ROCK: { float f = std::fabs(smooth(u * 8, v * 8, 8) - .5f); grain = (smooth(u * 16, v * 16, 16) - .5f) * .3f + (noise(x / 2, y / 2) - .5f) * .14f - (f < .02f ? .3f : 0); break; }  // speckle and cracks
            case sm::ICY: { float f = std::fabs(smooth(u * 8, v * 8, 8) - .5f); grain = f < .03f ? .3f : 0; glow = noise(x / 2, y / 2) > .985f ? .6f : .05f; break; }  // frost
            case sm::LIQUID: { float f = smooth(u * 8 + std::sin(6.2831853f * (t + v)) * .3f, v * 8 + std::cos(6.2831853f * (t + u)) * .3f, 8); glow = std::exp(-std::pow((f - .5f) * 16, 2.f)) * .4f; break; }  // ripples of light
            case sm::GEM: { float f = smooth(u * 8, v * 8, 8); grain = (std::fabs(f - .5f) - .25f) * .5f; glow = std::pow(.5f + .5f * std::sin(6.2831853f * (t + noise(x / 16, y / 16))), 12.f) * .6f; break; }  // facets twinkle
            case sm::MOLTEN: { float f = std::fabs(smooth(u * 8, v * 8, 8) - .5f); glow = f < .06f ? (.6f + .3f * std::sin(6.2831853f * t)) * (1 - f / .06f) : 0; grain = -.1f; light[1] = .65f; light[2] = .1f; break; }  // glowing veins
            case sm::NEON: glow = .18f + .14f * std::sin(6.2831853f * t); for (int k = 0; k < 3; k++) light[k] = .5f + .5f * c[k]; break;                  // pulses
            case sm::SWEET: { float f = smooth(u * 8, v * 8, 8); grain = (f - .5f) * .2f; glow = noise(x / 5, y / 5) > .97f ? .45f : 0; break; }          // sprinkles
            case sm::METAL: grain = (noise(0, y) - .5f) * .12f + (smooth(u * 2, v * 2, 2) - .5f) * .3f; break;                                           // brushed
            case sm::GOLDEN: { float d = std::fmod(u + v * .5f - t * 1.5f + 3, 1.5f) - .75f; glow = std::exp(-d * d * 60) * .55f; break; }                // a glint sweeps across
            case sm::CLEAR: { float d = std::fmod(u + v, .5f) - .25f; glow = d * d < .0016f ? .35f : .12f; break; }                                       // reflections
            default: break;                                                                                                                               // plain, clean plastic
        }
        uint8_t* q = &o.px[(size_t(y) * o.w + x) * 4];
        for (int k = 0; k < 3; k++) { float m = c[k] * (.3f + .95f * lum) * (1 + grain), z = rgb[k] + (m - rgb[k]) * tint; z += (light[k] - z) * glow * tint; q[k] = uint8_t(std::clamp(z, 0.f, 1.f) * 255 + .5f); }
        q[3] = uint8_t(a * 255 + .5f);
    }
    return o;
}
}  // namespace models
