// Tests for armor that bends: edge loops, weights, and finding the player's bones among everything the game draws.
// Runs on its own bones; given the path of a real SUPER_MINIFIG_DX11.GHG it uses those too.
#include <cstdio>
#include <random>
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "../src/studio.h"
static int fails;
#define CHECK(x) ((x) ? (void)0 : (void)(fails++, printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #x)))
using namespace rig;
static std::mt19937 rng(7); static double rnd(double a, double b) { return a + (b - a) * double(rng()) / 4294967295.; }

static body::Body own() {  // the same bones the game has, and a simple body of boxes and tubes around them
    body::Body b; auto& s = b.skeleton; auto bone = [&](const char* n, const char* p, double x, double y, double z) { s.bones.push_back({n, p ? s.find(p) : -1, {x, y, z}}); };
    bone("Character", nullptr, 0, .1605, 0); bone("Hips", "Character", 0, .1131, 0); bone("SpineBase", "Hips", 0, .1605, 0); bone("Spine1", "SpineBase", 0, .2012, 0); bone("Spine2", "Spine1", 0, .2428, 0); bone("Neck", "Spine2", 0, .2891, 0); bone("Head", "Neck", 0, .2999, 0);
    for (int k : {1, -1}) {
        std::string n = k > 0 ? "Left" : "Right"; auto b2 = [&](const char* a, std::string p, double x, double y, double z) { bone((n + a).c_str(), p.c_str(), k * x, y, z); };
        b2("Shoulder", "Spine2", .0126, .2723, 0); b2("Arm", n + "Shoulder", .0637, .2574, 0); b2("ForeArm", n + "Arm", .0862, .2171, .0015); b2("Hand", n + "ForeArm", .1072, .1795, -.0412); b2("Weapon", n + "Hand", .1159, .1639, -.0618);
    }
    bone("Pelvis", "Hips", 0, .1605, 0); for (int k : {-1, 1}) { std::string n = k > 0 ? "Left" : "Right"; bone((n + "UpLeg").c_str(), "Pelvis", .04 * k, .1125, 0); bone((n + "Leg").c_str(), (n + "UpLeg").c_str(), .04 * k, .0614, 0); bone((n + "Foot").c_str(), (n + "Leg").c_str(), .04 * k, .0322, .0034); bone((n + "ToeBase").c_str(), (n + "Foot").c_str(), .04 * k, .0272, -.0181); }
    uint32_t at = 0; auto piece = [&](std::vector<const char*> names, double r) {  // a tube along the bones
        body::Piece p{"", {}, {}}; Draw d; for (auto* n : names) d.bones.push_back(uint8_t(s.find(n))); const int N = 10; const int rings = int(names.size()) * 2 - 1;  // each bone holds the first three quarters of its stretch
        for (int i = 0; i < rings; i++) for (int q = 0; q < N; q++) { P3 c = s.bones[d.bones[size_t(i / 2)]].pos; if (i % 2) c = c + (s.bones[d.bones[size_t(i / 2 + 1)]].pos - c) * .75; double a = q * 6.2831853 / N; p.mesh.verts.push_back({{float(c.x + r * std::cos(a)), float(c.y), float(c.z + r * std::sin(a))}, {float(std::cos(a)), 0, float(std::sin(a))}, 0, 0}); Weight w; w.bone[0] = d.bones[size_t(i / 2)]; w.w[0] = 1; p.weights.push_back(w); }
        for (int i = 0; i + 1 < rings; i++) for (int q = 0; q < N; q++) { uint32_t a = uint32_t(i * N + q), e = uint32_t(i * N + (q + 1) % N), c = a + N, f = e + N; for (uint32_t x : {a, e, f, a, f, c}) p.mesh.idx.push_back(x); }
        d.first = at; d.count = uint32_t(p.mesh.idx.size()); at += d.count; s.draws.push_back(d); b.pieces.push_back(p);
    };
    piece({"SpineBase", "Spine1", "Spine2"}, .06); piece({"Neck", "Head"}, .05); piece({"LeftArm", "LeftForeArm", "LeftHand"}, .02); piece({"RightArm", "RightForeArm", "RightHand"}, .02); piece({"LeftUpLeg", "LeftLeg", "LeftFoot"}, .035); piece({"RightUpLeg", "RightLeg", "RightFoot"}, .035);
    s.draws.push_back({at, 60, 0, {}, s.find("Pelvis"), {0, .1131, 0}}); return b;
}
// Bodies and limbs from the player's own models.
static std::vector<body::Limb> made(const body::Body& b) {  // what a body file says about its draws, for the simple body
    std::vector<body::Limb> v; const Skeleton& s = b.skeleton; uint32_t at = 5000;
    for (int k = 0; k < limbs::LIMBS; k++) for (auto& p : b.pieces) {
        if (p.weights.empty()) continue;
        const int bone = s.find(limbs::kLimbs[k].bone); if (k == limbs::HIPS || k == limbs::LEFT_HAND || k == limbs::RIGHT_HAND || p.weights[0].bone[0] != (k == limbs::TORSO ? s.find("SpineBase") : bone)) continue;
        for (int role : {int(limbs::MAIN), int(limbs::SHADOW), int(limbs::REST)}) {
            body::Limb l; l.draw = {k, role, 0, at, uint32_t(p.mesh.idx.size() - size_t(role) * 3), 0, 0, s.bones[size_t(bone)].pos}; at += 900; l.mesh = p.mesh; std::set<uint8_t> used; for (auto& w : p.weights) used.insert(w.bone[0]); l.slots.assign(used.rbegin(), used.rend()); l.draw.slot = int(std::find(l.slots.begin(), l.slots.end(), uint8_t(bone)) - l.slots.begin());
            for (auto w : p.weights) { w.bone[0] = uint8_t(std::find(l.slots.begin(), l.slots.end(), w.bone[0]) - l.slots.begin()); l.weights.push_back(w); }
            l.layout.attrs = {{0, 6, 0}, {1, 8, 8}}; if (role != limbs::SHADOW) l.layout.attrs.insert(l.layout.attrs.end(), {{2, 9, 12}, {3, 8, 16}, {5, 6, 20}, {7, 4, 28}, {9, 7, 44}, {10, 8, 48}}); else l.layout.attrs.insert(l.layout.attrs.end(), {{9, 7, 12}, {10, 8, 16}}); l.layout.stride = role != limbs::SHADOW ? 52 : 20; v.push_back(l);
        }
    }
    return v;
}
static void limbTest(const body::Body& b) {
    const Skeleton& s = b.skeleton; const auto all = b.limbs.empty() ? made(b) : b.limbs; CHECK(all.size() > 9); std::vector<limbs::Draw> draws; for (auto& l : all) draws.push_back(l.draw);
    { auto t = limbs::fromText(limbs::toText(draws)); CHECK(t.size() == draws.size() && t.back().count == draws.back().count && len(t[0].spot - draws[0].spot) < 1e-6); CHECK(limbs::fromText("limb 1 0 0 5\n").empty());
      limbs::Finder f; f.use(draws); for (size_t i = 0; i < draws.size(); i++) CHECK(f.find(draws[i].count, draws[i].first, draws[i].base, false) == int(i)); CHECK(f.find(77777, 0, 0, true) < 0);
      std::map<uint32_t, int> same; for (auto& d : draws) same[d.count]++; for (size_t i = 0; i < draws.size(); i++) if (same[draws[i].count] == 1) { limbs::Finder g; g.use(draws); CHECK(g.find(draws[i].count, draws[i].first + 640, draws[i].base + 31, false) < 0 && g.find(draws[i].count, draws[i].first + 640, draws[i].base + 31, true) == int(i)); for (size_t k = 0; k < draws.size(); k++) CHECK(g.find(draws[k].count, draws[k].first + 640, draws[k].base + 31, false) == int(k)); break; } }
    { limbs::Places p; p.saw(10, limbs::LEFT_ARM, 1005, {1, 1, 1}); p.saw(10, limbs::LEFT_ARM, 0, {1.4, 1, 1}); CHECK(p.at(10, limbs::LEFT_ARM, {1.05, 1, 1}, .2) == 1005 && p.at(11, limbs::LEFT_ARM, {1.35, 1, 1}, .2) == 0 && p.at(10, limbs::RIGHT_ARM, {1, 1, 1}, .2) == 0 && p.at(13, limbs::LEFT_ARM, {1, 1, 1}, .2) == 0); }
    // The game's own limbs put in as if they were the player's have to move like before.
    std::vector<std::pair<int, studio::Mesh>> mine; for (auto& l : all) if (l.draw.role == limbs::MAIN && !l.draw.level) { mine.push_back({l.draw.limb, {}}); for (uint32_t i : l.mesh.idx) { auto& v = l.mesh.verts[i]; gsc::Vert o = v; if (l.slots.empty()) o.p.y += .1131f; mine.back().second.push_back({studio::onMannequin({o.p.x, o.p.y, o.p.z}), {0, 1, 0}, v.u, v.v}); } }
    const auto began = std::chrono::steady_clock::now(); const limbs::Model m = studio::limbModel(mine, all, s, false); limbs::Model again; const std::string file = limbs::toFile(m); CHECK(limbs::fromFile(file, again) && again.use == m.use && again.meshes.size() == m.meshes.size() && again.meshes.back().data == m.meshes.back().data && !limbs::fromFile(file.substr(0, file.size() - 1), again));
    printf("  %zu draws, %zu shapes, %zu KB, %.1f s\n", all.size(), m.meshes.size(), file.size() / 1024, std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count()); CHECK(m.use.size() == all.size());
    {   // Something above a floor keeps light from what is below it, and only there. All of a color stays grey.
        gsc::Mesh g; auto quad = [&](float x, float y, float size, float up) { for (int i = 0; i < 20; i++) for (int k = 0; k < 20; k++) { const uint32_t a = uint32_t(g.verts.size()); for (int c = 0; c < 4; c++) g.verts.push_back({{x + size * float(i + (c & 1)) / 20, y, x + size * float(k + (c >> 1)) / 20}, {0, up, 0}, 0, 0}); for (uint32_t c : {0, 1, 2, 2, 1, 3}) g.idx.push_back(a + c); } };
        quad(-1, 0, 2, 1); quad(-.3f, .15f, .6f, -1); const auto shade = studio::shadeOf(g); int under = 0, beside = 255, n = 0; for (size_t i = 0; i < shade.size(); i++) if (auto& p = g.verts[i].p; p.y == 0) { const float r = std::max(std::fabs(p.x), std::fabs(p.z)); if (r < .15f) under = std::max(under, int(shade[i])), n++; if (r > .8f) beside = std::min(beside, int(shade[i])); } CHECK(n && under < 180 && beside > 240);
        const auto& main = *std::find_if(all.begin(), all.end(), [](auto& l) { return l.draw.role == limbs::MAIN; }); const float plain[2] = {.25f, .75f}; gsc::Stream s; s.stride = 24; s.attrs = {{0, 6, 0}, {2, 9, 8}, {7, 2, 12}}; const auto p = limbs::pack(g, {}, s, plain, shade); float at[2]; memcpy(at, &p.data[12], 8); CHECK(at[0] == .25f && at[1] == .75f && p.data[8] == shade[0] && p.data[10] == shade[0] && p.data[11] == 255);
    }
    const auto pose = posed(s, {{"LeftForeArm", {60, 0, 0}}, {"RightArm", {80, 0, 20}}, {"LeftUpLeg", {50, 0, 0}}, {"RightLeg", {-40, 0, 0}}, {"Spine1", {12, 8, 0}}}); double off = 0; int moved = 0;
    for (size_t i = 0; i < all.size(); i++) {
        const body::Limb& l = all[i]; if (l.draw.role == limbs::REST) CHECK(m.use[i] == limbs::NOTHING);
        if (l.draw.role == limbs::MAIN || l.draw.role == limbs::SHADOW) CHECK(m.use[i] >= 0);
        if (m.use[i] < 0) continue;
        const limbs::Packed& p = m.meshes[size_t(m.use[i])]; CHECK(int(p.stride) == l.layout.stride && !p.idx.empty() && p.idx.size() % 3 == 0); if (l.slots.empty()) continue;
        const gsc::Attr *ba = nullptr, *wa = nullptr; for (auto& a : l.layout.attrs) { if (a.use == 9) ba = &a; if (a.use == 10) wa = &a; } if (!ba || !wa) { CHECK(!"no weights"); continue; }
        for (uint32_t v = 0; v < p.verts; v++) {
            const uint8_t* e = &p.data[size_t(v) * p.stride]; float f[4]; for (int k = 0; k < 4; k++) f[k] = gsc::fromHalf(uint16_t(e[k * 2] | e[k * 2 + 1] << 8)); Weight w; int sum = 0; bool fine = true; for (int k = 0; k < 4; k++) { sum += e[wa->offset + k]; if (e[wa->offset + k]) { if (e[ba->offset + k] >= l.slots.size()) { fine = false; continue; } w.bone[k] = l.slots[e[ba->offset + k]]; w.w[k] = e[wa->offset + k] / 255.f; } } if (!fine || sum != 255 || f[3] != 1) { CHECK(!"a corner that can't be drawn"); break; }
            if (l.draw.role != limbs::MAIN || l.draw.level || l.draw.limb == limbs::LEFT_HAND || l.draw.limb == limbs::RIGHT_HAND) continue;
            const P3 at_{f[0], f[1], f[2]}; double near_ = 1e9; Weight was; for (size_t q = 0; q < l.mesh.verts.size(); q++) { auto& o = l.mesh.verts[q].p; if (const double d = len(P3{o.x, o.y, o.z} - at_); d < near_) { near_ = d; was = l.weights[q]; } } if (near_ > 1e-4) continue;
            for (int k = 0; k < 4; k++) if (was.w[k] > 0) was.bone[k] = l.slots[was.bone[k]]; P3 x, y, n; bend(at_, {0, 1, 0}, w, pose, x, n); bend(at_, {0, 1, 0}, was, pose, y, n); off = std::max(off, len(x - y)); moved += len(y - at_) > .02;
        }
    }
    printf("  %d corners that moved, up to %.4f from where the game has them\n", moved, off); CHECK(moved > 50 && off < .012);
}
static double area(const Soup& s) { double a = 0; for (size_t i = 0; i + 2 < s.size(); i += 3) { P3 u = s[i + 1].p - s[i].p, v = s[i + 2].p - s[i].p; a += len({u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x}) / 2; } return a; }
static size_t openEdges(const gsc::Mesh& m) {  // edges with a triangle on one side only
    auto key = [&](uint32_t i) { auto& p = m.verts[i].p; return std::array<long, 3>{std::lround(p.x * 1e5), std::lround(p.y * 1e5), std::lround(p.z * 1e5)}; }; std::map<std::pair<std::array<long, 3>, std::array<long, 3>>, int> n;
    for (size_t i = 0; i + 2 < m.idx.size(); i += 3) for (size_t k = 0; k < 3; k++) { auto a = key(m.idx[i + k]), b = key(m.idx[i + (k + 1) % 3]); if (a != b) n[{std::min(a, b), std::max(a, b)}]++; }
    size_t o = 0; for (auto& e : n) o += e.second % 2; return o;
}
static void test(const body::Body& b) {
    const Skeleton& s = b.skeleton; studio::Bones bones = studio::bonesOf(b); CHECK(bones.ok()); if (!bones.ok()) return;
    { Skeleton t; CHECK(fromText(toText(s), t) && t.bones.size() == s.bones.size() && t.draws.size() == s.draws.size() && t.draws.back().hung == s.draws.back().hung && len(t.bones.back().pos - s.bones.back().pos) < 1e-7); CHECK(!fromText("", t) && !fromText("bone A 3 0 0 0\n", t) && !fromText("bone A -1 0 0 0\ndraw 0 3 0 9 0 0 0\n", t)); }
    const int spine = s.find("Spine2"), arm = s.find("LeftArm"), fore = s.find("LeftForeArm"), hand = s.find("LeftHand"), knee = s.find("LeftLeg"), hip = s.find("LeftUpLeg"), pelvis = s.find("Pelvis"), head = s.find("Head"); CHECK(spine > 0 && arm > 0 && fore > 0 && hand > 0 && knee > 0 && hip > 0 && pelvis > 0 && head > 0);

    const P3 joint = s.bones[size_t(fore)].pos;
    // A sleeve with nothing but its two ends gets edges at the elbow, keeps its surface, and stays closed.
    studio::Mesh sleeve; auto man = [](P3 p) { return studio::onMannequin({float(p.x), float(p.y), float(p.z)}); }; const P3 a = s.bones[size_t(arm)].pos, c = s.bones[size_t(hand)].pos;
    { P3 d = unit(c - a), u = unit(P3{0, 0, 1} - d * d.z), v{d.y * u.z - d.z * u.y, d.z * u.x - d.x * u.z, d.x * u.y - d.y * u.x}; const int N = 12; auto ring = [&](P3 o, int i) { double k = i * 6.2831853 / N; return man(o + u * (.03 * std::cos(k)) + v * (.03 * std::sin(k))); }; for (int i = 0; i < N; i++) { studio::tri(sleeve, ring(a, i), ring(a, i + 1), ring(c, i + 1)); studio::tri(sleeve, ring(a, i), ring(c, i + 1), ring(c, i)); studio::tri(sleeve, man(a), ring(a, i + 1), ring(a, i)); studio::tri(sleeve, man(c), ring(c, i), ring(c, i + 1)); } }
    sm::ItemDef d; d.slot = sm::TORSO; d.bends = true; auto anchor = studio::fitFor(sm::TORSO).anchor; for (auto& v : sleeve) v.p = v.p - anchor;
    Soup raw; for (auto& v : sleeve) raw.push_back({{v.p.x, v.p.y, v.p.z}, {v.n.x, v.n.y, v.n.z}, v.u, v.v});
    for (int inside = 0; inside < 2; inside++) {  // whichever way its surface faces
    if (inside) for (size_t i = 0; i < sleeve.size(); i++) { sleeve[i].n = sleeve[i].n * -1; if (i % 3 == 2) std::swap(sleeve[i], sleeve[i - 1]); }
    studio::Bent x = studio::bendable(sleeve, d, bones); CHECK(x.mesh.verts.size() == x.weights.size() && x.mesh.idx.size() > sleeve.size() * 2); CHECK(openEdges(x.mesh) == 0);
    { Soup o; for (uint32_t i : x.mesh.idx) { auto& v = x.mesh.verts[i]; o.push_back({{v.p.x, v.p.y, v.p.z}, {}, 0, 0}); } double k = studio::kUnit; CHECK(std::fabs(area(o) / (area(raw) * k * k) - 1) < .002); }
    int upper = 0, lower = 0, mixed = 0; for (auto& w : x.weights) { double t = 0, up = 0; for (int k = 0; k < 4; k++) { t += w.w[k]; if (w.w[k] > 0) { CHECK(!s.under(w.bone[k], head) && !s.under(w.bone[k], hip)); if (!s.under(w.bone[k], fore)) up += w.w[k]; } } CHECK(std::fabs(t - 1) < 1e-4); (up > .95 ? upper : up < .05 ? lower : mixed)++; } CHECK(upper > 8 && lower > 8 && mixed > 3);
    // Bent at the elbow, the upper half stays and the lower half follows the arm, even where this very wide cuff reaches inside the torso.
    auto pose = posed(s, {{"LeftForeArm", {70, 0, 0}}}); CHECK(len(at(joint, pose[size_t(fore)]) - joint) < 1e-9);
    for (size_t i = 0; i < x.weights.size(); i++) { P3 p{x.mesh.verts[i].p.x, x.mesh.verts[i].p.y, x.mesh.verts[i].p.z}, o, n; bend(p, {0, 1, 0}, x.weights[i], pose, o, n); CHECK(std::fabs(len(n) - 1) < 1e-6); if (len(p - a) < .035) CHECK(len(o - p) < .012); if (len(p - c) < .031) CHECK(len(o - at(p, pose[size_t(hand)])) < .017 && len(o - p) > .02); }
    }

    // Leggings come as two halves that fit together; helmets only follow what is above the arms.
    sm::ItemDef legs; legs.slot = sm::LEGS; legs.bends = true; studio::Mesh box; studio::prism(box, {0, 0, 0}, {.95f, .85f, .5f}); size_t both = 0; const auto pair = studio::bendable(box, legs, bones); for (int k : {int(models::LEG_RIGHT), int(models::LEG_LEFT)}) { auto h = studio::legOf(pair, s, k); both += h.mesh.idx.size(); for (auto& w : h.weights) for (int q = 0; q < 4; q++) if (w.w[q] > 0) CHECK(!s.under(w.bone[q], arm) && !s.under(w.bone[q], s.find("RightArm")) && !s.under(w.bone[q], head)); } CHECK(both == pair.mesh.idx.size());
    sm::ItemDef hat; hat.bends = true; { auto h = studio::bendable(studio::simpleShape(hat), hat, bones); for (auto& w : h.weights) CHECK(w.bone[0] == head && w.w[0] > .5f); }

    // A chestplate stays on the torso when an arm swings, though the arm goes right past it. Its shoulder pads may follow.
    { studio::Mesh vest; studio::prism(vest, {0, 2.62f, 0}, {1.05f, .72f, .55f}); sm::ItemDef v; v.slot = sm::TORSO; for (auto& q : vest) q.p = q.p - anchor; for (auto& w : studio::bendable(vest, v, bones).weights) { double limb = 0; for (int k = 0; k < 4; k++) if (w.w[k] > 0 && (s.under(w.bone[k], arm) || s.under(w.bone[k], s.find("RightArm")))) limb += w.w[k]; CHECK(limb < .12); } }

    // A jacket whose torso and sleeves are separate pieces: the torso stays, and each sleeve goes with its arm all the way to the cuff.
    { studio::Mesh jacket; studio::prism(jacket, {0, 2.62f, 0}, {1.05f, .72f, .55f}); const size_t torso = jacket.size(); const int N = 12;
      { P3 d2 = unit(c - a), u = unit(P3{0, 0, 1} - d2 * d2.z), v{d2.y * u.z - d2.z * u.y, d2.z * u.x - d2.x * u.z, d2.x * u.y - d2.y * u.x}; auto ring = [&](P3 o, int i) { double k = i * 6.2831853 / N; return man(o + u * (.034 * std::cos(k)) + v * (.034 * std::sin(k))); }; for (int i = 0; i < N; i++) { studio::tri(jacket, ring(a, i), ring(a, i + 1), ring(c, i)); studio::tri(jacket, ring(a, i + 1), ring(c, i + 1), ring(c, i)); } }
      const float side = man(a).x; for (auto& q : jacket) q.p = q.p - anchor;
      sm::ItemDef v; v.slot = sm::TORSO; auto x = studio::bendable(jacket, v, bones); int cuff = 0, chest = 0; CHECK(torso && side != 0);
      for (size_t i = 0; i < x.weights.size(); i++) { auto& q = x.mesh.verts[i].p; P3 p{q.x, q.y, q.z}; double limb = 0; for (int k = 0; k < 4; k++) if (x.weights[i].w[k] > 0 && s.under(x.weights[i].bone[k], arm)) limb += x.weights[i].w[k];
          P3 l = unit(c - a), o = p - c; double along = o.x * l.x + o.y * l.y + o.z * l.z, out = len(o - l * along);
          if (std::fabs(along) < .002 && std::fabs(out - .034) < .002) { cuff++; CHECK(limb > .95); }  // the sleeve's end, not the torso's side next to it
           if (std::fabs(p.x) < .03 && p.z * p.z > 1e-4) { chest++; CHECK(limb < .05); } }
      CHECK(cuff > 8 && chest > 8); }

    // The files.
    { std::vector<gsc::Stream> st(1); st[0].attrs = {{0, 6, 0}, {1, 8, 8}, {5, 5, 12}}; st[0].stride = 16; gsc::Mesh g; Rigged r, q; CHECK(studio::bentPiece(studio::bendable(sleeve, d, bones), studio::hangs(sm::TORSO)[0], bones, st, g, r)); CHECK(r.anchor == spine && r.rest.size() == g.verts.size() && r.normal.offset == 8); std::string f = toFile(r); CHECK(fromFile(f, q) && q.anchor == r.anchor && q.rest == r.rest && q.weights.back().w[0] == r.weights.back().w[0]); for (size_t cut = 0; cut < f.size(); cut += 97) CHECK(!fromFile(f.substr(0, cut), q)); CHECK(!studio::bentPiece({}, studio::hangs(sm::TORSO)[0], bones, st, g, r)); }

    // A crowd in which one character wears the armor. Everyone moves, pieces come in any order, some a frame late.
    Poses all; all.use(&s); int asked = 0; double worst = 0;
    struct Who { M34 place; std::vector<M34> pose; }; auto someone = [&](P3 where) { std::map<std::string, std::array<double, 3>> t; for (auto& b2 : s.bones) if (b2.name.find("Spine") != b2.name.npos || b2.name == "Neck") t[b2.name] = {rnd(-8, 8), rnd(-15, 15), rnd(-5, 5)}; else if (b2.name.find("Arm") != b2.name.npos && b2.name.find("Peg") == b2.name.npos && b2.name.find("Roll") == b2.name.npos) t[b2.name] = {rnd(-60, 60), rnd(-10, 10), rnd(-20, 20)}; else if (b2.name.find("Leg") != b2.name.npos) t[b2.name] = {rnd(-35, 35), 0, 0}; Who w; w.pose = posed(s, t); w.place = mul(spin(1, rnd(0, 360)), moved(where)); return w; };
    std::vector<int> need; for (const char* n : {"Spine2", "SpineBase", "LeftArm", "LeftForeArm", "LeftHand", "RightArm", "RightForeArm", "RightUpLeg", "LeftLeg", "Pelvis"}) need.push_back(s.find(n));
    for (uint32_t frame = 1; frame < 60; frame++) {
        std::vector<Who> crowd; P3 me{rnd(-900, 900), rnd(5, 60), rnd(-900, 900)}; crowd.push_back(someone(me)); for (int i = 0; i < 6; i++) crowd.push_back(someone(me + P3{rnd(-1, 1), 0, rnd(-1, 1)} * .4 + P3{i % 2 ? .3 : -.3, 0, 0}));
        std::vector<Drawn> all2; for (auto& w : crowd) for (auto& dr : s.draws) { if (!dr.bones.empty() && dr.count < 40 && dr.first > 60000) continue; Drawn q; q.frame = frame; q.draw = &dr; if (dr.hung >= 0) q.place = mul(mul(moved(dr.spot), w.pose[size_t(dr.hung)]), w.place); else { q.place = w.place; for (int b2 : dr.bones) q.bones.push_back(w.pose[size_t(b2)]); } all2.push_back(q); }
        std::shuffle(all2.begin(), all2.end(), rng); all.forget(frame - 1); for (auto& q : all2) { all.add(q); all.add(q); } CHECK(all.size() <= 2 * all2.size());
        P3 spot = s.bones[size_t(spine)].pos; M34 hung = mul(mul(moved(spot), crowd[0].pose[size_t(spine)]), crowd[0].place); Solved r = all.solve(frame, spine, spot, hung, need); CHECK(r.found && r.now == r.needed && r.off < .001); M34 back; inverse(crowd[0].pose[size_t(spine)], back);
        for (int b2 : need) { M34 want = mul(crowd[0].pose[size_t(b2)], back); P3 p = s.bones[size_t(b2)].pos + P3{.01, .02, .03}; double off = len(at(p, want) - at(p, r.pose[size_t(b2)])); worst = std::max(worst, off); asked++; if (off > .002) { CHECK(!"the wrong character's bone"); break; } }
        // Drawn before its body this time: last frame's bend is used, measured from the anchor, so it stays on the character.
        Solved late = all.solve(frame + 1, spine, spot, mul(hung, moved({.02, .01, 0})), need); CHECK(late.found && late.now == 0); for (int b2 : need) CHECK(len(at(s.bones[size_t(b2)].pos, late.pose[size_t(b2)]) - at(s.bones[size_t(b2)].pos, r.pose[size_t(b2)])) < 1e-6);
        CHECK(!all.solve(frame, spine, spot, mul(hung, moved({50, 0, 0})), need).found && !all.solve(frame + 5, spine, spot, hung, need).found);
    }
    // A missing piece goes along with what it is attached to.
    { all.use(&s); Who w = someone({1, 2, 3}); for (auto& dr : s.draws) if (std::find(dr.bones.begin(), dr.bones.end(), spine) != dr.bones.end()) { Drawn q; q.frame = 5; q.draw = &dr; q.place = w.place; for (int b2 : dr.bones) q.bones.push_back(w.pose[size_t(b2)]); all.add(q); break; } P3 spot = s.bones[size_t(spine)].pos; Solved r = all.solve(5, spine, spot, mul(mul(moved(spot), w.pose[size_t(spine)]), w.place), {spine, hand}); CHECK(r.found && r.now == 1 && len(at(joint, r.pose[size_t(hand)]) - joint) < .06); }
    printf("  %zu bones: %d checks among other characters, furthest off %.6f\n", s.bones.size(), asked, worst);
}
// The player runs around among others. The game says where the player is at any time, and draws a few pictures behind.
static void follow() {
    int wrong = 0, missed = 0, frames = 0, late = 0; double fastest = 0;
    for (int lag = 0; lag < 3; lag++) for (double speed : {0., .5, 2., 6., 15.}) for (int crowd : {0, 1, 6}) {
        const int had = missed + late;
        Follow f; P3 me{5, 1, 5}; double way = 0; std::vector<P3> was(4, me); std::vector<P3> others, drift; for (int i = 0; i < crowd; i++) { others.push_back(me + P3{rnd(-1.5, 1.5), rnd(-.1, .1), rnd(-1.5, 1.5)}); drift.push_back({rnd(-.01, .01), 0, rnd(-.01, .01)}); }
        f.player(me);
        for (uint32_t n = 100; n < 500; n++) {
            way += rnd(-.3, .3); const double step = speed / 60 * rnd(.3, 1.7); fastest = std::max(fastest, step); me = me + P3{std::sin(way) * step, rnd(-.2, .2) * step, std::cos(way) * step}; was.insert(was.begin(), me); was.pop_back(); const P3 drawn = was[size_t(lag)];
            for (size_t i = 0; i < others.size(); i++) { others[i] = others[i] + drift[i]; if (len(others[i] - drawn) < .25) others[i] = others[i] + unit(others[i] - drawn) * .08; }  // people don't stand inside each other
            if (n % 7 == 0) f.player(me);  // sometimes twice, sometimes in the middle of a picture
            bool mine = true; for (int pass = 0; pass < 3; pass++) { if (pass == int(n % 3)) f.player(me); for (size_t i = 0; i <= others.size(); i++) { const size_t k = (i + n) % (others.size() + 1); if (k == others.size()) mine = f.is(n, drawn) && mine; else if (f.is(n, others[k])) { wrong++; if (n > 110) late++; } } }
            frames++; missed += !mine && n > 110;
        }
        if (missed + late > had) printf("  %d behind, speed %.1f, %d others: %d\n", lag, speed, crowd, missed + late - had);
    }
    printf("  following the player: %d pictures, up to %.2f a step, missing in %d, on someone else in %d (%d after the start)\n", frames, fastest, missed, wrong, late); CHECK(!missed && !late);
    Follow f; CHECK(!f.is(1, {0, 0, 0})); f.player({0, 0, 0}); CHECK(f.is(1, {0, .01, 0}) && !f.is(1, {.5, 0, 0}) && f.is(2, {0, .01, 0}) && !f.is(2, {3, 0, 0}));
    f.player({40, 0, 0}); f.is(3, {0, .01, 0}); CHECK(f.is(3, {40, 0, 0}));  // through a door: the body is there at once
    f.player({40, 0, 0}); CHECK(f.is(4, {40, 0, 0}) && !f.is(4, {0, .01, 0})); f.lost(); CHECK(!f.is(5, {40, 0, 0}));
}
int main(int argc, char** argv) {
    follow();
    { M34 m = mul(mul(spin(0, 30), spin(1, 50)), moved({1, 2, 3})), i; CHECK(inverse(m, i)); P3 p{.3, .4, .5}; CHECK(len(at(at(p, m), i) - p) < 1e-12); float bone[12] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12}; P3 q = at({1, 1, 1}, fromBone(bone)); CHECK(q.x == 10 && q.y == 26 && q.z == 42); }
    test(own()); limbTest(own()); for (int i = 1; i < argc; i++) { std::string t = sm::readFile(argv[i]); const body::Body b = body::read(gsc::Bytes(t.begin(), t.end())); CHECK(b.limbs.size() > 60); test(b); limbTest(b); }
    printf(fails ? "%d FAILED\n" : "rig tests passed\n", fails); return fails ? 1 : 0;
}
