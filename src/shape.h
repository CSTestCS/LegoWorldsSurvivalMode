// Reads any of the game's models (.GSC and .GHG) for the previews: hats, hair, skinned pieces, weapons, tools.
//
// A model is a list of mesh parts, groups that say which parts are drawn with which material, and named objects that point
// at one group per level of detail. The last group of an object is the one seen up close.
#pragma once
#include <set>
#include "gsc.h"

namespace shape {
using gsc::Bad; using gsc::Bytes;
struct Piece { gsc::Mesh mesh; int texture = -1; bool glass = false; };  // texture: index into gsc::Textures::list

class File {
    const Bytes& d_;
    struct Buf { size_t at = 0, count = 0; gsc::Stream s; bool index = false, little = true; };
    struct Part { std::vector<uint32_t> vb; uint32_t ib = 0, first = 0, count = 0, base = 0; bool bones = false; };
    struct Item { int material; size_t part; };
    struct Object { std::string name; float m[16]; size_t first, levels; };
    std::map<uint32_t, Buf> bufs_; std::vector<Part> parts_; std::vector<std::vector<Item>> groups_; std::vector<Object> objects_; std::vector<std::pair<size_t, size_t>> materials_;
    uint16_t u16(size_t p) const { if (p + 2 > d_.size()) throw Bad("model file is cut short"); return uint16_t(d_[p] << 8 | d_[p + 1]); }
    uint32_t u32(size_t p) const { if (p > d_.size() || p + 4 > d_.size()) throw Bad("model file is cut short"); return uint32_t(d_[p]) << 24 | d_[p + 1] << 16 | d_[p + 2] << 8 | d_[p + 3]; }
    float f32(size_t p) const { uint32_t v = u32(p); float f; memcpy(&f, &v, 4); return f; }
    size_t find(const char* tag, size_t n, size_t from) const { auto it = std::search(d_.begin() + long(std::min(from, d_.size())), d_.end(), (const uint8_t*)tag, (const uint8_t*)tag + n); return size_t(it - d_.begin()); }

    size_t readMesh(size_t p) {
        if (u32(p) != 0xaf) throw Bad("unknown mesh version");
        uint32_t n = u32(p + 4), id = 2; p += 8; if (!n || n > 4096) throw Bad("unexpected mesh");
        for (uint32_t i = 0; i < n; i++) {  // buffers are numbered as they appear, and later parts refer back by number
            Part a; uint32_t k = u32(p + 4); p += 8; id += 2; if (k > 8) throw Bad("unexpected mesh");
            for (uint32_t j = 0; j < k; j++) {
                uint32_t t = u32(p);
                if (t & 0xC0000000) { a.vb.push_back(t & 0xFFFFFF); p += 8; }
                else {
                    Buf b; b.little = u32(p + 4) & 0x100; b.count = u32(p + 8); uint32_t c = u32(p + 20); if (memcmp(&d_[p + 12], "DXTV", 4) || c > 16) throw Bad("unexpected vertex data");
                    p += 24; u32(p + c * 3 + 2);
                    for (uint32_t q = 0; q < c; q++, p += 3) { gsc::Attr x{d_[p], d_[p + 1], d_[p + 2]}; b.s.attrs.push_back(x); b.s.stride = std::max(b.s.stride, x.offset + gsc::typeSize(x.type)); }
                    p += 6; b.at = p; p += size_t(b.s.stride) * b.count; u32(p); a.vb.push_back(++id); bufs_[id] = b;
                }
                p += 4;
            }
            p += 4; uint32_t t = u32(p);
            if (t & 0xC0000000) { a.ib = t & 0xFFFFFF; p += 8; }
            else { Buf b; b.little = u32(p + 4) & 0x100; b.count = u32(p + 8); if (u32(p + 12) != 2) throw Bad("unexpected index data"); b.index = true; b.at = p + 16; p += 16 + b.count * 2; u32(p); a.ib = ++id; bufs_[id] = b; }
            a.first = u32(p); a.count = u32(p + 4); a.base = u32(p + 8); uint32_t c = u32(p + 22); if (c > 256 || p + 70 + c > d_.size()) throw Bad("unexpected mesh");
            if (c) { id++; a.bones = true; }
            p += 70 + c; parts_.push_back(a);
        }
        return p;
    }
    void readObjects(size_t from) {
        size_t p = find("PSID", 4, from); if (p >= d_.size()) throw Bad("no objects"); p += 12;
        uint32_t n = u32(p); p += 4; if (n > 20000) throw Bad("unexpected objects");
        for (uint32_t i = 0; i < n; i++) { std::vector<Item> g; uint32_t c = u16(p); p += 2; for (uint32_t j = 0; j < c; j++, p += 15) { size_t part = u16(p + 8); if (part >= parts_.size()) throw Bad("unexpected objects"); g.push_back({u16(p), part}); u32(p + 11); } groups_.push_back(g); }
        p += 4; n = u32(p); p += 4; if (n > 20000) throw Bad("unexpected objects");
        for (uint32_t i = 0; i < n; i++) {
            Object o; size_t l = u16(p); p += 2; if (p + l > d_.size() || l > 512) throw Bad("unexpected objects"); o.name.assign(d_.begin() + long(p), d_.begin() + long(p + l)); o.name.resize(std::min(o.name.find('\0'), o.name.size())); p += l;
            for (int k = 0; k < 16; k++) o.m[k] = f32(p + size_t(k) * 4);
            p += 112; o.first = u32(p); uint32_t lods = u32(p + 12); if (lods > 16) throw Bad("unexpected objects"); o.levels = std::max(1u, lods); p += 16 + lods * 4 + 12; if (o.first < groups_.size()) objects_.push_back(o);
        }
    }
    // A material has a name; copies of it for skinned or see-through drawing follow as "<name>:...VARIANT...". Parts number the
    // materials without those copies.
    void readMaterials(size_t from) {
        size_t start = find("LTMU", 4, from), end = std::min(find("PSID", 4, start), d_.size()); static const char mark[] = "\x3f\x80\0\0"; std::vector<size_t> at;
        for (size_t p = start; (p = find(mark, 4, p)) + 12 < end; p++) {
            if (d_[p + 8] != 1 || d_[p + 9] || p + 12 < start + 1137) continue;
            size_t l = u16(p + 10), q = p + 12; if (l < 2 || l > 200 || q + l > end || d_[q + l - 1]) continue;
            std::string name(d_.begin() + long(q), d_.begin() + long(q + l - 1)); if (std::any_of(name.begin(), name.end(), [](char c) { return uint8_t(c) < 32 || uint8_t(c) > 126; })) continue;
            if (name.find("VARIANT") == name.npos) at.push_back(q - 1137);
        }
        for (size_t i = 0; i < at.size(); i++) materials_.push_back({at[i], i + 1 < at.size() ? at[i + 1] : end});
    }
    size_t triangles(const std::vector<Item>& g) const { size_t t = 0; for (auto& i : g) t += parts_[i.part].count / 3; return t; }
    gsc::Mesh mesh(const Part& a, const float* m) const {
        auto ib = bufs_.find(a.ib); if (ib == bufs_.end() || !ib->second.index || size_t(a.first) + a.count > ib->second.count || a.count > 3000000) throw Bad("unexpected mesh");
        gsc::Mesh out; std::map<uint32_t, uint32_t> seen; bool placed = false;
        for (uint32_t i = 0; i < a.count / 3 * 3; i++) {
            const uint8_t* q = &d_[ib->second.at + size_t(a.first + i) * 2]; uint32_t v = a.base + (ib->second.little ? uint32_t(q[0] | q[1] << 8) : uint32_t(q[0] << 8 | q[1]));
            auto f = seen.emplace(v, uint32_t(out.verts.size())); out.idx.push_back(f.first->second); if (!f.second) continue;
            gsc::Vert o;
            for (uint32_t vb : a.vb) {
                auto it = bufs_.find(vb); if (it == bufs_.end() || it->second.index) throw Bad("unexpected mesh");
                const Buf& b = it->second; if (v >= b.count) { if (b.count == 0) continue; throw Bad("unexpected mesh"); }
                const uint8_t* e = &d_[b.at + size_t(v) * size_t(b.s.stride)];
                bool uv = false;
                for (const gsc::Attr& x : b.s.attrs) {
                    const uint8_t* r = e + x.offset;
                    auto num = [&](int k) { if (x.type == 6 || x.type == 5) return gsc::fromHalf(b.little ? uint16_t(r[k * 2] | r[k * 2 + 1] << 8) : uint16_t(r[k * 2] << 8 | r[k * 2 + 1])); uint32_t w = 0; for (int s = 0; s < 4; s++) w |= uint32_t(r[k * 4 + s]) << (b.little ? 8 * s : 24 - 8 * s); float g; memcpy(&g, &w, 4); return std::isfinite(g) ? g : 0.f; };
                    if (x.use == 0 && (x.type == 3 || x.type == 4 || x.type == 6)) { o.p = {num(0), num(1), num(2)}; placed = true; }
                    else if (x.use == 1) { if (gsc::typeSize(x.type) == 4) o.n = {r[0] / 127.5f - 1, r[1] / 127.5f - 1, r[2] / 127.5f - 1}; else if (x.type != 2) o.n = {num(0), num(1), num(2)}; }
                    else if (x.use == 2 && gsc::typeSize(x.type) == 4) { for (int k = 0; k < 4; k++) o.c[k] = r[k]; }
                    else if (x.use == 5 && !uv) { uv = true; o.u = num(0); o.v = num(1); }
                }
            }
            if (m) { gsc::V3 p = o.p, n = o.n; o.p = {p.x * m[0] + p.y * m[4] + p.z * m[8] + m[12], p.x * m[1] + p.y * m[5] + p.z * m[9] + m[13], p.x * m[2] + p.y * m[6] + p.z * m[10] + m[14]}; o.n = {n.x * m[0] + n.y * m[4] + n.z * m[8], n.x * m[1] + n.y * m[5] + n.z * m[9], n.x * m[2] + n.y * m[6] + n.z * m[10]}; }
            out.verts.push_back(o);
        }
        if (!placed && a.count) throw Bad("unexpected vertex layout");
        return out;
    }
    static std::string upper(std::string s) { for (char& c : s) c = c >= 'a' && c <= 'z' ? char(c - 32) : c; return s; }
public:
    explicit File(const Bytes& d) : d_(d) {
        size_t at = find("HSEM", 4, 0); if (at >= d.size()) throw Bad("no mesh in this model");
        size_t end = readMesh(at + 4);
        try { readObjects(end); } catch (Bad&) { groups_.clear(); objects_.clear(); }  // an unusual file: the most detailed part is used instead
        readMaterials(end);
    }
    gsc::Mesh meshOf(size_t part) const { return mesh(parts_.at(part), nullptr); }
    std::vector<std::string> objects() const { std::vector<std::string> v; for (auto& o : objects_) v.push_back(o.name); return v; }

    // Every mesh part drawn for an object, near and far.
    std::vector<size_t> partsOf(const std::string& object) const { std::set<size_t> v; for (auto& o : objects_) if (upper(o.name) == upper(object)) for (size_t k = 0; k < o.levels && o.first + k < groups_.size(); k++) for (auto& i : groups_[o.first + k]) v.insert(i.part); return {v.begin(), v.end()}; }
    // How the game draws one of them. plain: from one buffer, without bones.
    struct Raw { uint32_t first, count, base; gsc::Stream layout; bool plain; };
    Raw raw(size_t part) const { const Part& a = parts_.at(part); auto b = a.vb.empty() ? bufs_.end() : bufs_.find(a.vb[0]); Raw r{a.first, a.count, a.base, {}, false}; if (b != bufs_.end() && !b->second.index) { r.layout = b->second.s; r.plain = a.vb.size() == 1 && !a.bones; } return r; }
    // Everything that is drawn, by object, from near to far: one entry for each mesh part of each level.
    struct Used { std::string object; size_t group, material, part; };
    std::vector<Used> uses() const { std::vector<Used> v; std::set<size_t> seen; for (auto& o : objects_) for (size_t k = 0; k < o.levels && o.first + k < groups_.size(); k++) if (seen.insert(o.first + k).second) for (auto& i : groups_[o.first + k]) v.push_back({upper(o.name), o.first + k, size_t(i.material), i.part}); return v; }
    // The model as seen up close. object picks one of several in the file; when it isn't there, or empty, everything is taken.
    std::vector<Piece> pieces(const std::string& object = "", const gsc::Textures* tex = nullptr) const {
        std::map<std::string, std::pair<const Object*, size_t>> best; bool named = false; for (auto& o : objects_) named = named || (!object.empty() && upper(o.name) == upper(object));
        for (int pass = 0; pass < 2 && best.empty(); pass++) for (auto& o : objects_) {  // skinned models repeat an object's name for its lower levels of detail
            std::string n = upper(o.name); if (named ? n != upper(object) : !pass && (n.find("BREAKUP") != n.npos || n.find("SKELETON") != n.npos || n.find("SHADOW") != n.npos || n.find("COLLISION") != n.npos)) continue;
            for (size_t k = 0; k < o.levels && o.first + k < groups_.size(); k++) { auto it = best.find(n); if (it == best.end() || triangles(groups_[o.first + k]) >= triangles(groups_[it->second.second])) best[n] = {&o, o.first + k}; }
        }
        std::vector<Piece> out;
        auto put = [&](const Part& a, int material, const float* m, bool glass) { if (a.count < 3) return; Piece p; p.mesh = mesh(a, m); if (material >= 0 && tex) p.texture = textureOf(size_t(material), *tex); p.glass = glass; if (!p.mesh.idx.empty()) out.push_back(std::move(p)); };
        for (auto& b : best) {
            const float* m = b.second.first->m; float size = 0; bool plain = true; for (int k = 0; k < 16; k++) { if (!std::isfinite(m[k]) || std::fabs(m[k]) > 1000) { size = 0; plain = true; break; } if (k < 12) size += std::fabs(m[k]); plain = plain && std::fabs(m[k] - (k % 5 ? 0.f : 1.f)) < 1e-6f; }
            for (auto& i : groups_[b.second.second]) put(parts_[i.part], i.material, plain || size < .01f ? nullptr : m, b.first.find("VISOR") != std::string::npos || b.first.find("GLASS") != std::string::npos);
        }
        if (out.empty()) { const Part* a = nullptr; for (auto& q : parts_) if (!a || q.count > a->count) a = &q; if (a) put(*a, 0, nullptr, false); }
        if (out.empty()) throw Bad("this model is empty");
        return out;
    }
    // The first real color picture a material uses; -1 for a material without one.
    int textureOf(size_t material, const gsc::Textures& t) const {
        if (material >= materials_.size()) { int only = -1; for (size_t i = 0; i < t.list.size(); i++) if (t.list[i].color()) { if (only >= 0) return -1; only = int(i); } return only; }
        auto a = d_.begin() + long(materials_[material].first), b = d_.begin() + long(materials_[material].second); int best = -1; auto first = b;
        for (size_t i = 0; i < t.list.size(); i++) if (t.list[i].color()) { auto id = t.d.begin() + long(t.list[i].id); auto it = std::search(a, b, id, id + 16); if (it < first) { first = it; best = int(i); } }
        return best;
    }
};
}  // namespace shape
