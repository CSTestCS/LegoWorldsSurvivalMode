// Turning the player's models into heads, bodies, arms, hands, hips and legs for the game (limbs.h). Included by studio.h.
#pragma once

namespace studio {
// Where each of them is on the mannequin, and how big the game's own is. With both sides in one model that is the pair.
struct Room { Vec middle, size; };
inline Room roomFor(const std::string& pool, bool both) {
    Room r = pool == "Right Arm" ? Room{{-.864f, 2.594f, .133f}, {1.095f, 1.25f, .857f}} : pool == "Right Hand" ? Room{{-1.32f, 1.96f, .617f}, {.651f, .737f, .742f}} : pool == "Right Leg" ? Room{{-.462f, .837f, .049f}, {.82f, 1.675f, .895f}} : pool == "Hips" ? Room{{0, 1.355f, 0}, {1.622f, .945f, .876f}} : pool == "Head Front" ? Room{{0, 3.955f, 0}, {1.164f, 1.313f, 1.164f}} : Room{{0, 2.561f, 0}, {1.756f, 1.467f, .896f}};
    if (both && limbs::paired(pool)) { r.size.x -= 2 * r.middle.x; r.middle.x = 0; } return r;
}
inline float limbScale(const std::string& pool, bool both, Vec size) {  // as tall as the game's own, unless that makes it far too wide or deep
    const Room r = roomFor(pool, both); const float loose = pool == "Right Hand" ? 1.1f : 1.6f; auto k = [](float want, float have) { return want / std::max(have, 1e-6f); }; return std::min({k(r.size.y, size.y), k(r.size.x * (both ? 1.1f : loose), size.x), k(r.size.z * loose, size.z)});
}
// The pieces of a model that hang together, by triangle.
inline std::vector<size_t> connected(const Mesh& m) {
    std::map<std::array<long, 3>, size_t> spot; std::vector<size_t> up; std::vector<size_t> at; Vec lo, hi; if (m.empty()) return {}; bounds(m, lo, hi); const float cell = std::max({hi.x - lo.x, hi.y - lo.y, hi.z - lo.z, 1e-6f}) / 20000;
    for (auto& v : m) { auto r = spot.emplace(std::array<long, 3>{std::lround((v.p.x - lo.x) / cell), std::lround((v.p.y - lo.y) / cell), std::lround((v.p.z - lo.z) / cell)}, up.size()); if (r.second) up.push_back(up.size()); at.push_back(r.first->second); }
    auto root = [&](size_t i) { while (up[i] != i) i = up[i] = up[up[i]]; return i; }; for (size_t i = 0; i + 2 < at.size(); i += 3) { up[root(at[i])] = root(at[i + 1]); up[root(at[i + 1])] = root(at[i + 2]); }
    std::vector<size_t> o; for (size_t i = 0; i + 2 < at.size(); i += 3) o.push_back(root(at[i])); return o;
}
inline void halves(const Mesh& m, const std::vector<size_t>& piece, Mesh side[2]) {  // 0: the character's right, which is where x is below 0
    std::map<size_t, std::array<double, 4>> all; for (size_t t = 0; t < piece.size(); t++) { auto& a = all[piece[t]]; for (size_t k = 0; k < 3; k++) { const double x = m[t * 3 + k].p.x; a[0] += x; a[1]++; a[2] = std::min(a[2], x); a[3] = std::max(a[3], x); } }
    for (size_t t = 0; t < piece.size(); t++) { auto& a = all[piece[t]]; const bool over = a[2] < -.12 && a[3] > .12; const float x = m[t * 3].p.x + m[t * 3 + 1].p.x + m[t * 3 + 2].p.x; Mesh& to = side[(over ? x : float(a[0])) >= 0]; to.insert(to.end(), m.begin() + long(t * 3), m.begin() + long(t * 3 + 3)); }
}
// Two separate things side by side: most likely the left and the right one.
inline bool looksPaired(const Mesh& m) {
    Vec lo, hi; if (m.empty()) return false; bounds(m, lo, hi); const float mid = (lo.x + hi.x) / 2, gap = (hi.x - lo.x) * .01f; size_t n[2] = {};
    for (size_t i = 0; i + 2 < m.size(); i += 3) { const float a = std::min({m[i].p.x, m[i + 1].p.x, m[i + 2].p.x}) - mid, b = std::max({m[i].p.x, m[i + 1].p.x, m[i + 2].p.x}) - mid; if (a < -gap && b > gap) return false; n[a + b > 0]++; } return n[0] * 4 > n[1] && n[1] * 4 > n[0];
}
inline Mesh mirrored(Mesh m) { for (auto& v : m) { v.p.x = -v.p.x; v.n.x = -v.n.x; } for (size_t i = 0; i + 2 < m.size(); i += 3) std::swap(m[i + 1], m[i + 2]); return m; }
// The limbs a part of the player's own becomes, on the mannequin. c: how one character has it; on a pair that goes for both sides
// alike, unless it is only the left one that is different.
inline std::vector<std::pair<int, Mesh>> limbsFrom(const content::NewPart& p, const Mesh& model, const content::Choice* c = nullptr, bool leftOnly = false, const std::vector<size_t>* pieces = nullptr) {
    auto moved = [](Mesh m, const Mat& at) { for (auto& v : m) { v.p = apply(at, v.p); v.n = turn(at, v.n); } return m; }; const Vec middle = roomFor(p.pool, false).middle;
    Mesh m = moved(model, placeAt(roomFor(p.pool, p.both).middle, p.pos, p.rot, p.scale)); const Mat own = c ? adjusted(*c, middle) : scaleBy(1);
    if (!limbs::paired(p.pool)) return {{p.pool == "Hips" ? limbs::HIPS : p.pool == "Head Front" ? limbs::HEAD : limbs::TORSO, moved(std::move(m), own)}};
    const int right = p.pool == "Right Arm" ? limbs::RIGHT_ARM : p.pool == "Right Hand" ? limbs::RIGHT_HAND : limbs::RIGHT_LEG; Mesh side[2];
    if (p.both) halves(m, pieces ? *pieces : connected(model), side); else { side[1] = mirrored(m); side[0] = std::move(m); }
    if (c) side[1] = leftOnly ? moved(std::move(side[1]), adjusted(*c, {-middle.x, middle.y, middle.z})) : mirrored(moved(mirrored(std::move(side[1])), own));
    std::vector<std::pair<int, Mesh>> v; v.push_back({right, moved(std::move(side[0]), own)}); v.push_back({right - 1, std::move(side[1])}); return v;
}
// Which pieces of the game's body each of them takes the place of.
inline std::vector<std::string> piecesOf(int limb) { static const char* const n[] = {"Body Front", "Left Arm", "Right Arm", "Left Hand", "Right Hand", "Hips", "Left Leg", "Right Leg", "Head Front"}; if (limb < 0 || limb >= limbs::LIMBS) return {}; std::vector<std::string> v{n[limb]}; if (limb == limbs::TORSO) v.push_back("Body Back"); if (limb == limbs::HEAD) v.push_back("Head Back"); return v; }

#include "facewrap.h"

// The surface of one of the game's own draws, with the weights by the numbers the draw gives its bones, or by the skeleton's.
inline rig::Skin surfaceOf(const body::Limb& l, const rig::Skeleton& s, bool slots) {
    // The fingers of a model from outside keep still in the hand, wherever the game would have its own.
    rig::Skin o; std::vector<int> to; for (size_t i = 0; i < l.slots.size(); i++) { const int b = std::max(0, rig::followed(s, l.slots[i], rig::ON_TORSO)), kept = l.draw.limb == limbs::LEFT_HAND || l.draw.limb == limbs::RIGHT_HAND ? b : l.slots[i]; const auto at = std::find(l.slots.begin(), l.slots.end(), uint8_t(kept)); to.push_back(slots ? at == l.slots.end() ? int(i) : int(at - l.slots.begin()) : kept); }
    std::vector<rig::Weight> w = l.weights; for (auto& x : w) for (int k = 0; k < 4; k++) if (x.w[k] > 0) x.bone[k] = uint8_t(to[x.bone[k]]);
    for (size_t i = 0; i + 2 < l.mesh.idx.size(); i += 3) {
        rig::P3 v[3]; rig::Weight q[3]; for (size_t k = 0; k < 3; k++) { const uint32_t x = l.mesh.idx[i + k]; auto& p = l.mesh.verts[x].p; v[k] = {p.x, p.y, p.z}; q[k] = w[x]; }
        const int n = std::clamp(int(std::max({rig::len(v[1] - v[0]), rig::len(v[2] - v[1]), rig::len(v[0] - v[2])}) / .009) + 1, 1, 24);
        for (int a = 0; a <= n; a++) for (int c = 0; a + c <= n; c++) if (n > 1 || !(a + c)) { double k[3] = {1 - double(a + c) / n, double(a) / n, double(c) / n}; if (n == 1) k[0] = k[1] = k[2] = 1 / 3.; o.add({v[0] * k[0] + v[1] * k[1] + v[2] * k[2], rig::blend(q, k, 3)}); }
    }
    o.sort(); return o;
}
inline std::vector<rig::Weight> weighAll(const gsc::Mesh& m, const rig::Skin& s) {
    std::map<std::array<float, 3>, rig::Weight> seen; std::vector<rig::Weight> o;
    for (auto& v : m.verts) { auto r = seen.emplace(std::array<float, 3>{v.p.x, v.p.y, v.p.z}, rig::Weight()); if (r.second) r.first->second = rig::weigh(s, {v.p.x, v.p.y, v.p.z}); o.push_back(r.first->second); }
    return o;
}
inline std::vector<Vertex> readied(const Mesh& m, int limb, const rig::Skeleton& s) {  // in the game's space, with edges at the joints
    rig::Soup o; o.reserve(m.size()); for (auto& v : m) { const Vec p = v.p * kUnit; o.push_back({{p.x, p.y, -p.z}, {v.n.x, v.n.y, -v.n.z}, v.u, v.v}); }
    if (limb != limbs::HIPS && limb != limbs::HEAD) o = rig::withLoops(std::move(o), s, limb >= limbs::HIPS ? rig::ON_LEGS : rig::ON_TORSO);
    std::vector<Vertex> t; t.reserve(o.size()); for (auto& c : o) t.push_back({{float(c.p.x), float(c.p.y), float(c.p.z)}, {float(c.n.x), float(c.n.y), float(c.n.z)}, c.u, c.v}); return t;
}
// How it bends in the preview.
inline Bent bentLimb(const Mesh& m, int limb, const std::vector<body::Limb>& body, const rig::Skeleton& s) {
    Bent o; if (m.empty() || s.bones.empty()) return o;
    o.mesh = weld(readied(m, limb, s)); if (limb == limbs::HIPS) { rig::Weight w; w.bone[0] = uint8_t(std::max(0, s.find("Pelvis"))); w.w[0] = 1; o.weights.assign(o.mesh.verts.size(), w); return o; }
    for (auto& l : body) if (l.draw.limb == limb && l.draw.role == limbs::MAIN && !l.draw.level) { o.weights = weighAll(o.mesh, surfaceOf(l, s, false)); break; }
    return o;
}
// What the game gets: for everything it draws of these limbs, the model in the same form.
inline limbs::Model limbModel(const std::vector<std::pair<int, Mesh>>& mine, const std::vector<body::Limb>& body, const rig::Skeleton& s, bool flip, const FaceOn& face = {}) {
    limbs::Model o; o.use.assign(body.size(), limbs::AS_IT_IS); content::Template way; way.flip = flip;
    for (auto& [limb, mesh] : mine) {
        const std::vector<Vertex> soup = readied(mesh, limb, s); std::map<size_t, gsc::Mesh> sizes; std::map<std::vector<int>, int32_t> have;
        for (size_t i = 0; i < body.size(); i++) {
            const body::Limb& l = body[i]; if (l.draw.limb != limb) continue;
            if (l.draw.role == limbs::FACE) {  // on the same shape as the head has at that distance, a little further out the further away it is
                o.use[i] = limbs::NOTHING; if (!face.on || soup.empty()) continue;
                static constexpr struct { size_t most; float out; } steps[] = {{30000, .007f}, {9000, .01f}, {2500, .016f}, {700, .025f}}; auto& k = steps[std::clamp(l.draw.level, 0, 3)]; gsc::Mesh& g = sizes[k.most]; if (g.verts.empty()) { g = weld(soup, k.most); way.orient(g); }
                const int h = s.find("Head"); gsc::Mesh f = toGame(faceOn(toMesh(g), face, k.out), scaleBy(1), h < 0 ? locator(11) : Vec{float(s.bones[size_t(h)].pos.x), float(s.bones[size_t(h)].pos.y), float(s.bones[size_t(h)].pos.z)}); if (f.idx.empty()) continue;
                content::Template own; own.flip = l.turned; own.orient(f); limbs::Packed q = limbs::pack(f, {}, l.layout, l.plain); if (!q.verts || q.idx.empty()) continue;
                o.use[i] = int32_t(o.meshes.size()); o.meshes.push_back(std::move(q)); continue;
            }
            const bool broken = l.draw.role == limbs::BROKEN; bool first = true; if (broken) for (auto& x : body) if (x.draw.limb == limb && x.draw.role == limbs::BROKEN && x.draw.count > l.draw.count) first = false;
            if (broken && (!l.fits || !first)) { bool stay = !l.fits; for (auto& x : body) if (x.draw.limb == limb && x.draw.role == limbs::BROKEN && x.draw.count > l.draw.count) stay = !x.fits; o.use[i] = stay ? limbs::AS_IT_IS : limbs::NOTHING; continue; }
            if (l.draw.role == limbs::REST || soup.empty()) { o.use[i] = limbs::NOTHING; continue; }
            const size_t most = l.draw.level > 2 ? 700 : l.draw.level == 2 ? 2500 : l.draw.level == 1 || l.draw.role == limbs::SHADOW ? 9000 : 30000; gsc::Mesh& g = sizes[most]; if (g.verts.empty()) { g = weld(soup, most); way.orient(g); }
            std::vector<int> key{int(most), l.layout.stride, broken}; for (uint8_t b : l.slots) key.push_back(b); if (auto h = have.find(key); h != have.end()) { o.use[i] = h->second; continue; }
            gsc::Mesh put = g; if (l.slots.empty()) for (auto& v : put.verts) { rig::P3 p{v.p.x, v.p.y, v.p.z}, n{v.n.x, v.n.y, v.n.z}; if (limb == limbs::HIPS) p.y -= .1131; if (broken) { p = rig::at(p, l.from); n = rig::turn(n, l.from); } v.p = {float(p.x), float(p.y), float(p.z)}; v.n = {float(n.x), float(n.y), float(n.z)}; }
            limbs::Packed q = limbs::pack(put, l.slots.empty() ? std::vector<rig::Weight>() : weighAll(g, surfaceOf(l, s, true)), l.layout, l.plain); if (!q.verts || q.idx.empty()) continue;
            o.use[i] = have[key] = int32_t(o.meshes.size()); o.meshes.push_back(std::move(q));
        }
    }
    return o;
}
// Which way round the triangles of the game's body are.
inline bool turned(const std::vector<body::Piece>& body) { int sum = 0; for (auto& p : body) for (size_t i = 0; i + 2 < p.mesh.idx.size(); i += 3) { const float x = content::Template::facing(p.mesh, i); sum += (x > 0) - (x < 0); } return sum < 0; }
}  // namespace studio
