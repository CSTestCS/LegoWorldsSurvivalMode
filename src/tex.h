// DDS textures as LEGO Worlds stores them (.TEX files and the end of .NXG_TEXTURES): DXT1 or DXT5, top row first.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <stdexcept>
#include <vector>

namespace tex {
typedef std::vector<uint8_t> Bytes;
struct Image { int w = 0, h = 0; Bytes px; };  // RGBA

inline uint16_t to565(const int* c) { return uint16_t(((c[0] * 31 + 127) / 255) << 11 | ((c[1] * 63 + 127) / 255) << 5 | ((c[2] * 31 + 127) / 255)); }
inline void from565(uint16_t v, int* c) { c[0] = ((v >> 11) * 255 + 15) / 31; c[1] = (((v >> 5) & 63) * 255 + 31) / 63; c[2] = ((v & 31) * 255 + 15) / 31; }

inline void palette(const uint8_t* b, bool dxt1, int pal[4][4]) {
    uint16_t c0 = uint16_t(b[0] | b[1] << 8), c1 = uint16_t(b[2] | b[3] << 8);
    from565(c0, pal[0]); from565(c1, pal[1]); pal[0][3] = pal[1][3] = pal[2][3] = pal[3][3] = 255;
    for (int k = 0; k < 3; k++) {
        if (!dxt1 || c0 > c1) { pal[2][k] = (2 * pal[0][k] + pal[1][k]) / 3; pal[3][k] = (pal[0][k] + 2 * pal[1][k]) / 3; }
        else { pal[2][k] = (pal[0][k] + pal[1][k]) / 2; pal[3][k] = 0; }
    }
    if (dxt1 && c0 <= c1) pal[3][3] = 0;
}
inline void encodeColor(const uint8_t px[64], uint8_t* out) {
    // Endpoints along the block's strongest color direction; always written in four-color mode.
    float mean[3] = {}, cov[6] = {};
    for (int i = 0; i < 16; i++) for (int k = 0; k < 3; k++) mean[k] += px[i * 4 + k] / 16.f;
    for (int i = 0; i < 16; i++) {
        float d[3]; for (int k = 0; k < 3; k++) d[k] = px[i * 4 + k] - mean[k];
        cov[0] += d[0] * d[0]; cov[1] += d[0] * d[1]; cov[2] += d[0] * d[2]; cov[3] += d[1] * d[1]; cov[4] += d[1] * d[2]; cov[5] += d[2] * d[2];
    }
    float a[3] = {.6f, .7f, .5f};
    for (int it = 0; it < 6; it++) {
        float n[3] = {a[0] * cov[0] + a[1] * cov[1] + a[2] * cov[2], a[0] * cov[1] + a[1] * cov[3] + a[2] * cov[4], a[0] * cov[2] + a[1] * cov[4] + a[2] * cov[5]};
        float l = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]); if (l < 1e-6f) break;
        for (int k = 0; k < 3; k++) a[k] = n[k] / l;
    }
    float lo = 1e9f, hi = -1e9f;
    for (int i = 0; i < 16; i++) { float t = 0; for (int k = 0; k < 3; k++) t += (px[i * 4 + k] - mean[k]) * a[k]; lo = std::min(lo, t); hi = std::max(hi, t); }
    int e0[3], e1[3];
    for (int k = 0; k < 3; k++) { e0[k] = std::clamp(int(mean[k] + a[k] * hi + .5f), 0, 255); e1[k] = std::clamp(int(mean[k] + a[k] * lo + .5f), 0, 255); }
    uint16_t c0 = to565(e0), c1 = to565(e1); if (c0 < c1) std::swap(c0, c1);
    out[0] = uint8_t(c0); out[1] = uint8_t(c0 >> 8); out[2] = uint8_t(c1); out[3] = uint8_t(c1 >> 8);
    int pal[4][4]; palette(out, false, pal); uint32_t idx = 0;
    if (c0 != c1) for (int i = 0; i < 16; i++) {
        int best = 0, bd = 1 << 30;
        for (int j = 0; j < 4; j++) { int d = 0; for (int k = 0; k < 3; k++) { int e = px[i * 4 + k] - pal[j][k]; d += e * e; } if (d < bd) { bd = d; best = j; } }
        idx |= uint32_t(best) << (2 * i);
    }
    for (int i = 0; i < 4; i++) out[4 + i] = uint8_t(idx >> (8 * i));
}
inline void encodeAlpha(const uint8_t px[64], uint8_t* out) {
    int lo = 255, hi = 0; for (int i = 0; i < 16; i++) { lo = std::min<int>(lo, px[i * 4 + 3]); hi = std::max<int>(hi, px[i * 4 + 3]); }
    out[0] = uint8_t(hi); out[1] = uint8_t(lo); uint64_t idx = 0;
    if (hi > lo) for (int i = 0; i < 16; i++) {
        int best = 0, bd = 999;
        for (int j = 0; j < 8; j++) { int v = j == 0 ? hi : j == 1 ? lo : ((8 - j) * hi + (j - 1) * lo) / 7, d = std::abs(v - px[i * 4 + 3]); if (d < bd) { bd = d; best = j; } }
        idx |= uint64_t(best) << (3 * i);
    }
    for (int i = 0; i < 6; i++) out[2 + i] = uint8_t(idx >> (8 * i));
}
inline Image half(const Image& a) {
    Image b; b.w = std::max(1, a.w / 2); b.h = std::max(1, a.h / 2); b.px.resize(size_t(b.w) * b.h * 4);
    for (int y = 0; y < b.h; y++) for (int x = 0; x < b.w; x++) for (int k = 0; k < 4; k++) {
        int s = 0; for (int q = 0; q < 4; q++) s += a.px[(size_t(std::min(y * 2 + q / 2, a.h - 1)) * a.w + std::min(x * 2 + q % 2, a.w - 1)) * 4 + k];
        b.px[(size_t(y) * b.w + x) * 4 + k] = uint8_t((s + 2) / 4);
    }
    return b;
}
inline Image resize(const Image& a, int w, int h) {
    Image s = a; while (s.w >= w * 2 && s.h >= h * 2) s = half(s);
    Image b; b.w = w; b.h = h; b.px.resize(size_t(w) * h * 4);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        float fx = std::max(0.f, (x + .5f) * s.w / w - .5f), fy = std::max(0.f, (y + .5f) * s.h / h - .5f);
        int x0 = int(fx), y0 = int(fy), x1 = std::min(x0 + 1, s.w - 1), y1 = std::min(y0 + 1, s.h - 1); fx -= x0; fy -= y0;
        for (int k = 0; k < 4; k++) {
            auto at = [&](int X, int Y) { return float(s.px[(size_t(Y) * s.w + X) * 4 + k]); };
            b.px[(size_t(y) * w + x) * 4 + k] = uint8_t((at(x0, y0) * (1 - fx) + at(x1, y0) * fx) * (1 - fy) + (at(x0, y1) * (1 - fx) + at(x1, y1) * fx) * fy + .5f);
        }
    }
    return b;
}
inline int mipCount(int w, int h) { int n = 1; while (w > 1 || h > 1) { w = std::max(1, w / 2); h = std::max(1, h / 2); n++; } return n; }

// A number (1 to 65535) in the first 16 bytes of a picture, so that the in-game mod can recognise it. Nobody can see it: the few pixels it is
// in all get the color they have on average. Both colors of such a block are the same then, so which of them a pixel takes makes no
// difference, and that is where the number is. (Models without places on their picture show exactly that corner all over.)
inline constexpr uint32_t kMarked = 0x91248619u; inline constexpr uint8_t kMarkedClear[6] = {0x4A, 0x88, 0xAA, 0x48, 0xC5, 0x02};  // never 3, or never 6 and 7: those mean something else
inline uint32_t markDigits(int number) { uint32_t o = 0, n = uint32_t(number) & 0xFFFF, check = (n * 40503u >> 7) % 243; for (int i = 0; i < 16; i++) { uint32_t& from = i < 11 ? n : check; o |= from % 3 << (2 * i); from /= 3; } return o; }
inline int markNumber(uint32_t digits) { uint32_t n = 0; for (int i = 10; i >= 0; i--) n = n * 3 + (digits >> (2 * i) & 3); return n && n < 65536 && markDigits(int(n)) == digits ? int(n) : 0; }
inline void mark(uint8_t* p, int number, bool alpha) {
    auto even = [&](uint8_t* b, bool four, uint32_t bits) {
        const uint16_t c0 = uint16_t(b[0] | b[1] << 8), c1 = uint16_t(b[2] | b[3] << 8); int pal[4][3] = {}, sum[3] = {}; from565(c0, pal[0]); from565(c1, pal[1]);
        for (int k = 0; k < 3; k++) if (four || c0 > c1) { pal[2][k] = (2 * pal[0][k] + pal[1][k]) / 3; pal[3][k] = (pal[0][k] + 2 * pal[1][k]) / 3; } else pal[2][k] = (pal[0][k] + pal[1][k]) / 2;
        for (int i = 0; i < 16; i++) for (int k = 0; k < 3; k++) sum[k] += pal[b[4 + i / 4] >> (i % 4 * 2) & 3][k];
        const uint16_t c = uint16_t((sum[0] * 31 + 2040) / 4080 << 11 | (sum[1] * 63 + 2040) / 4080 << 5 | (sum[2] * 31 + 2040) / 4080); b[0] = b[2] = uint8_t(c); b[1] = b[3] = uint8_t(c >> 8); for (int i = 0; i < 4; i++) b[4 + i] = uint8_t(bits >> (8 * i));
    };
    if (!alpha) { even(p, false, kMarked); even(p + 8, false, markDigits(number)); return; }
    uint64_t bits = 0; for (int i = 0; i < 6; i++) bits |= uint64_t(p[2 + i]) << (8 * i); int a[8] = {p[0], p[1]}, sum = 0; for (int i = 1; i < 7; i++) a[i + 1] = p[0] > p[1] ? ((7 - i) * p[0] + i * p[1]) / 7 : i < 5 ? ((5 - i) * p[0] + i * p[1]) / 5 : i == 5 ? 0 : 255;
    for (int i = 0; i < 16; i++) sum += a[bits >> (3 * i) & 7];
    p[0] = p[1] = uint8_t(sum / 16); memcpy(p + 2, kMarkedClear, 6); even(p + 8, true, markDigits(number));
}
inline int markAt(const uint8_t* p) {
    auto digits = [](const uint8_t* b) { return uint32_t(b[4]) | uint32_t(b[5]) << 8 | uint32_t(b[6]) << 16 | uint32_t(b[7]) << 24; }; if (memcmp(p + 8, p + 10, 2)) return 0;
    if (!memcmp(p, p + 2, 2) && digits(p) == kMarked) return markNumber(digits(p + 8));
    return p[0] == p[1] && !memcmp(p + 2, kMarkedClear, 6) ? markNumber(digits(p + 8)) : 0;
}
// Marks every size of the image that has room for it, in case the game skips the largest.
inline void stamp(Bytes& o, int number) {
    const int bs = o[87] == '1' ? 8 : 16; size_t at = 128; int w = o[16] | o[17] << 8, h = o[12] | o[13] << 8;
    for (int l = o[28]; l > 0; l--, w = std::max(1, w / 2), h = std::max(1, h / 2)) { const size_t n = size_t(std::max(1, (w + 3) / 4) * std::max(1, (h + 3) / 4) * bs); if (n >= 16 && at + n <= o.size()) mark(&o[at], number, bs == 16); at += n; }
}
// Encodes with a full mip chain. number: the in-game mod recognises the picture by it.
inline Bytes encodeDds(const Image& src, bool alpha, int number = 0) {
    int bs = alpha ? 16 : 8, mips = mipCount(src.w, src.h); Bytes o(128, 0);
    auto put = [&](int at, uint32_t v) { for (int i = 0; i < 4; i++) o[at + i] = uint8_t(v >> (8 * i)); };
    put(0, 0x20534444); put(4, 124); put(8, 0xA1007); put(12, uint32_t(src.h)); put(16, uint32_t(src.w));
    put(20, uint32_t(std::max(1, (src.w + 3) / 4) * std::max(1, (src.h + 3) / 4) * bs)); put(24, 1); put(28, uint32_t(mips));
    put(76, 32); put(80, 4); put(84, alpha ? 0x35545844 : 0x31545844); put(108, 0x401008);
    Image m = src;
    for (int l = 0; l < mips; l++) {
        for (int y = 0; y < m.h; y += 4) for (int x = 0; x < m.w; x += 4) {
            uint8_t b[64], e[16];
            for (int i = 0; i < 16; i++) memcpy(b + i * 4, &m.px[(size_t(std::min(y + i / 4, m.h - 1)) * m.w + std::min(x + i % 4, m.w - 1)) * 4], 4);
            if (alpha) { encodeAlpha(b, e); encodeColor(b, e + 8); } else encodeColor(b, e);
            o.insert(o.end(), e, e + bs);
        }
        if (l + 1 < mips) m = half(m);
    }
    if (number) stamp(o, number);
    return o;
}

// With parts that aren't there at all, in the smallest format and one size only, which is how the game stores sheets of icons.
inline Bytes encodeCutout(const Image& im) {
    Bytes o = encodeDds(Image{8, 8, std::vector<uint8_t>(256, 0)}, false); o.resize(128); auto put = [&](size_t at, uint32_t v) { for (size_t i = 0; i < 4; i++) o[at + i] = uint8_t(v >> (8 * i)); };
    put(12, uint32_t(im.h)); put(16, uint32_t(im.w)); put(20, uint32_t(im.w / 4 * (im.h / 4) * 8)); put(28, 1); put(108, 0x1000);
    for (int y = 0; y + 3 < im.h; y += 4) for (int x = 0; x + 3 < im.w; x += 4) {
        uint8_t b[64], e[8]; int clear = 0, sum[3] = {}; for (int i = 0; i < 16; i++) { memcpy(b + i * 4, &im.px[(size_t(y + i / 4) * size_t(im.w) + size_t(x + i % 4)) * 4], 4); if (b[i * 4 + 3] < 128) clear++; else for (int k = 0; k < 3; k++) sum[k] += b[i * 4 + k]; }
        if (clear == 16) { const uint8_t none[8] = {0, 0, 0, 0, 255, 255, 255, 255}; o.insert(o.end(), none, none + 8); continue; }
        if (!clear) { encodeColor(b, e); o.insert(o.end(), e, e + 8); continue; }
        for (int i = 0; i < 16; i++) if (b[i * 4 + 3] < 128) for (int k = 0; k < 3; k++) b[i * 4 + k] = uint8_t(sum[k] / (16 - clear));
        encodeColor(b, e); uint16_t c0 = uint16_t(e[0] | e[1] << 8), c1 = uint16_t(e[2] | e[3] << 8); if (c0 > c1) std::swap(c0, c1);  // this order means: two colors, one between them, and nothing
        int pal[3][3]; from565(c0, pal[0]); from565(c1, pal[1]); for (int k = 0; k < 3; k++) pal[2][k] = (pal[0][k] + pal[1][k]) / 2;
        uint32_t bits = 0; for (int i = 0; i < 16; i++) { uint32_t best = 3; if (b[i * 4 + 3] >= 128) { int least = 1 << 30; for (uint32_t q = 0; q < 3; q++) { int d = 0; for (int k = 0; k < 3; k++) { const int z = pal[q][k] - b[i * 4 + k]; d += z * z; } if (d < least) { least = d; best = q; } } } bits |= best << (2 * i); }
        const uint8_t r[8] = {uint8_t(c0), uint8_t(c0 >> 8), uint8_t(c1), uint8_t(c1 >> 8), uint8_t(bits), uint8_t(bits >> 8), uint8_t(bits >> 16), uint8_t(bits >> 24)}; o.insert(o.end(), r, r + 8);
    }
    return o;
}

struct Dds { int w = 0, h = 0, mips = 1; bool dxt1 = true; size_t size = 0; };  // size includes the header
inline bool describe(const uint8_t* d, size_t n, Dds& o) {
    auto u = [&](int at) { return uint32_t(d[at] | d[at + 1] << 8 | d[at + 2] << 16) | uint32_t(d[at + 3]) << 24; };
    if (n < 128 || memcmp(d, "DDS ", 4) || (u(84) != 0x31545844 && u(84) != 0x35545844)) return false;
    o.h = int(u(12)); o.w = int(u(16)); o.mips = std::max(1, int(u(28))); o.dxt1 = u(84) == 0x31545844;
    if (o.w < 1 || o.h < 1 || o.w > 8192 || o.h > 8192 || o.mips > 14) return false;
    size_t s = 0; for (int i = 0, w = o.w, h = o.h; i < o.mips; i++, w = std::max(1, w / 2), h = std::max(1, h / 2)) s += size_t((w + 3) / 4) * ((h + 3) / 4) * (o.dxt1 ? 8 : 16);
    if (u(112) & 0x200) s *= 6;
    o.size = 128 + s; return o.size <= n;
}
inline bool decode(const Bytes& d, Image& out) {
    Dds i; if (!describe(d.data(), d.size(), i)) return false;
    out.w = i.w; out.h = i.h; out.px.assign(size_t(i.w) * i.h * 4, 255); const uint8_t* b = &d[128];
    for (int y = 0; y < i.h; y += 4) for (int x = 0; x < i.w; x += 4, b += i.dxt1 ? 8 : 16) {
        const uint8_t* c = i.dxt1 ? b : b + 8; int pal[4][4]; palette(c, i.dxt1, pal);
        uint32_t idx = c[4] | c[5] << 8 | c[6] << 16 | uint32_t(c[7]) << 24; uint64_t ai = 0;
        if (!i.dxt1) for (int k = 0; k < 6; k++) ai |= uint64_t(b[2 + k]) << (8 * k);
        for (int k = 0; k < 16; k++) {
            if (y + k / 4 >= i.h || x + k % 4 >= i.w) continue;
            uint8_t* p = &out.px[(size_t(y + k / 4) * i.w + x + k % 4) * 4]; const int* q = pal[idx >> (2 * k) & 3];
            for (int j = 0; j < 4; j++) p[j] = uint8_t(q[j]);
            if (!i.dxt1) {
                int j = int(ai >> (3 * k) & 7), a0 = b[0], a1 = b[1];
                p[3] = uint8_t(j == 0 ? a0 : j == 1 ? a1 : a0 > a1 ? ((8 - j) * a0 + (j - 1) * a1) / 7 : j == 6 ? 0 : j == 7 ? 255 : ((6 - j) * a0 + (j - 1) * a1) / 5);
            }
        }
    }
    return true;
}
// Recolors in place without re-compressing: only each block's two reference colors change, so no detail is lost.
inline bool recolor(Bytes& d, const std::function<void(int*)>& change) {
    Dds i; if (!describe(d.data(), d.size(), i)) return false;
    for (size_t p = 128; p < i.size; p += i.dxt1 ? 8 : 16) {
        uint8_t* b = &d[p + (i.dxt1 ? 0 : 8)]; uint16_t c[2] = {uint16_t(b[0] | b[1] << 8), uint16_t(b[2] | b[3] << 8)}, n[2];
        for (int k = 0; k < 2; k++) { int v[3]; from565(c[k], v); change(v); for (int& q : v) q = std::clamp(q, 0, 255); n[k] = to565(v); }
        bool four = c[0] > c[1]; uint32_t idx = b[4] | b[5] << 8 | b[6] << 16 | uint32_t(b[7]) << 24;
        if (i.dxt1 && four != (n[0] > n[1])) {  // the order of the two colors selects the block's mode
            if (n[0] == n[1]) { if (four) idx = 0; }
            else if (four) { std::swap(n[0], n[1]); idx ^= 0x55555555; }
            else { std::swap(n[0], n[1]); for (int k = 0; k < 16; k++) if ((idx >> (2 * k) & 3) < 2) idx ^= 1u << (2 * k); }
        }
        for (int k = 0; k < 2; k++) { b[k * 2] = uint8_t(n[k]); b[k * 2 + 1] = uint8_t(n[k] >> 8); }
        for (int k = 0; k < 4; k++) b[4 + k] = uint8_t(idx >> (8 * k));
    }
    return true;
}
}  // namespace tex
