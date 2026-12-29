// How armor bends with the character: the skeleton and weights of the game's own minifigure, edge loops cut into a model at
// every joint, and, in the game, working out where the player's bones are from what the game sends to the graphics card.
//
// Everything is in the game's units and row vectors (p * M). E(b) carries a point of bone b from the resting body to the world.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace rig {
struct P3 { double x = 0, y = 0, z = 0; };
inline P3 operator+(P3 a, P3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline P3 operator-(P3 a, P3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline P3 operator*(P3 a, double s) { return {a.x * s, a.y * s, a.z * s}; }
inline double dot(P3 a, P3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline double len(P3 a) { return std::sqrt(dot(a, a)); }
inline P3 unit(P3 a) { double l = len(a); return l > 1e-12 ? a * (1 / l) : P3{0, 1, 0}; }

struct M34 { double m[4][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, 0}}; };
inline P3 turn(P3 p, const M34& a) { return {p.x * a.m[0][0] + p.y * a.m[1][0] + p.z * a.m[2][0], p.x * a.m[0][1] + p.y * a.m[1][1] + p.z * a.m[2][1], p.x * a.m[0][2] + p.y * a.m[1][2] + p.z * a.m[2][2]}; }
inline P3 at(P3 p, const M34& a) { return turn(p, a) + P3{a.m[3][0], a.m[3][1], a.m[3][2]}; }
inline M34 mul(const M34& a, const M34& b) { M34 r; for (int i = 0; i < 4; i++) for (int j = 0; j < 3; j++) { r.m[i][j] = i == 3 ? b.m[3][j] : 0; for (int k = 0; k < 3; k++) r.m[i][j] += a.m[i][k] * b.m[k][j]; } return r; }
inline M34 moved(P3 t) { M34 r; r.m[3][0] = t.x; r.m[3][1] = t.y; r.m[3][2] = t.z; return r; }
inline bool inverse(const M34& a, M34& o) {
    const auto& m = a.m; double c[3][3]; for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) { int a1 = (j + 1) % 3, a2 = (j + 2) % 3, b1 = (i + 1) % 3, b2 = (i + 2) % 3; c[i][j] = m[a1][b1] * m[a2][b2] - m[a1][b2] * m[a2][b1]; }
    double d = m[0][0] * c[0][0] + m[0][1] * c[1][0] + m[0][2] * c[2][0]; if (!std::isfinite(d) || std::fabs(d) < 1e-18) return false;
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) o.m[i][j] = c[i][j] / d;
    P3 t = turn({m[3][0], m[3][1], m[3][2]}, o); o.m[3][0] = -t.x; o.m[3][1] = -t.y; o.m[3][2] = -t.z; return true;
}
inline M34 spin(int axis, double deg) { double a = deg * 3.14159265358979 / 180, c = std::cos(a), s = std::sin(a); int i = (axis + 1) % 3, j = (axis + 2) % 3; M34 r; r.m[i][i] = c; r.m[i][j] = s; r.m[j][i] = -s; r.m[j][j] = c; return r; }
// The matrices as they reach the graphics card: a bone is three rows of four, an object's place is sixteen numbers.
inline M34 fromBone(const float* f) { M34 r; for (int i = 0; i < 4; i++) for (int j = 0; j < 3; j++) r.m[i][j] = f[j * 4 + i]; return r; }
inline M34 fromPlace(const float* f) { M34 r; for (int i = 0; i < 4; i++) for (int j = 0; j < 3; j++) r.m[i][j] = f[i * 4 + j]; return r; }

struct Weight { uint8_t bone[4] = {}; float w[4] = {}; };
struct Bone { std::string name; int parent = -1; P3 pos; };
// One draw of a body piece, by its place in the body's index list. hung: the bone a piece without weights hangs from, at `spot`.
struct Draw { uint32_t first = 0, count = 0; int32_t base = 0; std::vector<uint8_t> bones; int hung = -1; P3 spot; };

struct Skeleton {
    std::vector<Bone> bones; std::vector<Draw> draws;
    int find(const char* n) const { for (size_t i = 0; i < bones.size(); i++) if (bones[i].name == n) return int(i); return -1; }
    int depth(int b) const { int d = 0; while (b >= 0 && d < 256) { b = bones[size_t(b)].parent; d++; } return d; }
    bool under(int b, int root) const { for (int n = 0; b >= 0 && n < 256; n++, b = bones[size_t(b)].parent) if (b == root) return true; return false; }
};
inline std::string toText(const Skeleton& s) {
    std::ostringstream o; o.precision(9);
    for (auto& b : s.bones) o << "bone " << b.name << ' ' << b.parent << ' ' << b.pos.x << ' ' << b.pos.y << ' ' << b.pos.z << "\n";
    for (auto& d : s.draws) { o << "draw " << d.first << ' ' << d.count << ' ' << d.base << ' ' << d.hung << ' ' << d.spot.x << ' ' << d.spot.y << ' ' << d.spot.z; for (int b : d.bones) o << ' ' << b; o << "\n"; }
    return o.str();
}
inline bool fromText(const std::string& t, Skeleton& s) {
    s = {};
    std::istringstream in(t); int n = 0;
    for (std::string l; std::getline(in, l);) {
        std::istringstream q(l); std::string k; q >> k;
        if (k == "bone") { Bone b; if (!(q >> b.name >> b.parent >> b.pos.x >> b.pos.y >> b.pos.z) || b.parent >= n || ++n > 128) return false; s.bones.push_back(b); }
        else if (k == "draw") { Draw d; if (!(q >> d.first >> d.count >> d.base >> d.hung >> d.spot.x >> d.spot.y >> d.spot.z) || d.hung >= n) return false; for (int b; q >> b;) { if (b < 0 || b >= n) return false; d.bones.push_back(uint8_t(b)); } s.draws.push_back(d); }
    }
    return !s.bones.empty() && !s.draws.empty();
}

// --- Fitting a model to the skeleton ------------------------------------------------------------------------------------------
struct Corner { P3 p, n; float u = 0, v = 0; }; typedef std::vector<Corner> Soup;  // three corners per triangle

// A plane through a joint, square to the limb there.
struct Cut { P3 at, n; double reach; };
enum Use { ON_HEAD, ON_TORSO, ON_LEGS };
inline std::vector<Cut> cuts(const Skeleton& s, Use use) {
    std::vector<Cut> v; auto pos = [&](const char* n, P3& p) { int b = s.find(n); if (b < 0) return false; p = s.bones[size_t(b)].pos; return true; };
    auto loop = [&](P3 at, P3 n, double reach, double wide) { for (double k : {-1., 0., 1.}) v.push_back({at + n * (k * wide), n, reach}); };
    P3 a, b, c; if (use != ON_LEGS && pos("Neck", a)) loop(a, {0, 1, 0}, .12, .006);
    for (const char* k : {"SpineBase", "Spine1", "Spine2"}) if (pos(k, a)) loop(a, {0, 1, 0}, .14, .01);
    for (std::string side : {"Left", "Right"}) {
        auto joint = [&](const char* before, const char* here, const char* after, double reach, double wide) { if (pos((side + before).c_str(), a) && pos((side + here).c_str(), b) && pos((side + after).c_str(), c)) loop(b, unit(unit(b - a) + unit(c - b)), reach, wide); };
        if (use == ON_TORSO) { joint("Shoulder", "Arm", "ForeArm", .05, .006); joint("Arm", "ForeArm", "Hand", .045, .008); joint("ForeArm", "Hand", "Weapon", .04, .006); }
        if (use != ON_HEAD) { if (pos((side + "UpLeg").c_str(), a)) loop(a, {0, 1, 0}, .06, .009); joint("UpLeg", "Leg", "Foot", .06, .009); joint("Leg", "Foot", "ToeBase", .05, .007); }
    }
    return v;
}
// Cuts new edges into a model where a plane crosses it. Whether an edge is cut depends on that edge alone, so triangles that share
// one always agree and no gaps can open.
inline Soup cutAt(const Soup& in, const Cut& c) {
    Soup o; o.reserve(in.size() + in.size() / 4);
    auto before = [](const Corner& a, const Corner& b) { return a.p.x != b.p.x ? a.p.x < b.p.x : a.p.y != b.p.y ? a.p.y < b.p.y : a.p.z < b.p.z; };
    auto split = [&](const Corner& a, const Corner& b, Corner& m) {
        const Corner &p = before(b, a) ? b : a, &q = before(b, a) ? a : b; double x = dot(p.p - c.at, c.n), y = dot(q.p - c.at, c.n); if ((x > 0) == (y > 0) || std::fabs(x) < 1e-6 || std::fabs(y) < 1e-6) return false;
        double t = x / (x - y); m.p = p.p + (q.p - p.p) * t; if (len(m.p - c.at) > c.reach) return false;
        m.n = unit(p.n + (q.n - p.n) * t); m.u = float(p.u + (q.u - p.u) * t); m.v = float(p.v + (q.v - p.v) * t); return true;
    };
    for (size_t i = 0; i + 2 < in.size(); i += 3) {
        const Corner* k = &in[i]; Corner m[3]; bool s[3]; int n = 0; for (int e = 0; e < 3; e++) n += s[e] = split(k[e], k[(e + 1) % 3], m[e]);
        auto add = [&](const Corner& x, const Corner& y, const Corner& z) { o.push_back(x); o.push_back(y); o.push_back(z); };
        if (!n) { add(k[0], k[1], k[2]); continue; }
        if (n == 1) { int e = s[0] ? 0 : s[1] ? 1 : 2; add(k[e], m[e], k[(e + 2) % 3]); add(m[e], k[(e + 1) % 3], k[(e + 2) % 3]); continue; }
        int e = !s[0] ? 0 : !s[1] ? 1 : 2; const Corner &a = k[e], &b = k[(e + 1) % 3], &top = k[(e + 2) % 3], &r = m[(e + 1) % 3], &l = m[(e + 2) % 3];  // the uncut edge, and the corner across from it
        add(l, r, top); add(a, b, r); add(a, r, l);
    }
    return o;
}
inline Soup withLoops(Soup m, const Skeleton& s, Use use) { for (auto& c : cuts(s, use)) if (m.size() < 1500000) m = cutAt(m, c); return m; }

// The body's own surface, as points with the weights the game gives them, sorted so the closest ones are found quickly.
struct Point { P3 p; Weight w; };
struct Skin {
    std::vector<Point> points;
    void add(const Point& p) { points.push_back(p); }
    void sort() { sort(0, points.size(), 0); }
    template <class F> void near_(P3 p, double& reach, F&& each) const { look(0, points.size(), 0, p, reach, each); }  // every point closer than `reach`, which `each` may bring down
    double distance(P3 p, double most) const { double r = most; near_(p, r, [&](double d, const Point&) { r = d; }); return r; }
private:
    static double axis(P3 p, int a) { return a == 0 ? p.x : a == 1 ? p.y : p.z; }
    void sort(size_t a, size_t b, int k) { if (b - a < 2) return; size_t m = (a + b) / 2; std::nth_element(points.begin() + long(a), points.begin() + long(m), points.begin() + long(b), [k](const Point& x, const Point& y) { return axis(x.p, k) < axis(y.p, k); }); sort(a, m, (k + 1) % 3); sort(m + 1, b, (k + 1) % 3); }
    template <class F> void look(size_t a, size_t b, int k, P3 p, double& reach, F&& each) const {
        if (a >= b) return;
        size_t m = (a + b) / 2; double side = axis(p, k) - axis(points[m].p, k), d = len(points[m].p - p); if (d < reach) each(d, points[m]);
        if (side < 0) { look(a, m, (k + 1) % 3, p, reach, each); if (-side < reach) look(m + 1, b, (k + 1) % 3, p, reach, each); } else { look(m + 1, b, (k + 1) % 3, p, reach, each); if (side < reach) look(a, m, (k + 1) % 3, p, reach, each); }
    }
};
inline Weight blend(const Weight* w, const double* k, int n) {
    std::map<int, double> t; double all = 0; for (int i = 0; i < n; i++) for (int j = 0; j < 4; j++) if (w[i].w[j] > 0) { t[w[i].bone[j]] += k[i] * w[i].w[j]; all += k[i] * w[i].w[j]; }
    std::vector<std::pair<double, int>> v; for (auto& x : t) v.push_back({x.second, x.first});
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.first != b.first ? a.first > b.first : a.second < b.second; }); if (v.size() > 4) v.resize(4);
    double sum = 0; for (auto& x : v) sum += x.first; Weight o; if (sum <= 0) return o; for (size_t i = 0; i < v.size(); i++) { o.bone[i] = uint8_t(v[i].second); o.w[i] = float(v[i].first / sum); } return o;
}
// Which bones an item may follow. Fingers count as the hand, so a glove doesn't tear.
inline int followed(const Skeleton& s, int b, Use use) {
    static const char* const sides[] = {"Left", "Right"}; for (const char* k : sides) { int hand = s.find((std::string(k) + "Hand").c_str()); if (hand >= 0 && s.under(b, hand)) return use == ON_TORSO ? hand : -1; int arm = s.find((std::string(k) + "Arm").c_str()); if (arm >= 0 && s.under(b, arm)) return use == ON_TORSO ? b : -1; int leg = s.find((std::string(k) + "UpLeg").c_str()); if (leg >= 0 && s.under(b, leg)) return use == ON_HEAD ? -1 : b; }
    int neck = s.find("Neck"); if (neck >= 0 && s.under(b, neck)) { int head = s.find("Head"); return use == ON_HEAD ? head : -1; }
    return use == ON_HEAD && s.under(b, s.find("Pelvis")) ? -1 : b;
}
enum Limb { BODY, LEFT_ARM, RIGHT_ARM, LEFT_LEG, RIGHT_LEG, LIMBS };
typedef std::array<Skin, LIMBS> Limbs;
inline Limbs limbsFor(const Skeleton& s, const Skin& all, Use use) {
    Limbs o; std::vector<int> to(s.bones.size()), limb(s.bones.size()); const int root[] = {-1, s.find("LeftArm"), s.find("RightArm"), s.find("LeftUpLeg"), s.find("RightUpLeg")};
    for (size_t i = 0; i < to.size(); i++) { to[i] = followed(s, int(i), use); for (int k = LEFT_ARM; k < LIMBS; k++) if (root[k] >= 0 && s.under(int(i), root[k])) limb[i] = k; }
    for (auto& p : all.points) {
        Weight w = p.w; double part[LIMBS] = {}; for (int k = 0; k < 4; k++) { int b = w.w[k] > 0 && w.bone[k] < to.size() ? to[w.bone[k]] : -1; if (b < 0) { w.w[k] = 0; continue; } w.bone[k] = uint8_t(b); part[limb[size_t(b)]] += w.w[k]; }
        size_t most = size_t(std::max_element(part, part + LIMBS) - part); double one = 1; if (part[most] > 0) o[most].add({p.p, blend(&w, &one, 1)});
    }
    for (auto& k : o) k.sort();
    return o;
}
// The weights of the body right behind a point. Points further out blend over a wider stretch.
inline Weight weigh(const Skin& skin, P3 p) {
    if (skin.points.empty()) return {};
    const double best = skin.distance(p, 1e30), wide = .004 + best * .25; double reach = best + 3 * wide; std::vector<Weight> w; std::vector<double> k;
    skin.near_(p, reach, [&](double d, const Point& q) { d = (d - best) / wide; w.push_back(q.w); k.push_back(std::exp(-d * d)); });
    return blend(w.data(), k.data(), int(w.size()));
}
// A sleeve goes all the way around an arm. The side of a chestplate only passes by, however close, and has to stay put when the
// arm moves. So lines are sent out around the arm, to see how many of them meet the same piece of the model.
class Sleeves {
    struct Ring { P3 at; std::map<uint32_t, uint32_t> met; }; std::vector<Ring> rings_[2]; std::vector<uint32_t> piece_; std::vector<bool> own_[2]; static constexpr int kRays = 16;
    static bool many(uint32_t rays) { int n = 0; for (; rays; rays &= rays - 1) n++; return n >= kRays * 3 / 4; }
    uint32_t root(uint32_t i) { while (piece_[i] != i) i = piece_[i] = piece_[piece_[i]]; return i; }
public:
    Sleeves(const Skeleton& s, const Limbs& limbs, const std::vector<P3>& at, const std::vector<uint32_t>& idx) : piece_(at.size()) {
        for (uint32_t i = 0; i < piece_.size(); i++) piece_[i] = i;
        for (size_t i = 0; i + 2 < idx.size(); i += 3) { piece_[root(idx[i])] = root(idx[i + 1]); piece_[root(idx[i + 1])] = root(idx[i + 2]); }
        for (uint32_t i = 0; i < piece_.size(); i++) piece_[i] = root(i);
        for (int side = 0; side < 2; side++) {
            const size_t limb = size_t(LEFT_ARM + side); own_[side].assign(at.size(), false); if (limbs[limb].points.empty()) continue;
            std::vector<uint32_t> all(at.size()), arm(at.size()); for (size_t i = 0; i < at.size(); i++) { double d = limbs[limb].distance(at[i], 1); all[piece_[i]]++; arm[piece_[i]] += limbs[BODY].points.empty() || limbs[BODY].distance(at[i], d) >= d; }
            std::vector<P3> joints; for (const char* k : {"Arm", "ForeArm", "Hand", "Weapon"}) if (int b = s.find((std::string(side ? "Right" : "Left") + k).c_str()); b >= 0) joints.push_back(s.bones[size_t(b)].pos);
            for (size_t j = 0; j + 1 < joints.size(); j++) {
                const P3 way = joints[j + 1] - joints[j], a = unit(way), u = unit(std::fabs(a.z) < .9 ? P3{0, 0, 1} - a * a.z : P3{1, 0, 0} - a * a.x), v{a.y * u.z - a.z * u.y, a.z * u.x - a.x * u.z, a.x * u.y - a.y * u.x}; const int steps = std::max(1, int(len(way) / .008));
                for (int q = 0; q < steps; q++) {
                    Ring r; r.at = joints[j] + way * ((q + .5) / steps); P3 ray[kRays]; for (int k = 0; k < kRays; k++) { double t = k * 6.283185307 / kRays; ray[k] = u * std::cos(t) + v * std::sin(t); }
                    for (size_t i = 0; i + 2 < idx.size(); i += 3) {
                        const P3 p = at[idx[i]] - r.at, e = at[idx[i + 1]] - at[idx[i]], f = at[idx[i + 2]] - at[idx[i]]; const double x = dot(p, a), y = dot(p + e, a), z = dot(p + f, a); if ((x > 0 && y > 0 && z > 0) || (x < 0 && y < 0 && z < 0)) continue;
                        for (int k = 0; k < kRays; k++) {
                            const P3 d = ray[k], h{d.y * f.z - d.z * f.y, d.z * f.x - d.x * f.z, d.x * f.y - d.y * f.x}; const double det = dot(e, h); if (std::fabs(det) < 1e-14) continue;
                            const P3 o = p * -1, g{o.y * e.z - o.z * e.y, o.z * e.x - o.x * e.z, o.x * e.y - o.y * e.x}; const double b = dot(o, h) / det, c = dot(d, g) / det, t = dot(f, g) / det; if (b >= -1e-9 && c >= -1e-9 && b + c <= 1 + 1e-9 && t > 0 && t < .055) r.met[piece_[idx[i]]] |= 1u << k;
                        }
                    }
                    rings_[side].push_back(std::move(r));
                }
            }
            // A piece of its own that lies along the arm belongs to it, whatever its shape, and so does one that goes around it and is mostly there or keeps to its side.
            std::set<uint32_t> around; for (auto& r : rings_[side]) for (auto& m : r.met) if (many(m.second)) around.insert(m.first);
            // (Half a jacket goes around the arm too, but reaches the middle.)
            std::vector<double> inner(at.size(), 1e30); const double sign = joints.empty() || joints[0].x >= 0 ? 1 : -1, edge = joints.empty() ? 0 : std::fabs(joints[0].x) * .4; for (size_t i = 0; i < at.size(); i++) inner[piece_[i]] = std::min(inner[piece_[i]], at[i].x * sign);
            for (size_t i = 0; i < at.size(); i++) { const uint32_t p = piece_[i]; own_[side][i] = arm[p] * 10 >= all[p] * 9 || (around.count(p) && (arm[p] * 10 >= all[p] * 6 || inner[p] > edge)); }
        }
    }
    int whole(size_t i) const { return own_[0][i] ? LEFT_ARM : own_[1][i] ? RIGHT_ARM : -1; }  // the arm a whole piece belongs to
    bool on(size_t i, int limb, P3 p) const {
        const int side = limb - LEFT_ARM;
        auto& all = rings_[side]; size_t best = 0; double least = 1e30; for (size_t k = 0; k < all.size(); k++) if (double d = len(all[k].at - p); d < least) { least = d; best = k; }
        for (size_t k = best < 5 ? 0 : best - 5; k < all.size() && k <= best + 5; k++)  // a little past the end of a cuff
            if (auto m = all[k].met.find(piece_[i]); m != all[k].met.end()) if (many(m->second)) return true;
        return false;
    }
};
// The weights for every corner of a model. The inside of a wide sleeve can be closer to the leg it hangs beside than to its arm, so
// where more than one limb is close by, a corner goes with the limb that the surface it is part of belongs to.
inline std::vector<Weight> weigh(const Skeleton& s, const Limbs& limbs, const std::vector<P3>& at, const std::vector<uint32_t>& idx) {
    const Sleeves sleeves(s, limbs, at, idx);
    typedef std::array<float, LIMBS> Share; const size_t n = at.size(); std::vector<Share> want(n), have; std::vector<double> sure(n); std::vector<std::vector<std::pair<uint32_t, float>>> next(n);
    for (size_t i = 0; i < n; i++) {
        if (int k = sleeves.whole(i); k >= 0) { want[i] = {}; want[i][size_t(k)] = 1; sure[i] = 30; continue; }
        double first = 1e30, second = 1e30; int who = 0; for (int k = 0; k < LIMBS; k++) if (!limbs[size_t(k)].points.empty() && (k == BODY || k >= LEFT_LEG || sleeves.on(i, k, at[i]))) { double d = limbs[size_t(k)].distance(at[i], second); if (d < first) { second = first; first = d; who = k; } else second = std::min(second, d); }
        want[i] = {}; want[i][size_t(who)] = 1; double x = std::clamp((second - first - .02) / .02, 0., 1.); sure[i] = 1e-4 + 30 * x * x;
    }
    for (size_t i = 0; i + 2 < idx.size(); i += 3) for (size_t k = 0; k < 3; k++) { uint32_t a = idx[i + k], b = idx[i + (k + 1) % 3]; if (a == b) continue; float w = float(.005 / (len(at[a] - at[b]) + .0005)); next[a].push_back({b, w}); next[b].push_back({a, w}); }
    have = want; for (int round = 0; round < 300; round++) {
        float moved = 0; for (size_t j = 0; j < n; j++) {
            size_t i = round % 2 ? n - 1 - j : j; if (next[i].empty()) continue;
            Share t; float all = float(sure[i]); for (size_t k = 0; k < LIMBS; k++) t[k] = want[i][k] * all; for (auto& e : next[i]) { all += e.second; for (size_t k = 0; k < LIMBS; k++) t[k] += have[e.first][k] * e.second; }
            for (size_t k = 0; k < LIMBS; k++) { float v = t[k] / all; moved = std::max(moved, std::fabs(v - have[i][k])); have[i][k] = v; }
        }
        if (moved < .0005f) break;
    }
    std::vector<Weight> o(n); for (size_t i = 0; i < n; i++) { Weight w[LIMBS]; double k[LIMBS]; int c = 0; for (size_t l = 0; l < LIMBS; l++) if (have[i][l] > .02f) { w[c] = weigh(limbs[l], at[i]); k[c++] = have[i][l]; } o[i] = blend(w, k, c); }
    return o;
}

// A model that bends: how it looks at rest, in the body's own space, and what moves each corner. Sits next to the packed mesh.
struct Rigged { int anchor = 0; P3 spot; std::vector<std::array<float, 6>> rest; std::vector<Weight> weights; struct { uint8_t stream = 0, offset = 0, type = 0; } pos, normal; };
inline std::string toFile(const Rigged& r) {
    std::string o = "LWSMBEND"; auto put = [&](const void* p, size_t n) { o.append((const char*)p, n); }; uint32_t n = uint32_t(r.rest.size()); int32_t a = r.anchor; float s[3] = {float(r.spot.x), float(r.spot.y), float(r.spot.z)}; uint8_t l[6] = {r.pos.stream, r.pos.offset, r.pos.type, r.normal.stream, r.normal.offset, r.normal.type};
    put(&n, 4); put(&a, 4); put(s, 12); put(l, 6); for (auto& v : r.rest) put(v.data(), 24); for (auto& w : r.weights) { put(w.bone, 4); put(w.w, 16); } return o;
}
inline bool fromFile(const std::string& s, Rigged& r) {
    const size_t head = 8 + 4 + 4 + 12 + 6; if (s.size() < head || s.compare(0, 8, "LWSMBEND")) return false;
    uint32_t n; int32_t a; float p[3]; uint8_t l[6]; const char* q = s.data() + 8; memcpy(&n, q, 4); memcpy(&a, q + 4, 4); memcpy(p, q + 8, 12); memcpy(l, q + 20, 6); q += 26;
    if (!n || n > 65535 || s.size() != head + size_t(n) * 44 || a < 0 || a > 127 || l[0] > 1 || l[3] > 1) return false;
    r = {}; r.anchor = a; r.spot = {p[0], p[1], p[2]}; r.pos = {l[0], l[1], l[2]}; r.normal = {l[3], l[4], l[5]}; r.rest.resize(n); r.weights.resize(n);
    for (auto& v : r.rest) { memcpy(v.data(), q, 24); q += 24; for (float x : v) if (!std::isfinite(x)) return false; }
    for (auto& w : r.weights) { memcpy(w.bone, q, 4); memcpy(w.w, q + 4, 16); q += 20; for (int k = 0; k < 4; k++) if (w.bone[k] > 127 || !std::isfinite(w.w[k])) return false; }
    return true;
}
inline void bend(P3 p, P3 n, const Weight& w, const std::vector<M34>& pose, P3& op, P3& on) {
    op = on = {}; for (int k = 0; k < 4; k++) if (w.w[k] > 0) { const M34& m = pose[w.bone[k]]; op = op + at(p, m) * w.w[k]; on = on + turn(n, m) * w.w[k]; }
    on = unit(on);
}

// --- Poses for the preview ----------------------------------------------------------------------------------------------------------
// turns: joint -> degrees around the character's own side-to-side, up and front-to-back lines.
inline std::vector<M34> posed(const Skeleton& s, const std::map<std::string, std::array<double, 3>>& turns) {
    std::vector<M34> e(s.bones.size()); for (size_t i = 0; i < e.size(); i++) { auto& b = s.bones[i]; M34 m; if (auto t = turns.find(b.name); t != turns.end()) m = mul(mul(mul(mul(moved(b.pos * -1), spin(0, t->second[0])), spin(1, t->second[1])), spin(2, t->second[2])), moved(b.pos)); e[i] = b.parent < 0 ? m : mul(m, e[size_t(b.parent)]); }
    return e;
}

// --- In the game: finding the player's bones among everything that was drawn ---------------------------------------------------------
struct Drawn { uint32_t frame = 0; const Draw* draw = nullptr; M34 place; std::vector<M34> bones; };
struct Solved { std::vector<M34> pose; std::vector<bool> have; int now = 0, needed = 0; bool found = false; double off = 0; };  // pose: relative to the anchor bone

class Poses {
    const Skeleton* s_ = nullptr; std::vector<Drawn> seen_; size_t next_ = 0; static constexpr size_t kMost = 3000;
public:
    // Where bone b of a drawn piece is, or false if it doesn't have it.
    static bool bone(const Drawn& d, int b, M34& m) { if (d.draw->hung >= 0) { if (d.draw->hung != b) return false; m = moved(d.draw->spot * -1); return true; } for (size_t i = 0; i < d.draw->bones.size() && i < d.bones.size(); i++) if (d.draw->bones[i] == b) { m = d.bones[i]; return true; } return false; }
private:
    P3 pos(int b) const { return s_->bones[size_t(b)].pos; }

    void solveFrame(uint32_t frame, int anchor, P3 spot, const M34& hung, const std::vector<int>& need, std::vector<M34>& pose, std::vector<bool>& have, double& off) const {
        const Drawn* a = nullptr; M34 skin; off = 1e30; double size = len({hung.m[0][0], hung.m[0][1], hung.m[0][2]}); if (size < 1e-6) return;
        for (auto& d : seen_) if (d.frame == frame) if (M34 m; bone(d, anchor, m)) {
            P3 where = at(at(spot, m), d.place), want = at({}, hung); double apart = len(where - want) / size, turned = 0; M34 e = mul(m, d.place); for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) turned += std::fabs(e.m[i][j] - hung.m[i][j]) / size;
            double score = apart + .02 * turned; if (score < off) { off = score; a = &d; skin = m; }
        }
        if (!a || off > .15) return;
        // Everything is measured from the anchor, so a piece that was drawn a moment ago still bends the right way.
        M34 back, home; if (!inverse(skin, back) || !inverse(a->place, home)) return;
        auto rel = [&](const Drawn& d, const M34& m) { return mul(mul(m, mul(d.place, home)), back); };
        auto take = [&](const Drawn& d) { if (d.draw->hung >= 0) { M34 m; bone(d, d.draw->hung, m); pose[size_t(d.draw->hung)] = rel(d, m); have[size_t(d.draw->hung)] = true; return; } for (size_t i = 0; i < d.draw->bones.size() && i < d.bones.size(); i++) { size_t b = d.draw->bones[i]; if (!have[b]) { pose[b] = rel(d, d.bones[i]); have[b] = true; } } };
        take(*a);
        std::vector<const Drawn*> mine; for (auto& d : seen_) if (d.frame == frame && &d != a) { int b = d.draw->hung >= 0 ? d.draw->hung : d.draw->bones.empty() ? -1 : d.draw->bones[0]; if (M34 m; b >= 0 && bone(d, b, m) && len(at(pos(b), rel(d, m)) - spot) < .8) mine.push_back(&d); }
        // The other pieces of the same body are the ones whose joints meet the ones already found.
        for (int round = 0; round < 6; round++) {
            bool any = false;
            for (int b : need) if (!have[size_t(b)]) {
                const Drawn* best = nullptr; double least = .06;
                for (const Drawn* e : mine) {
                    const Drawn& d = *e; M34 m; if (!bone(d, b, m)) continue; int t = b; for (int p = b; p >= 0; p = s_->bones[size_t(p)].parent) if (M34 q; bone(d, p, q)) { t = p; m = q; }
                    int link = -1, how = 0; double gap = 1e30; P3 joint = pos(t);
                    for (size_t k = 0; k < have.size(); k++) if (have[k]) {
                        int h = s_->bones[size_t(t)].parent == int(k) ? 2 : s_->bones[k].parent == t ? 1 : 0; double g = len(pos(int(k)) - pos(t));
                        if (h > how || (h == how && g < gap)) { link = int(k); how = h; gap = g; joint = h == 1 ? pos(int(k)) : pos(t); }
                    }
                    if (link < 0) continue;
                    double miss = len(at(joint, rel(d, m)) - at(joint, pose[size_t(link)])); if (miss < least && (how || gap < .03 || miss < .03)) { least = miss; best = &d; }
                }
                if (best) { take(*best); any = true; }
            }
            if (!any) break;
        }
    }

public:
    void use(const Skeleton* s) { s_ = s; seen_.clear(); next_ = 0; }
    void add(Drawn d) {
        for (size_t i = seen_.size(), n = 0; i-- && n < 64; n++) if (seen_[i].frame == d.frame && seen_[i].draw == d.draw && !memcmp(&seen_[i].place, &d.place, sizeof d.place) && seen_[i].bones.size() == d.bones.size() && (d.bones.empty() || !memcmp(seen_[i].bones.data(), d.bones.data(), d.bones.size() * sizeof(M34)))) return;  // the same body in another pass
        if (seen_.size() < kMost) seen_.push_back(std::move(d));
    }
    void forget(uint32_t before) { seen_.erase(std::remove_if(seen_.begin(), seen_.end(), [&](const Drawn& d) { return int32_t(d.frame - before) < 0; }), seen_.end()); }
    size_t size() const { return seen_.size(); }
    // hung: where the game draws the armor piece itself. That finds the body it belongs to, however many characters are around.
    Solved solve(uint32_t frame, int anchor, P3 spot, const M34& hung, const std::vector<int>& need) const {
        Solved r; if (!s_ || anchor < 0 || size_t(anchor) >= s_->bones.size()) return r; const size_t n = s_->bones.size(); r.needed = int(need.size());
        std::vector<M34> p[2]; std::vector<bool> h[2]; double off[2]; for (int k = 0; k < 2; k++) { p[k].resize(n); h[k].assign(n, false); solveFrame(frame - uint32_t(k), anchor, spot, hung, need, p[k], h[k], off[k]); }
        if (h[0][size_t(anchor)] && h[1][size_t(anchor)] && off[1] < off[0] - .03) h[0].assign(n, false);  // so far only someone else was drawn
        r.off = h[0][size_t(anchor)] ? off[0] : off[1]; r.pose.resize(n); r.have.assign(n, false);
        for (int b : need) for (int k = 0; k < 2 && !r.have[size_t(b)]; k++) if (h[k][size_t(b)]) { r.pose[size_t(b)] = p[k][size_t(b)]; r.have[size_t(b)] = true; r.now += !k; }
        r.found = h[0][size_t(anchor)] || h[1][size_t(anchor)]; if (!r.found) return r;
        for (int b : need) if (!r.have[size_t(b)]) {  // a hidden piece goes along with what it is attached to
            int from = -1; for (int q = s_->bones[size_t(b)].parent; q >= 0 && from < 0; q = s_->bones[size_t(q)].parent) for (auto& have : h) if (from < 0 && have[size_t(q)]) { from = q; r.pose[size_t(b)] = p[&have - h][size_t(q)]; }
            if (from < 0) r.pose[size_t(b)] = M34();
        }
        return r;
    }
};

// --- In the game: which of the bodies that are drawn is the player's ------------------------------------------------------------------
// The game moves the player on one thread and draws on others, a little later. So where a body is drawn never quite is where the player
// is said to be, the less so the faster they move. Bodies are followed from picture to picture instead, and the player's stays the
// player's until another one clearly is closer to where the player has just been.
class Follow {
    struct One { int id; P3 at, move; double off; uint32_t frame; };
    std::vector<One> all_; std::vector<P3> path_; uint32_t frame_ = 0; int mine_ = -1, ids_ = 0; double step_ = 0, off_ = 0;
    static constexpr double kFar = .8, kClearly = .15;
    // From the way the player came, and from where the next step leads.
    double offPath(P3 p) const {
        double best = 1e30; if (path_.empty()) return best;
        P3 a = path_.size() > 1 ? path_[0] * 2 - path_[1] : path_[0]; for (auto& b : path_) { const P3 d = b - a; const double l = dot(d, d), t = l > 1e-12 ? std::clamp(dot(p - a, d) / l, 0., 1.) : 0; best = std::min(best, len(p - (a + d * t))); a = b; }
        return best;
    }
    bool seen(const One& o, uint32_t lately) const { return frame_ - o.frame <= lately; }
    void choose() {
        const One *best = nullptr, *now = nullptr; for (auto& o : all_) if (seen(o, 1)) { if (!best || o.off < best->off) best = &o; if (o.id == mine_) now = &o; }
        if (!best || best->off > kFar) { if (now && now->off > kFar) mine_ = -1; return; }
        if (!now || now->off > best->off + kClearly) mine_ = best->id;
    }
public:
    void lost() { path_.clear(); step_ = 0; mine_ = -1; }
    void player(P3 p) {
        if (!path_.empty()) { const double d = len(p - path_[0]); if (d < 1e-6) { step_ *= .7; return; } step_ = d; }
        if (step_ > 2) path_.clear();  // somewhere else all of a sudden
        path_.insert(path_.begin(), p); if (path_.size() > 5) path_.pop_back();
    }
    double off() const { return off_; }  // how far the player's body was drawn from where the player was, last time
    double step() const { return std::min(step_, 2.); }
    // A body drawn at this place in this frame: is it the player's?
    bool is(uint32_t frame, P3 at) {
        if (path_.empty()) return false;
        if (frame != frame_) { choose(); frame_ = frame; all_.erase(std::remove_if(all_.begin(), all_.end(), [&](const One& o) { return !seen(o, 3); }), all_.end()); }
        One* me = nullptr; for (auto& o : all_) if (o.frame == frame && len(o.at - at) < 1e-3) me = &o;  // another piece of it, or another pass
        const double off = offPath(at);
        if (!me) { double least = .5 + 2 * step(); for (auto& o : all_) if (o.frame != frame) if (const double d = len(o.at + o.move * double(frame - o.frame) - at); d < least) { least = d; me = &o; } if (me) { me->move = (at - me->at) * (1. / double(frame - me->frame)); me->at = at; me->frame = frame; me->off += (off - me->off) * .3; } }
        if (!me) { if (all_.size() > 500) return false; all_.push_back({++ids_, at, {}, off, frame}); me = &all_.back(); }
        bool about = false; for (auto& o : all_) about = about || (o.id == mine_ && seen(o, 1) && o.off < kFar); if (!about && me->off < kFar) mine_ = me->id;
        if (me->id == mine_) off_ = off;
        return me->id == mine_;
    }
};
}  // namespace rig
