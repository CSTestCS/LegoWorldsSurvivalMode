// The game's own minifigure body, read from the player's files (SUPER_MINIFIG_DX11.GHG) for the previews.
//
// The file holds the body at several levels of detail, plus skeletons, shadows and pieces that fly off. Each piece lists the
// bones that move it, which tells what it is.
#pragma once
#include <set>
#include "gsc.h"

namespace body {
struct Piece { const char* pool; gsc::Mesh mesh; };  // pool: the customizer's name for that part of the body. Game space.

inline std::vector<Piece> read(const gsc::Bytes& d) {
    using gsc::Bad; auto u32 = [&](size_t p) { if (p + 4 > d.size()) throw Bad("body file is cut short"); return uint32_t(d[p]) << 24 | d[p + 1] << 16 | d[p + 2] << 8 | d[p + 3]; };
    // Bones, in order: a name, two transforms' worth of numbers, a parent and flags.
    std::vector<std::string> bones; { static const char first[] = "\0\x0a" "Character"; auto it = std::search(d.begin(), d.end(), first, first + 12); if (it == d.end() || it - d.begin() < 8) throw Bad("the body has no bones"); size_t p = size_t(it - d.begin()); uint32_t n = u32(p - 4); if (n > 256) throw Bad("unexpected bones"); for (uint32_t i = 0; i < n; i++) { u32(p); size_t l = size_t(d[p]) << 8 | d[p + 1]; if (!l || p + 2 + l > d.size()) throw Bad("unexpected bones"); bones.emplace_back(d.begin() + long(p + 2), d.begin() + long(p + 1 + l)); p += 2 + l + 78; } }
    struct Buf { size_t at, count; gsc::Stream s; bool index; }; std::map<uint32_t, Buf> bufs;
    struct Part { uint32_t vb, ib, first, count, base; std::vector<uint8_t> bones; }; std::vector<Part> parts;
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
        if (c) id++;
        std::sort(a.bones.begin(), a.bones.end()); p += 70 + c; parts.push_back(a);
    }
    auto use = [&](const Buf& b, int u) { for (auto& x : b.s.attrs) if (x.use == u) return &x; return (const gsc::Attr*)nullptr; };
    auto mesh = [&](const Part& a, const Buf& b) {
        const Buf& ib = bufs.at(a.ib); if (!ib.index || size_t(a.first) + a.count > ib.count) throw Bad("unexpected mesh");
        gsc::Mesh m; std::map<uint32_t, uint32_t> seen; auto *po = use(b, 0), *no = use(b, 1), *uo = use(b, 5); if (!po || po->type != 6 || !no || !uo) throw Bad("unexpected vertex layout");
        for (uint32_t i = 0; i < a.count; i++) {
            const uint8_t* q = &d[ib.at + size_t(a.first + i) * 2]; uint32_t v = a.base + uint32_t(q[0] | q[1] << 8); if (v >= b.count) throw Bad("unexpected mesh");
            auto f = seen.emplace(v, uint32_t(m.verts.size())); m.idx.push_back(f.first->second); if (!f.second) continue;
            const uint8_t* e = &d[b.at + size_t(v) * b.s.stride]; auto h = [&](const gsc::Attr* x, int k) { return gsc::fromHalf(uint16_t(e[x->offset + k * 2] | e[x->offset + k * 2 + 1] << 8)); };
            m.verts.push_back({{h(po, 0), h(po, 1), h(po, 2)}, {e[no->offset] / 127.5f - 1, e[no->offset + 1] / 127.5f - 1, e[no->offset + 2] / 127.5f - 1}, h(uo, 0), h(uo, 1)});
        }
        return m;
    };
    std::vector<Piece> out; std::set<std::string> have; std::set<std::vector<uint32_t>> met; bool hips = false;
    for (auto& a : parts) {
        auto f = bufs.find(a.vb); if (f == bufs.end() || f->second.index) throw Bad("unexpected mesh"); const Buf& b = f->second;
        if (!a.bones.empty()) { std::vector<uint32_t> key{a.vb, a.count}; key.insert(key.end(), a.bones.begin(), a.bones.end()); if (!met.insert(key).second) break; }  // the shadow shapes repeat: the next level of detail starts
        if (!use(b, 5) || !use(b, 7)) continue;  // a shadow or a skeleton
        std::set<std::string> on; for (uint8_t x : a.bones) if (x < bones.size()) on.insert(bones[x]);
        const char* pool = on.count("LeftArm") ? "Left Arm" : on.count("RightArm") ? "Right Arm" : on.count("LeftHand") ? "Left Hand" : on.count("RightHand") ? "Right Hand" : on.count("LeftUpLeg") ? "Left Leg" : on.count("RightUpLeg") ? "Right Leg" : on.count("Head") ? "Head Front" : on.count("Spine2") ? "Body Front" : a.bones.empty() && !hips ? "Hips" : nullptr;
        if (!pool) continue;
        gsc::Mesh m = mesh(a, b); if (m.verts.empty()) continue;
        if (!strcmp(pool, "Hips")) { hips = true; for (auto& v : m.verts) v.p.y += .1131f; }  // measured from the hip bone
        float z = 0; for (auto& v : m.verts) z += v.p.z / float(m.verts.size());
        if (z > .012f && on.count("Head")) pool = "Head Back";
        if (z > .012f && on.count("Spine2")) pool = "Body Back";
        have.insert(pool); out.push_back({pool, std::move(m)});
    }
    for (const char* k : {"Head Front", "Body Front", "Left Arm", "Right Arm", "Left Hand", "Right Hand", "Hips", "Left Leg", "Right Leg"}) if (!have.count(k)) throw Bad("the body is missing a piece");
    return out;
}
}  // namespace body
