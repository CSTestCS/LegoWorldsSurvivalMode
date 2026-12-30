// Items and parts of more than one piece: another imported model, or a cape from the game, each with a look of its own. They become
// one model with one picture, in which every piece has its own square. Included by studio.h.
//
// A cape that moves isn't part of that model in the game: there it is the game's own cape, next to it (content.h, capes.h). Here it is
// only drawn, the way it hangs when nobody moves, and it keeps its square in the picture.
#pragma once

namespace studio {
// Pictures that repeat across a model are written out as often as they do: whether the game would repeat them isn't certain.
inline void tidyPicture(Mesh& m, tex::Image& im) {
    float most = 1; for (size_t i = 0; i + 2 < m.size(); i += 3) for (float Vertex::*c : {&Vertex::u, &Vertex::v}) { float lo = std::min({m[i].*c, m[i + 1].*c, m[i + 2].*c}); lo = std::floor(lo + 1e-4f); for (size_t k = 0; k < 3; k++) { float& x = m[i + k].*c; x = std::isfinite(x) ? std::clamp(x - lo, 0.f, 16.f) : 0; most = std::max(most, x); } }
    const int n = std::clamp(int(std::ceil(most - 1e-3f)), 1, 8); if (n == 1) { for (auto& v : m) { v.u = std::min(v.u, 1.f); v.v = std::min(v.v, 1.f); } return; }
    for (auto& v : m) { v.u = std::min(v.u / float(n), 1.f); v.v = std::min(v.v / float(n), 1.f); } if (im.w < 1) return;
    const int side = std::min(1024, std::max(im.w, im.h) * n) / n; const tex::Image one = tex::resize(im, side, side); im.w = im.h = side * n; im.px.resize(size_t(im.w) * size_t(im.h) * 4); for (int y = 0; y < im.h; y++) for (int x = 0; x < n; x++) memcpy(&im.px[(size_t(y) * size_t(im.w) + size_t(x * side)) * 4], &one.px[size_t(y % side) * size_t(side) * 4], size_t(side) * 4);
}

struct Shaped { Mesh mesh; std::vector<tex::Image> pictures; };  // the pictures of the pieces: the item's own first
inline Mat inverseOf(const Mat& m) {  // of one that turns, moves, and resizes evenly
    const float k = m.m[0][0] * m.m[0][0] + m.m[0][1] * m.m[0][1] + m.m[0][2] * m.m[0][2]; Mat r = scaleBy(1); for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) r.m[i][j] = m.m[j][i] / std::max(k, 1e-20f);
    const Vec t = apply(r, {m.m[3][0], m.m[3][1], m.m[3][2]}) * -1; r.m[3][0] = t.x; r.m[3][1] = t.y; r.m[3][2] = t.z; return r;
}
// Where an extra goes on the character. main: where the item itself goes.
inline Mat extraPlace(const sm::Extra& e, Vec anchor, const Mat& main) { return e.along() ? mul(placeAt({}, e.pos, e.rot, e.scale), main) : placeAt(anchor, e.pos, e.rot, e.scale); }
inline void extraShape(const World* w, const fs::path& dir, const std::string& id, const sm::Extra& e, Vec anchor, Mesh& mesh, tex::Image& picture);
// The item with its extras, measured like the item alone, so everything that places, bends or draws it needs to know nothing about them.
// get: the model and picture of one of them.
// without: which of them to leave out of the model.
template <class F> inline Shaped pile(Mesh&& mesh, tex::Image&& picture, const std::vector<sm::Extra>& extras, Vec anchor, const Mat& main, F&& get, const std::set<size_t>& without = {}) {
    Shaped o; o.mesh = std::move(mesh); o.pictures.push_back(std::move(picture)); if (extras.empty()) return o;
    const int side = sm::sideOf(extras.size() + 1); const Mat back = inverseOf(main); tidyPicture(o.mesh, o.pictures[0]); for (auto& v : o.mesh) models::intoSquare(v.u, v.v, 0, side);
    for (size_t i = 0; i < extras.size(); i++) {
        Mesh m; tex::Image im; get(i, m, im); tidyPicture(m, im); if (without.count(i)) m.clear(); const Mat to = mul(extraPlace(extras[i], anchor, main), back);
        for (auto& v : m) { v.p = apply(to, v.p); v.n = turn(to, v.n); models::intoSquare(v.u, v.v, i + 1, side); } o.mesh.insert(o.mesh.end(), m.begin(), m.end()); o.pictures.push_back(std::move(im));
    }
    if (o.mesh.empty() && !without.empty()) prism(o.mesh, {}, {.002f, .002f, .002f});  // only a cape: the item still needs something to be
    return o;
}
// The capes among the extras that move by themselves. Only one can be worn at a time.
inline std::set<size_t> clothsOf(const World& w, const std::vector<sm::Extra>& extras);
inline Shaped pile(const World* w, const fs::path& dir, const std::string& id, Mesh&& mesh, tex::Image&& picture, const std::vector<sm::Extra>& extras, Vec anchor, const Mat& main, bool worn = false) { return pile(std::move(mesh), std::move(picture), extras, anchor, main, [&](size_t i, Mesh& m, tex::Image& im) { extraShape(w, dir, id, extras[i], anchor, m, im); }, worn && w ? clothsOf(*w, extras) : std::set<size_t>()); }
// The one picture of a part of a character. Nothing but it says what the part is made of, so materials are painted on.
inline tex::Image partPicture(const Shaped& s, const std::vector<sm::Extra>& extras, const std::vector<sm::Material>& materials, const float* color = nullptr) {
    if (extras.empty()) return s.pictures[0];
    std::vector<tex::Image> v{s.pictures[0]}; if (color && !v[0].w) { v[0].w = v[0].h = 8; for (int i = 0; i < 256; i++) v[0].px.push_back(i % 4 == 3 ? 255 : uint8_t(std::clamp(color[i % 4], 0.f, 1.f) * 255 + .5f)); } else if (color) content::recolorImage(v[0], color);
    for (size_t i = 0; i < extras.size(); i++) v.push_back(models::skin(s.pictures[i + 1].w ? &s.pictures[i + 1] : nullptr, extras[i], materials, 0, 1, false));
    return models::joined(v);
}
}  // namespace studio
