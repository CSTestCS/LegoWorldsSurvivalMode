// Faces on heads of the player's own. The game shows a face on a thin shell in front of its own head, which would hang in the air or be
// inside a head of another shape. So the shell is made again from the head itself: every bit of it that looks forward gets the part of
// the face that is in front of it, as if the face was projected onto it. Included by limbmake.h.
#pragma once

// Where the game's own shell has which part of the picture: u and v of a place on the head, in the game's measure. One face is a
// quarter of a picture with 4 x 4 of them.
struct FaceMap { float u = .125f, perX = 2.557f, top = .3769f, v = .065f, perY = 2.557f, lo[2] = {.001f, .065f}, hi[2] = {.249f, .248f}; };
struct FaceOn { bool on = false; float pos[2] = {}, scale = 1; FaceMap map; Mat back = scaleBy(1); };  // back: undoes what one character has changed about the head, so the face goes along with it

inline Mat undone(const Mat& m) {
    rig::M34 a, b; for (int i = 0; i < 4; i++) for (int j = 0; j < 3; j++) a.m[i][j] = m.m[i][j];
    Mat r = scaleBy(1); if (!rig::inverse(a, b)) return r;
    for (int i = 0; i < 4; i++) for (int j = 0; j < 3; j++) r.m[i][j] = float(b.m[i][j]);
    return r;
}
inline FaceOn faceFor(const content::NewPart& p, const content::Choice* c, const FaceMap& map) {
    FaceOn f; f.on = p.head() && p.face; f.map = map; f.scale = p.faceScale; std::copy_n(p.facePos, 2, f.pos); if (c) f.back = undone(adjusted(*c, roomFor(p.pool, false).middle)); return f;
}
// The shell for a head on the mannequin. out: how far it is above the head. was: where each corner is on the head's own picture.
inline Mesh faceOn(const Mesh& head, const FaceOn& f, float out = .007f, std::vector<std::array<float, 2>>* was = nullptr) {
    Mesh o; if (!f.on || head.empty()) return o;
    struct At { Vertex v; float x, y, z; };  // x and y: on the picture. z: how far to the front
    const float middle = f.map.top - ((f.map.lo[1] + f.map.hi[1]) / 2 - f.map.v) / f.map.perY, size = std::max(.05f, f.scale);
    auto see = [&](const Vertex& v) { const Vec q = apply(f.back, v.p); return At{v, f.map.u + (q.x - f.pos[0]) / size * kUnit * f.map.perX, f.map.v + (f.map.top - middle - ((q.y - f.pos[1]) * kUnit - middle) / size) * f.map.perY, q.z}; };
    // What is seen from the front, so that nothing is printed on what is behind something else.
    constexpr int N = 160; const float w = f.map.hi[0] - f.map.lo[0], h = f.map.hi[1] - f.map.lo[1]; std::vector<float> front(N * N, -1e30f); auto cx = [&](float x) { return (x - f.map.lo[0]) / w * N; }; auto cy = [&](float y) { return (y - f.map.lo[1]) / h * N; };
    std::vector<std::array<At, 3>> all; for (size_t i = 0; i + 2 < head.size(); i += 3) {
        const std::array<At, 3> t{see(head[i]), see(head[i + 1]), see(head[i + 2])}; const float x0 = std::min({t[0].x, t[1].x, t[2].x}), x1 = std::max({t[0].x, t[1].x, t[2].x}), y0 = std::min({t[0].y, t[1].y, t[2].y}), y1 = std::max({t[0].y, t[1].y, t[2].y});
        if (x1 <= f.map.lo[0] || x0 >= f.map.hi[0] || y1 <= f.map.lo[1] || y0 >= f.map.hi[1]) continue;
        all.push_back(t); const float ax = cx(t[0].x), ay = cy(t[0].y), bx = cx(t[1].x) - ax, by = cy(t[1].y) - ay, qx = cx(t[2].x) - ax, qy = cy(t[2].y) - ay, area = bx * qy - qx * by; if (std::fabs(area) < 1e-9f) continue;
        for (int y = std::max(0, int(cy(y0))); y <= std::min(N - 1, int(cy(y1))); y++) for (int x = std::max(0, int(cx(x0))); x <= std::min(N - 1, int(cx(x1))); x++) {
            const float px = float(x) + .5f - ax, py = float(y) + .5f - ay, b = (px * qy - qx * py) / area, c = (bx * py - px * by) / area; if (b < 0 || c < 0 || b + c > 1) continue;
            float& z = front[size_t(y * N + x)]; z = std::max(z, t[0].z * (1 - b - c) + t[1].z * b + t[2].z * c);
        }
    }
    auto hidden = [&](float x, float y, float z) { float least = 1e30f; const int X = int(cx(x)), Y = int(cy(y)); for (int j = std::max(0, Y - 1); j <= std::min(N - 1, Y + 1); j++) for (int i = std::max(0, X - 1); i <= std::min(N - 1, X + 1); i++) least = std::min(least, front[size_t(j * N + i)]); return least < 1e29f && z < least - .05f; };
    auto between = [](const At& a, const At& b, float t) { At r = a; auto k = [&](float p, float q) { return p + (q - p) * t; }; r.v.p = a.v.p + (b.v.p - a.v.p) * t; r.v.n = norm(a.v.n + (b.v.n - a.v.n) * t); r.v.u = k(a.v.u, b.v.u); r.v.v = k(a.v.v, b.v.v); r.x = k(a.x, b.x); r.y = k(a.y, b.y); r.z = k(a.z, b.z); return r; };
    for (auto& t : all) {
        Vec n = t[0].v.n + t[1].v.n + t[2].v.n; if (turn(f.back, n).z < .08f) continue;       // the sides, the top and what is under the chin
        std::vector<At> p(t.begin(), t.end()); for (int side = 0; side < 4 && !p.empty(); side++) {  // only what is on the picture
            const bool y = side > 1, most = side & 1; const float edge = most ? f.map.hi[y] : f.map.lo[y]; auto in = [&](const At& a) { const float d = (y ? a.y : a.x) - edge; return most ? -d : d; };
            std::vector<At> q; for (size_t i = 0; i < p.size(); i++) { const At &a = p[i], &b = p[(i + 1) % p.size()]; const float d = in(a), e = in(b); if (d >= 0) q.push_back(a); if ((d >= 0) != (e >= 0)) q.push_back(between(a, b, d / (d - e))); } p.swap(q);
        }
        std::vector<std::array<At, 3>> left; for (size_t i = 1; i + 1 < p.size(); i++) left.push_back({p[0], p[i], p[i + 1]});
        while (!left.empty()) {  // in small pieces, because one may be partly behind something
            const auto s = left.back(); left.pop_back(); float longest = 0; int e = 0; for (int k = 0; k < 3; k++) { const At &a = s[size_t(k)], &b = s[size_t((k + 1) % 3)]; const float d = std::max(std::fabs(a.x - b.x) / w, std::fabs(a.y - b.y) / h); if (d > longest) { longest = d; e = k; } }
            if (longest > .08f && o.size() + left.size() * 3 < 60000) { const At &a = s[size_t(e)], &b = s[size_t((e + 1) % 3)], &c = s[size_t((e + 2) % 3)], m = between(a, b, .5f); left.push_back({a, m, c}); left.push_back({m, b, c}); continue; }
            if (hidden((s[0].x + s[1].x + s[2].x) / 3, (s[0].y + s[1].y + s[2].y) / 3, (s[0].z + s[1].z + s[2].z) / 3)) continue;
            for (auto& a : s) { Vertex v = a.v; v.p = v.p + norm(v.n) * out; if (was) was->push_back({v.u, v.v}); v.u = a.x; v.v = a.y; o.push_back(v); }
        }
    }
    return o;
}
// The game shows a face without anything see-through, so where there are no lines the picture has to look like the head behind it. This is
// that part of the head, the size of one face. im: the head's picture, over color.
inline tex::Image behindFace(const Mesh& head, const FaceOn& f, const tex::Image& im, const float* color) {
    constexpr int N = 256; tex::Image o; std::vector<std::array<float, 2>> was; const Mesh m = faceOn(head, f, 0, &was); if (m.empty()) return o;
    o.w = o.h = N; o.px.assign(size_t(N) * N * 4, 0); double sum[3] = {}; size_t n = 0;
    auto look = [&](float u, float v, float* c) {
        for (size_t k = 0; k < 3; k++) c[k] = color[k] * 255;
        if (im.w < 1) return;
        const float x = (u - std::floor(u)) * float(im.w) - .5f, y = (v - std::floor(v)) * float(im.h) - .5f, fx = x - std::floor(x), fy = y - std::floor(y); const int i = int(std::floor(x)), j = int(std::floor(y)); float s[4] = {};
        for (int q = 0; q < 4; q++) { const uint8_t* p = &im.px[(size_t((j + q / 2 + im.h) % im.h) * size_t(im.w) + size_t((i + q % 2 + im.w) % im.w)) * 4]; const float w = (q % 2 ? fx : 1 - fx) * (q / 2 ? fy : 1 - fy); for (size_t k = 0; k < 4; k++) s[k] += float(p[k]) * w; }
        for (size_t k = 0; k < 3; k++) c[k] = c[k] * (1 - s[3] / 255) + s[k] * s[3] / 255;
    };
    for (size_t i = 0; i + 2 < m.size(); i += 3) {
        float x[3], y[3]; for (size_t k = 0; k < 3; k++) { x[k] = m[i + k].u * 4 * N; y[k] = m[i + k].v * 4 * N; }
        const float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]); if (std::fabs(area) < 1e-6f) continue;
        for (int py = std::max(0, int(std::min({y[0], y[1], y[2]}))); py <= std::min(N - 1, int(std::max({y[0], y[1], y[2]}))); py++) for (int px = std::max(0, int(std::min({x[0], x[1], x[2]}))); px <= std::min(N - 1, int(std::max({x[0], x[1], x[2]}))); px++) {
            const float dx = float(px) + .5f - x[0], dy = float(py) + .5f - y[0], b = (dx * (y[2] - y[0]) - (x[2] - x[0]) * dy) / area, c = ((x[1] - x[0]) * dy - dx * (y[1] - y[0])) / area, a = 1 - b - c; if (a < -.001f || b < -.001f || c < -.001f) continue;
            uint8_t* to = &o.px[(size_t(py) * N + size_t(px)) * 4]; if (to[3]) continue;
            float rgb[3]; look(was[i][0] * a + was[i + 1][0] * b + was[i + 2][0] * c, was[i][1] * a + was[i + 1][1] * b + was[i + 2][1] * c, rgb); for (size_t k = 0; k < 3; k++) { to[k] = uint8_t(std::clamp(rgb[k], 0.f, 255.f) + .5f); sum[k] += to[k]; } to[3] = 255; n++;
        }
    }
    if (!n) return {};
    // Around it, where smaller sizes of the picture still reach, it goes on the same way.
    std::vector<size_t> edge, next; for (size_t i = 0; i < size_t(N) * N; i++) if (o.px[i * 4 + 3]) edge.push_back(i);
    while (!edge.empty()) { next.clear(); for (size_t i : edge) { const int x = int(i % N), y = int(i / N); for (int q = 0; q < 4; q++) { const int a = x + (q == 0) - (q == 1), b = y + (q == 2) - (q == 3); if (a < 0 || b < 0 || a >= N || b >= N) continue; const size_t t = size_t(b) * N + size_t(a); if (o.px[t * 4 + 3]) continue; memcpy(&o.px[t * 4], &o.px[i * 4], 4); next.push_back(t); } } edge.swap(next); }
    return o;
}
// The game's own shells, from the files of its faces, and how the picture lies on them.
inline std::vector<body::Limb> facesOf(const content::Files& files, FaceMap& map) {
    std::vector<body::Limb> v; std::set<std::array<uint32_t, 4>> met; int read = 0; bool known = false; std::vector<std::string> names;
    for (auto& n : files.names) if (n.find("\\FACETEX\\") != n.npos && content::ends(n, "_DX11.GSC")) names.push_back(n);
    std::stable_partition(names.begin(), names.end(), [](const std::string& n) { return n.find("FACETEX_HEAD_") != n.npos; });  // the one most faces have
    for (auto& n : names) if (read++ < 400) try {
        const content::Bytes b = files.read(n); const shape::File f(b); std::map<std::string, std::set<uint32_t, std::greater<>>> levels; for (auto& u : f.uses()) levels[u.object].insert(f.raw(u.part).count);  // by how much there is to them: these files list the ones for far away first
        for (auto& u : f.uses()) {
            const auto r = f.raw(u.part); auto& g = levels[u.object];
            if (!r.plain || !r.count || !met.insert({r.count, r.first, r.base, uint32_t(r.layout.stride)}).second) continue;
            body::Limb l; l.draw.limb = limbs::HEAD; l.draw.role = limbs::FACE; l.draw.level = int(std::distance(g.begin(), g.find(r.count))); l.draw.first = r.first; l.draw.count = r.count; l.draw.base = int32_t(r.base); l.draw.stride = r.layout.stride; l.layout = r.layout; l.mesh = f.meshOf(u.part);
            int sum = 0; for (size_t i = 0; i + 2 < l.mesh.idx.size(); i += 3) { const float x = content::Template::facing(l.mesh, i); sum += (x > 0) - (x < 0); } l.turned = sum < 0;
            if (!known && l.mesh.verts.size() > 8) {  // how the picture lies on it, from the part that looks straight ahead
                double xx = 0, xu = 0, y1 = 0, v1 = 0, yy = 0, yv = 0; int k = 0; FaceMap m; m.lo[0] = m.lo[1] = 1; m.hi[0] = m.hi[1] = 0;
                for (auto& c : l.mesh.verts) { m.lo[0] = std::min(m.lo[0], c.u); m.hi[0] = std::max(m.hi[0], c.u); m.lo[1] = std::min(m.lo[1], c.v); m.hi[1] = std::max(m.hi[1], c.v); if (c.p.z > -.02f || std::fabs(c.p.x) > .04f || c.n.y > .3f || c.n.y < -.3f) continue; const double x = c.p.x, y = c.p.y + locator(11).y; xx += x * x; xu += x * (c.u - .125); y1 += y; v1 += c.v; yy += y * y; yv += y * c.v; k++; }
                const double d = k * yy - y1 * y1; if (k >= 6 && xx > 1e-6 && d > 1e-9) { const double slope = (k * yv - y1 * v1) / d; m.perX = float(xu / xx); m.perY = float(-slope); m.v = m.lo[1]; m.top = float((v1 / k - m.v) / -slope + y1 / k); if (m.perX > 1.2f && m.perX < 5 && m.perY > 1.2f && m.perY < 5 && m.lo[0] >= 0 && m.lo[1] >= 0 && m.hi[0] <= .26f && m.hi[1] <= .26f && m.top > .3f && m.top < .45f) { map = m; known = true; } }
            }
            v.push_back(std::move(l));
        }
    } catch (std::exception&) {}
    if (v.size() > 200) v.resize(200);
    return v;
}
