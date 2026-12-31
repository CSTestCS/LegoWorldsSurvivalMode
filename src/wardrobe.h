// The game's own models for the previews and for gear: hats, hair, skinned pieces, weapons and tools, exactly as the game has
// them, and where they sit on a character. Included by studio.h.
#pragma once

namespace studio {
struct Bit { Mesh mesh; tex::Image picture; bool glass = false; };  // mannequin units, measured from the place it hangs from
struct GameModel { std::vector<Bit> bits; bool tinted = false; float tint[3] = {1, 1, 1}; };

inline tex::Image picture(const content::Files& f, const std::string& path) {
    content::Bytes b = f.read(path); static const char dds[] = "DDS "; b.erase(b.begin(), std::search(b.begin(), b.end(), dds, dds + 4)); tex::Image im; if (!tex::decode(b, im)) throw content::Problem("a picture is in an unexpected format"); return im;
}
inline Mesh toMesh(const gsc::Mesh& g) { Mesh m; m.reserve(g.idx.size()); for (uint32_t i : g.idx) { auto& v = g.verts[i]; m.push_back({onMannequin({v.p.x, v.p.y, v.p.z}), {v.n.x, v.n.y, -v.n.z}, v.u, v.v, {v.c[0], v.c[1], v.c[2], v.c[3]}}); } return m; }
inline GameModel readModel(const content::Files& f, const content::ModelFile& from) {
    const content::Bytes data = f.read(from.file); shape::File file(data); std::unique_ptr<gsc::Textures> tex; std::string base = from.file.substr(0, from.file.size() - 4); if (f.has(base + ".NXG_TEXTURES")) try { tex = std::make_unique<gsc::Textures>(f.read(base + ".NXG_TEXTURES")); } catch (std::exception&) {}
    GameModel m; m.tinted = from.tinted; m.tint[0] = from.tint.r; m.tint[1] = from.tint.g; m.tint[2] = from.tint.b; tex::Image own; if (!from.picture.empty()) try { own = picture(f, from.picture); } catch (std::exception&) {}
    std::map<int, tex::Image> seen;
    for (auto& p : file.pieces(from.object, tex.get())) {
        Bit b; b.mesh = toMesh(p.mesh); b.glass = p.glass;
        if (own.w) b.picture = own;
        else if (p.texture >= 0) { auto it = seen.find(p.texture); if (it == seen.end()) { tex::Image im; auto& q = tex->list[size_t(p.texture)]; tex::decode(content::Bytes(tex->d.begin() + long(q.dds), tex->d.begin() + long(q.dds + q.info.size)), im); it = seen.emplace(p.texture, std::move(im)).first; } b.picture = it->second; }
        m.bits.push_back(std::move(b));
    }
    return m;
}

// --- Where parts sit ------------------------------------------------------------------------------------------------------------
inline Vec usualSpot(const std::string& pool) {
    const std::string n = content::upper(pool); auto has = [&](const char* k) { return n.find(k) != n.npos; };
    if (has("HAND")) return has("LEFT") ? Vec{-handSpot().x, handSpot().y, handSpot().z} : handSpot();
    if (has("SKIRT") || has("HIP")) return onMannequin(locator(8));
    if (has("LEG")) return onMannequin(locator(has("LEFT") ? 31 : 30));
    if (has("TORSO_") || has("CAPE") || has("BODY") || has("TAIL") || has("WING") || has("BACK")) return onMannequin(locator(9));
    return {0, 3.95f, 0};
}
// The bone that carries something hung on a character.
inline const char* boneFor(const std::string& pool, int locator) {
    const std::string n = content::upper(pool); if (locator == 0) return "RightHand";
    if (locator == 1) return "LeftHand";
    if (locator == 30 || locator == 31) return locator == 30 ? "RightUpLeg" : "LeftUpLeg";
    if (locator == 8 || n.find("SKIRT") != n.npos || n.find("HIP") != n.npos) return "Pelvis";
    return usualSpot(pool).y > 3.9f ? "Head" : "Spine2";
}
// A model is measured either from its locator or from the character's feet. When the locator isn't one of the known ones, the
// answer is whichever puts the model closest to where that kind of part belongs.
inline Vec hangingFrom(const std::string& pool, int id, const GameModel& m) {
    Vec want = usualSpot(pool), lo{1e30f, 1e30f, 1e30f}, hi = lo * -1; for (auto& b : m.bits) { Vec a, c; if (b.mesh.empty()) continue; bounds(b.mesh, a, c); lo = {std::min(lo.x, a.x), std::min(lo.y, a.y), std::min(lo.z, a.z)}; hi = {std::max(hi.x, c.x), std::max(hi.y, c.y), std::max(hi.z, c.z)}; }
    if (lo.x > hi.x) return {};
    Vec mid = (lo + hi) * .5f, known = onMannequin(locator(id)); bool sure = dot(known, known) > 0; Vec best{}; float least = 1e30f;
    auto test = [&](Vec at, float worth) { Vec d = mid + at - want; float off = std::sqrt(dot(d, d)) - worth; if (off < least) { least = off; best = at; } };
    test({}, 0); if (sure) test(known, 1.4f); else { test(want, .3f); if (const content::Spot* s = content::spotFor(pool)) test(onMannequin(locator(s->locator)), .5f); }
    return best;
}
// What the player changed about a part on one character: resized and turned around the middle of where it sits, then moved.
inline Vec pivotOf(const std::string& pool, int id) { Vec k = onMannequin(locator(id)); bool head = usualSpot(pool).y > 3.9f; return head && k.y < 4 ? Vec{0, 3.95f, 0} : dot(k, k) > 0 ? k : usualSpot(pool); }
inline Mat adjusted(const content::Choice& c, Vec pivot) { Mat turn = mul(mul(rotate(0, c.rot[0]), rotate(1, c.rot[1])), rotate(2, c.rot[2])); return mul(mul(moveBy(pivot * -1), mul(scaleBy(c.scale), turn)), moveBy(pivot + Vec{c.pos[0], c.pos[1], c.pos[2]})); }
// A change of place on the character in the game's own units, measured from a locator.
inline void inUnits(const Mat& change, int id, float* offset) {
    Vec l = locator(id); const float k = kUnit; Mat in{{{1 / k, 0, 0, 0}, {0, 1 / k, 0, 0}, {0, 0, -1 / k, 0}, {0, 0, 0, 1}}}, out{{{k, 0, 0, 0}, {0, k, 0, 0}, {0, 0, -k, 0}, {0, 0, 0, 1}}};
    Mat m = mul(mul(mul(mul(moveBy(l), in), change), out), moveBy(l * -1)); for (int i = 0; i < 16; i++) offset[i] = m.m[i / 4][i % 4];
}
inline void toOffset(content::Choice& c, const std::string& pool, int id) { inUnits(adjusted(c, pivotOf(pool, id)), id, c.offset); }

// --- Weapons and tools ------------------------------------------------------------------------------------------------------------
// One mesh with one picture, which is how the mod shows gear. Several pictures and painted corners share a larger picture.
inline void merge(const GameModel& m, Mesh& mesh, tex::Image& sheet) {
    struct Cell { size_t bit; int c[3]; }; std::vector<Cell> cells; std::vector<size_t> of; mesh.clear(); sheet = {};
    for (size_t b = 0; b < m.bits.size(); b++) for (size_t i = 0; i + 2 < m.bits[b].mesh.size(); i += 3) {
        const Vertex* v = &m.bits[b].mesh[i]; int c[3]; for (int k = 0; k < 3; k++) c[k] = std::min(255, ((v[0].c[k] + v[1].c[k] + v[2].c[k]) / 3 + 4) / 8 * 8); size_t best = cells.size(); int off = 1 << 30;
        for (size_t q = 0; q < cells.size(); q++) if (cells[q].bit == b) { int d = 0; for (int k = 0; k < 3; k++) d += std::abs(cells[q].c[k] - c[k]); if (d < off) { off = d; best = q; } }
        if (off && (cells.size() < 64 || best == cells.size())) { best = cells.size(); cells.push_back({b, {c[0], c[1], c[2]}}); }
        of.push_back(best); mesh.insert(mesh.end(), v, v + 3);
    }
    if (cells.empty()) return;
    int n = 1; while (size_t(n) * size_t(n) < cells.size()) n++;
    int side = 32; for (auto& c : cells) side = std::max(side, std::max(m.bits[c.bit].picture.w, m.bits[c.bit].picture.h)); side = std::clamp(side, 32, std::max(32, 512 / n)); while (side & (side - 1)) side &= side - 1; int whole = 64; while (whole < side * n) whole *= 2;
    sheet.w = sheet.h = whole; sheet.px.assign(size_t(whole) * size_t(whole) * 4, 255); float cell = 1.f / float(n);
    for (size_t q = 0; q < cells.size(); q++) {
        const tex::Image& p = m.bits[cells[q].bit].picture; int x0 = int(q) % n * whole / n, y0 = int(q) / n * whole / n, w = (int(q) % n + 1) * whole / n - x0, h = (int(q) / n + 1) * whole / n - y0; tex::Image r; if (p.w) r = tex::resize(p, w, h);
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) for (int k = 0; k < 4; k++) { int v = p.w ? r.px[(size_t(y) * size_t(w) + size_t(x)) * 4 + size_t(k)] : k == 3 ? 255 : 215; sheet.px[(size_t(y0 + y) * size_t(whole) + size_t(x0 + x)) * 4 + size_t(k)] = uint8_t(k == 3 ? v : v * cells[q].c[k] / 255); }
    }
    if (cells.size() > 1) for (size_t i = 0; i + 2 < mesh.size(); i += 3) {
        size_t q = of[i / 3]; float lu = std::min({mesh[i].u, mesh[i + 1].u, mesh[i + 2].u}), lv = std::min({mesh[i].v, mesh[i + 1].v, mesh[i + 2].v}); if (std::fabs(lu) > 1e-4f) lu = std::floor(lu + 1e-4f); else lu = 0; if (std::fabs(lv) > 1e-4f) lv = std::floor(lv + 1e-4f); else lv = 0;
        const float edge = 1.f / float(side); for (size_t k = 0; k < 3; k++) { Vertex& v = mesh[i + k]; v.u = (float(q % size_t(n)) + std::clamp(v.u - lu, edge, 1 - edge)) * cell; v.v = (float(q / size_t(n)) + std::clamp(v.v - lv, edge, 1 - edge)) * cell; }
    }
    for (auto& v : mesh) for (uint8_t& c : v.c) c = 255;
}
// Something from the game as the look of an item: "part:<key>" for anything characters wear, "item:<name>" for what they carry.
// It is measured from where that kind of item sits, so left alone it looks exactly like in the game.
inline void gameShape(const content::Files& f, const content::Catalog& c, const content::ModelFinder& finder, const std::string& from, Vec anchor, Mesh& mesh, tex::Image& sheet) {
    GameModel m; Vec at; const float* color = nullptr; float own[3];
    if (!from.compare(0, 5, "part:")) {
        const content::Part* p = c.part(from.substr(5)); if (!p) throw content::Problem("the game no longer has the model this item uses"); const std::string& pool = c.pools[size_t(p->pool)].name;
        m = readModel(f, finder.part(p->main.path, p->special)); at = hangingFrom(pool, p->locator, m); if (p->main.tinted) { cd::Color t = cd::fromTint(p->main.tint); own[0] = t.r; own[1] = t.g; own[2] = t.b; color = own; } else if (m.tinted) color = m.tint;
    } else {
        const content::GameItem* i = from.compare(0, 5, "item:") ? nullptr : c.items.find(from.substr(5)); if (!i) throw content::Problem("the game no longer has the model this item uses"); m = readModel(f, finder.item(*i, c.items.folders)); at = handSpot();
    }
    if (color) for (auto& b : m.bits) for (auto& v : b.mesh) for (int k = 0; k < 3; k++) v.c[k] = uint8_t(std::clamp(float(v.c[k]) * color[k], 0.f, 255.f) + .5f);
    merge(m, mesh, sheet); at = at - anchor; for (auto& v : mesh) v.p = v.p + at; if (mesh.empty()) throw content::Problem("this model is empty");
}
// A small picture of a model for the menus, drawn slanted, the way the game shows items.
// where: which square of its picture each spot is from, when that has several to a side.
inline tex::Image drawIcon(const Mesh& m, const tex::Image& im, int size = 96, int side = 1, std::string* where = nullptr) {
    const int S = size * 2; std::vector<uint8_t> from(where ? size_t(S) * size_t(S) : 0); if (where) where->assign(size_t(size) * size_t(size), 0); tex::Image big; big.w = big.h = S; big.px.assign(size_t(S) * size_t(S) * 4, 0); if (m.empty()) return tex::half(big);
    Mat turnTo = mul(mul(rotate(1, 35), rotate(0, 15)), rotate(2, -40)); Mesh t = m; for (auto& v : t) { v.p = apply(turnTo, v.p); v.n = turn(turnTo, v.n); }
    Vec lo, hi; bounds(t, lo, hi); float k = float(S) * .92f / std::max({hi.x - lo.x, hi.y - lo.y, 1e-6f}); Vec mid = (lo + hi) * .5f, sun = norm({.4f, .8f, .6f}); std::vector<float> depth(size_t(S) * size_t(S), -1e30f);
    for (size_t i = 0; i + 2 < t.size(); i += 3) {
        float x[3], y[3]; for (size_t c = 0; c < 3; c++) { x[c] = float(S) / 2 + (t[i + c].p.x - mid.x) * k; y[c] = float(S) / 2 - (t[i + c].p.y - mid.y) * k; }
        float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]); if (std::fabs(area) < 1e-6f) continue;
        for (int py = std::max(0, int(std::min({y[0], y[1], y[2]}))); py <= std::min(S - 1, int(std::max({y[0], y[1], y[2]}))); py++) for (int px = std::max(0, int(std::min({x[0], x[1], x[2]}))); px <= std::min(S - 1, int(std::max({x[0], x[1], x[2]}))); px++) {
            float fx = float(px) + .5f, fy = float(py) + .5f, b1 = ((fx - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (fy - y[0])) / area, b2 = ((x[1] - x[0]) * (fy - y[0]) - (fx - x[0]) * (y[1] - y[0])) / area, b0 = 1 - b1 - b2; if (b0 < 0 || b1 < 0 || b2 < 0) continue;
            const Vertex &a = t[i], &b = t[i + 1], &c = t[i + 2]; float z = a.p.z * b0 + b.p.z * b1 + c.p.z * b2; size_t at = size_t(py) * size_t(S) + size_t(px); if (z <= depth[at]) continue;
            depth[at] = z; Vec n = norm(a.n * b0 + b.n * b1 + c.n * b2); if (n.z < 0) n = n * -1;
            float light = .45f + .6f * std::max(0.f, dot(n, sun)), rgb[3] = {200, 200, 200}; if (im.w) { float u = a.u * b0 + b.u * b1 + c.u * b2, v = a.v * b0 + b.v * b1 + c.v * b2; if (where) from[at] = uint8_t(std::clamp(int(v * float(side)), 0, side - 1) * side + std::clamp(int(u * float(side)), 0, side - 1)); const uint8_t* q = &im.px[(size_t(std::min(im.h - 1, int((v - std::floor(v)) * float(im.h)))) * size_t(im.w) + size_t(std::min(im.w - 1, int((u - std::floor(u)) * float(im.w))))) * 4]; for (int e = 0; e < 3; e++) rgb[e] = q[e]; }
            uint8_t* o = &big.px[at * 4]; for (int e = 0; e < 3; e++) o[e] = uint8_t(std::min(255.f, rgb[e] * light)); o[3] = 255;
        }
    }
    if (where) for (int y = 0; y < size; y++) for (int x = 0; x < size; x++) for (int k = 0; k < 4; k++) if (const size_t at = size_t(y * 2 + k / 2) * size_t(S) + size_t(x * 2 + k % 2); big.px[at * 4 + 3]) { (*where)[size_t(y) * size_t(size) + size_t(x)] = char(from[at]); break; }
    return tex::half(big);
}
// How the game's items work as survival gear. The numbers follow the game's own damage and price.
inline std::vector<sm::ItemDef> gearOf(const content::Catalog& c, const content::ModelFinder& finder, std::map<std::string, content::ModelFile>* models = nullptr, int* without = nullptr) {
    std::vector<sm::ItemDef> v; std::set<std::string> ids; float most = 1; for (auto& i : c.items.all) if (i.kind == content::GameItem::WEAPON) most = std::max(most, float(i.damage));
    // After what the game gives the player comes what it doesn't, but what can be made. Last is what the player doesn't get as gear at all,
    // like food. Characters can have even that in any material.
    for (int part : {0, 1, 2}) for (auto& i : c.items.all) {
        const bool rest = part == 2; if ((c.items.lasting(i) ? 0 : c.items.makeable(i) ? 1 : 2) != part || (rest && i.kind == content::GameItem::WORN)) continue;
        content::ModelFile file; try { file = finder.item(i, c.items.folders); } catch (std::exception&) { if (without && !rest) ++*without; continue; }
        sm::ItemDef d; d.id = "game_" + sm::safeId(i.id); while (!ids.insert(d.id).second) d.id += "x"; d.name = i.label; d.source = i.id; d.slot = sm::WEAPON; d.game = true; d.hidden = rest; d.workshop = part == 1; d.materialTint = 1; bool tool = i.kind == content::GameItem::TOOL, thing = !i.gear();
        const std::string n = content::upper(i.id + " " + i.object + " " + i.label); auto has = [&](std::initializer_list<const char*> l) { for (const char* k : l) if (n.find(k) != n.npos) return true; return false; };
        bool heavy = i.flags.count("BLUNT") || i.flags.count("HAMMER") || has({"HAMMER", "AXE", "CLUB", "MACE"}), gun = c.items.shoots(i) || i.flags.count("MAX_AMMO") || has({"GUN", "PISTOL", "RIFLE", "BLASTER", "BOW", "CANNON", "ZOOKA", "LAUNCHER"});
        d.power = thing ? 5 : tool ? 15 : int(30 + 120 * std::sqrt(float(i.damage) / most)) + (i.blast ? 40 : 0) + (heavy ? 15 : 0); d.durability = tool || thing ? 110 : gun ? 60 : heavy ? 100 : 80;
        if (has({"PICKAXE", "PICK_AXE", "PICK AXE", "SHOVEL", "SPADE"})) d.dig = 60; else if (has({"JACKHAMMER", "JACK_HAMMER", "PNEUMATIC", "DRILL"})) d.dig = 100;
        d.uses = !d.dig && (gun || tool || thing);
        d.price = (i.price > 0 ? std::clamp(i.price, 100, 20000) : 300 + 6 * d.power + 5 * d.dig) * sm::kGamePrice; sm::sanitize(d); if (models) (*models)[d.id] = file; v.push_back(d);
    }
    return v;
}
}  // namespace studio
