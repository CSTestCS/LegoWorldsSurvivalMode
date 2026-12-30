// Heads, bodies, arms, hands, hips and legs from the player's own models.
//
// The game draws its minifigure in pieces, each at several levels of detail and again for its shadow. For every one of those the
// app packs the player's model the way the game has its own: the same layout of the corners, moved by the same bones. The in-game
// mod only hands it over in place of the game's, so the light, the color and the movement are the game's own.
#pragma once
#include <atomic>
#include <mutex>
#include "gsc.h"
#include "rig.h"

namespace limbs {
enum Limb { TORSO, LEFT_ARM, RIGHT_ARM, LEFT_HAND, RIGHT_HAND, HIPS, LEFT_LEG, RIGHT_LEG, HEAD, LIMBS };
struct Kind { const char *object, *pool, *bone; };  // what the game's file calls it, the list it is in in the character editor, and the bone it is known by
inline constexpr Kind kLimbs[LIMBS] = {{"BODY", "Body Front", "Spine2"}, {"LEFTARM", "Right Arm", "LeftArm"}, {"RIGHTARM", "Right Arm", "RightArm"}, {"LEFTHAND", "Right Hand", "LeftHand"}, {"RIGHTHAND", "Right Hand", "RightHand"}, {"HIPS", "Hips", "Pelvis"}, {"LEFTLEG", "Right Leg", "LeftUpLeg"}, {"RIGHTLEG", "Right Leg", "RightUpLeg"}, {"HEAD", "Head Front", "Head"}};
inline bool isPool(const std::string& pool) { for (auto& k : kLimbs) if (pool == k.pool) return true; return false; }
inline bool paired(const std::string& pool) { return pool == "Right Arm" || pool == "Right Hand" || pool == "Right Leg"; }
inline bool isLeft(int limb) { return limb == LEFT_ARM || limb == LEFT_HAND || limb == LEFT_LEG; }

// MAIN: what is seen of it. REST: more of the same, like the back of the torso. SHADOW: its shape alone. BROKEN: the piece that flies off.
// FACE: the thin shell in front of the head that the game shows a face on. It is a model of its own, so its numbers can be anyone's.
enum Role { MAIN, REST, SHADOW, BROKEN, FACE };
// One thing the game draws of a body. slot: which of its bones it is known by, -1 without bones; spot: that bone in the resting body.
struct Draw { int limb = 0, role = MAIN, level = 0; uint32_t first = 0, count = 0; int32_t base = 0; int slot = -1; rig::P3 spot; int stride = 0; };  // stride: bytes for each corner, 0 if it isn't known
inline std::string toText(const std::vector<Draw>& v) {
    std::ostringstream o; o.precision(9); for (auto& d : v) o << "limb " << d.limb << ' ' << d.role << ' ' << d.level << ' ' << d.first << ' ' << d.count << ' ' << d.base << ' ' << d.slot << ' ' << d.spot.x << ' ' << d.spot.y << ' ' << d.spot.z << ' ' << d.stride << "\n"; return o.str();
}
inline std::vector<Draw> fromText(const std::string& t) {
    std::vector<Draw> v; std::istringstream in(t);
    for (std::string l, k; std::getline(in, l);) { std::istringstream s(l); Draw d; if (s >> k >> d.limb >> d.role >> d.level >> d.first >> d.count >> d.base >> d.slot >> d.spot.x >> d.spot.y >> d.spot.z && k == "limb" && d.limb >= 0 && d.limb < LIMBS && d.slot < 52) { if (!(s >> d.stride)) d.stride = 0; v.push_back(d); } else return {}; }
    return v;
}

// The player's model for every one of those draws, in the same order.
struct Packed { uint32_t verts = 0, stride = 0; std::vector<uint8_t> data; std::vector<uint16_t> idx; };
enum { AS_IT_IS = -2, NOTHING = -1 };
struct Model { std::vector<int32_t> use; std::vector<Packed> meshes; };  // use: which mesh, or one of the above
inline std::string toFile(const Model& m) {
    std::string o = "LWSMLIMB"; auto u = [&](uint32_t v) { o.append((const char*)&v, 4); }; u(uint32_t(m.use.size())); for (int32_t i : m.use) u(uint32_t(i)); u(uint32_t(m.meshes.size()));
    for (auto& p : m.meshes) { u(p.verts); u(p.stride); u(uint32_t(p.idx.size())); o.append((const char*)p.data.data(), p.data.size()); o.append((const char*)p.idx.data(), p.idx.size() * 2); } return o;
}
inline bool fromFile(const std::string& s, Model& m) {
    m = {}; size_t p = 8; auto u = [&](uint32_t& v) { if (p + 4 > s.size()) return false; memcpy(&v, s.data() + p, 4); p += 4; return true; }; uint32_t n = 0, k = 0; if (s.compare(0, 8, "LWSMLIMB") || !u(n) || n > 4096) return false;
    for (uint32_t i = 0; i < n; i++) { uint32_t v; if (!u(v)) return false; m.use.push_back(int32_t(v)); } if (!u(k) || k > n) return false;
    for (int32_t i : m.use) if (i < AS_IT_IS || i >= int32_t(k)) return false;
    for (uint32_t i = 0; i < k; i++) {
        Packed q; uint32_t c; if (!u(q.verts) || !u(q.stride) || !u(c) || !q.verts || q.verts > 65535 || !q.stride || q.stride > 128 || !c || c > 3000000) return false;
        const size_t a = size_t(q.verts) * q.stride, b = size_t(c) * 2; if (p + a + b > s.size()) return false;
        q.data.assign(s.begin() + long(p), s.begin() + long(p + a)); q.idx.resize(c); memcpy(q.idx.data(), s.data() + p + a, b); p += a + b; for (uint16_t x : q.idx) if (x >= q.verts) return false;
        m.meshes.push_back(std::move(q));
    }
    return p == s.size();
}
// weights: the numbers of the draw's own bones. plain: what the game's second set of picture coordinates says where nothing is worn or dirty.
// shade: how much of the light around gets to each corner, like the game has it in the color of the corners.
inline Packed pack(const gsc::Mesh& g, const std::vector<rig::Weight>& w, const gsc::Stream& s, const float plain[2], const std::vector<uint8_t>& shade = {}) {
    Packed p; if (g.verts.empty() || g.verts.size() > 65535) return p;
    p.verts = uint32_t(g.verts.size()); p.stride = uint32_t(s.stride); gsc::Stream known; known.stride = s.stride; for (auto& a : s.attrs) if (a.use <= 3 || a.use == 5) known.attrs.push_back(a); p.data = gsc::packStream(g, known);
    for (size_t i = 0; i < g.verts.size(); i++) for (auto& a : s.attrs) {
        uint8_t* q = &p.data[i * size_t(s.stride) + a.offset];
        if (a.use == 2 && gsc::typeSize(a.type) == 4 && i < shade.size()) q[0] = q[1] = q[2] = shade[i];
        else if (a.use == 7 && a.type == 2) memcpy(q, plain, 8);
        else if (a.use == 7 && a.type == 5) for (int k = 0; k < 2; k++) { const uint16_t h = gsc::toHalf(plain[k]); memcpy(q + k * 2, &h, 2); }
        else if (a.use == 7 && a.type == 4) { const float f[4] = {plain[0], plain[1], g.verts[i].u, g.verts[i].v}; memcpy(q, f, 16); }
        else if (a.use == 7 && a.type == 6) { const float f[4] = {plain[0], plain[1], g.verts[i].u, g.verts[i].v}; for (int k = 0; k < 4; k++) { const uint16_t h = gsc::toHalf(f[k]); memcpy(q + k * 2, &h, 2); } }
        else if (a.use == 9 && gsc::typeSize(a.type) == 4 && i < w.size()) for (int k = 0; k < 4; k++) q[k] = w[i].w[k] > 0 ? w[i].bone[k] : 0;
        else if (a.use == 10 && gsc::typeSize(a.type) == 4 && i < w.size()) { int left = 255; for (int k = 3; k > 0; k--) { q[k] = uint8_t(std::clamp(std::lround(w[i].w[k] * 255), 0L, long(left))); left -= q[k]; } q[0] = uint8_t(left); }  // the first is the heaviest and takes what rounding leaves
    }
    for (uint32_t i : g.idx) p.idx.push_back(uint16_t(i));
    return p;
}

// Finds out in the game which draw is which. The game may keep the body behind something else in a larger buffer; then everything is
// off by the same amount, which a piece with a count of its own gives away.
class Finder {
    std::vector<Draw> all_; std::map<uint32_t, std::vector<int>> by_; mutable std::atomic<uint64_t> off_{0};
public:
    void use(std::vector<Draw> d) { all_ = std::move(d); by_.clear(); for (size_t i = 0; i < all_.size(); i++) by_[all_[i].count].push_back(int(i)); }
    bool empty() const { return all_.empty(); } const Draw& operator[](int i) const { return all_[size_t(i)]; } size_t size() const { return all_.size(); }
    int find(uint32_t count, uint32_t first, int32_t base, bool sure) const {  // sure: it has a picture of ours on, so it can't be anything else
        auto it = by_.find(count); if (it == by_.end()) return -1; const uint64_t off = off_; int one = -1, n = 0;
        for (int i : it->second) { const Draw& d = all_[size_t(i)]; if (d.role == FACE) continue; if (d.first == first && d.base == base) return i; if (off && first - d.first == uint32_t(off >> 32) && uint32_t(base - d.base) == uint32_t(off)) return i; one = i; n++; }
        if (n != 1 || off || !sure) return -1;
        const Draw& d = all_[size_t(one)]; off_ = uint64_t(first - d.first) << 32 | uint32_t(base - d.base); return one;
    }
    // The shell of a face, by its size alone. Whether it is one shows in where it is (scene.cpp).
    int face(uint32_t count, uint32_t first, int32_t base) const {
        auto it = by_.find(count); if (it == by_.end()) return -1; int any = -1; for (int i : it->second) { const Draw& d = all_[size_t(i)]; if (d.role != FACE) continue; if (d.first == first && d.base == base) return i; if (any < 0) any = i; } return any;
    }
};
// Shadows have no picture to be known by, so they go by where they are: whose limb was drawn there a moment ago.
class Places {
    struct One { uint32_t frame; int limb, number; rig::P3 at; }; std::vector<One> all_; std::mutex lock_;
public:
    void saw(uint32_t frame, int limb, int number, rig::P3 at) {
        std::lock_guard<std::mutex> l(lock_); if (!all_.empty() && all_.front().frame + 4 < frame) all_.erase(std::remove_if(all_.begin(), all_.end(), [&](const One& o) { return o.frame + 2 < frame; }), all_.end());
        for (auto& o : all_) if (o.frame == frame && o.limb == limb && rig::len(o.at - at) < 1e-4) { o.number = std::max(o.number, number); return; }
        if (all_.size() < 4000) all_.push_back({frame, limb, number, at});
    }
    int at(uint32_t frame, int limb, rig::P3 at, double most) {  // the number of whoever has it, 0 for the game's own
        std::lock_guard<std::mutex> l(lock_); int best = 0; for (auto& o : all_) if (o.limb == limb && o.frame + 2 >= frame) if (const double d = rig::len(o.at - at); d < most) { most = d; best = o.number; } return best;
    }
};
}  // namespace limbs
