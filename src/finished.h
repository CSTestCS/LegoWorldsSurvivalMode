// What the app fitted and drew before, so that only what changed is done again. Every piece of work has a name and a fingerprint of
// everything that goes into it. As long as the fingerprint stays the same, the result in SurvivalMode/finished is used.
#pragma once
#include <type_traits>
#include "content.h"

namespace finished {
namespace fs = std::filesystem;
class Print {  // the fingerprint. Every piece goes in with its length, so nothing can move from one to the next
    uint64_t a_ = 0x9e3779b97f4a7c15ull, b_ = 0xc2b2ae3d27d4eb4full;
    static uint64_t mix(uint64_t x) { x ^= x >> 33; x *= 0xff51afd7ed558ccdull; x ^= x >> 33; x *= 0xc4ceb9fe1a85ec53ull; return x ^ x >> 33; }
    void one(uint64_t v) { a_ = mix(a_ ^ v); b_ = mix(b_ + v * 0x9fb21c651e98df25ull) ^ a_; }
public:
    Print& add(const std::string& s) { one(s.size()); for (size_t i = 0; i < s.size(); i += 8) { uint64_t v = 0; memcpy(&v, s.data() + i, std::min<size_t>(8, s.size() - i)); one(v); } return *this; }
    Print& add(int v) { return add(std::to_string(v)); }
    std::string text() const { char t[40]; snprintf(t, sizeof t, "%016llx%016llx", (unsigned long long)a_, (unsigned long long)b_); return t; }
};
inline std::string load(const fs::path& p) { std::ifstream f(p, std::ios::binary | std::ios::ate); if (!f) return {}; const auto n = f.tellg(); if (n <= 0) return {}; std::string s(size_t(n), 0); f.seekg(0); f.read(&s[0], n); return f ? s : std::string(); }

// Pictures without loss: runs of the same color, colors from shortly before, small steps, and the rest as it is.
inline std::string packed(const tex::Image& im) {
    std::string o; uint8_t was[4] = {0, 0, 0, 255}, seen[64][4] = {}; const size_t n = im.px.size() / 4; auto put = [&](int v) { o += char(uint8_t(v)); };
    for (size_t i = 0; i < n;) {
        const uint8_t* p = &im.px[i * 4]; size_t run = 0; while (i + run < n && run < 62 && !memcmp(&im.px[(i + run) * 4], was, 4)) run++; if (run) { put(0xc0 | int(run - 1)); i += run; continue; }
        const int at = (p[0] * 3 + p[1] * 5 + p[2] * 7 + p[3] * 11) % 64, r = int8_t(p[0] - was[0]), g = int8_t(p[1] - was[1]), b = int8_t(p[2] - was[2]);
        if (!memcmp(seen[at], p, 4)) put(at);
        else if (p[3] != was[3]) { put(0xff); for (int k = 0; k < 4; k++) put(p[k]); }
        else if (r >= -2 && r < 2 && g >= -2 && g < 2 && b >= -2 && b < 2) put(0x40 | (r + 2) << 4 | (g + 2) << 2 | (b + 2));
        else if (g >= -32 && g < 32 && r - g >= -8 && r - g < 8 && b - g >= -8 && b - g < 8) { put(0x80 | (g + 32)); put((r - g + 8) << 4 | (b - g + 8)); }
        else { put(0xfe); for (int k = 0; k < 3; k++) put(p[k]); }
        memcpy(seen[at], p, 4); memcpy(was, p, 4); i++;
    }
    return o;
}
inline bool unpacked(const std::string& s, tex::Image& im) {  // w and h are known
    if (im.w < 0 || im.h < 0 || im.w > 16384 || im.h > 16384) return false;
    im.px.resize(size_t(im.w) * size_t(im.h) * 4); uint8_t c[4] = {0, 0, 0, 255}, seen[64][4] = {}; size_t i = 0, at = 0; const size_t n = im.px.size();
    while (at < n) {
        if (i >= s.size()) return false;
        const int v = uint8_t(s[i++]); size_t run = 1; auto next = [&](int k) { if (i + size_t(k) > s.size()) return false; for (int q = 0; q < k; q++) c[q] = uint8_t(s[i++]); return true; };
        if (v == 0xff) { if (!next(4)) return false; } else if (v == 0xfe) { if (!next(3)) return false; }
        else if (v >= 0xc0) run = size_t(v & 63) + 1;
        else if (v >= 0x80) { if (i >= s.size()) return false; const int g = (v & 63) - 32, w = uint8_t(s[i++]); c[0] = uint8_t(c[0] + g + (w >> 4) - 8); c[1] = uint8_t(c[1] + g); c[2] = uint8_t(c[2] + g + (w & 15) - 8); }
        else if (v >= 0x40) { c[0] = uint8_t(c[0] + (v >> 4 & 3) - 2); c[1] = uint8_t(c[1] + (v >> 2 & 3) - 2); c[2] = uint8_t(c[2] + (v & 3) - 2); }
        else memcpy(c, seen[v], 4);
        if (at + run * 4 > n) return false;
        if (v < 0xc0 || v >= 0xfe) memcpy(seen[(c[0] * 3 + c[1] * 5 + c[2] * 7 + c[3] * 11) % 64], c, 4);
        for (; run; run--, at += 4) memcpy(&im.px[at], c, 4);
    }
    return i == s.size();
}

// The result of one piece of work. Which of these there are depends on what it is.
struct Work {
    std::vector<std::pair<std::string, uint64_t>> files;  // in SurvivalMode/models, and how long they are
    gsc::Mesh mesh, whole; tex::Image picture, back, under; content::Bytes skin; std::vector<content::Cloth> capes; std::vector<std::pair<int, gsc::Mesh>> limbs;
};
struct Out {
    std::string s; template <class T> void num(const T& v) { static_assert(std::is_trivially_copyable_v<T>); s.append((const char*)&v, sizeof v); }
    void put(const std::string& t) { num(uint64_t(t.size())); s += t; }
    template <class T> void put(const std::vector<T>& v) { static_assert(std::is_trivially_copyable_v<T>); num(uint64_t(v.size())); if (!v.empty()) s.append((const char*)v.data(), v.size() * sizeof(T)); }
    void put(const gsc::Mesh& m) { put(m.verts); put(m.idx); }
    void put(const tex::Image& i) { num(i.w); num(i.h); put(packed(i)); }
};
struct In {
    const std::string& s; size_t at = 0; bool ok = true; bool room(uint64_t n) { ok = ok && n <= s.size() - at; return ok; }
    template <class T> void num(T& v) { if (room(sizeof v)) { memcpy(&v, s.data() + at, sizeof v); at += sizeof v; } }
    uint64_t count(size_t each) { uint64_t n = 0; num(n); if (n > s.size() / each) ok = false; return ok && room(n * each) ? n : 0; }
    void get(std::string& t) { const uint64_t n = count(1); t = s.substr(at, size_t(n)); at += size_t(n); }
    template <class T> void get(std::vector<T>& v) { const uint64_t n = count(sizeof(T)); v.resize(size_t(n)); if (n) memcpy(v.data(), s.data() + at, size_t(n) * sizeof(T)); at += size_t(n) * sizeof(T); }
    void get(gsc::Mesh& m) { get(m.verts); get(m.idx); for (uint32_t i : m.idx) ok = ok && i < m.verts.size(); }
    void get(tex::Image& i) { std::string t; num(i.w); num(i.h); get(t); ok = ok && unpacked(t, i); }
};
inline std::string toBytes(const Work& w) {
    Out o; o.num(uint32_t(w.files.size())); for (auto& f : w.files) { o.put(f.first); o.num(f.second); }
    o.put(w.mesh); o.put(w.whole); o.put(w.picture); o.put(w.back); o.put(w.under); o.put(w.skin); o.num(uint32_t(w.capes.size()));
    for (auto& c : w.capes) { o.put(c.key); o.num(c.tinted); o.num(c.same); o.num(c.material); o.num(c.tint); o.num(c.offset); }
    o.num(uint32_t(w.limbs.size())); for (auto& l : w.limbs) { o.num(l.first); o.put(l.second); } return o.s;
}
inline bool fromBytes(const std::string& s, Work& w) {
    w = {}; In i{s}; uint32_t n = 0; auto many = [&] { n = 0; i.num(n); return n; };
    for (uint32_t k = many(); k && i.ok; k--) { w.files.emplace_back(); i.get(w.files.back().first); i.num(w.files.back().second); }
    i.get(w.mesh); i.get(w.whole); i.get(w.picture); i.get(w.back); i.get(w.under); i.get(w.skin);
    for (uint32_t k = many(); k && i.ok; k--) { w.capes.emplace_back(); auto& c = w.capes.back(); i.get(c.key); i.num(c.tinted); i.num(c.same); i.num(c.material); i.num(c.tint); i.num(c.offset); }
    for (uint32_t k = many(); k && i.ok; k--) { w.limbs.emplace_back(); i.num(w.limbs.back().first); i.get(w.limbs.back().second); }
    return i.ok && i.at == s.size();
}

class Shelf {
    fs::path dir_, models_; std::string all_; bool fresh_; std::set<std::string> used_;
public:
    std::vector<std::string> made;  // what had to be done this time
    // all: what every piece of work depends on. fresh: nothing from before is used.
    Shelf(const fs::path& mod, const std::string& all, bool fresh) : dir_(mod / "finished"), models_(mod / "models"), all_(all), fresh_(fresh) { std::error_code ec; fs::create_directories(dir_, ec); }
    Print print() const { return Print().add(all_); }
    // The work is only kept when `fine` says so, so anything with a problem is tried again the next time.
    template <class Do, class Fine> Work get(const std::string& name, const std::string& print, Do&& work, Fine&& fine) {
        const fs::path at = dir_ / fs::path(std::u8string(name.begin(), name.end())); used_.insert(name); std::error_code ec; Work w;
        if (!fresh_) if (std::string s = load(at); s.size() > print.size() && !s.compare(0, print.size(), print) && fromBytes(s.erase(0, print.size()), w)) {
            bool there = true; for (auto& f : w.files) { const auto n = fs::file_size(models_ / f.first, ec); there = there && !ec && n == f.second; } if (there) return w;
        }
        fs::remove(at, ec); made.push_back(name);  // first, so nothing half finished is ever taken for this
        w = work(); if (fine()) sm::writeFile(at, print + toBytes(w)); return w;
    }
    void tidy() {  // what is left from things that no longer exist
        std::error_code ec; std::vector<fs::path> gone; for (fs::directory_iterator it(dir_, ec), end; !ec && it != end; it.increment(ec)) { const auto n = it->path().filename().u8string(); if (!used_.count(std::string(n.begin(), n.end()))) gone.push_back(it->path()); }
        for (auto& p : gone) fs::remove(p, ec);
    }
};
}  // namespace finished
