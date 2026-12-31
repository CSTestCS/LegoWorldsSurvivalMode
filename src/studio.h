// Survival Forge without its windows: shapes, model import, and turning everything the player made into game files.
// The mannequin uses the game's own proportions: x to the character's left, y up, z out of the chest, 1 unit = kUnit in game.
#pragma once
#include <atomic>
#include <functional>
#include <mutex>
#include "body.h"
#include "content.h"
#include "finished.h"
#include "stb_image.h"
#include "ufbx.h"

namespace studio {
namespace fs = std::filesystem;
struct Vec { float x = 0, y = 0, z = 0; };
inline Vec operator+(Vec a, Vec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec operator-(Vec a, Vec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec operator*(Vec a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec cross(Vec a, Vec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline Vec norm(Vec a) { float l = std::sqrt(dot(a, a)); return l > 1e-12f ? a * (1 / l) : Vec{0, 1, 0}; }
struct Mat { float m[4][4]; };  // row vectors: p * M
inline Mat mul(const Mat& a, const Mat& b) { Mat r{}; for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) for (int k = 0; k < 4; k++) r.m[i][j] += a.m[i][k] * b.m[k][j]; return r; }
inline Mat moveBy(Vec t) { return {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {t.x, t.y, t.z, 1}}}; }
inline Mat scaleBy(float s) { return {{{s, 0, 0, 0}, {0, s, 0, 0}, {0, 0, s, 0}, {0, 0, 0, 1}}}; }
inline Mat rotate(int axis, float deg) { float a = deg * 3.14159265f / 180, c = std::cos(a), s = std::sin(a); int i = (axis + 1) % 3, j = (axis + 2) % 3; Mat r = scaleBy(1); r.m[i][i] = c; r.m[i][j] = s; r.m[j][i] = -s; r.m[j][j] = c; return r; }
inline Vec apply(const Mat& m, Vec p) { return {p.x * m.m[0][0] + p.y * m.m[1][0] + p.z * m.m[2][0] + m.m[3][0], p.x * m.m[0][1] + p.y * m.m[1][1] + p.z * m.m[2][1] + m.m[3][1], p.x * m.m[0][2] + p.y * m.m[1][2] + p.z * m.m[2][2] + m.m[3][2]}; }
inline Vec turn(const Mat& m, Vec n) { return norm(apply(m, n) - apply(m, {})); }

struct Vertex { Vec p, n; float u = 0, v = 0; uint8_t c[4] = {255, 255, 255, 255}; };  // c: color painted on the corners
typedef std::vector<Vertex> Mesh;  // plain triangles
inline void tri(Mesh& m, Vec a, Vec b, Vec c) { Vec n = norm(cross(b - a, c - a)); m.push_back({a, n}); m.push_back({b, n}); m.push_back({c, n}); }
inline void prism(Mesh& m, Vec c, Vec half, float topX = 1) {  // box whose top can be narrower; every face shows the whole texture
    Vec p[8]; for (int i = 0; i < 8; i++) p[i] = {c.x + (i & 1 ? half.x : -half.x) * (i & 2 ? topX : 1), c.y + (i & 2 ? half.y : -half.y), c.z + (i & 4 ? half.z : -half.z)};
    const int f[6][4] = {{4, 5, 7, 6}, {1, 0, 2, 3}, {5, 1, 3, 7}, {0, 4, 6, 2}, {6, 7, 3, 2}, {0, 1, 5, 4}}; const float uv[4][2] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
    for (auto& q : f) for (auto& t : {std::array<int, 3>{0, 1, 2}, std::array<int, 3>{0, 2, 3}}) { tri(m, p[q[t[0]]], p[q[t[1]]], p[q[t[2]]]); for (int k = 0; k < 3; k++) { Vertex& v = m[m.size() - 3 + size_t(k)]; v.u = uv[t[size_t(k)]][0]; v.v = uv[t[size_t(k)]][1]; } }
}
inline void cylinder(Mesh& m, Vec bottom, float r, float h, float topR = -1, float from = 0, float to = 6.2831853f, bool caps = true) {
    if (topR < 0) topR = r;
    const int N = 32;
    for (int i = 0; i < N; i++) {
        float f0 = float(i) / N, f1 = float(i + 1) / N, a = from + (to - from) * f0, b = from + (to - from) * f1; Vec da{std::sin(a), 0, std::cos(a)}, db{std::sin(b), 0, std::cos(b)}, top = bottom + Vec{0, h, 0};
        Vec p0 = bottom + da * r, p1 = bottom + db * r, p2 = top + db * topR, p3 = top + da * topR;
        for (auto& v : {Vertex{p0, da, f0, 1}, Vertex{p1, db, f1, 1}, Vertex{p2, db, f1, 0}, Vertex{p0, da, f0, 1}, Vertex{p2, db, f1, 0}, Vertex{p3, da, f0, 0}}) m.push_back(v);
        if (caps) { tri(m, top, p3, p2); tri(m, bottom, p1, p0); }
    }
}
inline void bounds(const Mesh& m, Vec& lo, Vec& hi) { lo = {1e30f, 1e30f, 1e30f}; hi = lo * -1; for (auto& v : m) { lo = {std::min(lo.x, v.p.x), std::min(lo.y, v.p.y), std::min(lo.z, v.p.z)}; hi = {std::max(hi.x, v.p.x), std::max(hi.y, v.p.y), std::max(hi.z, v.p.z)}; } }

inline constexpr float kUnit = .0876f;
// Where the game hangs things on a character, in game units.
inline Vec locator(int id) { switch (id) { case 0: return {-.1159f, .1639f, -.0618f}; case 1: return {.1159f, .1639f, -.0618f}; case 3: return {0, .3742f, 0}; case 6: return {0, .288f, 0}; case 8: return {0, .1131f, 0}; case 9: return {0, .2428f, 0}; case 11: return {0, .2999f, 0}; case 30: return {-.04f, .1125f, 0}; case 31: return {.04f, .1125f, 0}; } return {}; }
inline Vec onMannequin(Vec g) { return Vec{g.x, g.y, -g.z} * (1 / kUnit); }
inline Vec handSpot() { return onMannequin(locator(0)); }

struct Fit { Vec anchor; float size; };
inline Fit fitFor(int slot) { switch (slot) { case sm::HEAD: return {{0, 3.93f, 0}, 1.42f}; case sm::TORSO: return {{0, 2.6f, 0}, 2.15f}; case sm::LEGS: return {{0, .95f, 0}, 2.05f}; } return {handSpot(), slot == sm::WEAPON ? 2.6f : 1.9f}; }
inline Fit fitFor(const std::string& pool) {
    if (pool == "Hair") return {{0, 3.95f, 0}, 1.4f};
    if (pool == "Torso_Attachment") return {{0, 2.5f, -.85f}, 1.6f};
    if (pool == "Cape") return {{0, 2.0f, -.6f}, 3.0f};
    if (pool == "SkinnedBeard") return {{0, 3.4f, .3f}, 1.1f};
    return {{0, 4.35f, 0}, 1.42f};
}
inline Mat placeAt(Vec anchor, const float pos[3], const float rot[3], float scale) { return mul(mul(mul(mul(scaleBy(scale), rotate(0, rot[0])), rotate(1, rot[1])), rotate(2, rot[2])), moveBy(anchor + Vec{pos[0], pos[1], pos[2]})); }

inline Mesh simpleShape(const sm::ItemDef& d) {  // used until a model is imported. Armor has none: it needs a model
    Mesh m; const Vec no{};
    if (d.slot == sm::WEAPON) {
        prism(m, no, {.1f, .35f, .1f});
        { prism(m, {0, .38f, 0}, {.38f, .07f, .12f}); prism(m, {0, 1.25f, 0}, {.16f, .85f, .05f}, .45f); }
    }
    if (d.slot > sm::WEAPON) {  // tools: a grip and barrel, and a different head each
        prism(m, no, {.12f, .32f, .12f}); prism(m, {0, .45f, .1f}, {.2f, .22f, .4f});
        if (d.slot == sm::BUILD) { prism(m, {0, .5f, .75f}, {.3f, .14f, .25f}); for (float x : {-.14f, .14f}) for (float z : {.62f, .88f}) cylinder(m, {x, .64f, z}, .09f, .09f); }
        if (d.slot == sm::PAINT) { cylinder(m, {0, .67f, .1f}, .2f, .4f); prism(m, {0, .45f, .62f}, {.28f, .3f, .12f}); }
        if (d.slot == sm::LANDSCAPE) { prism(m, {0, .45f, .75f}, {.5f, .06f, .25f}); prism(m, {0, .25f, 1.0f}, {.5f, .25f, .05f}); }
        if (d.slot == sm::DISCOVER) { cylinder(m, {0, .38f, .5f}, .13f, .14f); cylinder(m, {0, .4f, .85f}, .34f, .1f); }
        if (d.slot == sm::COPY) for (float x : {-.26f, .26f}) prism(m, {x, .45f, .7f}, {.16f, .16f, .22f});
    }
    return m;
}

struct Whole { Vec middle; float size = 1; };  // of a model as it is in its file
inline bool loadFbx(const std::string& bytes, Mesh& out, std::string& error, Whole* whole = nullptr) {
    ufbx_load_opts o{}; o.target_axes = ufbx_axes_right_handed_y_up; o.target_unit_meters = 1; o.generate_missing_normals = true; o.ignore_animation = true;
    ufbx_error e; ufbx_scene* s = ufbx_load_memory(bytes.data(), bytes.size(), &o, &e);
    if (!s) { error = std::string("This FBX file couldn't be read: ") + e.description.data; return false; }
    Mesh m; std::vector<uint32_t> idx;
    for (ufbx_node* n : s->nodes) {
        if (!n->mesh || !n->visible) continue;
        ufbx_matrix nm = ufbx_matrix_for_normals(&n->geometry_to_world); idx.resize(n->mesh->max_face_triangles * 3);
        for (ufbx_face f : n->mesh->faces) {
            uint32_t t = ufbx_triangulate_face(idx.data(), idx.size(), n->mesh, f);
            for (uint32_t i = 0; i < t * 3; i++) {
                ufbx_vec3 p = ufbx_transform_position(&n->geometry_to_world, ufbx_get_vertex_vec3(&n->mesh->vertex_position, idx[i])), q = ufbx_transform_direction(&nm, ufbx_get_vertex_vec3(&n->mesh->vertex_normal, idx[i]));
                ufbx_vec2 uv{}; if (n->mesh->vertex_uv.exists) uv = ufbx_get_vertex_vec2(&n->mesh->vertex_uv, idx[i]);
                m.push_back({{float(p.x), float(p.y), float(p.z)}, norm({float(q.x), float(q.y), float(q.z)}), float(uv.x), 1 - float(uv.y)});
            }
            if (m.size() > 3000000) { ufbx_free_scene(s); error = "This model is too detailed (more than 1 million triangles)."; return false; }
        }
    }
    ufbx_free_scene(s);
    if (m.empty()) { error = "This FBX file has no visible mesh in it."; return false; }
    // Models come in any unit and any distance from the origin: center them and make the longest side 1.
    Vec lo, hi; bounds(m, lo, hi); Vec c = (lo + hi) * .5f, size = hi - lo; float k = 1 / std::max({size.x, size.y, size.z, 1e-9f}); for (auto& v : m) v.p = (v.p - c) * k;
    if (whole) *whole = {c, 1 / k};
    out = std::move(m); return true;
}
inline tex::Image loadPng(const std::string& png) { tex::Image im; int w, h, n; if (uint8_t* p = png.empty() ? nullptr : stbi_load_from_memory((const uint8_t*)png.data(), int(png.size()), &w, &h, &n, 4)) { im.w = w; im.h = h; im.px.assign(p, p + size_t(w) * h * 4); stbi_image_free(p); } return im; }

// Shared corners merged, detail reduced if there is too much.
inline gsc::Mesh weld(const std::vector<Vertex>& t, size_t most = 30000) {
    Vec lo, hi; bounds(t, lo, hi); Vec size = hi - lo; float longest = std::max({size.x, size.y, size.z, 1e-6f});
    for (int grid = 0;; grid = grid ? grid * 3 / 4 : 400) {
        gsc::Mesh g; std::map<std::array<int, 8>, uint32_t> seen; float cell = longest / float(grid ? grid : 100000);
        auto q = [](float f, float s) { return int(std::lround(std::clamp(f / s, -1e9f, 1e9f))); };
        for (size_t i = 0; i + 2 < t.size(); i += 3) {
            uint32_t id[3];
            for (size_t k = 0; k < 3; k++) {
                const Vertex& v = t[i + k]; float ns = grid ? .7f : .02f, us = grid ? .02f : .0005f; std::array<int, 8> key{q(v.p.x - lo.x, cell), q(v.p.y - lo.y, cell), q(v.p.z - lo.z, cell), q(v.n.x, ns), q(v.n.y, ns), q(v.n.z, ns), q(v.u, us), q(v.v, us)};
                auto it = seen.emplace(key, uint32_t(g.verts.size())); if (it.second) g.verts.push_back({{v.p.x, v.p.y, v.p.z}, {v.n.x, v.n.y, v.n.z}, v.u, v.v}); id[k] = it.first->second;
            }
            if (id[0] != id[1] && id[1] != id[2] && id[0] != id[2]) g.idx.insert(g.idx.end(), {id[0], id[1], id[2]});
        }
        if (g.verts.size() <= most || grid == 1) { if (g.idx.empty() && !g.verts.empty()) g.idx = {0, 0, 0}; return g; }
    }
}
// From the mannequin to the game: relative to the place it hangs from.
inline gsc::Mesh toGame(const Mesh& m, const Mat& place, Vec origin, size_t most = 30000) {
    std::vector<Vertex> t; t.reserve(m.size()); for (auto& v : m) { Vec p = apply(place, v.p) * kUnit, n = turn(place, v.n); t.push_back({{p.x - origin.x, p.y - origin.y, -p.z - origin.z}, {n.x, n.y, -n.z}, v.u, v.v}); }
    return weld(t, most);
}
struct Hang { int piece, locator, layer; };
inline std::vector<Hang> hangs(int slot) { switch (slot) { case sm::HEAD: return {{models::HEAD, 3, 13}}; case sm::TORSO: return {{models::TORSO, 9, 16}}; case sm::LEGS: return {{models::LEG_RIGHT, 30, 17}, {models::LEG_LEFT, 31, 17}}; } return {{models::HAND, 0, 25}}; }
inline gsc::Mesh pieceMesh(const Mesh& m, const sm::ItemDef& d, const Hang& h, size_t most = 30000) {
    if (m.empty()) throw content::Problem("it has no model yet");
    Mat place = placeAt(fitFor(d.slot).anchor, d.pos, d.rot, d.scale); if (d.slot != sm::LEGS || h.piece == models::LOOSE) return toGame(m, place, locator(h.locator), most);
    Mesh half; for (size_t i = 0; i + 2 < m.size(); i += 3) { float x = apply(place, (m[i].p + m[i + 1].p + m[i + 2].p) * (1 / 3.f)).x; if ((x < 0) == (h.piece == models::LEG_RIGHT)) half.insert(half.end(), m.begin() + long(i), m.begin() + long(i) + 3); }
    if (half.empty()) half.assign(3, m.at(0));  // a one-legged model: nothing to see on the other side
    return toGame(half, place, locator(h.locator));
}

// --- Armor that bends ----------------------------------------------------------------------------------------------------------------
struct Bones { rig::Skeleton skeleton; rig::Skin skin; bool ok() const { return !skeleton.bones.empty() && !skin.points.empty(); } };
inline Bones bonesOf(const body::Body& b) {  // points all over the body, close enough together to follow every curve
    Bones o; o.skeleton = b.skeleton; if (o.skeleton.bones.empty() || o.skeleton.draws.empty()) return o;
    for (auto& p : b.pieces) if (p.weights.size() == p.mesh.verts.size()) for (size_t i = 0; i + 2 < p.mesh.idx.size(); i += 3) {
        rig::P3 v[3]; rig::Weight w[3]; for (size_t k = 0; k < 3; k++) { uint32_t x = p.mesh.idx[i + k]; auto& q = p.mesh.verts[x].p; v[k] = {q.x, q.y, q.z}; w[k] = p.weights[x]; }
        int n = std::clamp(int(std::max({rig::len(v[1] - v[0]), rig::len(v[2] - v[1]), rig::len(v[0] - v[2])}) / .009) + 1, 1, 24);
        for (int a = 0; a <= n; a++) for (int c = 0; a + c <= n; c++) if (n > 1 || !(a + c)) { double k[3] = {1 - double(a + c) / n, double(a) / n, double(c) / n}; if (n == 1) k[0] = k[1] = k[2] = 1 / 3.; o.skin.add({v[0] * k[0] + v[1] * k[1] + v[2] * k[2], rig::blend(w, k, 3)}); }
    }
    return o;
}
inline rig::Use useFor(int slot) { return slot == sm::HEAD ? rig::ON_HEAD : slot == sm::LEGS ? rig::ON_LEGS : rig::ON_TORSO; }
struct Bent { gsc::Mesh mesh; std::vector<rig::Weight> weights; };  // measured from the character's feet
inline int anchorOf(const rig::Skeleton& s, int piece) { return s.find(piece == models::HEAD ? "Head" : piece == models::LEG_RIGHT ? "RightUpLeg" : piece == models::LEG_LEFT ? "LeftUpLeg" : "Spine2"); }
// One bending model from a stiff one: edges cut in at the joints, then the weights of the body underneath.
inline Bent bendable(const Mesh& m, const Mat& place, rig::Use use, const Bones& b, size_t most = 30000) {
    rig::Soup s; s.reserve(m.size());
    for (auto& v : m) { Vec p = apply(place, v.p) * kUnit, n = turn(place, v.n); s.push_back({{p.x, p.y, -p.z}, {n.x, n.y, -n.z}, v.u, v.v}); }
    s = rig::withLoops(std::move(s), b.skeleton, use);
    std::vector<Vertex> t; t.reserve(s.size());
    for (auto& c : s) t.push_back({{float(c.p.x), float(c.p.y), float(c.p.z)}, {float(c.n.x), float(c.n.y), float(c.n.z)}, c.u, c.v});
    Bent o; o.mesh = weld(t, most); const rig::Limbs limbs = rig::limbsFor(b.skeleton, b.skin, use);
    // Corners in the same place count as one whatever way their own side faces, or hard edges would come apart.
    std::map<std::array<long, 3>, uint32_t> spots; std::vector<uint32_t> which; std::vector<rig::P3> at; for (auto& v : o.mesh.verts) { auto r = spots.emplace(std::array<long, 3>{std::lround(v.p.x * 2e4), std::lround(v.p.y * 2e4), std::lround(v.p.z * 2e4)}, uint32_t(at.size())); if (r.second) at.push_back({v.p.x, v.p.y, v.p.z}); which.push_back(r.first->second); }
    std::vector<uint32_t> idx; for (uint32_t i : o.mesh.idx) idx.push_back(which[i]);
    auto w = rig::weigh(b.skeleton, limbs, at, idx); for (uint32_t i : which) o.weights.push_back(w[i]);
    return o;
}
inline Bent bendable(const Mesh& m, const sm::ItemDef& d, const Bones& b) { return bendable(m, placeAt(fitFor(d.slot).anchor, d.pos, d.rot, d.scale), useFor(d.slot), b); }
// The same for armor that doesn't bend: all of it goes along with one bone.
inline Bent rigid(const Mesh& m, const sm::ItemDef& d, const Bones& b) {
    Bent o; o.mesh = toGame(m, placeAt(fitFor(d.slot).anchor, d.pos, d.rot, d.scale), {}); auto one = [&](int piece) { rig::Weight w; w.bone[0] = uint8_t(std::max(0, anchorOf(b.skeleton, piece))); w.w[0] = 1; return w; };
    const rig::Weight right = one(d.slot == sm::HEAD ? models::HEAD : d.slot == sm::LEGS ? models::LEG_RIGHT : models::TORSO), left = one(models::LEG_LEFT); for (auto& v : o.mesh.verts) o.weights.push_back(d.slot == sm::LEGS && v.p.x >= 0 ? left : right); return o;
}
// A bone's movement, in the space of the preview.
inline Mat inView(const rig::M34& g) { const double c[3] = {1. / kUnit, 1. / kUnit, -1. / kUnit}; Mat r = moveBy({0, 0, 0}); for (int i = 0; i < 4; i++) for (int j = 0; j < 3; j++) r.m[i][j] = float(g.m[i][j] * c[j] / (i < 3 ? c[i] : 1)); return r; }
// Leg armor comes in two pieces, one on each leg.
inline Bent legOf(const Bent& o, const rig::Skeleton& s, int piece) {
    Bent half; std::vector<int> to(o.mesh.verts.size(), -1);  // one leg of it, with the same weights along the middle as the other
    for (size_t i = 0; i + 2 < o.mesh.idx.size(); i += 3) { const uint32_t* k = &o.mesh.idx[i]; float x = 0; for (int c = 0; c < 3; c++) x += o.mesh.verts[k[c]].p.x; if ((x < 0) == (piece == models::LEG_RIGHT)) for (int c = 0; c < 3; c++) { int& n = to[k[c]]; if (n < 0) { n = int(half.mesh.verts.size()); half.mesh.verts.push_back(o.mesh.verts[k[c]]); half.weights.push_back(o.weights[k[c]]); } half.mesh.idx.push_back(uint32_t(n)); } }
    if (half.mesh.idx.empty()) { Vec l = locator(piece == models::LEG_RIGHT ? 30 : 31); rig::Weight w; w.bone[0] = uint8_t(std::max(0, anchorOf(s, piece))); w.w[0] = 1; half.mesh.verts.assign(3, gsc::Vert{{l.x, l.y, l.z}, {0, 1, 0}, 0, 0}); half.mesh.idx = {0, 1, 2}; half.weights.assign(3, w); }  // a one-legged model
    return half;
}
// The pieces for the game: the same mesh as a stiff one, plus what the mod needs to bend it.
inline bool bentPiece(const Bent& all, const Hang& h, const Bones& b, const std::vector<gsc::Stream>& streams, gsc::Mesh& mesh, rig::Rigged& r) {
    r = {}; r.anchor = anchorOf(b.skeleton, h.piece); if (all.weights.empty() || r.anchor < 0) return false;
    bool where = false, way = false; for (size_t i = 0; i < streams.size() && i < 2; i++) for (auto& a : streams[i].attrs) { if (a.use == 0) { r.pos = {uint8_t(i), a.offset, a.type}; where = true; } if (a.use == 1) { r.normal = {uint8_t(i), a.offset, a.type}; way = true; } } if (!where || !way) return false;
    Bent x = h.piece == models::LEG_RIGHT || h.piece == models::LEG_LEFT ? legOf(all, b.skeleton, h.piece) : all; Vec l = locator(h.locator); r.spot = {l.x, l.y, l.z}; r.weights = std::move(x.weights); mesh = std::move(x.mesh); for (auto& v : mesh.verts) { r.rest.push_back({v.p.x, v.p.y, v.p.z, v.n.x, v.n.y, v.n.z}); v.p = {v.p.x - l.x, v.p.y - l.y, v.p.z - l.z}; } return true;
}

}  // namespace studio
namespace studio { struct World; }
#include "wardrobe.h"
#include "pile.h"
#include "limbmake.h"

namespace studio {
// --- The player's folder and the game's files ----------------------------------------------------------------------------------
struct World {
    content::Files files; content::Catalog catalog; std::vector<sm::Material> materials = sm::defaultMaterials(); std::vector<std::string> biomes;
    std::map<std::string, int> materialPictures;                // file -> material, for the icons in the paint and build menus
    std::vector<body::Piece> body; std::vector<body::Limb> limbs; FaceMap face; Bones rig; std::vector<std::string> notes;  // face: how the game lays a face on a head
    std::map<std::string, Mesh> bones;                          // the skeleton shapes of the body, per part
    std::unique_ptr<content::ModelFinder> finder;
    std::vector<std::pair<std::string, int>> cells;             // what the game calls every kind of brick, and the material it is
    std::vector<std::string> lands, islands;                    // the game's biomes, and the shapes its worlds have
    std::vector<content::Shade> colors, shades;                 // colors the game has a name for, and the ones its parts are tinted with
    std::vector<sm::ItemDef> gear; std::map<std::string, content::ModelFile> gearModels; int gearWithout = 0;
    std::string stamp;                                          // which files of the game these are
};
// The model of one of the game's weapons or tools, ready to be colored.
inline void gearShape(const World& w, const std::string& id, Mesh& mesh, tex::Image& sheet) { auto it = w.gearModels.find(id); if (it == w.gearModels.end()) throw content::Problem("this item isn't in the game files"); merge(readModel(w.files, it->second), mesh, sheet); }
inline void extraShape(const World* w, const fs::path& dir, const std::string& id, const sm::Extra& e, Vec anchor, Mesh& mesh, tex::Image& picture) {
    if (!e.model.empty()) { if (!w) throw content::Problem("the game's files aren't read yet"); gameShape(w->files, w->catalog, *w->finder, e.model, anchor, mesh, picture); return; }
    const std::string name = id + "." + std::to_string(e.number); std::string err; if (!loadFbx(sm::readFile(dir / (name + ".fbx")), mesh, err)) throw content::Problem("one of its models can't be used. " + err); picture = loadPng(sm::readFile(dir / (name + ".png")));
}
inline bool isCloth(const content::Catalog& c, const std::string& model) {
    if (model.compare(0, 5, "part:")) return false;
    const content::Part* p = c.part(model.substr(5)); if (!p || p->main.path.empty() || p->main.path.find('\\') != std::string::npos) return false;
    const content::Pool& pool = c.pools[size_t(p->pool)]; return !pool.body && (content::upper(pool.name).find("CAPE") != std::string::npos || content::upper(p->main.path).find("CAPE") != std::string::npos);
}
inline std::set<size_t> clothsOf(const World& w, const std::vector<sm::Extra>& extras) { std::set<size_t> v; for (size_t i = 0; i < extras.size(); i++) if (isCloth(w.catalog, extras[i].model)) v.insert(i); return v; }
// The cape of an item or part as the game is to hang it. moved: how else the whole thing is moved. material: what the item is made of, if it is.
inline std::vector<content::Cloth> clothOf(const World& w, const std::vector<sm::Extra>& extras, Vec anchor, const Mat& moved, int material) {
    std::vector<content::Cloth> v; const auto which = clothsOf(w, extras); if (which.empty()) return v;
    const sm::Extra& e = extras[*which.begin()]; content::Cloth c; c.key = e.model.substr(5); const content::Part* p = w.catalog.part(c.key); inUnits(mul(mul(moveBy(anchor * -1), placeAt(anchor, e.pos, e.rot, e.scale)), moved), p && p->locator >= 0 ? p->locator : 9, c.offset);
    int m = -1; if (e.look == sm::Extra::SAME) { m = material; c.same = m >= 0; } else if (e.look == sm::Extra::MATERIAL) m = sm::findMaterial(w.materials, e.material);
    if (e.look == sm::Extra::COLOR) { c.tinted = true; for (size_t i = 0; i < 3; i++) c.tint[i] = std::clamp(e.color[i], 0.f, 1.f); } else if (m >= 0) { c.tinted = c.material = true; c.tint = capes::tintOf(w.materials[size_t(m)]); }
    v.push_back(c); return v;
}
// The model of an item the player made: imported, taken from the game, or a plain stand-in. Unless it is replaced, the picture comes with it.
// worn: the way it is on a character in the game, where a cape is something of its own.
inline Shaped itemShape(const World* w, const fs::path& items, const sm::ItemDef& d, bool worn = false) {
    Mesh mesh; tex::Image sheet; std::string err; if (d.game) { if (!w) throw content::Problem("the game's files aren't read yet"); gearShape(*w, d.id, mesh, sheet); return {mesh, {sheet}}; }
    const std::string id = d.id.compare(0, 7, "custom_") ? d.id : d.id.substr(7); const Vec anchor = fitFor(d.slot).anchor;
    if (d.custom) {
        if (!d.model.empty()) { if (!w) throw content::Problem("the game's files aren't read yet"); gameShape(w->files, w->catalog, *w->finder, d.model, anchor, mesh, sheet); }
        else if (std::string f = sm::readFile(items / (id + ".fbx")); !f.empty() && !loadFbx(f, mesh, err)) throw content::Problem(err);
        if (tex::Image own = loadPng(sm::readFile(items / (id + ".png"))); own.w) sheet = std::move(own);
    }
    if (mesh.empty()) mesh = simpleShape(d);
    return pile(w, items, id, std::move(mesh), std::move(sheet), d.extras, anchor, placeAt(anchor, d.pos, d.rot, d.scale), worn && d.slot == sm::TORSO);
}
// And of a part of a character. Pictures for the body have none.
inline Shaped partShape(const World* w, const fs::path& parts, const content::NewPart& p, bool worn = false) {
    Mesh m; std::string err; if (!loadFbx(sm::readFile(parts / (p.id + ".fbx")), m, err)) throw content::Problem(err); const Vec anchor = fitFor(p.pool).anchor;
    return pile(w, parts, p.id, std::move(m), loadPng(sm::readFile(parts / (p.id + ".png"))), p.extras, anchor, placeAt(anchor, p.pos, p.rot, p.scale), worn);
}
typedef std::function<void(const std::string&)> Progress;

// --- The game's materials: names, colors, and which biomes they are found in ------------------------------------------------
inline bool wordChar(char c) { return isalnum(uint8_t(c)) || c == '_'; }
// How different two colors are. Brightness counts less than hue, because pictures are lit differently.
inline float colorsApart(const float* a, const float* b) {
    float sa = a[0] + a[1] + a[2] + .06f, sb = b[0] + b[1] + b[2] + .06f, x = a[0] / sa - b[0] / sb, y = a[1] / sa - b[1] / sb;
    auto light = [](const float* c) { return std::log2(c[0] * .3f + c[1] * .59f + c[2] * .11f + .02f); }; float l = light(a) - light(b); return (x * x + y * y) / .0009f + l * l / .64f;
}
// Colors are only taken over when they are plausible for a material this app already knows.
inline void setColor(World& w, int i, const float* c) {
    static const std::vector<sm::Material> known = sm::defaultMaterials(); sm::Material& m = w.materials[size_t(i)]; if (m.exact) return; int k = sm::findMaterial(known, m.id);
    if (k >= 0 && colorsApart(c, known[size_t(k)].rgb) > 16) return;
    std::copy_n(c, 3, m.rgb); sm::guessLook(m);
}
// The average color of a picture, leaving out what is see-through.
inline bool averageColor(const tex::Image& im, float* c) { double t[4] = {}; for (size_t i = 0; i + 3 < im.px.size(); i += 4) if (im.px[i + 3] > 128) { for (int k = 0; k < 3; k++) t[k] += im.px[i + size_t(k)]; t[3]++; } if (t[3] < 16) return false; for (int k = 0; k < 3; k++) c[k] = float(t[k] / t[3] / 255); return true; }
inline void readMaterials(World& w, const Progress& say) {
    using content::upper; using content::ends; say("Reading materials"); auto& ms = w.materials;
    for (const char* n : {"STUFF\\TEXT\\TEXT.CSV", "STUFF\\TEXT\\PATCH.CSV"}) {
        if (!w.files.has(n)) continue;
        std::string t; try { t = w.files.readText(n); } catch (std::exception& e) { w.notes.push_back(e.what()); continue; }
        for (size_t p = 0; (p = t.find("\"CELLTYPE_", p)) != t.npos;) {
            size_t e = std::min(t.find('\n', p), t.size()); std::string v[4]; size_t q = p; int k = 0; for (; k < 4 && q < e && t[q] == '"'; k++) { size_t z = t.find('"', q + 1); if (z == t.npos || z > e) break; v[k] = t.substr(q + 1, z - q - 1); q = z + 2; }
            p = e; if (k < 4 || v[3].empty() || v[3].size() > 60) continue;
            std::string id = v[0].substr(9), u = upper(id); if (!u.compare(0, 9, "MATERIAL_")) id = id.substr(9); else if (!u.compare(0, 17, "COLOUR_LEGOBRICK_")) id = id.substr(7); else continue;
            if (id.empty() || id.size() > 60 || !std::all_of(id.begin(), id.end(), wordChar)) continue;
            int i = sm::findMaterial(ms, id); if (i < 0) { if (ms.size() < 600) ms.push_back(sm::unknownMaterial(id, v[3])); } else if (sm::plainId(ms[size_t(i)].id) == sm::plainId(id)) ms[size_t(i)].name = v[3];
        }
    }
    std::map<std::string, int> byId; for (size_t i = 0; i < ms.size(); i++) byId[upper(ms[i].id)] = int(i);
    auto idOfWord = [&](const std::string& x) { auto it = byId.find(upper(x)); return it != byId.end() ? it->second : upper(x).compare(0, 6, "OCTAVE") && upper(x).compare(0, 7, "MESACOL") ? -1 : sm::findMaterial(ms, x); };

    // The game's own list of what the world is made of has the exact colors and effects.
    if (w.files.has("STUFF\\TERRAFORM\\CELLTYPES.TXT")) try {
        auto looks = sm::cellLooks(w.files.readText("STUFF\\TERRAFORM\\CELLTYPES.TXT")); int known = 0;
        for (auto& l : looks) { std::string id = l.first; for (const char* k : {"CELLTYPE", "MATERIAL", "COLOURLEGO"}) if (!id.compare(0, strlen(k), k) && id.size() > strlen(k)) id.erase(0, strlen(k) - (k[1] == 'O' ? 4 : 0)); int i = sm::findMaterial(ms, id); if (i >= 0 && (!ms[size_t(i)].exact || sm::plainId(ms[size_t(i)].id) == id)) { sm::applyLook(ms[size_t(i)], l.second); known++; } }
        if (known < 20) w.notes.push_back("Only " + std::to_string(known) + " of the game's materials have known colors, so some may look a little different in the preview.");
    } catch (std::exception& e) { w.notes.push_back(e.what()); }
    // Biomes name their materials. Files that also give colors for them are used for that.
    int read = 0;
    for (auto& f : w.files.names) {
        if (!ends(f, ".TXT") || f.compare(0, 6, "STUFF\\") || f.find("\\TEXT\\") != f.npos) continue;
        bool land = f.find("TERRAFORM") != f.npos || f.find("BIOME") != f.npos, other = false; for (const char* k : {"CELL", "MATERIAL", "PAINT", "COLOUR", "COLOR", "PALETTE"}) other = other || f.find(k) != f.npos;
        if ((!land && !other) || read > 3000) continue;
        if (read++ % 100 == 0) say("Reading materials (" + std::to_string(read) + ")");
        std::string t; try { t = w.files.readText(f); } catch (std::exception&) { continue; }
        std::set<int> found; int now = -1, since = 0;
        for (auto& raw : content::lines(t)) {
            std::string l = content::noComment(raw); if (l.empty()) continue;
            since++; for (size_t i = 0; i < l.size();) { if (!wordChar(l[i])) { i++; continue; } size_t j = i; while (j < l.size() && wordChar(l[j])) j++; bool marked = i && (l[i - 1] == '#' || l[i - 1] == '"'); int m = marked || other ? idOfWord(l.substr(i, j - i)) : -1; if (m >= 0) { found.insert(m); now = m; since = 0; } i = j; }
            std::string u = upper(l); size_t c = std::min(u.find("COLOR"), std::min(u.find("COLOUR"), u.find("RGB"))); if (now < 0 || since > 12 || c == u.npos) continue;
            float v[3]; int n = 0; bool byte = false; for (size_t i = c; i < l.size() && n < 3;) { if (!isdigit(uint8_t(l[i])) || wordChar(l[i - 1])) { i++; continue; } char* e; v[n] = std::strtof(l.c_str() + i, &e); byte = byte || v[n] > 1; n++; i = size_t(e - l.c_str()); }
            if (n == 3) { if (byte) for (float& x : v) x /= 255; if (*std::max_element(v, v + 3) <= 1) setColor(w, now, v); now = -1; }
        }
        if (land && found.size() >= 2 && found.size() <= 30 && w.biomes.size() < 500) { for (int m : found) ms[size_t(m)].biomes.push_back(int(w.biomes.size())); w.biomes.push_back(content::stem(f)); }
    }
    // The menus have a picture of each material. They come as a family with the same start of the name.
    std::map<std::string, std::map<int, std::string>> family;
    for (auto& f : w.files.names) {
        if (!ends(f, ".TEX") && !ends(f, ".TSH")) continue;
        std::string n = content::stem(f); if (ends(n, "_DX11")) n.resize(n.size() - 5);
        for (size_t at = 0; at < n.size(); at++) if (!at || !isalnum(uint8_t(n[at - 1]))) { int m = idOfWord(n.substr(at)); if (m >= 0) { family[content::folder(f) + n.substr(0, at)][m] = f; break; } }
    }
    for (auto& k : family) if (k.second.size() >= 8) for (auto& x : k.second) {
        w.materialPictures[x.second] = x.first; float c[3]; tex::Image im;
        try { content::Bytes b = w.files.read(x.second); static const char dds[] = "DDS "; auto it = std::search(b.begin(), b.end(), dds, dds + 4); b.erase(b.begin(), it); if (tex::decode(b, im) && averageColor(im, c)) setColor(w, x.first, c); } catch (std::exception&) {}
    }
}
// Follows the edges the front of the torso shares with the back.
inline content::Seam seamOf(const std::vector<body::Piece>& pieces) {
    content::Seam r; const gsc::Mesh *front = nullptr, *back = nullptr; for (auto& p : pieces) { if (!strcmp(p.pool, "Body Front")) front = &p.mesh; if (!strcmp(p.pool, "Body Back")) back = &p.mesh; }
    if (!front || !back) return r;
    std::vector<bool> on; for (auto& v : front->verts) on.push_back(std::any_of(back->verts.begin(), back->verts.end(), [&](auto& o) { return std::fabs(v.p.x - o.p.x) + std::fabs(v.p.y - o.p.y) + std::fabs(v.p.z - o.p.z) < .0015f; }));
    for (size_t i = 0; i + 2 < front->idx.size(); i += 3) for (size_t k = 0; k < 3; k++) {
        const uint32_t a = front->idx[i + k], b = front->idx[i + (k + 1) % 3]; if (!on[a] || !on[b]) continue;
        const auto &p = front->verts[a], &q = front->verts[b]; for (int n = 0; n <= 8; n++) { const float t = float(n) / 8; r.push_back({p.u + (q.u - p.u) * t, p.v + (q.v - p.v) * t}); }
    }
    return r;
}
inline void readBody(World& w) {
    std::string why = "it isn't in the game files";
    for (auto& f : w.files.names) if (content::ends(f, "\\SUPER_MINIFIG_DX11.GHG")) try {
        content::Bytes b = w.files.read(f); body::Body all = body::read(b); w.rig = bonesOf(all); w.body = std::move(all.pieces); w.limbs = std::move(all.limbs); if (!w.limbs.empty()) for (auto& l : facesOf(w.files, w.face)) w.limbs.push_back(std::move(l)); w.catalog.seam = seamOf(w.body); if (!w.rig.ok()) w.notes.push_back("Armor won't bend with the body, because the bones of the game's character model are laid out in an unknown way.");
        static const std::pair<const char*, const char*> bones[] = {{"BODY", "Body Front"}, {"LEFTARM", "Left Arm"}, {"RIGHTARM", "Right Arm"}, {"LEFTHAND", "Left Hand"}, {"RIGHTHAND", "Right Hand"}, {"HIPS", "Hips"}, {"LEFTLEG", "Left Leg"}, {"RIGHTLEG", "Right Leg"}};
        try {
            shape::File s(b); for (auto& o : s.objects()) for (auto& k : bones) if (content::upper(o) == std::string(k.first) + "_SKELETON_MESH" && !w.bones.count(k.second)) {
                Mesh m; for (auto& p : s.pieces(o)) { Mesh x = toMesh(p.mesh); bool shadow = true; for (auto& v : x) shadow = shadow && v.u == 0 && v.v == 0 && v.c[0] == 255; if (!shadow || m.empty()) m.insert(m.end(), x.begin(), x.end()); }
                Vec lo, hi; bounds(m, lo, hi); if (!strcmp(k.second, "Hips") && hi.y < .9f) for (auto& v : m) v.p.y += .1131f / kUnit;
                w.bones[k.second] = m;
            }
        } catch (std::exception&) {}
        return;
    } catch (std::exception& e) { why = e.what(); }
    w.notes.push_back("The previews use a simple figure, because the game's own character model couldn't be read: " + why);
}
// The colors the game has: its named plastic colors, and every tint its own characters use.
inline void readColors(World& w) {
    for (auto& f : w.files.names) {
        if (f.find("\\LEGO_COLOUR") == f.npos || !content::ends(f, "_DX11.TEX")) continue;
        std::string n = content::stem(f); n.resize(n.size() - 5); if (content::ends(n, "_BRDF") || content::ends(n, "_NRM") || content::ends(n, "_NORMAL")) continue;
        for (const char* k : {"LEGO_", "SOLID_", "MINIFIG_", "PLAIN_"}) if (!n.compare(0, strlen(k), k)) n.erase(0, strlen(k));
        content::Shade c; c.name = content::GameItems::nice(n); try { if (!averageColor(picture(w.files, f), c.rgb)) continue; } catch (std::exception&) { continue; }
        bool have = false; for (auto& o : w.colors) have = have || o.name == c.name; if (!have) w.colors.push_back(c);
    }
    auto apart = [](const float* a, const float* b) { float d = 0; for (int k = 0; k < 3; k++) d += (a[k] - b[k]) * (a[k] - b[k]); return d; };
    for (auto s : w.catalog.shades) {
        float least = .0012f; for (auto& c : w.colors) if (float d = apart(c.rgb, s.rgb); d < least) { least = d; s.name = c.name; }
        for (auto& m : w.materials) if (!content::upper(m.id).compare(0, 9, "LEGOBRICK")) if (float d = apart(m.rgb, s.rgb); d < least) { least = d; s.name = m.name; }
        w.shades.push_back(s);
    }
}
inline const std::string kLands = "STUFF\\TERRAFORM\\BIOMES\\DEFINITIONS\\", kThemes = "STUFF\\TERRAFORM\\THEMES\\", kIslands = "STUFF\\TERRAFORM\\ISLANDS\\";
inline void readLands(World& w) {
    for (auto& f : w.files.names) for (auto& k : {std::pair{&kLands, &w.lands}, {&kIslands, &w.islands}}) if (!f.compare(0, k.first->size(), *k.first) && content::ends(f, ".TXT") && !content::ends(f, "\\INDEX.TXT")) k.second->push_back(content::stem(f));
    if (w.files.has("STUFF\\TERRAFORM\\CELLTYPES.TXT")) try { for (auto& l : biome::parse(w.files.readText("STUFF\\TERRAFORM\\CELLTYPES.TXT"))) if (biome::same(l.key, "CellType") && !l.word().empty()) if (int m = sm::findMaterial(w.materials, l.word()); m >= 0) w.cells.push_back({l.word(), m}); } catch (std::exception&) {}
    if (w.cells.size() < 20) { w.cells.clear(); for (size_t i = 0; i < w.materials.size(); i++) w.cells.push_back({w.materials[i].id, int(i)}); }
}
inline std::string stampOf(const fs::path& game, const char* version, bool times = false) {  // changes when the game's files do
    std::string stamp = version; std::error_code ec; std::vector<std::string> sizes; for (fs::directory_iterator it(game, ec), end; !ec && it != end; it.increment(ec)) { std::string n = content::upper(content::Files::name8(it->path())); std::error_code e2; if (content::ends(n, ".DAT") && !content::Files::isOurs(it->path())) sizes.push_back(n + ":" + std::to_string(it->file_size(e2)) + (times ? "@" + std::to_string(it->last_write_time(e2).time_since_epoch().count()) : std::string())); }
    std::sort(sizes.begin(), sizes.end()); for (auto& s : sizes) stamp += " " + s;
    return stamp;
}
inline std::shared_ptr<World> openWorld(const fs::path& game, const Progress& say) {
    auto w = std::make_shared<World>(); w->stamp = stampOf(game, "", true); w->files.open(game, [&](const std::string& n) { say("Reading " + n); });
    if (!w->files.has(content::Catalog::kMainXml)) throw content::Problem(w->files.skipped.empty() ? "The game's files (GAME.DAT and so on) weren't found in this folder." : "The game's files couldn't be read. " + w->files.skipped[0]);
    w->catalog.load(w->files, [&](const std::string& n) { say("Reading " + n); });
    readBody(*w); readMaterials(*w, say); readLands(*w); say("Reading colors, weapons and tools"); readColors(*w);
    w->finder = std::make_unique<content::ModelFinder>(w->files); w->gear = gearOf(w->catalog, *w->finder, &w->gearModels, &w->gearWithout);
    if (w->gear.empty()) w->notes.push_back(w->files.has("CHARS\\ITEMS.TXT") ? "None of the game's weapons could be read, so only the mod's own are offered." : "The game's list of weapons (Items.txt) wasn't found, so only the mod's own are offered.");
    return w;
}
inline fs::path modDir(const fs::path& game) { return game / "SurvivalMode"; }
inline std::string idOf(const fs::path& p) { auto u = p.stem().u8string(); return std::string(u.begin(), u.end()); }
inline std::vector<std::string> idsIn(const fs::path& dir) { std::vector<std::string> v; std::error_code ec; for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) if (it->path().extension() == ".txt" && sm::safeId(idOf(it->path())) == idOf(it->path())) v.push_back(idOf(it->path())); std::sort(v.begin(), v.end()); return v; }
inline std::vector<content::NewCharacter> loadCharacters(const fs::path& game) { std::vector<content::NewCharacter> v; for (auto& id : idsIn(modDir(game) / "characters")) v.push_back(content::characterFromText(id, sm::readFile(modDir(game) / "characters" / (id + ".txt")))); return v; }
inline std::vector<content::NewPart> loadParts(const fs::path& game) { std::vector<content::NewPart> v; for (auto& id : idsIn(modDir(game) / "parts")) v.push_back(content::partFromText(id, sm::readFile(modDir(game) / "parts" / (id + ".txt")))); return v; }
inline std::vector<biome::NewBiome> loadBiomes(const fs::path& game) { std::vector<biome::NewBiome> v; const fs::path d = modDir(game) / "biomes"; for (auto& id : idsIn(d)) v.push_back(biome::fromText(id, sm::readFile(d / (id + ".txt")), sm::readFile(d / (id + ".land")), sm::readFile(d / (id + ".theme")))); return v; }
inline fs::path gearDir(const fs::path& game) { return modDir(game) / "gear"; }
inline std::vector<sm::ItemDef> loadGear(const fs::path& game, const World& w) {  // with the numbers the player changed
    auto v = w.gear; for (auto& d : v) { if (d.hidden) continue; std::string t = sm::readFile(gearDir(game) / (d.id + ".txt")); if (t.empty()) continue; sm::ItemDef m = sm::gearDef(d.id, t); d.power = m.power; d.durability = m.durability; if (t.find("studs=") != t.npos || m.price != sm::plainPrice(d)) d.price = m.price; d.materialTint = m.materialTint; d.dig = m.dig; }
    return v;
}
inline std::vector<sm::ItemDef> allItems(const fs::path& game, const World* w) { auto v = sm::builtinItems(); if (w) sm::addGear(v, loadGear(game, *w)); for (auto& d : sm::loadItems(modDir(game) / "items")) v.push_back(d); return v; }

inline void copyOutfit(const content::Catalog& c, const std::string& from, content::NewCharacter& n) { n.parts.clear(); for (auto& p : c.outfit(from)) n.parts[p.first] = {p.second}; if (auto* q = c.find(from)) { n.moves = n.voice = q->id; n.weapon = ""; } }
// From one of the player's own: everything but who it is, where it lives and how it is unlocked. The Survivor is the player, so nothing about behaviour goes to or from them.
inline void copyOutfit(const content::NewCharacter& from, content::NewCharacter& n) {
    n.parts = from.parts; n.moves = from.moves; n.voice = from.voice; n.weapon = from.weapon; for (int k = 0; k < 3; k++) n.armor[k] = from.armor[k];
    if (from.hero() || n.hero()) return;
    n.mood = from.mood; n.health = from.health; n.damage = from.damage; for (int k = 0; k < sm::kKinds; k++) n.maybe[k] = from.maybe[k];
    n.hearts = from.hearts; n.hit = from.hit; n.hurts = from.hurts;
}
inline content::NewCharacter survivor(const content::Catalog& c) {
    content::NewCharacter n; std::string from = c.chars.at(0).id; for (const char* k : {"Explorer_M", "Cowboy", "Builder_60076_A", "Police_M"}) if (c.find(k) && !c.outfit(k).empty()) { from = k; break; }
    copyOutfit(c, from, n); for (auto it = n.parts.begin(); it != n.parts.end();) { const std::string& p = it->first; if (p.find("Hat") != p.npos || p.find("Hair") != p.npos || p.find("ttachment") != p.npos || p.find("ape") != p.npos) it = n.parts.erase(it); else ++it; }
    n.id = "survivor"; n.name = "Survivor"; n.price = 0; n.spawns = false; return n;
}


// A weapon in a character's hand is "item:<item>|<material>". This names the model built for it.
using sm::heldId;  // "<item>|<material>" as the name of a file
// A part of the player's own in the color, size and place that one character has it.
inline std::string wornId(const std::string& id, const content::Choice& c, bool left = false) { content::NewCharacter n; n.parts["x"] = c; n.parts["x"].key = id; return heldId(id + "|" + content::toText(n) + (left ? "left" : "")); }
struct Report { std::vector<std::string> notes; size_t characters = 0, parts = 0; int items = 0, places = 0; std::string file; std::vector<std::string> made; };  // made: what was fitted and drawn, because it is new or changed
// The models of the game's weapons and tools as the mod shows them. Only done again when the game's files change.
inline std::string lowToFile(const gsc::Mesh& m) { std::string o; uint32_t n[2] = {uint32_t(m.verts.size()), uint32_t(m.idx.size())}; o.append((const char*)n, 8); for (auto& v : m.verts) { const float f[8] = {v.p.x, v.p.y, v.p.z, v.n.x, v.n.y, v.n.z, v.u, v.v}; o.append((const char*)f, 32); } o.append((const char*)m.idx.data(), m.idx.size() * 4); return o; }
inline bool lowFromFile(const std::string& s, gsc::Mesh& m) {
    uint32_t n[2]; if (s.size() < 8) return false;
    memcpy(n, s.data(), 8); if (!n[0] || !n[1] || n[0] > 65535 || n[1] > 1000000 || s.size() != 8 + size_t(n[0]) * 32 + size_t(n[1]) * 4) return false;
    m = {}; const char* p = s.data() + 8; for (uint32_t i = 0; i < n[0]; i++, p += 32) { float f[8]; memcpy(f, p, 32); m.verts.push_back({{f[0], f[1], f[2]}, {f[3], f[4], f[5]}, f[6], f[7]}); } m.idx.resize(n[1]); memcpy(m.idx.data(), p, size_t(n[1]) * 4); for (uint32_t i : m.idx) if (i >= n[0]) return false;
    return true;
}
// "item:<item>|<material>": which of the player's own characters come with an item. Those have to be unlocked before the item shows up.
inline std::map<std::string, std::vector<std::string>> ownersOf(const std::vector<content::NewCharacter>& people) {
    std::map<std::string, std::vector<std::string>> o; for (auto& c : people) for (std::string k : {c.weapon.compare(0, 5, "item:") ? std::string() : c.weapon.substr(5), c.armor[0], c.armor[1], c.armor[2]}) { k = k.substr(0, k.find('|')); if (k.compare(0, 7, "custom_")) continue; auto& v = o[k]; if (std::find(v.begin(), v.end(), "LWSM_" + c.id) == v.end()) v.push_back("LWSM_" + c.id); }
    return o;
}
// What is wrong with what a character takes to be unlocked, or nothing.
inline std::string unlockProblem(const content::NewCharacter& c, const std::vector<content::NewCharacter>& people, const std::vector<sm::ItemDef>& items) {
    if (c.unlock.kind == sm::Unlock::BRICKS) { const int m = sm::findMaterial(c.unlock.material); return m >= 0 && sm::gMaterials[size_t(m)].biomes.empty() ? "No biome has " + sm::gMaterials[size_t(m)].name + " in its ground. It can only come from buildings and from what the player builds." : ""; }
    if (c.unlock.kind != sm::Unlock::GEAR && c.unlock.kind != sm::Unlock::FRIEND) return "";
    const auto owners = ownersOf(people); auto find = [&](const std::string& id) -> const content::NewCharacter* { if (id == c.id) return &c; for (auto& p : people) if (p.id == id) return &p; return nullptr; };
    // Follows who waits for whom. What characters carry or wear is the player's only once one of them is unlocked, unless it is from the game.
    std::function<bool(const content::NewCharacter&, std::set<std::string>)> can = [&](const content::NewCharacter& p, std::set<std::string> asked) {
        if (!asked.insert(p.id).second) return false;
        if (p.unlock.kind == sm::Unlock::FRIEND) { auto* o = find(p.unlock.what); return o && o->id != p.id && can(*o, asked); }
        if (p.unlock.kind != sm::Unlock::GEAR) return true;
        const sm::ItemDef* d = nullptr; for (auto& i : items) if (i.id == p.unlock.what) d = &i; if (!d || d->hidden) return false;
        auto o = owners.find(d->id); if (d->game || o == owners.end()) return true;
        return std::any_of(o->second.begin(), o->second.end(), [&](const std::string& w) { auto* q = find(w.substr(5)); return q && can(*q, asked); });
    };
    if (can(c, {})) return "";
    const std::string then = " As it is, finding them is enough."; if (c.unlock.what.empty()) return (c.unlock.kind == sm::Unlock::GEAR ? "Pick the item that unlocks them." : "Pick the character that unlocks them.") + then;
    if (c.unlock.kind == sm::Unlock::FRIEND) return (find(c.unlock.what) ? "That can't be done: in the end, one of them waits for the other." : "The character it takes no longer exists.") + then;
    return (std::any_of(items.begin(), items.end(), [&](auto& d) { return d.id == c.unlock.what && !d.hidden; }) ? "That can't be done: the player only gets this item by unlocking them." : "The item it takes no longer exists, or isn't offered.") + then;
}
inline void writeGear(const World& w, const fs::path& game, const content::Template& base, const std::vector<sm::ItemDef>& items, Report& rep, const Progress& say) {
    const fs::path dir = modDir(game) / "models"; std::string stamp = stampOf(game, "# 3 ") + " " + base.path; bool fresh = sm::readFile(dir / "gear.stamp") == stamp; std::vector<sm::ItemDef> gear; int n = 0, bad = 0;
    for (auto& d : items) if (d.game) {
        const std::string name = d.id + "." + models::kPieceIds[models::HAND] + ".mesh"; std::error_code ec; if (n++ % 20 == 0) say("Preparing the game's weapons and tools (" + std::to_string(n) + ")");
        if (!fresh || !fs::exists(dir / name, ec)) try {
            Mesh m; tex::Image sheet; gearShape(w, d.id, m, sheet); gsc::Mesh g = pieceMesh(m, d, hangs(d.slot)[0]); if (g.idx.empty()) throw content::Problem("empty"); base.orient(g);
            auto save = [&](const std::string& to, const content::Bytes& b) { if (!sm::writeFile(dir / to, std::string(b.begin(), b.end()))) throw content::Problem("Windows wouldn't let me write to the game folder."); };
            save(d.id + ".dds", tex::encodeDds(sheet, false)); save(d.id + ".icon.dds", tex::encodeDds(drawIcon(m, sheet, models::kPicture), true)); sm::writeFile(dir / (d.id + ".low"), lowToFile(pieceMesh(m, d, hangs(d.slot)[0], 500))); sm::writeFile(dir / name, models::toFile(models::pack(g, base.streams)));
        } catch (std::exception& e) { bad++; if (bad < 6) rep.notes.push_back(d.name + " can't be used as gear: " + e.what()); continue; }
        gear.push_back(d);
    }
    sm::writeFile(modDir(game) / "gear.txt", sm::gearToText(gear)); sm::writeFile(dir / "gear.stamp", stamp);
    if (bad > 5) rep.notes.push_back(std::to_string(bad) + " of the game's items can't be used as gear.");
}
inline void removePatch(const fs::path& game) { for (auto& p : content::Files::patches(game)) if (content::Files::isOurs(p.second)) { std::error_code ec; fs::remove(p.second, ec); if (ec) throw content::Problem("Windows wouldn't let me replace the mod's files. Close LEGO Worlds and try again."); } }

// The brick that comes out of the ground: the shape of the game's Gold Brick, without its color. Its middle is at 0, and it is as big as a
// brick of 2 by 2 studs in the world.
inline Mesh looseBrick(const World& w, bool* own = nullptr) {
    static constexpr float kLongest = .18f / kUnit; Mesh m; if (own) *own = false;
    try {
        std::string file = w.finder->model("CHARS\\MISC\\ITEMS\\DISCOVERYBRICK"); if (file.empty()) file = w.finder->named("DISCOVERYBRICK_DX11.GSC");
        if (!file.empty()) { content::ModelFile from; from.file = file; for (auto& b : readModel(w.files, from).bits) if (!b.glass) m.insert(m.end(), b.mesh.begin(), b.mesh.end()); }
    } catch (std::exception&) { m.clear(); }
    if (m.empty()) { if (own) *own = true; prism(m, {0, 0, 0}, {1, .6f, 1}); for (float x : {-.5f, .5f}) for (float z : {-.5f, .5f}) cylinder(m, {x, .6f, z}, .3f, .2f); }
    Vec lo, hi; bounds(m, lo, hi); const Vec mid = (lo + hi) * .5f, size = hi - lo; const float k = kLongest / std::max({size.x, size.y, size.z, 1e-6f});
    for (auto& v : m) { v.p = (v.p - mid) * k; std::fill_n(v.c, 4, uint8_t(255)); } return m;
}

}  // namespace studio
#include "icons.h"
#include "land.h"

namespace studio {
// A piece of the biome from above, for the game's list of biomes.
inline tex::Image biomeIcon(const World& w, const biome::NewBiome& b) {
    const Land l = landOf(*biome::grow(b.def, {}, 7, 4), w.materials, 2); std::vector<Layer> v(2); v[0].mesh = l.ground; v[1].mesh = l.water; tex::Image im = paint(v, mul(rotate(1, -35), rotate(0, 35)));
    for (size_t i = 0; i + 3 < im.px.size(); i += 4) if (!im.px[i + 3]) { im.px[i] = 120; im.px[i + 1] = 180; im.px[i + 2] = 225; im.px[i + 3] = 255; }
    return im;
}
// The files an item or part is made from.
inline void addSources(finished::Print& to, const fs::path& dir, const std::string& id, const std::vector<sm::Extra>& extras) {
    for (const char* e : {".fbx", ".png", ".back.png"}) to.add(finished::load(dir / (id + e)));
    for (auto& x : extras) if (x.model.empty()) for (const char* e : {".fbx", ".png"}) to.add(finished::load(dir / (id + "." + std::to_string(x.number) + e)));
}
// Puts what's in the SurvivalMode folder into the game. Models are only fitted, and icons only drawn, for what changed since the last
// time, unless everything is asked for. app: which version of this program it is, because another one may do things differently.
inline Report rebuild(const fs::path& game, const World& w, const Progress& say, bool everything = false, const std::string& app = "") {
    Report rep; rep.notes = w.notes; const fs::path mod = modDir(game); std::error_code ec; fs::create_directories(mod / "models", ec); fs::create_directories(mod / "characters", ec); fs::create_directories(mod / "parts", ec);
    if (!fs::exists(mod / "characters" / "survivor.txt")) sm::writeFile(mod / "characters" / "survivor.txt", content::toText(survivor(w.catalog)));
    auto people = loadCharacters(game); std::stable_partition(people.begin(), people.end(), [](auto& c) { return c.id == "survivor"; });

    say("Looking for changes"); const content::Template base = content::findTemplate(w.files); auto items = allItems(game, &w);
    // Of the game's things that aren't gear for the player, only those that are used.
    std::set<std::string> lent, needed; for (auto& c : people) { for (auto& i : c.maybe[sm::WEAPON]) lent.insert(i); if (!c.weapon.compare(0, 5, "item:")) needed.insert(c.weapon.substr(5, c.weapon.find('|') - 5)); } needed.insert(lent.begin(), lent.end());
    for (auto& d : items) if (d.custom) for (auto& g : items) if (g.hidden && g.game && (d.like == g.source || d.model == "item:" + g.source)) { needed.insert(g.id); }
    items.erase(std::remove_if(items.begin(), items.end(), [&](auto& d) { return d.game && d.hidden && !needed.count(d.id); }), items.end());
    finished::Shelf shelf(mod, "1 " + app + "\n" + w.stamp, everything); std::map<std::string, std::string> prints; std::set<std::string> troubled;  // troubled: items with a model that can't be used
    // Everything about an item that shows. Its name and numbers don't.
    auto printOf = [&](const sm::ItemDef& d) -> const std::string& {
        std::string& t = prints[d.id]; if (!t.empty()) return t;
        sm::ItemDef k = d; k.name = ""; k.power = k.durability = k.price = k.dig = 0; k.perks.clear(); auto p = shelf.print(); p.add(d.id).add(d.custom).add(d.game).add(sm::itemToText(k));
        if (d.custom) addSources(p, mod / "items", d.id.compare(0, 7, "custom_") ? d.id : d.id.substr(7), d.extras); return t = p.text();
    };
    // With a cape there are two shapes: the item as it is worn, and the whole of it for what lies around and for the icons.
    bool onBody = true; auto shape = [&](sm::ItemDef d) { try { return itemShape(&w, mod / "items", d, onBody); } catch (std::exception& e) { troubled.insert(d.id); if (const std::string n = d.name + ": " + e.what(); std::find(rep.notes.begin(), rep.notes.end(), n) == rep.notes.end()) rep.notes.push_back(n); } if (d.extras.empty()) return Shaped{simpleShape(d), {{}}}; d.extras.clear(); try { return itemShape(&w, mod / "items", d, onBody); } catch (std::exception&) { return Shaped{simpleShape(d), {{}}}; } };
    std::map<std::string, Shaped> shapes; auto shapeOf = [&](const sm::ItemDef& d) -> const Shaped& { auto it = shapes.find(d.id); return it != shapes.end() ? it->second : shapes[d.id] = shape(d); };
    auto wholeOf = [&](const sm::ItemDef& d) { if (d.slot != sm::TORSO || clothsOf(w, d.extras).empty()) return shapeOf(d); onBody = false; Shaped s = shape(d); onBody = true; return s; };
    auto save = [&](const std::string& name, const std::string& bytes) { if (!sm::writeFile(mod / "models" / name, bytes)) throw content::Problem("Windows wouldn't let me write to the game folder."); };
    const std::string kBrickMesh = std::string(sm::kLooseBrick) + "." + models::kPieceIds[models::HAND] + ".mesh"; std::set<std::string> keep{kBrickMesh}, shaped;
    for (auto& d : items) {
        if (d.game) { keep.insert(d.id + "." + models::kPieceIds[models::HAND] + ".mesh"); continue; }
        const std::string& print = printOf(d); const auto done = shelf.get("item." + d.id, print, [&] {
            finished::Work o; say("Fitting " + d.name); const Shaped& all = shapeOf(d); const Mesh& m = all.mesh; if (m.empty()) { troubled.insert(d.id); return o; }
            auto put = [&](const std::string& n, const std::string& bytes) { save(n, bytes); o.files.push_back({n, bytes.size()}); };
            const Shaped whole = wholeOf(d); if (!d.model.empty() || !d.extras.empty()) for (size_t i = 0; i < all.pictures.size(); i++) if (all.pictures[i].w) { auto b = tex::encodeDds(all.pictures[i], false); put(d.id + (i ? "." + std::to_string(i) : "") + ".dds", std::string(b.begin(), b.end())); }
            { std::string where; const size_t n = all.pictures.size(); auto b = tex::encodeDds(drawIcon(whole.mesh, models::joined(whole.pictures), models::kPicture, sm::sideOf(n), n > 1 ? &where : nullptr), true); put(d.id + ".icon.dds", std::string(b.begin(), b.end())); if (n > 1) put(d.id + ".icon.map", where); }
            const bool armor = d.slot < sm::WEAPON; const Bent bent = !armor || !w.rig.ok() ? Bent() : d.bends ? bendable(m, d, w.rig) : rigid(m, d, w.rig);
            if (armor || d.custom || d.slot > sm::WEAPON) { const Hang loose = {models::LOOSE, armor ? d.slot == sm::HEAD ? 3 : d.slot == sm::LEGS ? 8 : 9 : 0, 0}; gsc::Mesh low = pieceMesh(whole.mesh, d, loose, 1500), g = armor ? pieceMesh(whole.mesh, d, loose) : gsc::Mesh(); put(d.id + ".low", lowToFile(low)); if (armor) { base.orient(g); put(d.id + "." + models::kPieceIds[models::LOOSE] + ".mesh", models::toFile(models::pack(g, base.streams))); } }
            for (auto& h : hangs(d.slot)) {
                const std::string n = d.id + "." + models::kPieceIds[h.piece]; gsc::Mesh g; rig::Rigged r; if (bentPiece(bent, h, w.rig, base.streams, g, r)) put(n + ".bend", rig::toFile(r)); else g = pieceMesh(m, d, h);
                base.orient(g); put(n + ".mesh", models::toFile(models::pack(g, base.streams)));
            }
            return o;
        }, [&] { return !troubled.count(d.id); });
        if (done.files.empty()) { rep.notes.push_back(d.name + " isn't in the game yet, because it has no model. Import one or pick one from the game."); continue; }
        if (d.slot == sm::TORSO && clothsOf(w, d.extras).size() > 1) rep.notes.push_back(d.name + ": only one cape can be worn at a time, so the game shows the first one.");
        shaped.insert(d.id); for (auto& f : done.files) keep.insert(f.first);
    }
    for (fs::directory_iterator it(mod / "models", ec), end; !ec && it != end; it.increment(ec)) if (std::string f = content::Files::name8(it->path().filename()); ((it->path().extension() == ".mesh" || it->path().extension() == ".bend" || it->path().extension() == ".map") && !keep.count(f)) || ((it->path().extension() == ".dds" || it->path().extension() == ".low") && !keep.count(f) && !keep.count(f.substr(0, f.find('.')) + "." + models::kPieceIds[models::HAND] + ".mesh"))) { std::error_code e2; fs::remove(it->path(), e2); }

    if (w.rig.ok()) save("body.rig", rig::toText(w.rig.skeleton)); else fs::remove(mod / "models" / "body.rig", ec);
    writeGear(w, game, base, items, rep, say);

    { std::vector<limbs::Draw> v; for (auto& l : w.limbs) v.push_back(l.draw); if (!v.empty()) save("body.limbs", limbs::toText(v)); else fs::remove(mod / "models" / "body.limbs", ec); }
    std::vector<content::Built> built; auto parts = loadParts(game); int last = 1000; auto number = [&] { return ++last; }; std::string standins, owners; const bool turnedRound = turned(w.body);
    std::vector<std::pair<std::string, content::Cloth>> hung;  // capes the in-game mod hangs on the player
    // A part the player made, as it is or the way one character wears it.
    std::map<std::string, std::string> builtPrints; std::set<std::string> limbFiles;  // by the name it has in the game
    auto fit = [&](const content::NewPart& p, const content::Choice* c, bool left) {
        finished::Work b; bool flat = !content::spotFor(p.pool) && !p.model; Shaped own; if (p.model && (w.limbs.empty() || !w.rig.ok())) throw content::Problem("the game's character model is laid out in an unknown way, so this can't take the place of a part of it.");
        if (flat) b.picture = loadPng(sm::readFile(mod / "parts" / (p.id + ".png"))); else { own = partShape(&w, mod / "parts", p, !p.model); if (p.model) tidyPicture(own.mesh, own.pictures[0]); b.picture = partPicture(own, p.extras, w.materials, c && c->recolor && !p.extras.empty() ? c->color : nullptr); }
        if (flat && b.picture.w) { if (p.pool == "Body Front" && p.back != content::BACK_PLAIN) b.back = p.back == content::BACK_SAME ? b.picture : loadPng(sm::readFile(mod / "parts" / (p.id + ".back.png"))); if (b.back.w) b.back = content::printed(p, b.back, p.back == content::BACK_OWN); b.picture = content::printed(p, b.picture); }
        if (c && b.picture.w) {
            content::Choice k = *c; bool face = p.pool == "FaceTex";
            if (!flat) { k.recolor = k.recolor && p.extras.empty(); k.scale = 1; std::fill_n(k.pos, 3, 0.f); std::fill_n(k.rot, 3, 0.f); }  // its model moves instead
            content::change(b.picture, k, face, content::isSheet(b.picture)); if (b.back.w) content::change(b.back, k, false);
        } else if (c && c->recolor) { b.picture.w = b.picture.h = 8; for (int i = 0; i < 256; i++) b.picture.px.push_back(i % 4 == 3 ? 255 : uint8_t(std::clamp(c->color[i % 4], 0.f, 1.f) * 255 + .5f)); }
        const content::Spot* s = content::spotFor(p.pool); if (s) { Mat at = placeAt(fitFor(p.pool).anchor, p.pos, p.rot, p.scale); if (c) at = mul(at, adjusted(*c, pivotOf(p.pool, s->locator))); b.mesh = toGame(own.mesh, at, locator(s->locator)); const Vec anchor = fitFor(p.pool).anchor; b.capes = clothOf(w, p.extras, anchor, c ? adjusted(*c, pivotOf(p.pool, s->locator)) : scaleBy(1), -1); if (!b.capes.empty()) b.whole = toGame(partShape(&w, mod / "parts", p).mesh, at, locator(s->locator)); }
        if (p.model) {
            const auto mine = limbsFrom(p, own.mesh, c, left); const std::string f = (c ? wornId(p.id, *c, left) : p.id) + ".limb", bytes = limbs::toFile(limbModel(mine, w.limbs, w.rig.skeleton, turnedRound, faceFor(p, c, w.face))); save(f, bytes); b.files.push_back({f, bytes.size()});
            for (auto& x : mine) b.limbs.push_back({x.first, x.second.empty() ? gsc::Mesh() : toGame(x.second, scaleBy(1), {})});
            if (p.head()) b.limbs.push_back({limbs::LIMBS, toGame(faceOn(mine[0].second, faceFor(p, c, w.face)), scaleBy(1), {})});  // and the face on it, for the icons
            if (p.head()) { const float plain[3] = {.78f, .78f, .78f}; b.under = behindFace(mine[0].second, faceFor(p, c, w.face), b.picture, plain); }
        }
        if (!flat) b.skin = content::skinOf(b.picture);
        return b;
    };
    auto build = [&](const content::NewPart& p, const content::Choice* c, bool left) {
        content::Built b; b.part = p; if (c) b.part.id = wornId(p.id, *c, left);
        content::NewPart k = p; k.name = ""; auto print = shelf.print(); print.add(p.id).add(content::toText(k)).add(left); addSources(print, mod / "parts", p.id, p.extras); if (c) { content::NewCharacter n; n.parts["x"] = *c; print.add(content::toText(n)); }
        finished::Work o = shelf.get("part." + b.part.id, print.text(), [&] { say("Fitting " + p.name); return fit(p, c, left); }, [] { return true; });
        b.mesh = std::move(o.mesh); b.whole = std::move(o.whole); b.picture = std::move(o.picture); b.back = std::move(o.back); b.under = std::move(o.under); b.skin = std::move(o.skin); b.capes = std::move(o.capes); b.limbs = std::move(o.limbs); builtPrints[b.part.id] = print.text();
        if (!b.capes.empty()) hung.push_back({"part:" + b.part.id, b.capes[0]});
        if (p.model) { b.mark = number(); standins += "body " + std::to_string(b.mark) + " " + b.part.id + "\n"; for (auto& f : o.files) limbFiles.insert(f.first); }
        built.push_back(std::move(b));
    };
    for (auto& p : parts) try { build(p, nullptr, false); rep.parts++; } catch (std::exception& e) { rep.notes.push_back(p.name + ": " + e.what()); }
    std::set<std::string> worn; for (auto& who : people) for (auto& ch : who.parts) {
        content::Choice& c = ch.second; if (!c.recolor && !c.moved()) continue;
        if (c.key.compare(0, 5, "lwsm:")) { if (const content::Part* p = w.catalog.part(c.key)) toOffset(c, w.catalog.pools[size_t(p->pool)].name, p->locator); continue; }
        for (auto& p : parts) if ("lwsm:" + p.id == c.key) { const bool left = content::listOf(ch.first) != ch.first; std::string id = wornId(p.id, c, left); if (worn.insert(id).second) try { build(p, &c, left); } catch (std::exception&) { continue; } c = {"lwsm:" + id}; break; }
    }
    for (fs::directory_iterator it(mod / "models", ec), end; !ec && it != end; it.increment(ec)) if (it->path().extension() == ".limb" && !limbFiles.count(content::Files::name8(it->path().filename()))) { std::error_code e2; fs::remove(it->path(), e2); }
    // What the in-game mod has to know about the player's own characters: what unlocks them, and what they come with now and then.
    {
        std::map<std::string, sm::Locked> locks; std::map<std::string, sm::Chances> chances;
        for (auto& c : people) if (c.id != "survivor") {
            const std::string id = "LWSM_" + c.id; locks[id] = {c.unlock, c.name}; sm::Chances now;
            for (size_t k = 0; k < sm::kKinds; k++) {
                for (auto& i : c.maybe[k]) for (auto& d : items) if (d.id == i && d.slot == int(k) && (d.game || shaped.count(i))) now.items[k].push_back(i);
                const std::string usual = k < 3 ? c.armor[k] : c.weapon.compare(0, 5, "item:") ? "" : c.weapon.substr(5); if (const size_t bar = usual.find('|'); bar != usual.npos) now.usual[k] = usual.substr(bar + 1);
            }
            if (now.any()) chances[id] = now;
            if (const std::string why = unlockProblem(c, people, items); !why.empty()) rep.notes.push_back("Unlocking " + c.name + ": " + why);
        }
        { std::string h; for (auto& c : people) if (c.id != "survivor" && hearts::kInGame[c.hearts]) h += "LWSM_" + c.id + " " + std::to_string(hearts::kInGame[c.hearts]) + "\n"; sm::writeFile(mod / "hearts.txt", h); }
        sm::writeFile(mod / "unlocks.txt", sm::unlocksToText(locks)); sm::writeFile(mod / "chances.txt", sm::chancesToText(chances));
        std::string foods; for (auto& i : w.catalog.items.all) if (!i.block.empty() && i.id.compare(0, 12, "FirstPerson_") && !sm::gamesTool(i.id)) if (const int much = std::max(sm::foodValue(i.id), sm::foodValue(i.label))) foods += i.id + " " + std::to_string(much) + "\n";
        sm::writeFile(mod / "foods.txt", foods);
    }
    // "<item>|<material>", as something the player's own characters carry or wear.
    auto carried = [&](const std::string& k, const sm::ItemDef*& d) { const size_t bar = k.find('|'); d = nullptr; for (auto& i : items) if (i.id == k.substr(0, bar)) d = &i; if (!d) rep.notes.push_back("Something one of your characters carries or wears no longer exists."); return std::max(0, sm::findMaterial(w.materials, bar == k.npos ? "Stone" : k.substr(bar + 1))); };
    // Places in the backpack that can be any weapon or armor. The game has a thousand numbers for the items of its own list, and the mod takes
    // what is left of them. Their names and numbers stay the same from one time to the next, because the player's items know them by those.
    static constexpr int kPlaces = 900; content::NewItems fresh;
    for (auto& o : ownersOf(people)) { owners += o.first; for (auto& c : o.second) owners += " " + c; owners += "\n"; }
    {
        auto find = [&](const std::string& id) { const content::GameItem* i = id.empty() ? nullptr : w.catalog.items.find(id); return i && !i->block.empty() ? i : nullptr; };
        int skipped = 0; for (auto& g : w.gear) if (g.id == sm::starterWeapon(w.gear)) fresh.usual = find(g.source);
        std::map<const content::GameItem*, std::string> used; std::map<std::string, const content::GameItem*> likes;
        for (auto& d : items) if (d.game || shaped.count(d.id)) {  // the building tools too: they can be dropped
            const content::GameItem* like = nullptr; if (d.slot <= sm::WEAPON) for (const std::string& k : {d.game ? d.source : d.like, d.model.compare(0, 5, "item:") ? std::string() : d.model.substr(5)}) if (!like) like = find(k); if (!like) like = fresh.usual;
            gsc::Mesh low; if (!like || !lowFromFile(sm::readFile(mod / "models" / (d.id + ".low")), low)) { skipped++; continue; }
            if (d.game && d.hidden && !lent.count(d.id)) { likes[d.id] = like; continue; }  // one that is always the same doesn't need a place
            std::string& type = used[like]; if (type.empty()) { type = like->id; if (!w.catalog.items.collectable(*like)) { char t[24]; snprintf(t, sizeof t, "LWSM_like_%03d", int(fresh.patterns.size()) + 1); type = t; fresh.patterns.push_back({type, like}); standins += "pattern " + type + "\n"; } }
            standins += "like " + d.id + " " + type + "\n"; likes[d.id] = like; if (!fresh.usual) fresh.usual = like;
            if (last < sm::kCopies - 500) { const int n = number(); const std::string file = "LWSM\\M" + std::to_string(n); fresh.models.push_back({file, n, low}); standins += "model " + std::to_string(n) + " " + file + " " + d.id + "\n"; }
        }
        if (!fresh.models.empty()) {  // last, because the first one is what empty places look like
            const Mesh m = looseBrick(w); gsc::Mesh g = toGame(m, moveBy({}), {}); const int n = number(); const std::string file = "LWSM\\M" + std::to_string(n); fresh.models.push_back({file, n, toGame(m, moveBy({}), {}, 500)});
            base.orient(g); save(kBrickMesh, models::toFile(models::pack(g, base.streams))); standins += "model " + std::to_string(n) + " " + file + " " + sm::kLooseBrick + "\n";
        }
        // What the player's own characters carry is an item of its own, used like the one it is based on. The player doesn't get those.
        std::set<std::string> held; for (auto& c : people) if (!c.weapon.compare(0, 5, "item:")) held.insert(c.weapon.substr(5));
        for (auto& k : held) {
            const sm::ItemDef* d = nullptr; const int mat = carried(k, d); if (!d) continue;
            auto o = shelf.get("held." + heldId(k), shelf.print().add(printOf(*d)).add(w.materials[size_t(mat)].id).text(), [&] { say("Fitting " + d->name); finished::Work n; const Shaped& all = shapeOf(*d); if (!all.mesh.empty()) { n.mesh = pieceMesh(all.mesh, *d, hangs(sm::WEAPON)[0]); n.picture = models::dressed(*d, all.pictures, w.materials, mat); n.skin = content::skinOf(n.picture); } return n; }, [&] { return !troubled.count(d->id); });
            content::NewItems::Weapon x; x.mesh = std::move(o.mesh); auto l = likes.find(d->id);
            if (x.mesh.verts.empty() || l == likes.end()) { rep.notes.push_back(d->name + " can't be carried by a character, because it has no model that can be used."); continue; }
            char t[24]; snprintf(t, sizeof t, "LWSM_hold_%03d", int(fresh.weapons.size()) + 1); x.type = t; x.id = heldId(k); x.name = w.materials[size_t(mat)].name + " " + d->name; x.like = l->second; x.mark = number(); x.picture = std::move(o.picture); x.skin = std::move(o.skin);
            standins += "pattern " + x.type + "\nlook " + std::to_string(x.mark) + " " + w.materials[size_t(mat)].id + " " + d->id + " " + std::to_string(models::HAND) + "\n"; fresh.weapons.push_back(std::move(x));
        }
        rep.places = fresh.models.empty() ? 0 : std::clamp(980 - w.catalog.items.listed - int(fresh.patterns.size() + fresh.weapons.size()), 0, kPlaces);
        for (int n = 1; n <= rep.places; n++) { char type[24]; snprintf(type, sizeof type, "LWSM_place_%03d", n); fresh.places.push_back({type, n}); standins += "slot " + std::to_string(n) + " " + type + "\n"; }
        if (skipped) rep.notes.push_back(std::to_string(skipped) + " weapons can't be added to the backpack, because their models can't be used.");
        if (!fresh.models.empty() && rep.places < 50) rep.notes.push_back("The game's list of items is almost full, so there is room for only " + std::to_string(rep.places) + " weapons and pieces of armor in the backpack at a time. The rest can be taken out from the F8 menu.");
    }
    // Armor as it is worn: one model for each piece, which the in-game mod shows in any material. It is for the character editor, and for
    // characters that come with armor now and then.
    for (auto& m : w.materials) fresh.materials.push_back(m.id);
    for (auto& d : items) if (d.custom && d.slot < sm::WEAPON && shaped.count(d.id)) for (auto& h : hangs(d.slot)) if (last < sm::kCopies - 100) {
        content::NewItems::Base b; b.mesh = shelf.get("base." + d.id + "." + models::kPieceIds[h.piece], printOf(d), [&] { say("Fitting " + d.name); finished::Work o; o.mesh = pieceMesh(shapeOf(d).mesh, d, h); return o; }, [&] { return !troubled.count(d.id); }).mesh; if (b.mesh.verts.empty()) continue;
        b.mark = number(); b.piece = h.piece; b.def = d.id; b.name = d.name; b.file = "Survival\\LWSM\\M" + std::to_string(b.mark); standins += "base " + std::to_string(b.mark) + " " + b.file + " " + d.id + " " + std::to_string(h.piece) + "\n"; fresh.bases.push_back(std::move(b));
    }
    // What the player's own characters always wear.
    auto lookOf = [&](const std::string& k, int piece, const std::string& pool, const std::vector<std::string>& wornBy) {
        const sm::ItemDef* d = nullptr; const int mat = carried(k, d); if (!d) return;
        content::Built b; b.part.id = heldId(d->id + "|" + w.materials[size_t(mat)].id) + (piece == models::HAND ? "" : std::string("_") + models::kPieceIds[piece]); b.part.name = d->name; b.part.pool = pool; const std::string print = shelf.print().add(printOf(*d)).add(w.materials[size_t(mat)].id).add(piece).text();
        auto o = shelf.get("worn." + b.part.id, print, [&] {
            finished::Work n; say("Fitting " + d->name); const Shaped& all = shapeOf(*d); if (all.mesh.empty()) return n;
            for (auto& h : hangs(d->slot)) if (h.piece == piece) { n.mesh = pieceMesh(all.mesh, *d, h); if (d->slot == sm::TORSO) n.capes = clothOf(w, d->extras, fitFor(d->slot).anchor, scaleBy(1), mat); if (!n.capes.empty()) n.whole = pieceMesh(wholeOf(*d).mesh, *d, h); }
            n.picture = models::dressed(*d, all.pictures, w.materials, mat); n.skin = content::skinOf(n.picture); return n;
        }, [&] { return !troubled.count(d->id); });
        if (o.mesh.verts.empty()) return;
        b.mesh = std::move(o.mesh); b.whole = std::move(o.whole); b.capes = std::move(o.capes); b.picture = std::move(o.picture); b.skin = std::move(o.skin); builtPrints[b.part.id] = print; b.wornBy = wornBy; b.mark = number(); standins += "look " + std::to_string(b.mark) + " " + w.materials[size_t(mat)].id + " " + d->id + " " + std::to_string(piece) + "\n"; built.push_back(b);
    };
    for (auto& c : people) if (!c.weapon.compare(0, 5, "item:")) c.weapon = "item:" + heldId(c.weapon.substr(5));
    static const struct { int slot, piece; const char* pool; } kWorn[] = {{sm::HEAD, models::HEAD, "Worn Head"}, {sm::TORSO, models::TORSO, "Worn Torso"}, {sm::LEGS, models::LEG_RIGHT, "Worn Right Leg"}, {sm::LEGS, models::LEG_LEFT, "Worn Left Leg"}};
    for (auto& s : kWorn) { std::map<std::string, std::vector<std::string>> who; for (auto& c : people) if (!c.armor[s.slot].empty()) who[c.armor[s.slot]].push_back(c.id);
        for (auto& k : who) lookOf(k.first, s.piece, s.pool, k.second); }
    sm::writeFile(mod / "owners.txt", owners);
    for (auto& d : items) if (d.slot == sm::TORSO && shaped.count(d.id)) { auto c = clothOf(w, d.extras, fitFor(d.slot).anchor, scaleBy(1), std::max(0, sm::findMaterial(w.materials, "Stone"))); if (!c.empty()) hung.push_back({"item:" + d.id, c[0]}); }

    { std::error_code none; for (const char* old : {"pictures.txt", "tools.txt"}) fs::remove(mod / old, none); }  // from before the mod asked the game which tool is out
    sm::writeFile(mod / "materials.txt", sm::materialsToText(w.materials, w.biomes));
    std::map<std::string, tex::Image> portraits; auto always = [] { return true; };
    auto drawn = [&](const std::string& name, const std::string& print, const std::string& what, auto&& draw) { return shelf.get(name, print, [&] { say("Drawing the icon of " + what); finished::Work o; o.picture = draw(); return o; }, always).picture; };
    for (auto& p : people) try {
        auto print = shelf.print(); content::NewCharacter k; k.parts = p.parts; print.add(content::toText(k)); for (auto& a : p.armor) print.add(!a.empty());
        for (auto& c : p.parts) if (!c.second.key.compare(0, 5, "lwsm:")) { auto b = builtPrints.find(c.second.key.substr(5)); print.add(b == builtPrints.end() ? "" : b->second); }
        for (auto& b : built) if (std::find(b.wornBy.begin(), b.wornBy.end(), p.id) != b.wornBy.end()) print.add(b.part.pool).add(builtPrints[b.part.id]);
        portraits[p.id] = drawn("portrait." + p.id, print.text(), p.name, [&] { return portrait(w, built, p); });
    } catch (std::exception& e) { rep.notes.push_back(p.name + "'s icon: " + e.what()); }
    for (auto& p : built) if (p.part.pool.compare(0, 5, "Worn ")) try { p.icon = drawn("icon." + p.part.id, builtPrints[p.part.id], p.part.name, [&] { return partIcon(w, p); }); } catch (std::exception& e) { rep.notes.push_back(p.part.name + "'s icon: " + e.what()); }  // what characters wear isn't in a list
    std::map<std::string, tex::Image> heads, faceIcons;
    for (auto& p : people) if (p.shown() && p.parts.count("FaceTex") && p.parts.count("Head Front") && !p.parts.at("Head Front").key.empty()) try {
        const content::Choice &h = p.parts.at("Head Front"), &f = p.parts.at("FaceTex"); auto print = shelf.print(); content::NewCharacter k; k.parts = {{"Head Front", h}, {"FaceTex", f}}; print.add(content::toText(k));
        for (auto* c : {&h, &f}) if (!c->key.compare(0, 5, "lwsm:")) print.add(builtPrints[c->key.substr(5)]);
        heads[p.id] = shelf.get("head." + p.id, print.text(), [&] { finished::Work o; o.picture = headBehindFace(w, built, h); return o; }, always).picture;
        faceIcons[p.id] = drawn("face." + p.id, print.text(), p.name + "'s face", [&] { return faceIcon(w, built, h, f); });
    } catch (std::exception& e) { rep.notes.push_back(p.name + "'s face: " + e.what()); }
    say("Building the new game files"); content::Builder b(w.files, w.catalog, built, fresh); b.heads = std::move(heads); b.faceIcons = std::move(faceIcons); b.portraits = std::move(portraits); b.capes = std::move(hung); b.biomes = loadBiomes(game); for (auto& d : items) if (d.custom) b.ownItems.insert(d.id); for (auto& n : b.biomes) try { b.biomeIcons[n.id] = drawn("biome." + n.id, shelf.print().add(biome::write(n.def)).text(), n.name, [&] { return biomeIcon(w, n); }); } catch (std::exception& e) { rep.notes.push_back(n.name + "'s icon: " + e.what()); } content::Result r = b.build(people); sm::writeFile(mod / "standins.txt", standins + r.places + (r.folder.empty() ? "" : "folder " + r.folder + "\n")); if (r.worn.all.empty() && !r.worn.tagged) fs::remove(mod / "capes.txt", ec); else sm::writeFile(mod / "capes.txt", capes::toText(r.worn));
    for (auto& n : r.notes) rep.notes.push_back(n);
    rep.characters = r.added.size(); rep.items = r.items; content::Bytes data = r.files.build(content::Files::kTitle);
    say("Writing the new game files"); fs::path tmp = mod / "patch.tmp"; if (!sm::writeFile(tmp, std::string(data.begin(), data.end()))) throw content::Problem("Windows wouldn't let me write to the game folder.");
    removePatch(game); int n = 0; for (auto& p : content::Files::patches(game)) if (p.first == n) n++;  // the first free number
    rep.file = content::Files::patchName(n); fs::rename(tmp, game / rep.file, ec); if (ec) throw content::Problem("Windows wouldn't let me write to the game folder. Close LEGO Worlds and try again.");
    shelf.tidy(); rep.made = shelf.made; return rep;
}
}  // namespace studio
