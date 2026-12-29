// Biomes: reads and writes the game's own biome and theme files, and grows a piece of a world from them the way the game does, from the
// same kinds of noise, the same steps and the same layers of material. Heights count in plates here, and 0 is where the water stands.
#pragma once
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace biome {
inline std::string up(std::string s) { for (char& c : s) c = c >= 'a' && c <= 'z' ? char(c - 32) : c; return s; }
inline bool same(const std::string& a, const std::string& b) { return up(a) == up(b); }

// --- The files ------------------------------------------------------------------------------------------------------------------
// Everything is "Name values", "Name = values" or "Name values { more }". Values stay as they were written, with their quotes and #.
struct Line {
    std::string key; std::vector<std::string> v; bool eq = false, block = false; std::vector<Line> in;
    std::string word(size_t i = 0) const { if (i >= v.size()) return ""; const std::string& s = v[i]; if (s.size() > 1 && (s[0] == '"' || s[0] == '\'')) return s.substr(1, s.size() - 2); return !s.empty() && s[0] == '#' ? s.substr(1) : s; }
    float number(float otherwise = 0, size_t i = 0) const { if (i >= v.size()) return otherwise; char* e; float f = std::strtof(v[i].c_str(), &e); return e == v[i].c_str() || !std::isfinite(f) ? otherwise : f; }
    bool isNumber(size_t i = 0) const { if (i >= v.size() || v[i].empty()) return false; char* e; std::strtof(v[i].c_str(), &e); return !*e; }
};
typedef std::vector<Line> Lines;
inline Line line(const std::string& key, std::vector<std::string> v = {}, bool eq = true) { Line l; l.key = key; l.v = std::move(v); l.eq = eq && !l.v.empty(); return l; }
inline Line block(const std::string& key, std::vector<std::string> v = {}, Lines in = {}) { Line l; l.key = key; l.v = std::move(v); l.block = true; l.in = std::move(in); return l; }
inline std::string quoted(const std::string& s) { return "\"" + s + "\""; }
inline std::string real(float f) { std::ostringstream o; o.precision(6); o << (std::isfinite(f) ? f : 0.f); std::string s = o.str(); return s.find_first_of(".e") == s.npos ? s + ".0" : s; }

inline Lines parse(const std::string& text) {
    std::vector<Lines*> at; Lines all; at.push_back(&all); std::istringstream in(text);
    for (std::string l; std::getline(in, l);) {
        std::vector<std::string> w; bool eq = false; std::string now;
        auto end = [&] { if (!now.empty()) w.push_back(now); now.clear(); };
        auto put = [&] { end(); if (w.empty()) return; Line x; x.key = w[0]; x.v.assign(w.begin() + 1, w.end()); x.eq = eq; at.back()->push_back(std::move(x)); w.clear(); eq = false; };
        if (at.size() == 1 && all.empty() && l.size() > 2 && uint8_t(l[0]) == 0xEF) l = l.substr(3);
        for (size_t i = 0; i < l.size(); i++) {
            const char c = l[i];
            if (c == '"' || (c == '\'' && now.empty())) { end(); size_t e = l.find(c, i + 1); if (e == l.npos) e = l.size(); w.push_back(l.substr(i, e - i) + c); i = e; }
            else if ((c == '/' && i + 1 < l.size() && l[i + 1] == '/') || c == ';') break;
            else if (c == '{') { put(); if (at.back()->empty()) at.back()->push_back(line("")); Line& of = at.back()->back(); of.block = true; at.push_back(&of.in); }
            else if (c == '}') { put(); if (at.size() > 1) at.pop_back(); }
            else if (c == '=') { end(); eq = true; }
            else if (std::isspace(uint8_t(c)) || c == ',') end();
            else if (c == '<' || c == '>') { end(); w.push_back(std::string(1, c)); }
            else now += c;
        }
        put();
    }
    return all;
}
inline void write(const Lines& all, std::string& o, int deep = 0) {
    const std::string tab(size_t(deep), '\t');
    for (auto& l : all) {
        o += tab + l.key; if (l.eq) o += " ="; bool list = false;
        for (size_t i = 0; i < l.v.size(); i++) { const std::string& s = l.v[i]; if (list && s != ">" && l.v[i - 1] != "<") o += ","; o += " " + s; list = s == "<" || (list && s != ">"); }
        o += "\r\n"; if (l.block) { o += tab + "{\r\n"; write(l.in, o, deep + 1); o += tab + "}\r\n"; if (!deep) o += "\r\n"; }
    }
}
inline std::string write(const Lines& all) { std::string o; write(all, o); return o; }
inline Line* find(Lines& all, const std::string& key) { for (auto& l : all) if (same(l.key, key)) return &l; return nullptr; }
inline const Line* find(const Lines& all, const std::string& key) { for (auto& l : all) if (same(l.key, key)) return &l; return nullptr; }
inline Line& need(Lines& all, const std::string& key, std::vector<std::string> v = {}, bool eq = true) { if (Line* l = find(all, key)) return *l; all.push_back(line(key, std::move(v), eq)); return all.back(); }
inline Line& needBlock(Lines& all, const std::string& key) { if (Line* l = find(all, key)) return *l; all.push_back(block(key)); return all.back(); }
inline Line* stage(Lines& def, const std::string& name) { for (auto& l : def) if (same(l.key, "Stage") && same(l.word(), name)) return &l; return nullptr; }
inline Line* noise(Lines& def, const std::string& name) { for (auto& s : def) if (s.block) for (auto& l : s.in) if (same(l.key, "NoiseFunction") && same(l.word(), name)) return &l; for (auto& l : def) if (same(l.key, "NoiseFunction") && same(l.word(), name)) return &l; return nullptr; }

// --- Noise ------------------------------------------------------------------------------------------------------------------------
struct Dice { uint32_t s; float next() { s = s * 0x19660d + 0x3c6ef35f; uint32_t v = (s & 0x7fffff) | 0x3f800000; float f; memcpy(&f, &v, 4); return f - 1; } };
inline int below(float f) { int i = int(f); return f - float(i) < 0 ? i - 1 : i; }
inline uint32_t whole(float f) { return f > -2147483648.f && f < 2147483648.f ? uint32_t(int32_t(f)) : 0x80000000u; }  // as the processor does it
inline const std::array<uint8_t, 256>& classic() {  // the usual table of Perlin noise
    static const std::array<uint8_t, 256> t = {151,160,137,91,90,15,131,13,201,95,96,53,194,233,7,225,140,36,103,30,69,142,8,99,37,240,21,10,23,190,6,148,247,120,234,75,0,26,197,62,94,252,219,203,117,35,11,32,57,177,33,88,237,149,56,87,174,20,125,136,171,168,68,175,74,165,71,134,139,48,27,166,77,146,158,231,83,111,229,122,60,211,133,230,220,105,92,41,55,46,245,40,244,102,143,54,65,25,63,161,1,216,80,73,209,76,132,187,208,89,18,169,200,196,135,130,116,188,159,86,164,100,109,198,173,186,3,64,52,217,226,250,124,123,5,202,38,147,118,126,255,82,85,212,207,206,59,227,47,16,58,17,182,189,28,42,223,183,170,213,119,248,152,2,44,154,163,70,221,153,101,155,167,43,172,9,129,22,39,253,19,98,108,110,79,113,224,232,178,185,112,104,218,246,97,228,251,34,242,193,238,210,144,12,191,179,162,241,81,51,145,235,249,14,239,107,49,192,214,31,181,199,106,157,184,84,204,176,115,121,50,45,127,4,150,254,138,236,205,93,222,114,67,29,24,72,243,141,128,195,78,66,215,61,156,180};
    return t;
}
struct Gen {  // one kind of noise, stirred by a number
    enum Kind { SMOOTH, FINE, RIDGES, SPECKS, DOME, RIPPLE } kind = FINE; uint32_t seed = 1; float lac = 2, gain[10] = {}; int p[512] = {}; float g[2][3] = {};
    Gen(Kind k, uint32_t s, float l = 2) : kind(k), seed(s), lac(l) {
        float f = 1; for (float& x : gain) { x = 1 / f; f *= lac; }
        Dice d{seed}; for (size_t i = 0; i < 256; i++) p[i] = p[i + 256] = std::max(0, int(classic()[i]) - int(d.next() * -100 + 50));
        Dice e{seed}; for (int i = 0; i < 256; i++) { const float y = 1 - e.next() * 2, r2 = 1 - y * y, r = r2 > 0 ? std::sqrt(r2) : 0, a = float(int16_t(int(e.next() * 65536))) * 6.2831853f / 65536; if (i == 225 || !i) { float* q = g[i ? 0 : 1]; q[0] = std::cos(a) * r; q[1] = std::sin(a) * r; q[2] = y; } }
    }
    int at(int i) const { return p[size_t(i % 512 + (i < 0 ? 512 : 0)) & 511]; }
    static float curve(float t) { return ((t * 6 - 15) * t + 10) * t * t * t; }
    float fine(float x, float z) const {
        const int xi = below(x), zi = below(z); const float a = x - float(xi), b = z - float(zi), a1 = a - 1, b1 = b - 1; const int X = xi & 255, Z = zi & 255, A = at(X) + Z, B = at(X + 1) + Z;
        auto lean = [&](int i, float u, float v) { const int h = at(at(i)) & 15; const float s = h < 8 ? u : v, t = h < 4 ? v : u; return (h & 1 ? -s : s) + (h & 2 ? -t : t); };
        const float u = curve(a), v = curve(b), lo = lean(A, a, b), l1 = lean(B, a1, b), hi = lean(A + 1, a, b1), h1 = lean(B + 1, a1, b1), n0 = (l1 - lo) * u + lo, n1 = (h1 - hi) * u + hi; return (n1 - n0) * v + n0;
    }
    float fine(float x, float y, float z) const {
        const int xi = below(x), yi = below(y), zi = below(z); const float a = x - float(xi), b = y - float(yi), c = z - float(zi); const int X = xi & 255, Y = yi & 255, Z = zi & 255, A = at(X) + Y, AA = at(A) + Z, AB = at(A + 1) + Z, B = at(X + 1) + Y, BA = at(B) + Z, BB = at(B + 1) + Z;
        auto lean = [&](int i, float u, float v, float w) { const int h = at(i) & 15; const float s = h < 8 ? u : v, t = h < 4 ? v : h == 12 || h == 14 ? u : w; return (h & 1 ? -s : s) + (h & 2 ? -t : t); }; auto mix = [](float t, float m, float n) { return m + t * (n - m); };
        const float u = curve(a), v = curve(b), w = curve(c); return mix(w, mix(v, mix(u, lean(AA, a, b, c), lean(BA, a - 1, b, c)), mix(u, lean(AB, a, b - 1, c), lean(BB, a - 1, b - 1, c))), mix(v, mix(u, lean(AA + 1, a, b, c - 1), lean(BA + 1, a - 1, b, c - 1)), mix(u, lean(AB + 1, a, b - 1, c - 1), lean(BB + 1, a - 1, b - 1, c - 1))));
    }
    // The older smooth noise only ever uses two of its directions: in the game, too.
    const float* dir(int i) const { return g[i & 256 ? 1 : 0]; } static int two(int i) { return i & 256 ? 0 : 225; }
    float smooth(float x, float y, float z, bool flat) const {
        const int xi = below(x), yi = flat ? 0 : below(y), zi = below(z); const float a = x - float(xi), c = z - float(zi), b = flat ? 0 : y - float(yi); auto s = [](float t) { return (3 - 2 * t) * t * t; };
        if (flat) { auto lean = [&](int i, int j) { const float* q = dir(two(two(0) + zi + j) + xi + i); return (a - float(i)) * q[0] + (c - float(j)) * q[1] + q[2]; }; const float u = s(a), v = s(c), n0 = lean(0, 0) + (lean(1, 0) - lean(0, 0)) * u, n1 = lean(0, 1) + (lean(1, 1) - lean(0, 1)) * u; return n0 + (n1 - n0) * v; }
        auto lean = [&](int i, int j, int k) { const float* q = dir(two(two(zi + k) + yi + j) + xi + i); return (a - float(i)) * q[0] + (b - float(j)) * q[1] + (c - float(k)) * q[2]; };
        const float u = s(a), v = s(b), w = s(c); float n[2]; for (int k = 0; k < 2; k++) { const float m0 = lean(0, 0, k) + (lean(1, 0, k) - lean(0, 0, k)) * u, m1 = lean(0, 1, k) + (lean(1, 1, k) - lean(0, 1, k)) * u; n[k] = m0 + (m1 - m0) * v; } return n[0] + (n[1] - n[0]) * w;
    }
    static uint32_t spread(uint32_t v) { v &= 0xffff; v = (v << 8 ^ v) & 0xff00ff; v = (v << 4 ^ v) & 0xf0f0f0f; v = (v << 2 ^ v) & 0x33333333; return (v << 1 ^ v) & 0x55555555; }
    float specks(float x, float z) const { Dice d{spread(whole(x * 100000)) + seed + spread(whole(z * 100000)) * 2}; return d.next() * 2 - 1; }
    float specks(float x, float y, float z) const { const uint32_t a = whole(x * 100000), b = whole(y * 100000), c = whole(z * 100000); uint32_t h = (b & 0xff0) << 10; for (uint32_t i = 0; i < 5; i++) { h |= (a >> i & 1) << (3 * i) | (c >> i & 1) << (3 * i + 1); if (i < 4) h |= (b >> i & 1) << (3 * i + 2); } Dice d{h + seed}; return d.next() * 2 - 1; }
    static float dome(float x, float z, float f) { const float r = 1 / f * 320 / 1024, r2 = r * r, d = (z - 62.5f) * (z - 62.5f) + (x - 62.5f) * (x - 62.5f); return 1 - std::min(d, r2 + r2) / r2; }
    static float ripple(float x, float z, float f) { const float r = 1 / f * 320 / 1024, r2 = r * r, d = std::max(std::min((z - 62.5f) * (z - 62.5f) + (x - 62.5f) * (x - 62.5f), r2 + r2), .0025f) / r2; return std::pow(std::sin(d) / d, 40.f); }
    float once(float x, float y, float z, bool flat) const { return kind == SMOOTH ? smooth(x, y, z, flat) : kind == SPECKS ? flat ? specks(x, z) : specks(x, y, z) : flat ? fine(x, z) : fine(x, y, z); }
    float operator()(float x, float y, float z, bool flat, int octaves, float f) const {
        if (kind == DOME) return flat ? dome(x, z, f) : dome(x, y, f);
        if (kind == RIPPLE) return flat ? ripple(x, z, f) : ripple(x, y, f);
        float sum = 0; if (kind == RIDGES) { float w = 1; x *= f; y *= f; z *= f; for (int i = 0; i < std::min(octaves, 10); i++) { float s = 1 - std::fabs(flat ? fine(x, z) : fine(x, y, z)); s = s * s * w; w = std::clamp(s + s, 0.f, 1.f); sum += s * gain[i]; x *= lac; y *= lac; z *= lac; } return sum; }
        for (int i = 0; i < std::min(octaves, 32); i++, f += f) sum += once(x * f, y * f, z * f, flat);
        return sum;
    }
};

struct Fn;
struct Num { float v = 0; const Fn* of = nullptr; };                                   // a number, or another noise
struct Fn {
    enum { GEN, SUM, LESS, TIMES, PART } how = GEN; std::unique_ptr<Gen> gen; Num octaves{1}, w{1024}, d{1024}, h{1024}, pre, post, freq{1}, scale{1}, lo{-1e9f}, hi{1e9f}; std::vector<const Fn*> in;
    static float val(const Num& n, float x, float y, float z, bool flat, int deep) { return n.of ? n.of->eval(x, y, z, flat, deep + 1) : n.v; }
    float eval(float x, float y, float z, bool flat, int deep = 0) const {
        if (deep > 12) return 0;                                                       // made of itself
        auto v = [&](const Num& n) { return val(n, x, y, z, flat, deep); }; float n = 1;
        if (how == GEN) { if (gen) n = (*gen)(x / v(w), flat ? 0 : y / v(d), z / (flat ? v(d) : v(h)), flat, int(v(octaves)), v(freq)); }
        else if (how == PART) { if (!in.empty()) { n = in[0]->eval(x, y, z, flat, deep + 1); n -= float(below(n)); } }
        else for (size_t i = 0; i < in.size(); i++) { const float k = in[i]->eval(x, y, z, flat, deep + 1); if (how == TIMES) n *= k; else if (!i) n = k; else n += how == SUM ? k : -k; }
        return std::max(std::min((n + v(pre)) * v(scale) + v(post), v(hi)), v(lo));
    }
    float operator()(float x, float z) const { return eval(x, 0, z, true); }
    float operator()(float x, float y, float z) const { return eval(x, y, z, false); }     // the second and third are across and up, as the game does for layers
};
struct Noises {                                                                        // everything a file has by name
    std::map<std::string, std::unique_ptr<Fn>> all; uint32_t seed = 1;
    const Fn* get(const std::string& n) const { auto i = all.find(up(n)); return i == all.end() ? nullptr : i->second.get(); }
    static Gen::Kind kindOf(const std::string& n) { const std::string u = up(n); return u == "PERLINV1" ? Gen::SMOOTH : u == "RIDGEDMULTIFRACTAL" ? Gen::RIDGES : u == "WHITENOISE" ? Gen::SPECKS : u == "DOME" ? Gen::DOME : u == "SINXOVERX" ? Gen::RIPPLE : Gen::FINE; }
    void collect(const Lines& l, std::vector<const Line*>& o) const { for (auto& x : l) { if (same(x.key, "NoiseFunction") && !x.v.empty()) o.push_back(&x); else if (x.block && !same(x.key, "AddModifier")) collect(x.in, o); } }
    Num num(const Line& l) const { Num n; if (l.isNumber()) n.v = l.number(); else n.of = get(l.word()); return n; }
    void load(const Lines& file) {
        std::vector<const Line*> l; collect(file, l); for (auto* x : l) { auto& f = all[up(x->word())]; if (!f) f = std::make_unique<Fn>(); }
        for (auto* x : l) {
            Fn& f = *all[up(x->word())]; f = Fn(); std::string g; float lac = 2;
            for (auto& p : x->in) {
                const std::string k = up(p.key); if (k == "NOISEGEN") g = up(p.word()); else if (k == "LACUNARITY") lac = p.number(2); else if (k == "INPUT") { for (size_t i = 0; i < p.v.size(); i++) if (auto* q = get(p.word(i))) f.in.push_back(q); }
                else if (k == "OCTAVES") f.octaves = num(p); else if (k == "NOISEMAPWIDTH") f.w = num(p); else if (k == "NOISEMAPDEPTH") f.d = num(p); else if (k == "NOISEMAPHEIGHT") f.h = num(p); else if (k == "PRESCALEOFFSET") f.pre = num(p); else if (k == "POSTSCALEOFFSET") f.post = num(p); else if (k == "FREQUENCY") f.freq = num(p); else if (k == "SCALE") f.scale = num(p); else if (k == "LOWERCLAMP") f.lo = num(p); else if (k == "UPPERCLAMP") f.hi = num(p);
            }
            f.how = g == "ADDITION" ? Fn::SUM : g == "SUBTRACTION" ? Fn::LESS : g == "MULTIPLY" ? Fn::TIMES : g == "WOOD" ? Fn::PART : Fn::GEN; if (f.how == Fn::GEN) f.gen = std::make_unique<Gen>(kindOf(g), seed, lac);
        }
        auto& s = all["\1"]; s = std::make_unique<Fn>(); s->gen = std::make_unique<Gen>(Gen::SPECKS, seed); s->pre.v = 1; s->scale.v = .5f;  // what layers use when nothing is named
    }
    const Fn* specks() const { return get("\1"); }
};

// --- Height ------------------------------------------------------------------------------------------------------------------------
constexpr int kChunk = 32; constexpr float kPlate = .032f, kCell = .08f;
struct Map { int w = 0, h = 0, x = 0, z = 0; std::vector<float> v; float& at(int i, int j) { return v[size_t(j) * size_t(w) + size_t(i)]; } };
// The game doesn't work a noise out for every stud: it takes n samples to a side and fills in between.
inline void sample(const Fn& f, int n, int how, int w, int h, float x0, float z0, std::vector<float>& o) {
    const float spanX = float(std::max(w, kChunk)), spanZ = float(std::max(h, kChunk)), dx = spanX / float(n), dz = spanZ / float(n); o.assign(size_t(w) * size_t(h), 0);
    const int from = how == 1 ? -1 : 0, to = how == 1 ? n + 1 : how == 2 ? n - 1 : n, side = to - from + 1; std::vector<float> s(size_t(side) * size_t(side)); for (int j = from; j <= to; j++) for (int i = from; i <= to; i++) s[size_t(j - from) * size_t(side) + size_t(i - from)] = f(x0 + float(i) * dx, z0 + float(j) * dz);
    auto at = [&](int i, int j) { return s[size_t(std::clamp(j, from, to) - from) * size_t(side) + size_t(std::clamp(i, from, to) - from)]; };
    const float sx = float(n) / float(w), sz = float(n) / float(h);
    if (how == 1) {
        auto weights = [](float t, float* k) { const float u = 1 - t; k[0] = u * u * u; k[1] = 3 * t * u * u; k[2] = 3 * t * t * u; k[3] = t * t * t; };
        float v = sz * .5f; for (int j = 0; j < h; j++, v += sz) { const int b = below(v - 1); float kz[4]; weights((v - float(std::max(b, -1) + 1)) * .25f, kz); float u = 0; for (int i = 0; i < w; i++, u += sx) { const int a = below(u - 1); float kx[4]; weights((u - float(a)) * .25f, kx); float t = 0; for (int q = 0; q < 4; q++) for (int p = 0; p < 4; p++) t += at(a + p, b + q) * kx[p] * kz[q]; o[size_t(j) * size_t(w) + size_t(i)] = t; } }
        return;
    }
    if (how == 2) { float v = .01f; for (int j = 0; j < h; j++, v += sz) { float u = 0; for (int i = 0; i < w; i++, u += sx) o[size_t(j) * size_t(w) + size_t(i)] = at(std::max(0, below(u)), std::max(0, below(v))); } return; }
    // When it steps over a sample, the game leaves out the rest of the way for that one place. It shows in the terrain, so it's the same here.
    float v = 0; int b = 0;
    for (int j = 0; j < h; j++, v += sz) {
        const bool row = v > 1; if (row) { v -= 1; b++; }
        auto down = [&](int a, bool rest) { return at(a, b) + (rest ? (at(a, b + 1) - at(a, b)) * v : 0); }; float u = 0, lo = down(0, !row), hi = down(1, !row); int a = 0;
        for (int i = 0; i < w; i++, u += sx) { float& to = o[size_t(j) * size_t(w) + size_t(i)]; if (u > 1) { u -= 1; a++; to = lo = down(a, true); hi = down(a + 1, true); } else to = lo + (hi - lo) * u; }
    }
}
inline float blend(int how, float a, float b) { return how == 1 ? a * b : how == 2 ? b != 0 ? a / b : a : how == 3 ? a - b : a + b; }
inline int blendOf(const Lines& l) { auto* b = find(l, "BlendMode"); const std::string m = b ? up(b->word()) : ""; return m == "MULTIPLY" ? 1 : m == "DIVIDE" ? 2 : m == "SUBTRACT" ? 3 : 0; }
inline int samplesOf(const Lines& l) { auto* s = find(l, "SampleSize"); const int n = s ? int(s->number(4)) : 4; return n == 1 || n == 2 || n == 4 || n == 8 || n == 16 || n == 32 ? n : 4; }
inline int betweenOf(const Lines& l) { auto* s = find(l, "Interpolation"); const std::string m = s ? up(s->word()) : ""; return m == "BICUBIC" ? 1 : m == "NONE" ? 2 : 0; }
inline void shape(const Line& mod, const Noises& n, Map& m) {
    const std::string t = up(mod.word()); auto* il = find(mod.in, "Input"); const Fn* in = il ? n.get(il->word()) : nullptr;
    auto num = [&](const char* k, float d) { auto* l = find(mod.in, k); Num q; if (l) q = n.num(*l); else q.v = d; return q; }; auto val = [&](const Num& q, int i, int j) { return q.of ? (*q.of)(float(m.x + i), float(m.z + j)) : q.v; };
    if (t == "NOISE") { if (!in) return; std::vector<float> o; sample(*in, samplesOf(mod.in), betweenOf(mod.in), m.w, m.h, float(m.x), float(m.z), o); const int b = blendOf(mod.in); for (size_t i = 0; i < o.size(); i++) m.v[i] = blend(b, m.v[i], o[i]); }
    else if (t == "SQUARENOISE") {
        if (!in) return;
        const int sx = std::max(1, int(num("ScaleX", 1).v)), sz = std::max(1, int(num("ScaleZ", 1).v)), b = blendOf(mod.in); auto down = [](int a, int s) { return a - ((a % s) + s) % s; };
        for (int j = 0; j < m.h; j++) for (int i = 0; i < m.w; i++) m.at(i, j) = blend(b, m.at(i, j), (*in)(float(down(m.x + i, sx)), float(down(m.z + j, sz))));
    } else if (t == "QUANTISE") {
        const Num H = num("BandingHeight", .6f), P = num("BlendStartPerc", .5f);
        for (int j = 0; j < m.h; j++) for (int i = 0; i < m.w; i++) { const float b = val(H, i, j), p = val(P, i, j); float& h = m.at(i, j); if (b == 0) continue; const float base = float(below(h / b)) * b, f = (h - float(int(h / b)) * b) / b; h = f >= p && p < 1 ? (f - p) / (1 - p) * b + base : base; }
    } else if (t == "BOXSMOOTH") {
        for (int j = 1; j < m.h - 1; j++) for (int i = 1; i < m.w - 1; i++) { float s = 0; for (int q = -1; q < 2; q++) for (int p = -1; p < 2; p++) s += m.at(i + p, j + q); m.at(i, j) = s / 9; }
    } else if (t == "EROSION") {
        const int cycles = std::clamp(int(num("NumCycles", 1).v), 0, 200); const float most = num("Smoothness", 1).v / float(std::max(m.w, m.h) - 1); static const int d[8][2] = {{-1, -1}, {-1, 0}, {-1, 1}, {0, -1}, {0, 1}, {1, -1}, {1, 0}, {1, 1}};
        for (int c = 0; c < cycles; c++) for (int j = 1; j < m.h - 1; j++) for (int i = 1; i < m.w - 1; i++) { const float h = m.at(i, j); float drop = 0, *to = nullptr; for (auto& q : d) { float& o = m.at(i + q[0], j + q[1]); if (h - o > drop) { drop = h - o; to = &o; } } if (to && most >= drop) { m.at(i, j) = h - drop / 2; *to += drop / 2; } }
    } else if (t == "CIRCULARFALLOFF") {
        const Num B = num("BeginFalloffRange", .5f), E = num("EndFalloffRange", .95f); const float b = B.v * B.v, e = E.v * E.v; for (int j = 0; j < m.h; j++) for (int i = 0; i < m.w; i++) { const float hw = float(m.w) / 2, hh = float(m.h) / 2; float v = std::max(std::fabs(float(i) - hw) / hw, std::fabs(float(j) - hh) / hh); v *= v; if (v > b) { const float k = 1 - (v - b) / (e - b); m.at(i, j) = k > .001f ? m.at(i, j) * k : 0; } }
    }
}
// The height of one square of 32 by 32 studs, with as much around it as the biome asks for, so that smoothing doesn't stop at the edge.
inline Map heights(const Lines& def, const Noises& n, int cx, int cz) {
    float over = 1; const Line* st = nullptr; for (auto& l : def) if (same(l.key, "Stage") && same(l.word(), "HeightMap")) st = &l;
    if (st) if (auto* o = find(st->in, "OversampleScale")) over = std::clamp(o->number(1), 1.f, 1.95f);
    if (auto* o = find(def, "OversampleScale")) over = std::clamp(o->number(1), 1.f, 1.95f);
    Map m; m.w = m.h = std::max(kChunk, int(over * 32)); const int edge = (m.w - kChunk) / 2; m.x = cx * kChunk - edge; m.z = cz * kChunk - edge; m.v.assign(size_t(m.w) * size_t(m.h), 0);
    if (st) for (auto& l : st->in) if (same(l.key, "AddModifier")) shape(l, n, m);
    if (!edge) return m;
    Map o; o.w = o.h = kChunk; o.x = cx * kChunk; o.z = cz * kChunk; o.v.resize(kChunk * kChunk); for (int j = 0; j < kChunk; j++) for (int i = 0; i < kChunk; i++) o.at(i, j) = m.at(i + edge, j + edge); return o;
}

// --- What it's made of ---------------------------------------------------------------------------------------------------------------
struct Brick { std::string type; float chance = 1; bool colored = false; float rgb[2][3] = {}; };
struct Layer { int least = 1, most = 1; std::vector<Brick> bricks; };
struct Band { Num in, full, out, gone; std::vector<Layer> layers; Band() { out.v = gone.v = 3295; } };
struct Ground {                                                                        // one "BrickComposition"
    const Fn* noise = nullptr; std::string land, water; std::vector<Band> all, steep; float steepFrom = 0, steepTo = 0; bool underwater = false, ceiling = false, used = false;
    static void read(const Lines& l, const Noises& n, Ground& g) {
        g.used = true; if (auto* i = find(l, "Input")) g.noise = n.get(i->word()); if (!g.noise) g.noise = n.specks();
        std::vector<Band>* to = &g.all; std::vector<Band> none; Layer* lay = nullptr;
        for (auto& x : l) {
            const std::string k = up(x.key); auto cur = [&]() -> Band& { if (to->empty()) to->emplace_back(); return to->back(); };
            if (k == "DEFAULTGROUNDTYPE") g.land = x.word(); else if (k == "DEFAULTWATERTYPE") g.water = x.word(); else if (k == "UNDERWATER") g.underwater = true; else if (k == "CEILING") g.ceiling = true;
            else if (k == "STEEPCOMPOSITIONBLENDINSTART") g.steepFrom = x.number(); else if (k == "STEEPCOMPOSITIONBLENDINEND") g.steepTo = x.number();
            else if (k == "BEGINCOMPOSITION") { to = same(x.word(), "Steep") ? &g.steep : &none; } else if (k == "ENDCOMPOSITION") { to = &g.all; }
            else if (k == "BEGINHEIGHTRANGE") { to->emplace_back(); }
            else if (k == "STARTBLENDINHEIGHT") cur().in = n.num(x); else if (k == "ENDBLENDINHEIGHT") cur().full = n.num(x); else if (k == "STARTBLENDOUTHEIGHT") cur().out = n.num(x); else if (k == "ENDBLENDOUTHEIGHT") cur().gone = n.num(x);
            else if (k == "BEGINLAYER") { cur().layers.emplace_back(); lay = &cur().layers.back(); } else if (k == "ENDLAYER") lay = nullptr;
            else if (!lay) continue;
            else if (k == "MINDEPTH") lay->least = int(x.number()); else if (k == "MAXDEPTH") lay->most = int(x.number()); else if (k == "ADDBRICKTYPE") { lay->bricks.emplace_back(); lay->bricks.back().type = x.word(); }
            else if (k == "CHANCE" && !lay->bricks.empty()) lay->bricks.back().chance = x.number(1);
            else if (k == "COLOUR" && !lay->bricks.empty()) { Brick& b = lay->bricks.back(); std::vector<float> c; for (size_t i = 0; i < x.v.size(); i++) if (x.isNumber(i)) c.push_back(x.number(0, i) / 255); for (size_t i = 0; i < 2 && c.size() >= 3; i++) for (size_t q = 0; q < 3; q++) b.rgb[b.colored && !i ? 1 : i][q] = std::clamp(c[c.size() >= 6 ? i * 3 + q : q], 0.f, 1.f); b.colored = true; }
        }
        for (auto* v : {&g.all, &g.steep}) for (auto& b : *v) for (auto& q : b.layers) { float sum = 0; for (auto& r : q.bricks) sum += r.chance; if (sum > 0) for (auto& r : q.bricks) r.chance /= sum; }
    }
    struct Piece { const Brick* brick; int plates; };
    // From the surface down, never more than 32 plates. y counts from the bottom of the world, where 800 is the water.
    std::vector<Piece> at(float x, float z, float y, float slope) const {
        std::vector<Piece> o; const std::vector<Band>& list = !steep.empty() && slope > (steepFrom + steepTo) / 2 ? steep : all; const Band* best = nullptr; float most = 0; y += kPlate;
        auto v = [&](const Num& q) { return q.of ? (*q.of)(x, z) : q.v; }; const float c = y - kPlate;
        for (auto& b : list) { const float in = v(b.in), full = v(b.full), out = std::max(full, v(b.out)), gone = std::max(out, v(b.gone)); const float w = c > in && full >= c ? (c - in) / std::max(1e-6f, full - in) : c > full && out >= c ? 1 : c > out && gone >= c ? 1 - (c - out) / std::max(1e-6f, gone - out) : 0; if (w > most) { most = w; best = &b; } }
        int left = 32; if (best) for (auto& l : best->layers) {
            const int n = std::min(left, l.least + int(float(std::max(0, l.most - l.least)) * std::clamp((*noise)(x, z, y), 0.f, 1.f))); if (n <= 0 || l.bricks.empty()) continue;
            float pick = std::clamp((*noise)(x, z, y + 1000), 0.f, 1.f); const Brick* b = &l.bricks.back(); for (auto& r : l.bricks) { pick -= r.chance; if (pick <= 0) { b = &r; break; } } o.push_back({b, n}); left -= n; if (!left) break;
        }
        return o;
    }
};

// --- A piece of a world -----------------------------------------------------------------------------------------------------------------
struct Column { int top = 0; float slope = 0; std::vector<Ground::Piece> layers; };
struct Sample {
    int side = 0; std::vector<Column> v; Ground ground, sea; Noises noises, base; std::string water = "RiverWater"; std::string rest;  // rest: under all layers
    const Column& at(int x, int z) const { return v[size_t(std::clamp(z, 0, side - 1)) * size_t(side) + size_t(std::clamp(x, 0, side - 1))]; }
};
// island: the game's file with the usual height of the land, or empty. seed: any number, like the one a world has.
inline std::shared_ptr<Sample> grow(const Lines& def, const Lines& island, uint32_t seed, int chunks) {
    auto s = std::make_shared<Sample>(); s->side = chunks * kChunk; s->v.resize(size_t(s->side) * size_t(s->side)); s->noises.seed = seed; s->noises.load(def); s->base.seed = seed; s->base.load(island);
    const Fn* land = nullptr; int how = 0; bool off = false; if (auto* i = find(island, "IslandShapeHeightsInput")) land = s->base.get(i->word()); if (auto* b = find(island, "HeightMapBlendMode")) { const std::string m = up(b->word()); how = m == "MULTIPLY" ? 1 : m == "DIVIDE" ? 2 : m == "SUBTRACT" ? 3 : 0; off = m == "DISABLEISLANDSHAPE"; }
    std::vector<float> h(s->v.size());
    for (int cz = 0; cz < chunks; cz++) for (int cx = 0; cx < chunks; cx++) {
        Map m = heights(def, s->noises, cx, cz); std::vector<float> b; if (land && !off) sample(*land, samplesOf(island), betweenOf(island), kChunk, kChunk, float(m.x), float(m.z), b);
        for (int j = 0; j < kChunk; j++) for (int i = 0; i < kChunk; i++) { float v = m.at(i, j); if (!b.empty()) v = blend(how, b[size_t(j * kChunk + i)], v); h[size_t(cz * kChunk + j) * size_t(s->side) + size_t(cx * kChunk + i)] = std::isfinite(v) ? v : 0; }
    }
    for (size_t i = 0; i < h.size(); i++) s->v[i].top = std::clamp(int((kPlate * .5f + h[i]) / kPlate), -400, 3195);
    for (auto& st : def) if (same(st.key, "Stage")) for (auto& l : st.in) if (same(l.key, "AddModifier") && same(l.word(), "BrickComposition")) { Ground g; Ground::read(l.in, s->noises, g); if (g.ceiling) continue; Ground& to = g.underwater ? s->sea : s->ground; if (!to.used) to = std::move(g); }
    if (!s->ground.water.empty()) s->water = s->ground.water;
    s->rest = s->ground.land;
    for (int z = 0; z < s->side; z++) for (int x = 0; x < s->side; x++) {
        Column& c = s->v[size_t(z) * size_t(s->side) + size_t(x)]; auto step = [&](int a, int b, int n) { return std::fabs(float(b - a) / float(std::max(1, n))); };
        c.slope = std::max(step(s->at(x - 1, z).top, s->at(x + 1, z).top, std::min(x + 1, s->side - 1) - std::max(x - 1, 0)), step(s->at(x, z - 1).top, s->at(x, z + 1).top, std::min(z + 1, s->side - 1) - std::max(z - 1, 0)));
        const Ground& g = c.top < 0 && s->sea.used && (-c.top >= 11 || !s->ground.used) ? s->sea : s->ground; if (g.used) c.layers = g.at(float(x), float(z), float(c.top + 800), c.slope);
    }
    return s;
}

// --- A biome of the player's own ----------------------------------------------------------------------------------------------------------
struct NewBiome {
    std::string id, name = "My Biome"; Lines def, theme;                               // the land, and its sky, sounds, characters and things
    float land[3] = {.45f, .65f, .25f}, sea[3] = {.06f, .51f, .88f};                   // on the map of the worlds
    int often = 3; bool small = true, big = true, maker = true, zone = true;           // where it turns up
    std::string type() const { return "LWSM_" + id; }
    std::string themeName() const { return "LWSM_" + id + "Theme"; }
};
inline std::string settingsText(const NewBiome& b) { std::ostringstream o; o << "name=" << b.name << "\nland=" << b.land[0] << ' ' << b.land[1] << ' ' << b.land[2] << "\nsea=" << b.sea[0] << ' ' << b.sea[1] << ' ' << b.sea[2] << "\noften=" << b.often << "\nsmall=" << b.small << "\nbig=" << b.big << "\nmaker=" << b.maker << "\nzone=" << b.zone << "\n"; return o.str(); }
inline NewBiome fromText(const std::string& id, const std::string& settings, const std::string& def, const std::string& theme) {
    NewBiome b; b.id = id; b.name = id; b.def = parse(def); b.theme = parse(theme); std::istringstream in(settings);
    for (std::string l; std::getline(in, l);) {
        if (!l.empty() && l.back() == '\r') l.pop_back();
        const size_t e = l.find('='); if (e == l.npos) continue;
        const std::string k = l.substr(0, e), v = l.substr(e + 1); auto rgb = [&](float* c) { std::istringstream n(v); float x; for (int i = 0; i < 3 && n >> x; i++) if (std::isfinite(x)) c[i] = std::clamp(x, 0.f, 1.f); };
        if (k == "name" && !v.empty()) b.name = v.substr(0, 60); else if (k == "land") rgb(b.land); else if (k == "sea") rgb(b.sea); else if (k == "often") b.often = std::clamp(std::atoi(v.c_str()), 1, 100); else if (k == "small") b.small = v == "1"; else if (k == "big") b.big = v == "1"; else if (k == "maker") b.maker = v == "1"; else if (k == "zone") b.zone = v == "1";
    }
    return b;
}
// Where a new biome starts when it isn't made from one of the game's.
inline const char* const kPlainLand = R"(BiomeFileVersion 5
HeightRange 0.0 0.5
SelectionWeight 1.0
CaveWeight 0.25
Stage "HeightMap"
{
    NoiseFunction "Hills"
    {
        NoiseGen = #PerlinV2
        Frequency = 9.0
        Octaves = 1
        Scale = 2.0
        PostScaleOffset = 1.6
    }
    NoiseFunction "Bumps"
    {
        NoiseGen = #PerlinV2
        Frequency = 34.0
        Octaves = 2
        Scale = 0.35
        PostScaleOffset = 0.0
    }
    AddModifier "Noise"
    {
        Input = "Hills"
        BlendMode = #Add
        SampleSize = 8
        Interpolation = #Bicubic
    }
    AddModifier "Noise"
    {
        Input = "Bumps"
        BlendMode = #Add
        SampleSize = 16
        Interpolation = #Bicubic
    }
}
Stage "Composition"
{
    NoiseFunction "Patches"
    {
        NoiseGen = #PerlinV2
        Frequency = 40.0
        Octaves = 1
        Scale = 0.75
        PostScaleOffset = 0.5
        LowerClamp = 0.0
        UpperClamp = 1.0
    }
    AddModifier "BrickComposition"
    {
        Input = "Patches"
        DefaultGroundType = #Stone
        DefaultWaterType = #RiverWater
        BeginHeightRange
        StartBlendInHeight = 0
        EndBlendInHeight = 1
        StartBlendOutHeight = 3200
        EndBlendOutHeight = 3295
        BeginLayer
        MinDepth = 3
        MaxDepth = 6
        AddBrickType = #Grass
        Chance = 1.0
        EndLayer
        BeginLayer
        MinDepth = 6
        MaxDepth = 14
        AddBrickType = #Mud
        Chance = 1.0
        EndLayer
        EndHeightRange
    }
    AddModifier "BrickComposition"
    {
        Underwater
        Input = "Patches"
        BeginLayer
        MinDepth = 3
        MaxDepth = 10
        AddBrickType = #Sand
        Chance = 1.0
        EndLayer
    }
}
Stage "PostComposition"
{
    NoiseFunction "SlopeNoise"
    {
        NoiseGen = #WhiteNoise
        Scale = 1.0
    }
    AddModifier "SlopeCreation"
    {
        Input = "SlopeNoise"
        AllBricks
    }
    AddModifier "BrickMatching"
    {
    }
}
)";
// One thing after another without brackets: "AddCharacter = x, Weight = 1, EndCharacter".
struct Run { size_t from, to; std::string name; };                                     // to: the line that ends it
inline std::vector<Run> runs(const Lines& l, const std::string& first, const std::string& last) { std::vector<Run> v; for (size_t i = 0; i < l.size(); i++) if (same(l[i].key, first)) { size_t e = i + 1; while (e < l.size() && !same(l[e].key, last) && !same(l[e].key, first)) e++; if (e < l.size() && same(l[e].key, last)) { v.push_back({i, e, l[i].word()}); i = e; } } return v; }

// Puts the player's biomes next to the game's: their own files, and a line in each of the game's lists. "edit" gives a file of the game to
// add to, or null if there is none; "note" is told about what didn't work.
struct Placing { std::function<std::string*(const std::string&)> edit; std::function<void(const std::string&, const std::string&)> add; std::function<void(const std::string&)> note; };
// The letter for worlds with only the player's biomes: one that no other kind of world has, or 0.
inline char zoneLetter(const Lines& types) { std::set<std::string> taken; for (auto& l : types) if (same(l.key, "WorldType")) if (auto* n = find(l.in, "ShortName")) taken.insert(up(n->word())); for (char c : std::string("UTSWQPONMLKI")) if (!taken.count(std::string(1, c))) return c; return 0; }
inline void place(std::vector<NewBiome> all, const Placing& to) {
    if (all.empty()) return;
    const std::string dir = "STUFF\\TERRAFORM\\"; auto text = [&](const char* f) { std::string* t = to.edit(dir + f); if (t && !t->empty() && t->back() != '\n') *t += "\r\n"; return t; }; std::string groups; bool zone = false, big = false;
    for (auto& b : all) {
        const std::string id = b.type(); Line& theme = need(b.def, "DefaultTheme", {quoted(b.themeName()), "1.0"}, false); theme.v = {quoted(b.themeName()), "1.0"}; theme.eq = false; for (size_t i = 0, seen = 0; i < b.def.size();) if (same(b.def[i].key, "DefaultTheme") && seen++) b.def.erase(b.def.begin() + long(i)); else i++;
        Line& icon = need(b.def, "IconFileName", {}, false); icon.v = {quoted("ThemeIcon_" + id)}; icon.eq = false; need(b.def, "BiomeFileVersion", {"5"}, false);
        std::stable_sort(b.def.begin(), b.def.end(), [](const Line& x, const Line& y) { auto n = [](const Line& l) { return same(l.key, "BiomeFileVersion") ? 0 : l.block ? 2 : 1; }; return n(x) < n(y); });
        std::stable_sort(b.theme.begin(), b.theme.end(), [](const Line& x, const Line& y) { return same(x.key, "ThemeFileVersion") > same(y.key, "ThemeFileVersion"); });
        to.add(dir + "BIOMES\\DEFINITIONS\\" + up(id) + ".TXT", write(b.def)); to.add(dir + "THEMES\\" + up(b.themeName()) + ".TXT", write(b.theme)); to.add(dir + "BIOMES\\GROUPS\\SINGLEBIOME_" + up(id) + ".TXT", "Version 0\r\n\r\nAddBiome\r\n{\r\n\tType = \"" + id + "\"\r\n}\r\n");
        if (b.small) for (const char* k : {"Tier1", "Tier2", "Tier3"}) groups += "BiomeGroup SingleBiome_" + id + " " + real(float(b.often)) + " " + k + "SingleBiomeGroup\r\n";
        if (b.zone) { groups += "BiomeGroup SingleBiome_" + id + " 1.0 LWSM_Biomes\r\n"; zone = true; }
        big = big || b.big;
    }
    if (std::string* t = text("THEMES\\INDEX.TXT")) {                                  // the number is the next one that is free
        int n = 0; std::istringstream in(*t); for (std::string l; std::getline(in, l);) { std::istringstream w(l); std::string a; int k; if (w >> a >> k && a.compare(0, 2, "//") && a[0] != ';' && k < 9000) n = std::max(n, k); }
        *t += "\r\n"; for (auto& b : all) *t += b.themeName() + ".txt " + std::to_string(++n) + (b.maker ? "" : " NotInCustom") + "\r\n";
    } else to.note("The game's list of biome themes wasn't found, so the new biomes have no sky or characters of their own.");
    if (std::string* t = text("BIOMES\\GROUPS\\INDEX.TXT")) *t += "\r\n" + groups; else to.note("The game's list of worlds has an unexpected layout, so new biomes don't turn up by themselves.");
    if (std::string* t = text("BIOMES\\GALAXYMAPBIOMECOLOURS.TXT")) for (auto& b : all) { auto rgb = [](const float* c) { std::string s; for (int i = 0; i < 3; i++) s += (i ? ", " : "") + std::to_string(int(c[i] * 255 + .5f)); return s; }; *t += "\r\nBiome\r\n{\r\n\tName = \"" + b.type() + "\"\r\n\tColour = < " + rgb(b.land) + " >\r\n\tWaterColour = < " + rgb(b.sea) + " >\r\n}\r\n"; }
    if (big) for (const char* f : {"BIOMES\\GROUPS\\GENERICANDSIGNATUREBIOMES.TXT", "BIOMES\\GROUPS\\ALLBIOMES.TXT"}) if (std::string* t = text(f)) for (auto& b : all) if (b.big) *t += "\r\nAddBiome\r\n{\r\n\tType = \"" + b.type() + "\"\r\n}\r\n";
    if (std::string* t = zone ? text("WORLDTYPES.TXT") : nullptr) {                    // worlds of their own, with a letter that no other kind of world has
        const Lines w = parse(*t); const char letter = zoneLetter(w); const Line* like = nullptr; for (auto& l : w) if (same(l.key, "WorldType") && same(l.word(), "small") && !like) like = &l;
        if (!like || !letter) to.note("The game's list of kinds of worlds has an unexpected layout, so new biomes have no worlds of their own."); else { Line k = *like; need(k.in, "ShortName").v = {quoted(std::string(1, letter))}; need(k.in, "BiomeGroup").v = {quoted("LWSM_Biomes")}; *t += "\r\n" + write(Lines{k}); }
    }
}
}  // namespace biome
