// Pictures for the game's character editor: every part the player made, and every character, drawn the way the game's own are.
#pragma once

namespace studio {
// The thin shell in front of the head that a face is printed on. One face is a quarter of the picture wide.
inline void faceShell(Mesh& m) {
    cylinder(m, onMannequin({0, .3049f, 0}), .0512f / kUnit, .0725f / kUnit, -1, -1.33f, 1.33f, false);
    for (auto& v : m) { float a = std::atan2(v.p.x, v.p.z) / 1.33f, k = 1 - .035f * a * a * a * a; v.p.x *= k; v.p.z *= k; v.u = std::clamp(.125f + v.p.x * kUnit * 2.557f, .001f, .249f); v.v = std::clamp(.065f + (.3769f - v.p.y * kUnit) * 2.557f, .001f, .249f); }
}
struct Layer { Mesh mesh; tex::Image im; float color[3] = {1, 1, 1}; bool print = false, face = false; };  // print: what is see-through shows the color. face: shows what is behind it
struct Frame { float x, y, side; };                                                     // what part of the view is in the picture
inline tex::Image paint(const std::vector<Layer>& layers, const Mat& way, const Frame* frame = nullptr, int size = content::kPartIcon) {
    const int S = size * 2; const size_t W = size_t(S); tex::Image big; big.w = big.h = S; big.px.assign(W * W * 4, 0); std::vector<float> depth(W * W, -1e30f); Vec lo{1e30f, 1e30f, 1e30f}, hi = lo * -1;
    for (auto& l : layers) for (auto& v : l.mesh) { Vec p = apply(way, v.p); lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), 0}; hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), 0}; }
    if (lo.x > hi.x) return tex::half(big);
    Frame f = frame ? *frame : Frame{(lo.x + hi.x) / 2, (lo.y + hi.y) / 2, std::max({hi.x - lo.x, hi.y - lo.y, 1e-6f}) / .88f}; const float k = float(S) / f.side; const Vec sun = norm({-.35f, .7f, .75f});
    for (int late = 0; late < 2; late++) for (auto& l : layers) if (l.face == bool(late)) for (size_t i = 0; i + 2 < l.mesh.size(); i += 3) {
        const Vertex* t = &l.mesh[i]; Vec p[3]; float x[3], y[3]; for (int c = 0; c < 3; c++) { p[c] = apply(way, t[c].p); x[c] = float(S) / 2 + (p[c].x - f.x) * k; y[c] = float(S) / 2 - (p[c].y - f.y) * k; }
        const float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]); if (!(std::fabs(area) > 1e-6f)) continue;
        const int x0 = std::max(0, int(std::min({x[0], x[1], x[2]}))), x1 = std::min(S - 1, int(std::max({x[0], x[1], x[2]}))), y0 = std::max(0, int(std::min({y[0], y[1], y[2]}))), y1 = std::min(S - 1, int(std::max({y[0], y[1], y[2]})));
        for (int py = y0; py <= y1; py++)
            for (int px = x0; px <= x1; px++) {
            const float fx = float(px) + .5f, fy = float(py) + .5f, b = ((fx - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (fy - y[0])) / area, c = ((x[1] - x[0]) * (fy - y[0]) - (fx - x[0]) * (y[1] - y[0])) / area, a = 1 - b - c; if (a < 0 || b < 0 || c < 0) continue;
            const float z = p[0].z * a + p[1].z * b + p[2].z * c; const size_t at = size_t(py) * W + size_t(px); if (z <= depth[at]) continue;
            Vec n = norm(turn(way, t[0].n * a + t[1].n * b + t[2].n * c)); if (l.face && n.z < 0) continue;
            if (n.z < 0) n = n * -1;
            const float light = .5f + .55f * std::max(0.f, dot(n, sun)); float rgb[3], solid = 1; for (int e = 0; e < 3; e++) rgb[e] = 255 * l.color[e] * float(t[0].c[e] + t[1].c[e] + t[2].c[e]) / 765;
            if (l.im.w) {
                const float u = t[0].u * a + t[1].u * b + t[2].u * c, v = t[0].v * a + t[1].v * b + t[2].v * c; const uint8_t* q = &l.im.px[(size_t(std::min(l.im.h - 1, int((v - std::floor(v)) * float(l.im.h)))) * size_t(l.im.w) + size_t(std::min(l.im.w - 1, int((u - std::floor(u)) * float(l.im.w))))) * 4];
                const float o = float(q[3]) / 255; for (int e = 0; e < 3; e++) rgb[e] = l.face ? q[e] : l.print ? rgb[e] * (1 - o) + q[e] * o : rgb[e] * q[e] / 255; if (l.face) solid = o;
            }
            uint8_t* o = &big.px[at * 4]; if (l.face && (solid < .02f || !o[3])) continue;
            for (int e = 0; e < 3; e++) o[e] = uint8_t(std::clamp(rgb[e] * light * solid + o[e] * (1 - solid), 0.f, 255.f));
            o[3] = 255; if (!l.face) depth[at] = z;
        }
    }
    tex::Image im = tex::half(big), out = im; const int wide = std::max(1, size / 80);  // and a dark line around it
    for (int y = 0; y < size; y++) for (int x = 0; x < size; x++) if (uint8_t* o = &out.px[size_t(y * size + x) * 4]; o[3] < 128) {
        bool edge = false; for (int dy = -wide; dy <= wide && !edge; dy++) for (int dx = -wide; dx <= wide && !edge; dx++) if (dx * dx + dy * dy <= wide * wide && x + dx >= 0 && x + dx < size && y + dy >= 0 && y + dy < size) edge = im.px[size_t((y + dy) * size + x + dx) * 4 + 3] >= 128;
        o[0] = o[1] = 18; o[2] = 24; o[3] = edge ? 255 : 0;
    } else o[3] = 255;
    return out;
}
inline Mat iconView() { return mul(rotate(1, -28), rotate(0, 14)); }
inline float skinTone(int k) { return k == 0 ? .95f : k == 1 ? .78f : .2f; }

// Someone being dressed, from the game's own files and what the player made.
class Figure {
    const World& w_; const std::vector<content::Built>& built_;
    struct Paint { tex::Image im; bool colored = false, hidden = false; float color[3] = {1, 1, 1}; }; std::map<std::string, Paint> paint_; std::vector<Layer> on_; tex::Image face_; std::map<std::string, Layer> shape_; std::optional<Mesh> shell_;  // shape: pieces of the body with another shape. shell: what a face is on, with a head of another shape
    static std::string other(const std::string& pool) { static const std::map<std::string, std::string> m = {{"Body Front", "Body Back"}, {"Head Front", "Head Back"}, {"Right Arm", "Left Arm"}, {"Right Hand", "Left Hand"}, {"Right Leg", "Left Leg"}}; auto it = m.find(pool); return it == m.end() ? "" : it->second; }
    static tex::Image oneFace(const tex::Image& im) { if (content::isSheet(im)) return im; tex::Image one = tex::resize(im, 256, 256), o; o.w = o.h = 1024; o.px.assign(1024 * 1024 * 4, 0); for (size_t y = 0; y < 256; y++) memcpy(&o.px[y * 4096], &one.px[y * 1024], 1024); return o; }
    void back(const tex::Image& front, const tex::Image& own) { Paint& b = paint_["Body Back"]; b = {}; b.im = own; b.colored = true; cd::Color c = content::plainBack(front, w_.catalog.seam); b.color[0] = c.r; b.color[1] = c.g; b.color[2] = c.b; }
public:
    Figure(const World& w, const std::vector<content::Built>& b) : w_(w), built_(b) {}
    void hang(const content::Built& b) {  // something with a shape
        int at = 3; for (int k = 0; k < 4; k++) if (static const char* const n[] = {"Worn Torso", "Worn Right Leg", "Worn Left Leg", "Hand"}; b.part.pool == n[k]) at = k == 3 ? 0 : k == 0 ? 9 : 29 + k;
        if (const content::Spot* s = content::spotFor(b.part.pool); s && b.part.pool.compare(0, 5, "Worn ")) at = s->locator;
        Layer l; l.mesh = toMesh(b.whole.verts.empty() ? b.mesh : b.whole); const Vec o = onMannequin(locator(at)); for (auto& v : l.mesh) v.p = v.p + o; l.im = b.picture; if (!l.im.w) std::fill_n(l.color, 3, .78f); on_.push_back(std::move(l));
    }
    void own(const content::Built& b) {
        const std::string& pool = b.part.pool; if (!b.mesh.verts.empty()) { hang(b); return; }
        if (pool == "FaceTex") { face_ = oneFace(b.picture); return; }
        for (auto& x : b.limbs) if (x.first == limbs::LIMBS) shell_ = toMesh(x.second);
        for (auto& x : b.limbs) for (auto& n : piecesOf(x.first)) { Layer l; if (n != "Body Back" && n != "Head Back") l.mesh = toMesh(x.second); l.im = b.picture; l.print = true; if (!l.im.w) std::fill_n(l.color, 3, .78f); shape_[n] = std::move(l); }
        if (!b.limbs.empty()) return;
        Paint& p = paint_[pool]; p.im = b.picture; if (pool == "Body Front") back(b.picture, b.back); else if (const std::string o = other(pool); !o.empty()) paint_[o].im = b.picture;
    }
    void wear(const std::string& poolName, const content::Choice& c) {
        if (const std::string right = content::listOf(poolName); right != poolName) {  // only the left one is different
            Figure f(w_, built_); f.wear(right, c); auto p = f.paint_.find(poolName); if (p == f.paint_.end()) p = f.paint_.find(right); shape_.erase(poolName); if (p != f.paint_.end()) paint_[poolName] = p->second;
            if (auto l = f.shape_.find(poolName); l != f.shape_.end()) shape_[poolName] = l->second;
            return;
        }
        if (!c.key.compare(0, 5, "lwsm:")) { for (auto& b : built_) if (b.part.id == c.key.substr(5)) { own(b); return; } return; }
        const content::Part* p = w_.catalog.part(c.key); if (!p) return;
        const content::Pool& pool = w_.catalog.pools[size_t(p->pool)]; const cd::Color t = cd::fromTint(p->main.tint);
        if (pool.name == "FaceTex") {
            cd::File x(w_.files.read("CHARS\\SUPER_CHARACTER\\FACETEX\\" + content::upper(content::stem(p->main.path)) + ".CD")); auto* l = x.list("Texture"); if (!l || l->empty()) return;
            tex::Image im = picture(w_.files, cd::readTexture((*l)[0]).path + "_DX11.TEX"); content::change(im, c, true); face_ = oneFace(im); return;
        }
        if (pool.body) {
            auto put = [&](const std::string& spot, const content::Tinted& from) {
                Paint& d = paint_[spot]; if (from.tinted) { d.colored = true; const cd::Color q = cd::fromTint(from.tint); d.color[0] = q.r; d.color[1] = q.g; d.color[2] = q.b; } if (c.recolor) { d.colored = true; std::copy_n(c.color, 3, d.color); }
                if (from.path.empty()) return;
                d.im = picture(w_.files, "Chars\\Super_Character_Texture\\" + from.path + "_DX11.TEX"); content::change(d.im, c, false); if (spot == "Body Front") back(d.im, {});
            };
            put(pool.name, p->main); const std::string o = other(pool.name); if (o.empty()) return;
            if (!p->linked.empty() && (p->linked[0].tinted || !p->linked[0].path.empty())) put(o, p->linked[0]); else if (pool.name != "Body Front" || !paint_[o].colored) { const Paint first = paint_[pool.name]; paint_[o] = first; if (pool.name == "Body Front") paint_[o].im = {}; }
            return;
        }
        if (p->main.path.empty()) return;
        const GameModel m = readModel(w_.files, w_.finder->part(p->main.path, p->special)); const Mat at = mul(moveBy(hangingFrom(pool.name, p->locator, m)), adjusted(c, pivotOf(pool.name, p->locator)));
        for (auto& b : m.bits) if (!b.glass) { Layer l; l.mesh = b.mesh; for (auto& v : l.mesh) { v.p = apply(at, v.p); v.n = turn(at, v.n); } l.im = b.picture; const float own_[3] = {t.r, t.g, t.b}; if (c.recolor) std::copy_n(c.color, 3, l.color); else if (p->main.tinted) std::copy_n(own_, 3, l.color); else if (m.tinted) std::copy_n(m.tint, 3, l.color); on_.push_back(std::move(l)); }
    }
    tex::Image mainColor(const std::string& spot) const {  // what a part of the body has most of
        auto p = paint_.find(spot); if (p == paint_.end() || (!p->second.im.w && !p->second.colored)) return {};
        float c[3]; std::copy_n(p->second.color, 3, c); std::map<int, std::array<double, 4>> seen; const std::array<double, 4>* most = nullptr;
        const tex::Image& im = p->second.im; for (size_t i = 0; i + 3 < im.px.size(); i += 4) if (im.px[i + 3] > 127) { auto& s = seen[im.px[i] >> 4 << 8 | im.px[i + 1] >> 4 << 4 | im.px[i + 2] >> 4]; for (size_t k = 0; k < 3; k++) s[k] += im.px[i + k]; s[3]++; }
        for (auto& s : seen) if (!most || s.second[3] > (*most)[3]) most = &s.second;
        if (most) for (size_t k = 0; k < 3; k++) c[k] = float((*most)[k] / (*most)[3] / 255);
        tex::Image o; o.w = o.h = 8; for (int i = 0; i < 64; i++) for (int k = 0; k < 4; k++) o.px.push_back(k == 3 ? 255 : uint8_t(std::clamp(c[k], 0.f, 1.f) * 255 + .5f)); return o;
    }
    // What there is to draw: these parts of the body (all of it if there are none), and everything that is worn.
    std::vector<Layer> layers(const std::set<std::string>& only = {}) const {
        std::vector<Layer> v = on_; bool head = false;
        for (auto& b : w_.body) {
            const std::string n = b.pool; if (!only.empty() && !only.count(n)) continue;
            if (auto x = shape_.find(n); x != shape_.end()) { head = head || n.find("Head") != n.npos; if (!x->second.mesh.empty()) v.push_back(x->second); continue; }
            Layer l; l.mesh = toMesh(b.mesh); l.print = true; const bool skin = n.find("Head") != n.npos || n.find("Hand") != n.npos, legs = n == "Hips" || n.find("Leg") != n.npos; head = head || n.find("Head") != n.npos;
            for (int k = 0; k < 3; k++) l.color[k] = skin ? skinTone(k) : legs ? k == 0 ? .12f : k == 1 ? .25f : .6f : k == 0 ? .75f : .15f;
            if (auto p = paint_.find(n); p != paint_.end()) { l.im = p->second.im; if (p->second.colored) std::copy_n(p->second.color, 3, l.color); } v.push_back(std::move(l));
        }
        if (head && face_.w) { Layer l; if (shell_) l.mesh = *shell_; else faceShell(l.mesh); l.im = face_; l.face = true; v.push_back(std::move(l)); }
        return v;
    }
};
// A part on its own.
inline tex::Image partIcon(const World& w, const content::Built& b) {
    static const std::vector<content::Built> none; Figure f(w, none); f.own(b); const std::string& pool = b.part.pool; if (!b.mesh.verts.empty()) return paint(f.layers({"-"}), iconView());
    static const std::map<std::string, std::set<std::string>> shown = {{"Body Front", {"Body Front", "Body Back"}}, {"Right Arm", {"Right Arm", "Left Arm"}}, {"Right Hand", {"Right Hand", "Left Hand"}}, {"Right Leg", {"Right Leg", "Left Leg"}}, {"Hips", {"Hips"}}, {"Head Front", {"Head Front", "Head Back"}}, {"FaceTex", {"Head Front", "Head Back"}}};
    std::vector<Layer> l; if (auto it = shown.find(pool); it != shown.end()) l = f.layers(it->second);
    if (pool == "Right Arm" || pool == "Right Hand") {  // closer together than they are on the body
        float in[2] = {1e30f, 1e30f}; for (auto& x : l) for (auto& v : x.mesh) in[v.p.x > 0] = std::min(in[v.p.x > 0], std::fabs(v.p.x));
        for (auto& x : l) for (size_t i = 0; i + 2 < x.mesh.size(); i += 3) { const bool right = x.mesh[i].p.x + x.mesh[i + 1].p.x + x.mesh[i + 2].p.x > 0; for (size_t k = 0; k < 3; k++) x.mesh[i + k].p.x += right ? .12f - in[1] : in[0] - .12f; }
    }
    if (!l.empty()) return paint(l, pool == "FaceTex" ? mul(rotate(1, -12), rotate(0, 6)) : iconView());
    Layer flat; prism(flat.mesh, {}, {1, 1, .01f}); flat.im = b.picture; return paint({flat}, scaleBy(1));  // the body couldn't be read, so just the picture
}
// Someone's head with their face on it, for the character editor, and what of the head is behind the face.
inline tex::Image faceIcon(const World& w, const std::vector<content::Built>& built, const content::Choice& head, const content::Choice& face) { Figure f(w, built); f.wear("Head Front", head); f.wear("FaceTex", face); return paint(f.layers({"Head Front", "Head Back"}), mul(rotate(1, -12), rotate(0, 6))); }
inline tex::Image headBehindFace(const World& w, const std::vector<content::Built>& built, const content::Choice& head) {
    if (!head.key.compare(0, 5, "lwsm:")) for (auto& b : built) if (b.part.id == head.key.substr(5) && b.part.model) return b.under;
    Figure f(w, built); f.wear("Head Front", head); FaceOn on; on.on = true; on.map = w.face; for (auto& l : f.layers({"Head Front"})) if (tex::Image im = behindFace(l.mesh, on, l.im, l.color); im.w) return im;
    return f.mainColor("Head Front");  // the game's head couldn't be read or is somewhere else: one color
}
// Head and shoulders of a character.
inline tex::Image portrait(const World& w, const std::vector<content::Built>& built, const content::NewCharacter& who, std::vector<std::string>* notes = nullptr) {
    Figure f(w, built); auto under = [&](const std::string& pool) { return (!who.armor[sm::HEAD].empty() && (pool == "Hat" || pool == "Hair")) || (!who.armor[sm::TORSO].empty() && (pool == "Cape" || pool == "Torso_Attachment")); };
    for (auto& c : content::inOrder(who.parts)) if (!under(c.first)) try { f.wear(c.first, c.second); } catch (std::exception& e) { if (notes) notes->push_back(c.first + ": " + e.what()); }
    for (auto& b : built) if (std::find(b.wornBy.begin(), b.wornBy.end(), who.id) != b.wornBy.end()) f.hang(b);
    const auto l = f.layers(); const Mat way = mul(rotate(1, -22), rotate(0, 8)); if (l.empty()) return {};
    float top = 4.6f; for (auto& x : l) for (auto& v : x.mesh) if (std::fabs(v.p.x) < 1.2f) top = std::max(top, std::min(6.f, apply(way, v.p).y));
    const float low = 2.2f, side = (top - low) / .94f; const Vec mid = apply(way, {0, 3.4f, 0}); const Frame view{mid.x, low + side / 2, side}; return paint(l, way, &view);
}
}  // namespace studio
