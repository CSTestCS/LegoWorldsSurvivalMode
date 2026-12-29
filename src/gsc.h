// The game's .GSC models. New ones are made from one of the player's own files: the mesh and its bounds are replaced and
// everything else (material, shaders, display lists) is kept.
#pragma once
#include <cmath>
#include <map>
#include <string>
#include "tex.h"

namespace gsc {
typedef std::vector<uint8_t> Bytes;
struct V3 { float x = 0, y = 0, z = 0; };
struct Vert { V3 p, n; float u = 0, v = 0; uint8_t c[4] = {255, 255, 255, 255}; };
struct Mesh { std::vector<Vert> verts; std::vector<uint32_t> idx; };  // game space: characters face -Z, v runs downwards
struct Attr { uint8_t use, type, offset; };                          // use 0 position, 1 normal, 2 color, 3 tangent, 5 uv
struct Stream { std::vector<Attr> attrs; int stride = 0; };
struct Bad : std::runtime_error { using std::runtime_error::runtime_error; };

inline uint16_t toHalf(float f) {
    uint32_t b; memcpy(&b, &f, 4); uint32_t s = b >> 16 & 0x8000; int e = int(b >> 23 & 255) - 112; uint32_t m = b & 0x7fffff;
    if (e >= 31) return uint16_t(s | 0x7bff);
    if (e <= 0) { if (e < -10) return uint16_t(s); m |= 0x800000; int r = 14 - e; return uint16_t(s | ((m + (1u << (r - 1))) >> r)); }
    return uint16_t((s | uint32_t(e) << 10 | m >> 13) + (m >> 12 & 1));
}
inline float fromHalf(uint16_t h) {
    int e = h >> 10 & 31; float m = float(h & 1023), v = e ? std::ldexp(1024 + m, e - 25) : std::ldexp(m, -24); return h & 0x8000 ? -v : v;
}
inline int typeSize(int t) { switch (t) { case 2: case 6: return 8; case 3: return 12; case 4: return 16; case 5: case 7: case 8: case 9: return 4; } throw Bad("unknown vertex type"); }

// Vertex data for one stream, in the same layout the template uses.
inline Bytes packStream(const Mesh& m, const Stream& s) {
    Bytes o(m.verts.size() * s.stride, 0);
    for (size_t i = 0; i < m.verts.size(); i++) for (const Attr& a : s.attrs) {
        uint8_t* q = &o[i * s.stride + a.offset]; const Vert& v = m.verts[i];
        auto h = [&](int k, float f) { uint16_t x = toHalf(f); q[k * 2] = uint8_t(x); q[k * 2 + 1] = uint8_t(x >> 8); };
        auto f4 = [&](int k, float f) { memcpy(q + 4 * k, &f, 4); };
        auto snorm = [&](V3 n) { float c[3] = {n.x, n.y, n.z}; for (int k = 0; k < 3; k++) q[k] = uint8_t(std::clamp(std::lround((c[k] + 1) * 127.5f), 0L, 255L)); q[3] = 255; };
        if (a.use == 0) { if (a.type == 6) { h(0, v.p.x); h(1, v.p.y); h(2, v.p.z); h(3, 1); } else if (a.type == 3 || a.type == 4) { f4(0, v.p.x); f4(1, v.p.y); f4(2, v.p.z); if (a.type == 4) f4(3, 1); } else throw Bad("position type"); }
        else if (a.use == 1) { if (typeSize(a.type) != 4) throw Bad("normal type"); snorm(v.n); }
        else if (a.use == 2 && typeSize(a.type) == 4) memset(q, 255, 4);
        else if (a.use == 3 && typeSize(a.type) == 4) { V3 t = std::abs(v.n.y) < .99f ? V3{-v.n.z, 0, v.n.x} : V3{1, 0, 0}; float l = std::sqrt(t.x * t.x + t.z * t.z); snorm({t.x / l, 0, t.z / l}); }
        else if (a.use == 5) { if (a.type == 5 || a.type == 6) { h(0, v.u); h(1, v.v); if (a.type == 6) { h(2, v.u); h(3, v.v); } } else if (a.type == 2 || a.type == 4) { f4(0, v.u); f4(1, v.v); if (a.type == 4) { f4(2, v.u); f4(3, v.v); } } else throw Bad("uv type"); }
    }
    return o;
}

class Model {
    Bytes d_;
    struct Buf { size_t at = 0, end = 0, count = 0; bool ref = false, little = true; Stream s; };
    struct Part { size_t at = 0, ibAt = 0, ibEnd = 0, tail = 0; std::vector<Buf> vb; Buf ib; };
    std::vector<Part> parts_; size_t sizeAt_ = 0;  // sizeAt_: where the file says how long the model is. The game reads that much and no more.
    uint32_t u32(size_t p) const { if (p + 4 > d_.size()) throw Bad("model file is cut short"); return uint32_t(d_[p]) << 24 | d_[p + 1] << 16 | d_[p + 2] << 8 | d_[p + 3]; }
    float f32(size_t p) const { uint32_t v = u32(p); float f; memcpy(&f, &v, 4); return f; }
    static void be(Bytes& o, uint32_t v) { for (int i = 3; i >= 0; i--) o.push_back(uint8_t(v >> (8 * i))); }
    static void put(uint8_t* p, float f) { uint32_t v; memcpy(&v, &f, 4); for (int i = 0; i < 4; i++) p[i] = uint8_t(v >> (8 * (3 - i))); }
public:
    std::vector<Stream> streams;  // of the first part
    explicit Model(Bytes b) : d_(std::move(b)) {
        static const char tag[] = "HSEM"; auto it = std::search(d_.begin(), d_.end(), tag, tag + 4);
        if (it == d_.end()) throw Bad("no mesh in this model");
        sizeAt_ = size_t(u32(0)) + 4; if (sizeAt_ > size_t(it - d_.begin()) || sizeAt_ + 4 + u32(sizeAt_) > d_.size()) throw Bad("unexpected model file");
        size_t p = size_t(it - d_.begin()) + 4; if (u32(p) != 0xaf) throw Bad("unknown mesh version");
        uint32_t n = u32(p + 4); p += 8; if (!n || n > 512) throw Bad("unexpected mesh");
        for (uint32_t i = 0; i < n; i++) {
            Part a; a.at = p; uint32_t k = u32(p + 4); p += 8; if (!k || k > 8) throw Bad("unexpected mesh");
            for (uint32_t j = 0; j < k; j++) {
                Buf v; v.at = p; uint32_t t = u32(p);
                if (t & 0xC0000000) { v.ref = true; p += 8; }
                else {
                    v.little = u32(p + 4) & 0x100; v.count = u32(p + 8); p += 12;
                    if (p + 4 > d_.size() || memcmp(&d_[p], "DXTV", 4) || u32(p + 4) != 0xa9) throw Bad("unexpected vertex data");
                    uint32_t c = u32(p + 8); p += 12; if (c > 16) throw Bad("unexpected vertex data"); Stream s; u32(p + c * 3 + 2);
                    for (uint32_t q = 0; q < c; q++) { Attr x{d_[p], d_[p + 1], d_[p + 2]}; p += 3; s.attrs.push_back(x); s.stride = std::max(s.stride, x.offset + typeSize(x.type)); }
                    p += 6; v.at = p; p += size_t(s.stride) * v.count; v.s = s; if (!i) streams.push_back(s);
                }
                v.end = p; p += 4; a.vb.push_back(v);
            }
            p += 4; a.ibAt = p; uint32_t t = u32(p);
            if (t & 0xC0000000) { a.ib.ref = true; p += 8; }
            else { a.ib.little = u32(p + 4) & 0x100; a.ib.count = u32(p + 8); if (u32(p + 12) != 2) throw Bad("unexpected index data"); p += 16; a.ib.at = p; p += size_t(a.ib.count) * 2; }
            a.ibEnd = p; a.tail = p; p += 70; u32(p); parts_.push_back(a);
        }
        if (p > sizeAt_ + 4 + u32(sizeAt_)) throw Bad("this model ends in the middle of its mesh");
        if (streams.empty() || streams[0].attrs.empty() || streams[0].attrs[0].use != 0) throw Bad("unexpected vertex layout");
    }
    size_t partCount() const { return parts_.size(); }
    // The name a character file uses to pick this model: the first real entry in the file's name table.
    std::string objectName() const {
        static const char tag[] = "LBTN", first[] = "default_string"; auto it = std::search(d_.begin(), d_.end(), tag, tag + 4);
        it = std::search(it, d_.end(), first, first + 15); std::string s;
        for (it += it == d_.end() ? 0 : 15; it != d_.end() && *it && s.size() < 64; ++it) s += char(*it);
        if (s.empty()) throw Bad("this model has no name");
        return s;
    }

    // The mesh drawn up close. Used for previews.
    Mesh firstMesh() const {
        const Part& a = parts_[0]; Mesh m; uint32_t fi = u32(a.tail), ni = u32(a.tail + 4), fv = u32(a.tail + 8);
        if (a.ib.ref || size_t(fi) + ni > a.ib.count) throw Bad("unexpected mesh");
        m.verts.resize(a.vb[0].count);
        for (size_t s = 0; s < a.vb.size(); s++) {
            const Buf& b = a.vb[s]; if (b.ref || b.count != m.verts.size()) throw Bad("unexpected mesh");
            for (const Attr& x : streams[s].attrs) for (size_t i = 0; i < b.count; i++) {
                const uint8_t* q = &d_[b.at + i * streams[s].stride + x.offset]; Vert& v = m.verts[i];
                auto h = [&](int k) { return fromHalf(b.little ? uint16_t(q[k * 2] | q[k * 2 + 1] << 8) : uint16_t(q[k * 2] << 8 | q[k * 2 + 1])); };
                if (x.use == 0 && x.type == 6) v.p = {h(0), h(1), h(2)};
                else if (x.use == 1 && typeSize(x.type) == 4) v.n = {q[0] / 127.5f - 1, q[1] / 127.5f - 1, q[2] / 127.5f - 1};
                else if (x.use == 5 && (x.type == 5 || x.type == 6)) { v.u = h(0); v.v = h(1); }
            }
        }
        for (uint32_t i = 0; i < ni; i++) {
            const uint8_t* q = &d_[a.ib.at + size_t(fi + i) * 2]; uint32_t x = fv + (a.ib.little ? uint32_t(q[0] | q[1] << 8) : uint32_t(q[0] << 8 | q[1]));
            if (x >= m.verts.size()) throw Bad("unexpected mesh");
            m.idx.push_back(x);
        }
        return m;
    }

    Bytes withMesh(const Mesh& m) const {
        if (m.verts.empty() || m.verts.size() > 65535 || m.idx.size() < 3) throw Bad("This model is too detailed for the game. Reduce it to fewer than 65,000 vertices.");
        V3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
        for (auto& v : m.verts) { lo = {std::min(lo.x, v.p.x), std::min(lo.y, v.p.y), std::min(lo.z, v.p.z)}; hi = {std::max(hi.x, v.p.x), std::max(hi.y, v.p.y), std::max(hi.z, v.p.z)}; }
        float c[3] = {(lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2}, e[3] = {(hi.x - lo.x) / 2, (hi.y - lo.y) / 2, (hi.z - lo.z) / 2};
        float r = std::sqrt(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]);
        Bytes o(d_.begin(), d_.begin() + long(parts_[0].at)); size_t from = parts_[0].at;
        auto copyTo = [&](size_t to) { o.insert(o.end(), d_.begin() + long(from), d_.begin() + long(to)); from = to; };
        auto patchTail = [&](size_t at, uint32_t v) { for (int i = 0; i < 4; i++) o[at + i] = uint8_t(v >> (8 * (3 - i))); };
        for (const Part& a : parts_) {
            for (const Buf& b : a.vb) {
                if (b.ref) continue;
                size_t head = 12 + 12 + b.s.attrs.size() * 3 + 6;
                copyTo(b.at - head); size_t w = o.size(); copyTo(b.at);
                patchTail(w + 4, u32(b.at - head + 4) | 0x100); patchTail(w + 8, uint32_t(m.verts.size()));
                Bytes v = packStream(m, b.s); o.insert(o.end(), v.begin(), v.end()); from = b.end;
            }
            if (!a.ib.ref) {
                copyTo(a.ibAt); be(o, 1); be(o, u32(a.ibAt + 4) | 0x100); be(o, uint32_t(m.idx.size())); be(o, 2);
                for (uint32_t i : m.idx) { o.push_back(uint8_t(i)); o.push_back(uint8_t(i >> 8)); }
                from = a.ibEnd;
            }
            copyTo(a.tail); size_t w = o.size(); copyTo(a.tail + 70);
            patchTail(w, 0); patchTail(w + 4, uint32_t(m.idx.size())); patchTail(w + 8, 0); patchTail(w + 14, uint32_t(m.verts.size()));
            for (int k = 0; k < 3; k++) { put(&o[w + 34 + 4 * k], c[k]); put(&o[w + 50 + 4 * k], e[k]); }
        }
        // The same bounds are repeated in the object list further on.
        size_t t = parts_[0].tail; float oc[3], oe[3]; for (int k = 0; k < 3; k++) { oc[k] = f32(t + 34 + 4 * k); oe[k] = f32(t + 50 + 4 * k); }
        float oldR = std::sqrt(oe[0] * oe[0] + oe[1] * oe[1] + oe[2] * oe[2]);
        size_t shift = o.size(); copyTo(d_.size()); size_t base = from - (o.size() - shift);
        auto near_ = [&](float a, float b) { return std::abs(a - b) <= 2e-4f * oldR; };
        if (oldR > 1e-5f) for (size_t p = base; p + 16 <= d_.size(); p++) {
            float v[4]; for (int k = 0; k < 4; k++) v[k] = f32(p + 4 * k);
            auto is = [&](float a, float b, float g) { return near_(v[0], a) && near_(v[1], b) && near_(v[2], g); };
            const float *n = nullptr; float mn[3] = {lo.x, lo.y, lo.z}, mx[3] = {hi.x, hi.y, hi.z}; bool tail = false;
            if (is(oc[0] - oe[0], oc[1] - oe[1], oc[2] - oe[2])) n = mn;
            else if (is(oc[0] + oe[0], oc[1] + oe[1], oc[2] + oe[2])) n = mx;
            else if (is(oe[0], oe[1], oe[2])) { n = e; tail = near_(v[3], oldR); }
            else if (is(oc[0], oc[1], oc[2]) && near_(v[3], oldR)) { n = c; tail = true; }
            else if (is(oc[0], oc[1], oc[2]) && !memcmp(&d_[p - 8], "ROTV\0\0\0\1", 8) && p + 36 <= d_.size() && near_(f32(p + 24), oe[0]) && near_(f32(p + 28), oe[1]) && near_(f32(p + 32), oe[2])) n = c;  // with how far away it is drawn
            if (!n) continue;
            for (int k = 0; k < 3; k++) put(&o[shift + (p - base) + 4 * k], n[k]);
            if (tail) put(&o[shift + (p - base) + 12], r);
            p += 11;
        }
        patchTail(sizeAt_, uint32_t(u32(sizeAt_) + o.size() - d_.size()));
        return o;
    }
};

struct Textures {  // an .NXG_TEXTURES file
    Bytes d; struct Tex {
        size_t id, dds; tex::Dds info; bool shared; std::string name; int kind;  // kind 0: a color picture, 1: bumps, 12: shine
        bool color() const { if (shared || kind) return false; for (const char* k : {"_brdf.", "_glow.", "_normal.", "_norm.", "_nrm.", "_spec.", "_ao.", "/alpha.", "\\alpha."}) if (name.find(k) != name.npos) return false; return true; }
    }; std::vector<Tex> list;
    explicit Textures(Bytes b) : d(std::move(b)) {
        auto u32 = [&](size_t p) { if (p + 4 > d.size()) throw Bad("texture file is cut short"); return uint32_t(d[p]) << 24 | d[p + 1] << 16 | d[p + 2] << 8 | d[p + 3]; };
        static const char tag[] = ".CC4TSXT", rot[] = "ROTV"; auto it = std::search(d.begin(), d.end(), tag, tag + 8);
        it = std::search(it, d.end(), rot, rot + 4); if (it == d.end()) throw Bad("unexpected texture file");
        size_t p = size_t(it - d.begin()) + 4; uint32_t n = u32(p); p += 4; if (!n || n > 1024) throw Bad("unexpected texture file");
        for (uint32_t i = 0; i < n; i++) {
            u32(p + 24); size_t len = size_t(d[p + 19]) << 8 | d[p + 20]; if (p + 30 + len > d.size()) throw Bad("texture file is cut short");
            std::string name(d.begin() + long(p + 21), d.begin() + long(p + 21 + len)); for (char& c : name) c = char(tolower(c));
            list.push_back({p, 0, {}, name.find("forced") != name.npos, name, d[p + 21 + len]}); p += 21 + len + 9;
        }
        for (Tex& t : list) { t.dds = p; if (p >= d.size() || !tex::describe(d.data() + p, d.size() - p, t.info)) { list.resize(size_t(&t - list.data())); break; } p += t.info.size; }
    }
    int main() const { for (size_t i = 0; i < list.size(); i++) if (list[i].color()) return int(i); for (size_t i = 0; i < list.size(); i++) if (!list[i].shared) return int(i); throw Bad("this model has no texture of its own"); }
    // Swaps the model's own texture and gives it a new ID: the game keeps textures by ID, so two models must not share one.
    Bytes withTexture(const Bytes& dds, const uint8_t id[16], Bytes& model) const {
        const Tex& t = list[size_t(main())]; Bytes o = d; Bytes old(d.begin() + long(t.id), d.begin() + long(t.id) + 16);
        for (Bytes* f : {&o, &model}) for (auto it = f->begin(); (it = std::search(it, f->end(), old.begin(), old.end())) != f->end(); it += 16) std::copy(id, id + 16, it);
        o.erase(o.begin() + long(t.dds), o.begin() + long(t.dds + t.info.size)); o.insert(o.begin() + long(t.dds), dds.begin(), dds.end());
        return o;
    }
};
}  // namespace gsc
