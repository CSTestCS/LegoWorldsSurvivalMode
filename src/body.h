// The game's own minifigure body, read from the player's files (SUPER_MINIFIG_DX11.GHG) for the previews.
//
// The file holds the body at several levels of detail, plus skeletons, shadows and pieces that fly off. Each piece lists the
// bones that move it, which tells what it is.
#pragma once
#include <set>
#include "limbs.h"
#include "rig.h"
#include "shape.h"

namespace body {
struct Piece { const char* pool; gsc::Mesh mesh; std::vector<rig::Weight> weights; };  // pool: the customizer's name for that part of the body. Game space.
// One draw of a head, body, arm, hand, leg or the hips, with all that is needed to put another model in its place.
struct Limb { limbs::Draw draw; gsc::Stream layout; std::vector<uint8_t> slots; gsc::Mesh mesh; std::vector<rig::Weight> weights; std::vector<std::array<float, 2>> wrap; float plain[2] = {.5f, .5f}; rig::M34 from; bool fits = true, turned = false; };  // weights: by slot. wrap: the second set of picture coordinates. from: where a piece that flies off is measured from; fits: whether that is known. turned: which way round its triangles are, for a face
struct Body { std::vector<Piece> pieces; rig::Skeleton skeleton; std::vector<Limb> limbs; };  // no bones when they are laid out in an unknown way

// The turn and move that puts points a onto points b (Horn's way), and how far off the worst one is.
inline double fitPoints(const std::vector<rig::P3>& a, const std::vector<rig::P3>& b, rig::M34& m) {
    using rig::P3; if (a.size() < 4) return 1e9;
    const double n = double(a.size()); P3 ca, cb; for (size_t i = 0; i < a.size(); i++) { ca = ca + a[i] * (1 / n); cb = cb + b[i] * (1 / n); }
    double s[3][3] = {}; for (size_t i = 0; i < a.size(); i++) { const P3 p = a[i] - ca, q = b[i] - cb; const double u[3] = {p.x, p.y, p.z}, v[3] = {q.x, q.y, q.z}; for (int j = 0; j < 3; j++) for (int k = 0; k < 3; k++) s[j][k] += u[j] * v[k]; }
    const double w[4][4] = {{s[0][0] + s[1][1] + s[2][2], s[1][2] - s[2][1], s[2][0] - s[0][2], s[0][1] - s[1][0]}, {s[1][2] - s[2][1], s[0][0] - s[1][1] - s[2][2], s[0][1] + s[1][0], s[2][0] + s[0][2]}, {s[2][0] - s[0][2], s[0][1] + s[1][0], s[1][1] - s[0][0] - s[2][2], s[1][2] + s[2][1]}, {s[0][1] - s[1][0], s[2][0] + s[0][2], s[1][2] + s[2][1], s[2][2] - s[0][0] - s[1][1]}};
    double up = 0; for (auto& r : w) for (double x : r) up += std::fabs(x);
    double q[4] = {1, .31, .17, .05}; for (int round = 0; round < 3000; round++) { double r[4] = {}, l = 0; for (int i = 0; i < 4; i++) { for (int j = 0; j < 4; j++) r[i] += (w[i][j] + (i == j ? up : 0)) * q[j]; l += r[i] * r[i]; } l = std::sqrt(l); if (l < 1e-30) return 1e9; double d = 0; for (int i = 0; i < 4; i++) { r[i] /= l; d += std::fabs(r[i] - q[i]); q[i] = r[i]; } if (d < 1e-14) break; }
    const double c = q[0], x = q[1], y = q[2], z = q[3]; const double t[3][3] = {{c * c + x * x - y * y - z * z, 2 * (x * y + c * z), 2 * (x * z - c * y)}, {2 * (x * y - c * z), c * c - x * x + y * y - z * z, 2 * (y * z + c * x)}, {2 * (x * z + c * y), 2 * (y * z - c * x), c * c - x * x - y * y + z * z}};
    m = {}; for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) m.m[i][j] = t[i][j]; const P3 o = cb - rig::turn(ca, m); m.m[3][0] = o.x; m.m[3][1] = o.y; m.m[3][2] = o.z;
    double worst = 0; for (size_t i = 0; i < a.size(); i++) worst = std::max(worst, rig::len(rig::at(a[i], m) - b[i])); return worst;
}

// All the draws of the limbs. fill: reads one of the file's mesh parts.
template <class F> std::vector<Limb> limbsOf(const gsc::Bytes& d, const rig::Skeleton& s, F&& fill) {
    std::vector<Limb> v; const shape::File f(d); std::map<int, std::vector<size_t>> levels; std::set<size_t> had; if (s.bones.empty()) return v;
    for (auto& u : f.uses()) for (int k = 0; k < limbs::LIMBS; k++) {
        const std::string n = limbs::kLimbs[k].object; const bool broken = u.object == n + "_BREAKUP", ahead = u.object == "Z" + n + "_MESH", shade = u.object == n + "_SHADOW_MESH"; if ((!broken && !ahead && !shade && u.object != n + "_MESH") || !had.insert(u.part).second) continue;  // the head is drawn into the depth ahead of everything, and has a shadow of its own
        Limb l; fill(u.part, l); l.draw.limb = k; bool uv = false, wrap = false; for (auto& a : l.layout.attrs) { uv = uv || a.use == 5; wrap = wrap || a.use == 7; }
        auto& g = levels[(broken ? 100 : ahead ? 200 : shade ? 300 : 0) + k]; if (std::find(g.begin(), g.end(), u.group) == g.end()) g.push_back(u.group); l.draw.level = broken ? 0 : int(std::find(g.begin(), g.end(), u.group) - g.begin()); l.draw.role = broken ? limbs::BROKEN : uv && !ahead && !shade ? limbs::REST : limbs::SHADOW; l.draw.stride = l.layout.stride;
        if (!l.slots.empty()) { const int b = s.find(limbs::kLimbs[k].bone); if (const auto i = std::find(l.slots.begin(), l.slots.end(), uint8_t(b)); b >= 0 && i != l.slots.end()) { l.draw.slot = int(i - l.slots.begin()); l.draw.spot = s.bones[size_t(b)].pos; } else l.draw.slot = 0; }
        v.push_back(std::move(l));
    }
    // In each group the largest one with a picture stands for the whole limb.
    std::map<std::array<int, 3>, Limb*> best; for (auto& l : v) if (l.draw.role == limbs::REST || l.draw.role == limbs::BROKEN) { auto& b = best[{l.draw.limb, l.draw.role, l.draw.level}]; if (!b || l.draw.count > b->draw.count) b = &l; }
    for (auto& b : best) if (b.second->draw.role == limbs::REST) b.second->draw.role = limbs::MAIN;
    // Pieces that fly off are measured from their own middle. Their second set of picture coordinates is the same as on the body.
    for (auto& l : v) if (l.draw.role == limbs::BROKEN) {
        if (&l != best[{l.draw.limb, limbs::BROKEN, 0}]) continue;
        std::map<std::array<long, 2>, std::pair<rig::P3, int>> at; std::vector<rig::P3> a, b; auto key = [](const std::array<float, 2>& w) { return std::array<long, 2>{std::lround(w[0] * 2e4), std::lround(w[1] * 2e4)}; }; auto p3 = [](const gsc::V3& p) { return rig::P3{p.x, p.y, p.z}; };
        for (auto& r : v) if (r.draw.limb == l.draw.limb && !r.draw.level && (r.draw.role == limbs::MAIN || r.draw.role == limbs::REST)) for (size_t i = 0; i < r.wrap.size(); i++) { auto& e = at[key(r.wrap[i])]; if (e.second++ && rig::len(e.first - p3(r.mesh.verts[i].p)) < 1e-4) e.second--; e.first = p3(r.mesh.verts[i].p); }
        for (size_t i = 0; i < l.wrap.size(); i++) if (auto e = at.find(key(l.wrap[i])); e != at.end() && e->second.second == 1) { a.push_back(e->second.first); b.push_back(p3(l.mesh.verts[i].p)); }
        // A few corners share a spot on that picture by chance, so the worst tenth is left out and the rest have to agree.
        for (int round = 0; round < 6; round++) {
            l.fits = fitPoints(a, b, l.from) < .004; if (l.fits || a.size() < 12) break;
            std::vector<std::pair<double, size_t>> off; for (size_t i = 0; i < a.size(); i++) off.push_back({rig::len(rig::at(a[i], l.from) - b[i]), i}); std::sort(off.begin(), off.end()); off.resize(off.size() - off.size() / 10); std::vector<rig::P3> x, y; for (auto& o : off) { x.push_back(a[o.second]); y.push_back(b[o.second]); } a.swap(x); b.swap(y);
        }
    }
    return v;
}

inline Body read(const gsc::Bytes& d) {
    using gsc::Bad; auto u32 = [&](size_t p) { if (p + 4 > d.size()) throw Bad("body file is cut short"); return uint32_t(d[p]) << 24 | d[p + 1] << 16 | d[p + 2] << 8 | d[p + 3]; };
    // Bones, in order: a name, two transforms' worth of numbers, a parent and flags.
    Body out; std::vector<std::string> bones; std::vector<int> parents; size_t posesAt = 0; { static const char first[] = "\0\x0a" "Character"; auto it = std::search(d.begin(), d.end(), first, first + 12); if (it == d.end() || it - d.begin() < 8) throw Bad("the body has no bones"); size_t p = size_t(it - d.begin()); uint32_t n = u32(p - 4); if (n > 256) throw Bad("unexpected bones"); for (uint32_t i = 0; i < n; i++) { u32(p); size_t l = size_t(d[p]) << 8 | d[p + 1]; if (!l || p + 2 + l > d.size()) throw Bad("unexpected bones"); bones.emplace_back(d.begin() + long(p + 2), d.begin() + long(p + 1 + l)); p += 2 + l + 78; u32(p - 4); parents.push_back(int(int8_t(d[p - 2]))); } posesAt = p; }
    // Seen from far away the body has fewer bones, with numbers of their own. Their names say which ones they are.
    std::vector<std::vector<uint8_t>> tables; try { static const char first[] = "\0\x0a" "Character"; for (auto it = d.begin() + long(posesAt); (it = std::search(it, d.end(), first, first + 12)) != d.end();) {
        size_t p = size_t(it - d.begin()); const uint32_t n = u32(p - 4); it += 12; if (!n || n > 256) continue; std::vector<uint8_t> t;
        for (uint32_t i = 0; i < n; i++) { u32(p); const size_t l = size_t(d[p]) << 8 | d[p + 1]; if (!l || p + 2 + l > d.size()) break; const std::string name(d.begin() + long(p + 2), d.begin() + long(p + 1 + l)); const auto b = std::find(bones.begin(), bones.end(), name); if (b == bones.end()) break; t.push_back(uint8_t(b - bones.begin())); p += 2 + l + 78; }
        if (t.size() == n && t.size() < bones.size() && std::find(tables.begin(), tables.end(), t) == tables.end()) tables.push_back(t); } } catch (std::exception&) {}
    struct Buf { size_t at, count; gsc::Stream s; bool index; }; std::map<uint32_t, Buf> bufs;
    struct Part { uint32_t vb, ib, first, count, base; std::vector<uint8_t> bones, slots; }; std::vector<Part> parts;
    static const char tag[] = "HSEM"; auto it = std::search(d.begin(), d.end(), tag, tag + 4); if (it == d.end()) throw Bad("the body has no mesh");
    size_t p = size_t(it - d.begin()) + 4; if (u32(p) != 0xaf) throw Bad("unknown mesh version"); uint32_t n = u32(p + 4), id = 2; p += 8; if (n > 1024) throw Bad("unexpected mesh");
    for (uint32_t i = 0; i < n; i++) {  // everything in the file is numbered as it appears, and later pieces refer back by number
        Part a{}; uint32_t k = u32(p + 4); p += 8; id += 2; if (!k || k > 8) throw Bad("unexpected mesh");
        for (uint32_t j = 0; j < k; j++) {
            uint32_t t = u32(p), mine;
            if (t & 0xC0000000) { mine = t & 0xFFFFFF; p += 8; }
            else {
                Buf b{}; b.count = u32(p + 8); uint32_t c = u32(p + 20); if (memcmp(&d[p + 12], "DXTV", 4) || c > 16) throw Bad("unexpected vertex data"); p += 24; u32(p + c * 3 + 2);
                for (uint32_t q = 0; q < c; q++, p += 3) { gsc::Attr x{d[p], d[p + 1], d[p + 2]}; b.s.attrs.push_back(x); b.s.stride = std::max(b.s.stride, x.offset + gsc::typeSize(x.type)); }
                p += 6; b.at = p; p += size_t(b.s.stride) * b.count; u32(p); mine = ++id; bufs[mine] = b;
            }
            if (!j) a.vb = mine;
            p += 4;
        }
        p += 4; uint32_t t = u32(p); if (t & 0xC0000000) { a.ib = t & 0xFFFFFF; p += 8; } else { Buf b{}; b.count = u32(p + 8); b.index = true; b.at = p + 16; p += 16 + b.count * 2; u32(p); a.ib = ++id; bufs[a.ib] = b; }
        a.first = u32(p); a.count = u32(p + 4); a.base = u32(p + 8); uint32_t c = u32(p + 22); if (c > 256 || p + 70 + c > d.size()) throw Bad("unexpected mesh");
        for (uint32_t q = 0; q < c; q++) if (d[p + 26 + q] != 255) a.bones.push_back(d[p + 26 + q]);
        a.slots = a.bones; if (c) id++;
        std::sort(a.bones.begin(), a.bones.end()); p += 70 + c; parts.push_back(a);
    }
    auto use = [&](const Buf& b, int u) { for (auto& x : b.s.attrs) if (x.use == u) return &x; return (const gsc::Attr*)nullptr; };
    // Two blocks of matrices follow the bones: each bone from its parent, and from the resting body to the bone.
    try {
        rig::Skeleton& s = out.skeleton; size_t n = bones.size(), p = posesAt; auto block = [&] { return !memcmp(&d.at(p), "ROTV", 4) && u32(p + 4) == n; };
        if (block()) p += 8 + n * 64;
        if (n < 128 && block()) for (size_t i = 0; i < n; i++) {
            float f[16]; for (size_t k = 0; k < 16; k++) { uint32_t v = u32(p + 8 + i * 64 + k * 4); memcpy(&f[k], &v, 4); } rig::M34 m; if (!rig::inverse(rig::fromPlace(f), m) || parents[i] >= int(i)) { s = {}; break; }
            s.bones.push_back({bones[i], parents[i], {m.m[3][0], m.m[3][1], m.m[3][2]}}); for (char& c : s.bones.back().name) if (c == ' ') c = '_';
        }
        // Which of the numberings a piece uses shows in where its corners are. Where that isn't clear it is the one its neighbors in the file use.
        if (!s.bones.empty() && !tables.empty()) {
            auto real = [&](size_t t, uint8_t x) { return !t ? int(x) : x < tables[t - 1].size() ? int(tables[t - 1][x]) : -1; }; std::vector<int> sure(parts.size(), -1);
            for (size_t n = 0; n < parts.size(); n++) {
                const Part& a = parts[n]; const auto f = bufs.find(a.vb); if (f == bufs.end() || a.slots.empty()) continue;
                const Buf &b = f->second, &ib = bufs.at(a.ib); auto *po = use(b, 0), *bo = use(b, 9), *wo = use(b, 10); if (!po || po->type != 6 || !bo || !wo || gsc::typeSize(bo->type) != 4 || gsc::typeSize(wo->type) != 4 || size_t(a.first) + a.count > ib.count) continue;
                std::vector<double> off(tables.size() + 1);
                for (uint32_t i = 0; i < a.count; i++) {
                    const uint8_t* q = &d[ib.at + size_t(a.first + i) * 2]; const uint32_t v = a.base + uint32_t(q[0] | q[1] << 8); if (v >= b.count) break; const uint8_t* e = &d[b.at + size_t(v) * size_t(b.s.stride)]; auto h = [&](int k) { return double(gsc::fromHalf(uint16_t(e[po->offset + k * 2] | e[po->offset + k * 2 + 1] << 8))); }; const rig::P3 at{h(0), h(1), h(2)};
                    for (int k = 0; k < 4; k++) if (e[wo->offset + k] && e[bo->offset + k] < a.slots.size()) for (size_t t = 0; t < off.size(); t++) { const int r = real(t, a.slots[e[bo->offset + k]]); off[t] += e[wo->offset + k] * (r >= 0 && size_t(r) < s.bones.size() ? rig::len(at - s.bones[size_t(r)].pos) : 1); }
                }
                const size_t best = size_t(std::min_element(off.begin(), off.end()) - off.begin()); double next = 1e30; for (size_t t = 0; t < off.size(); t++) if (t != best) next = std::min(next, off[t]); if (off[best] < next * .7) sure[n] = int(best);
            }
            for (size_t n = 0; n < parts.size(); n++) { size_t t = 0; for (size_t k = 0; k < parts.size(); k++) if (n + k < parts.size() && sure[n + k] >= 0) { t = size_t(sure[n + k]); break; } else if (n >= k && sure[n - k] >= 0) { t = size_t(sure[n - k]); break; } if (t) { for (auto& x : parts[n].slots) x = uint8_t(std::max(0, real(t, x))); parts[n].bones = parts[n].slots; std::sort(parts[n].bones.begin(), parts[n].bones.end()); } }
        }
        if (!s.bones.empty()) for (auto& a : parts) if (!a.slots.empty() && a.slots.size() <= 52 && std::all_of(a.slots.begin(), a.slots.end(), [&](uint8_t b) { return b < n; })) s.draws.push_back({a.first, a.count, int32_t(a.base), a.slots, -1, {}});
        if (int hips = s.find("Pelvis"); hips >= 0) { shape::File f(d); for (size_t i : f.partsOf("Hips_Mesh")) if (i < parts.size() && parts[i].slots.empty()) s.draws.push_back({parts[i].first, parts[i].count, int32_t(parts[i].base), {}, hips, {0, .1131, 0}}); }
    } catch (std::exception&) {}
    auto mesh = [&](const Part& a, const Buf& b, std::vector<rig::Weight>& w) {
        const Buf& ib = bufs.at(a.ib); if (!ib.index || size_t(a.first) + a.count > ib.count) throw Bad("unexpected mesh");
        gsc::Mesh m; std::map<uint32_t, uint32_t> seen; auto *po = use(b, 0), *no = use(b, 1), *uo = use(b, 5), *bo = use(b, 9), *wo = use(b, 10); if (!po || po->type != 6 || !no || !uo) throw Bad("unexpected vertex layout");
        for (uint32_t i = 0; i < a.count; i++) {
            const uint8_t* q = &d[ib.at + size_t(a.first + i) * 2]; uint32_t v = a.base + uint32_t(q[0] | q[1] << 8); if (v >= b.count) throw Bad("unexpected mesh");
            auto f = seen.emplace(v, uint32_t(m.verts.size())); m.idx.push_back(f.first->second); if (!f.second) continue;
            const uint8_t* e = &d[b.at + size_t(v) * b.s.stride]; auto h = [&](const gsc::Attr* x, int k) { return gsc::fromHalf(uint16_t(e[x->offset + k * 2] | e[x->offset + k * 2 + 1] << 8)); };
            m.verts.push_back({{h(po, 0), h(po, 1), h(po, 2)}, {e[no->offset] / 127.5f - 1, e[no->offset + 1] / 127.5f - 1, e[no->offset + 2] / 127.5f - 1}, h(uo, 0), h(uo, 1)});
            rig::Weight q4; if (bo && wo && gsc::typeSize(bo->type) == 4 && gsc::typeSize(wo->type) == 4) for (int k = 0; k < 4; k++) if (uint8_t s = e[bo->offset + k]; e[wo->offset + k] && s < a.slots.size()) { q4.bone[k] = a.slots[s]; q4.w[k] = e[wo->offset + k] / 255.f; }
            w.push_back(q4);
        }
        return m;
    };
    std::set<std::string> have; std::set<std::vector<uint32_t>> met; bool hips = false;
    for (auto& a : parts) {
        auto f = bufs.find(a.vb); if (f == bufs.end() || f->second.index) throw Bad("unexpected mesh"); const Buf& b = f->second;
        if (!a.bones.empty()) { std::vector<uint32_t> key{a.vb, a.count}; key.insert(key.end(), a.bones.begin(), a.bones.end()); if (!met.insert(key).second) break; }  // the shadow shapes repeat: the next level of detail starts
        if (!use(b, 5) || !use(b, 7)) continue;  // a shadow or a skeleton
        std::set<std::string> on; for (uint8_t x : a.bones) if (x < bones.size()) on.insert(bones[x]);
        const char* pool = on.count("LeftArm") ? "Left Arm" : on.count("RightArm") ? "Right Arm" : on.count("LeftHand") ? "Left Hand" : on.count("RightHand") ? "Right Hand" : on.count("LeftUpLeg") ? "Left Leg" : on.count("RightUpLeg") ? "Right Leg" : on.count("Head") ? "Head Front" : on.count("Spine2") ? "Body Front" : a.bones.empty() && !hips ? "Hips" : nullptr;
        if (!pool) continue;
        std::vector<rig::Weight> w; gsc::Mesh m = mesh(a, b, w); if (m.verts.empty()) continue;
        if (!strcmp(pool, "Hips")) { hips = true; for (auto& v : m.verts) v.p.y += .1131f; int b = out.skeleton.find("Pelvis"); if (b >= 0) for (auto& q : w) { q = {}; q.bone[0] = uint8_t(b); q.w[0] = 1; } }  // measured from the hip bone
        float z = 0; for (auto& v : m.verts) z += v.p.z / float(m.verts.size());
        if (z > .012f && on.count("Head")) pool = "Head Back";
        if (z > .012f && on.count("Spine2")) pool = "Body Back";
        have.insert(pool); out.pieces.push_back({pool, std::move(m), std::move(w)});
    }
    for (const char* k : {"Head Front", "Body Front", "Left Arm", "Right Arm", "Left Hand", "Right Hand", "Hips", "Left Leg", "Right Leg"}) if (!have.count(k)) throw Bad("the body is missing a piece");
    try { out.limbs = limbsOf(d, out.skeleton, [&](size_t i, Limb& l) {
        const Part& a = parts.at(i); const Buf &b = bufs.at(a.vb), &ib = bufs.at(a.ib); l.draw.first = a.first; l.draw.count = a.count; l.draw.base = int32_t(a.base); l.layout = b.s; l.slots = a.slots; auto *po = use(b, 0), *uo = use(b, 5), *co = use(b, 2), *wr = use(b, 7), *bo = use(b, 9), *wo = use(b, 10);
        if (!po || po->type != 6 || size_t(a.first) + a.count > ib.count || (!a.slots.empty() && (!bo || !wo || gsc::typeSize(bo->type) != 4 || gsc::typeSize(wo->type) != 4))) throw Bad("unexpected vertex layout");
        std::map<uint32_t, uint32_t> seen; bool lit = false; for (uint32_t k = 0; k < a.count; k++) {
            const uint8_t* q = &d[ib.at + size_t(a.first + k) * 2]; const uint32_t v = a.base + uint32_t(q[0] | q[1] << 8); if (v >= b.count) throw Bad("unexpected mesh"); auto f = seen.emplace(v, uint32_t(l.mesh.verts.size())); l.mesh.idx.push_back(f.first->second); if (!f.second) continue;
            const uint8_t* e = &d[b.at + size_t(v) * size_t(b.s.stride)]; auto h = [&](const gsc::Attr* x, int n) { return gsc::fromHalf(uint16_t(e[x->offset + n * 2] | e[x->offset + n * 2 + 1] << 8)); }; gsc::Vert o; o.p = {h(po, 0), h(po, 1), h(po, 2)}; if (uo && (uo->type == 5 || uo->type == 6)) { o.u = h(uo, 0); o.v = h(uo, 1); } l.mesh.verts.push_back(o);
            std::array<float, 2> w{}; if (wr && (wr->type == 2 || wr->type == 4)) memcpy(w.data(), e + wr->offset, 8); else if (wr && (wr->type == 5 || wr->type == 6)) w = {h(wr, 0), h(wr, 1)}; l.wrap.push_back(w); if (wr && !lit && (!co || e[co->offset] == 255)) { lit = true; l.plain[0] = w[0]; l.plain[1] = w[1]; }
            rig::Weight x; if (!a.slots.empty()) for (int n = 0; n < 4; n++) if (e[bo->offset + n] < a.slots.size()) { x.bone[n] = e[bo->offset + n]; x.w[n] = e[wo->offset + n] / 255.f; } l.weights.push_back(x);
        }
    }); } catch (std::exception&) { out.limbs.clear(); }
    return out;
}
}  // namespace body
