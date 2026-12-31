// Character definitions (.CD) and character lists (.CPJ).
// Both are the same container: a dependency header (CD only), a description of the fields, then nested lists of records.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace cd {
typedef std::vector<uint8_t> Bytes;
struct Bad : std::runtime_error { using std::runtime_error::runtime_error; };

inline uint32_t le(const Bytes& b, size_t p) { if (p + 4 > b.size()) throw Bad("character file is cut short"); return b[p] | b[p + 1] << 8 | b[p + 2] << 16 | uint32_t(b[p + 3]) << 24; }
inline void put(Bytes& o, uint32_t v) { for (int i = 0; i < 4; i++) o.push_back(uint8_t(v >> (8 * i))); }
inline void putF(Bytes& o, float f) { uint32_t v; memcpy(&v, &f, 4); put(o, v); }
inline void putS(Bytes& o, const std::string& s) { put(o, uint32_t(s.size() + 1)); o.insert(o.end(), s.begin(), s.end()); o.push_back(0); }

struct Rec { std::string cls; Bytes body; };     // body of a MOBJ, starting with its version word
typedef std::vector<Rec> List;

class File {
    Bytes head_, lead_; bool old_ = false; std::vector<std::string> classes_, comps_;
    static void block(const Bytes& d, size_t p, std::string& name, size_t& b, size_t& e) {
        uint32_t s = le(d, p), n = le(d, p + 4); if (n < 1 || n > 64 || s < 8 + n || p + s > d.size()) throw Bad("unexpected character file");
        name.assign(d.begin() + long(p + 8), d.begin() + long(p + 7 + n)); b = p + 8 + n; e = p + s;
    }
    static void wrap(Bytes& o, const char* name, const Bytes& body) { put(o, uint32_t(8 + strlen(name) + 1 + body.size())); putS(o, name); o.insert(o.end(), body.begin(), body.end()); }
    size_t cls(const std::string& n) const { for (size_t i = 0; i < classes_.size(); i++) if (classes_[i] == n) return i; throw Bad("this character file has no " + n); }
    static void put16(Bytes& o, size_t v) { o.push_back(uint8_t(v)); o.push_back(uint8_t(v >> 8)); }
    List readList(const Bytes& d, size_t b, size_t e) const {
        List l; if (b + (old_ ? 6 : 4) > e) return l;
        uint32_t n = old_ ? le(d, b + 2) : le(d, b); size_t p = b + (old_ ? 6 : 4), c = old_ ? d[b] | d[b + 1] << 8 : 0;
        for (uint32_t i = 0; i < n; i++) {
            if (!old_) { if (p + 2 > e) throw Bad("unexpected character file"); c = d[p] | d[p + 1] << 8; p += 2; }
            std::string t; size_t rb, re; block(d, p, t, rb, re); if (t != "MOBJ" || c >= classes_.size() || re > e) throw Bad("unexpected character file");
            l.push_back({classes_[c], Bytes(d.begin() + long(rb), d.begin() + long(re))}); p = re;
        }
        return l;
    }
    void writeList(Bytes& o, const List& l, const std::string& emptyClass) const {
        Bytes b; size_t c = cls(l.empty() ? emptyClass : l[0].cls);
        if (old_) { put16(b, c); put(b, uint32_t(l.size())); } else put(b, uint32_t(l.size()));
        for (const Rec& r : l) { if (!old_) put16(b, cls(r.cls)); wrap(b, "MOBJ", r.body); }
        wrap(o, "OLST", b);
    }
    std::vector<std::string> empties_; Bytes tail_;
public:
    Bytes fields;                // the character's own settings, up to the first list
    std::vector<List> lists;     // in the order of comps()
    const std::vector<std::string>& comps() const { return comps_; }

    File() {}
    explicit File(const Bytes& d) {
        static const uint8_t tag[] = {11, 0, 0, 0, 'S', 't', 'r', 'e', 'a', 'm', 'I', 'n', 'f', 'o', 0};
        size_t p = 0; while (p + 4 + sizeof tag < d.size() && memcmp(&d[p + 4], tag, sizeof tag)) p++;
        std::string n; size_t b, e; block(d, p, n, b, e); if (n != "StreamInfo") throw Bad("unexpected character file"); old_ = le(d, b) < 0x20;
        block(d, e, n, b, e); if (n != "TypeList") throw Bad("unexpected character file");
        block(d, e, n, b, e); if (n != "ClassList") throw Bad("unexpected character file");
        size_t q = b + 4;
        for (uint32_t i = 0, c = le(d, b); i < c; i++) {
            size_t cb, ce; block(d, q, n, cb, ce); q = ce; uint32_t l = le(d, cb); if (cb + 4 + l > ce || !l) throw Bad("unexpected character file");
            classes_.emplace_back(d.begin() + long(cb + 4), d.begin() + long(cb + 3 + l));
            if (!i) for (size_t r = cb + 4 + l; r < ce;) {
                size_t sb, se; block(d, r, n, sb, se); r = se; if (n != "Components") continue;
                size_t t = sb + 4; for (uint32_t k = 0, kc = le(d, sb); k < kc; k++) { size_t xb, xe; std::string y; block(d, t, y, xb, xe); t = xe; uint32_t xl = le(d, xb); if (!xl || xb + 4 + xl > xe) throw Bad("unexpected character file"); comps_.emplace_back(d.begin() + long(xb + 4), d.begin() + long(xb + 3 + xl)); }
            }
        }
        head_.assign(d.begin(), d.begin() + long(e)); lead_.assign(d.begin() + long(e), d.begin() + long(std::min(d.size(), e + 4)));
        List root; { std::string t; size_t rb, re; block(d, e + 4, t, rb, re); if (t != "OLST") throw Bad("unexpected character file"); root = readList(d, rb, re); tail_.assign(d.begin() + long(re), d.end()); }
        if (root.size() != 1) throw Bad("unexpected character file");
        const Bytes& r = root[0].body; size_t at = 0;
        // The settings contain a record of their own, so look for the first list rather than decoding every setting.
        auto isList = [&](size_t x) { return x + 13 <= r.size() && !memcmp(&r[x + 4], "\5\0\0\0OLST", 9) && r[x + 12] == 0; };
        while (at < r.size() && !isList(at)) at++;
        fields.assign(r.begin(), r.begin() + long(at));
        while (at < r.size()) {
            if (!isList(at)) throw Bad("unexpected character file");
            block(r, at, n, b, e); lists.push_back(readList(r, b, e)); size_t c = old_ && b + 2 <= e ? r[b] | r[b + 1] << 8 : 0;
            empties_.push_back(c < classes_.size() ? classes_[c] : classes_[0]); at = e;
        }
        if (lists.size() != comps_.size()) throw Bad("unexpected character file");
    }
    Bytes build() const {
        Bytes r = fields; for (size_t i = 0; i < lists.size(); i++) writeList(r, lists[i], empties_[i]);
        Bytes o = head_; o.insert(o.end(), lead_.begin(), lead_.end());
        Bytes b; size_t c = 0; if (old_) { put16(b, c); put(b, 1); } else { put(b, 1); put16(b, c); }
        wrap(b, "MOBJ", r); wrap(o, "OLST", b); o.insert(o.end(), tail_.begin(), tail_.end()); return o;
    }
    List* list(const std::string& comp) { for (size_t i = 0; i < comps_.size(); i++) if (comps_[i] == comp) return &lists[i]; return nullptr; }
    const List* list(const std::string& comp) const { return const_cast<File*>(this)->list(comp); }
    bool hasClass(const std::string& n) const { for (auto& c : classes_) if (c == n) return true; return false; }
};

// --- Records -----------------------------------------------------------------------------------------------------------
struct Reader {
    const Bytes& b; size_t p = 4;
    int i() { uint32_t v = le(b, p); p += 4; return int(v); }
    float f() { uint32_t v = le(b, p); float x; memcpy(&x, &v, 4); p += 4; return x; }
    uint8_t c() { if (p >= b.size()) throw Bad("character file is cut short"); return b[p++]; }
    std::string s() { uint32_t n = le(b, p); p += 4; if (n > 512 || p + n > b.size()) throw Bad("character file is cut short"); std::string o(b.begin() + long(p), b.begin() + long(p + n)); p += n; return o.substr(0, o.find('\0')); }
};
struct Texture { int material = 0, slot = 0; std::string path; };
inline Texture readTexture(const Rec& r) { Reader x{r.body}; Texture t; t.material = x.i(); t.slot = x.i(); t.path = x.s(); return t; }
inline Rec make(const Texture& t) { Rec r{"Character Texture", {}}; put(r.body, 0); put(r.body, uint32_t(t.material)); put(r.body, uint32_t(t.slot)); putS(r.body, t.path); return r; }

struct Color { float r = 1, g = 1, b = 1; };
struct Material { int material = 0, source = 0; std::string file, name; Color tint[4]; };
inline Material readMaterial(const Rec& r) { Reader x{r.body}; Material m; m.material = x.i(); m.source = x.i(); m.file = x.s(); m.name = x.s(); for (Color& c : m.tint) c = {x.f(), x.f(), x.f()}; return m; }
inline Rec make(const Material& m) { Rec r{"Character Material", {}}; put(r.body, 0); put(r.body, uint32_t(m.material)); put(r.body, uint32_t(m.source)); putS(r.body, m.file); putS(r.body, m.name); for (auto& c : m.tint) { putF(r.body, c.r); putF(r.body, c.g); putF(r.body, c.b); } return r; }

struct Attachment { int id = 0, classes = int(0xF0000000), type = 4, locator = 0, layer = 0; Color tint; float offset[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}; uint8_t parentAlpha = 1; std::string file; uint8_t filter = 0; std::string object; size_t rest = 0; bool old = false; };  // old: from before there were classes, which some of the game's characters still are
inline Attachment readAttachment(const Rec& r, bool old) {
    Reader x{r.body}; Attachment a; a.old = old; a.id = x.i(); if (!old) a.classes = x.i(); a.type = x.i(); a.locator = x.c(); a.layer = x.i(); a.tint = {x.f(), x.f(), x.f()};
    for (float& f : a.offset) f = x.f();
    a.parentAlpha = x.c(); a.file = x.s(); a.filter = x.c(); a.object = x.s(); a.rest = x.p; return a;
}
inline Attachment readAttachment(const Rec& r) { try { return readAttachment(r, false); } catch (Bad&) { return readAttachment(r, true); } }
inline void moveTo(Rec& r, int id) { for (size_t i = 0; i < 4; i++) r.body.at(4 + i) = uint8_t(uint32_t(id) >> (8 * i)); }  // gives an attachment another id
// The fields after the object name (collision, light, ...) are taken from an existing record, which must be an attachment.
inline Rec make(const Attachment& a, const Rec& like) {
    const Attachment was = readAttachment(like); const size_t rest = was.rest; Rec r{like.cls, {}}; Bytes& b = r.body;
    put(b, 0); put(b, uint32_t(a.id)); if (!was.old) put(b, uint32_t(a.classes)); put(b, uint32_t(a.type)); b.push_back(uint8_t(a.locator)); put(b, uint32_t(a.layer)); putF(b, a.tint.r); putF(b, a.tint.g); putF(b, a.tint.b);
    for (float f : a.offset) putF(b, f);
    b.push_back(a.parentAlpha); putS(b, a.file); b.push_back(a.filter); putS(b, a.object); b.insert(b.end(), like.body.begin() + long(rest), like.body.end()); return r;
}
// Where a small character's own color is among its settings: what kind it is, seven names, two switches, another name, then the color.
inline size_t tintAt(const Bytes& fields) {
    size_t p = 5; auto name = [&] { const uint32_t n = le(fields, p); if (n > 512 || p + 4 + n > fields.size()) throw Bad("unexpected character file"); p += 4 + n; }; for (int i = 0; i < 7; i++) name(); p += 2; name();
    for (size_t i = 0; i < 4; i++) { const uint32_t v = le(fields, p + i * 4); float f; memcpy(&f, &v, 4); if (!(f >= 0 && f <= 8)) throw Bad("unexpected character file"); } return p;
}
inline void setTint(Bytes& fields, const float* c) { const size_t p = tintAt(fields); for (size_t i = 0; i < 3; i++) { uint32_t v; memcpy(&v, &c[i], 4); for (size_t k = 0; k < 4; k++) fields[p + i * 4 + k] = uint8_t(v >> (8 * k)); } }
// Everything a character has on is in a layer, and the file says which layers are on at first. That is a set of 64 bits among its settings:
// after the color and the glow come a name, a switch, two points in space, five numbers about the shadow (28 bytes and a color), how solid
// each of the 64 layers is, and whether the set is used. Points take 12 or 16 bytes.
inline size_t layersAt(const Bytes& fields) {
    size_t p = tintAt(fields) + 32; const uint32_t n = le(fields, p); if (n > 512) throw Bad("unexpected character file"); p += 4 + n + 1;
    size_t found = 0; for (size_t point : {12, 16}) {
        const size_t at = p + 2 * point + 32; bool ok = at + 256 + 4 + 8 <= fields.size();
        for (size_t i = 0; ok && i < 64; i++) { const uint32_t v = le(fields, at + i * 4); float f; memcpy(&f, &v, 4); ok = f >= 0 && f <= 1 && (v == 0 || f > .0001f); }
        if (ok && le(fields, at + 256) <= 1 && (le(fields, at + 260) || le(fields, at + 264))) {
            if (found) throw Bad("unexpected character file");
            found = at + 260;
        }
    }
    if (!found) throw Bad("unexpected character file");
    return found;
}
inline void showLayers(Bytes& fields, uint64_t also) { const size_t p = layersAt(fields); for (size_t i = 0; i < 8; i++) fields[p + i] = uint8_t(fields[p + i] | also >> (8 * i)); }
inline std::string readAnimSet(const Rec& r) { Reader x{r.body}; return x.s(); }

struct Entry { std::string path, name; };        // one line of a .CPJ list
inline Entry readEntry(const Rec& r) { Reader x{r.body}; Entry e; e.path = x.s(); e.name = x.s(); return e; }
inline Rec make(const Entry& e, const std::string& cls) { Rec r{cls, {}}; put(r.body, 0); putS(r.body, e.path); putS(r.body, e.name); return r; }

// XML tints are 0xAABBGGRR as a signed number.
inline Color fromTint(int t) { uint32_t v = uint32_t(t); return {float(v & 255) / 255, float(v >> 8 & 255) / 255, float(v >> 16 & 255) / 255}; }
inline int toTint(Color c) { auto b = [](float f) { return uint32_t(std::lround((f < 0 ? 0 : f > 1 ? 1 : f) * 255)); }; return int(0xFF000000u | b(c.b) << 16 | b(c.g) << 8 | b(c.r)); }
// The number the customizer's XML uses to refer to a character.
inline int nameHash(const std::string& n) { uint32_t h = 0x811c9dc5; for (char c : n) h = (h * 0x01000193) ^ uint8_t(toupper(uint8_t(c))); return int(h); }
}  // namespace cd
