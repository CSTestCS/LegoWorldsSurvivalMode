// Reads and writes the .DAT archives LEGO Worlds loads (".CC40TAD", version -11).
// Files are looked up by path hash, so names never need to be read from the big archives.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#endif

namespace dat {
typedef std::vector<uint8_t> Bytes;

inline std::string norm(std::string p) {
    for (char& c : p) c = c == '/' ? '\\' : (c >= 'a' && c <= 'z' ? char(c - 32) : c);
    size_t i = p.find_first_not_of('\\');
    return i == std::string::npos ? "" : p.substr(i);
}
inline uint32_t hashPath(const std::string& p) {
    uint32_t h = 0x811c9dc5;
    for (unsigned char c : norm(p)) h = (h ^ c) * 0x199933;
    return h;
}

// ---- Decompression --------------------------------------------------------------------------
namespace detail {
struct Fail : std::runtime_error { using std::runtime_error::runtime_error; };

inline void rc4(const uint8_t* key, size_t kn, uint8_t* d, size_t n) {
    uint8_t S[256]; int j = 0;
    for (int i = 0; i < 256; i++) S[i] = uint8_t(i);
    for (int i = 0; i < 256; i++) { j = (j + S[i] + key[i % kn]) & 255; std::swap(S[i], S[j]); }
    int i = j = 0;
    for (size_t k = 0; k < n; k++) {
        i = (i + 1) & 255; j = (j + S[i]) & 255; std::swap(S[i], S[j]);
        d[k] ^= S[(S[i] + S[j]) & 255];
    }
}

// Canonical Huffman decoder. Bits are supplied one at a time by the caller, first bit first.
struct Huff {
    uint16_t count[17], sym[600]; int single = -1;
    void build(const uint8_t* len, int n) {
        memset(count, 0, sizeof count); single = -1;
        for (int i = 0; i < n; i++) { if (len[i] > 16) throw Fail("bad code length"); count[len[i]]++; }
        count[0] = 0;
        uint16_t offs[18]; offs[1] = 0;
        for (int i = 1; i <= 16; i++) offs[i + 1] = uint16_t(offs[i] + count[i]);
        for (int i = 0; i < n; i++) if (len[i]) sym[offs[len[i]]++] = uint16_t(i);
    }
    template <class Bit> int get(Bit&& bit) const {
        if (single >= 0) return single;
        int code = 0, first = 0, index = 0;
        for (int l = 1; l <= 16; l++) {
            code |= bit();
            if (code - count[l] < first) return sym[index + code - first];
            index += count[l]; first = (first + count[l]) << 1; code <<= 1;
        }
        throw Fail("bad code");
    }
};

// LZ2K is LHA's lh5: blocks of canonical Huffman codes over an 8 KB window.
inline void lz2k(const uint8_t* in, size_t n, uint8_t* out, size_t outN) {
    size_t bitPos = 0;
    auto bit = [&]() -> int {
        size_t b = bitPos >> 3; int v = b < n ? (in[b] >> (7 - (bitPos & 7))) & 1 : 0;
        if (b > n + 16) throw Fail("LZ2K data ended early");
        bitPos++; return v;
    };
    auto bits = [&](int k) { int v = 0; while (k--) v = v * 2 + bit(); return v; };
    auto small = [&](Huff& h, int nn, int nbit, int special) {
        uint8_t len[20] = {}; int c = bits(nbit);
        if (!c) { h.single = bits(nbit); return; }
        for (int i = 0; i < c;) {
            int l = bits(3);
            if (l == 7) while (bit()) l++;
            if (i >= nn) throw Fail("LZ2K table");
            len[i++] = uint8_t(l);
            if (i == special) i += bits(2);
        }
        h.build(len, nn);
    };
    Huff t, c, p; int left = 0; size_t o = 0;
    while (o < outN) {
        if (!left) {
            left = bits(16);
            if (!left) left = 65536;
            small(t, 19, 5, 3);
            uint8_t len[510] = {}; int cn = bits(9);
            if (!cn) c.single = bits(9);
            else {
                for (int i = 0; i < cn;) {
                    int s = t.get(bit);
                    if (s > 2) { if (i >= 510) throw Fail("LZ2K table"); len[i++] = uint8_t(s - 2); }
                    else i += s == 0 ? 1 : s == 1 ? bits(4) + 3 : bits(9) + 20;
                }
                c.build(len, 510);
            }
            small(p, 14, 4, -1);
        }
        left--;
        int s = c.get(bit);
        if (s < 256) { out[o++] = uint8_t(s); continue; }
        int k = p.get(bit);
        size_t dist = size_t(k < 2 ? k : (1 << (k - 1)) + bits(k - 1)) + 1;
        for (int len = s - 253; len-- && o < outN; o++) out[o] = dist <= o ? out[o - dist] : 0;
    }
}

// TT's "DFLT": ordinary deflate with the block type numbers for stored and dynamic swapped.
// `plain`: ordinary Deflate block numbers. The other way round, 0 and 2 trade places and stored blocks have no check value.
inline void dflt(const uint8_t* in, size_t n, uint8_t* out, size_t outN, bool plain) {
    static const uint16_t LB[] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
    static const uint8_t LE[] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
    static const uint16_t DB[] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
    static const uint8_t DE[] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
    static const uint8_t ORD[] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
    size_t bp = 0, o = 0;
    auto bit = [&]() -> int {
        size_t b = bp >> 3; if (b > n + 16) throw Fail("DFLT data ended early");
        int v = b < n ? (in[b] >> (bp & 7)) & 1 : 0; bp++; return v;
    };
    auto bits = [&](int k) { int v = 0; for (int i = 0; i < k; i++) v |= bit() << i; return v; };
    for (bool last = false; !last && o < outN;) {
        last = bit(); int type = bits(2); if (plain && type != 1) type = type == 0 ? 2 : type == 2 ? 0 : 3;
        if (type == 2) {
            size_t b = (bp + 7) / 8; if (b + 2 > n) throw Fail("DFLT stored block");
            size_t len = in[b] | in[b + 1] << 8; b += 2;
            if (plain) { if (b + 2 > n || (in[b] | in[b + 1] << 8) != int(~len & 0xffff)) throw Fail("DFLT stored block"); b += 2; }
            if (b + len > n || o + len > outN) throw Fail("DFLT stored block");
            memcpy(out + o, in + b, len); o += len; bp = (b + len) * 8; continue;
        }
        if (type == 3) throw Fail("DFLT block type");
        uint8_t len[320] = {}; Huff l, d;
        if (type == 1) {
            for (int i = 0; i < 288; i++) len[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            l.build(len, 288); memset(len, 5, 32); d.build(len, 32);
        } else {
            int nl = bits(5) + 257, nd = bits(5) + 1, nc = bits(4) + 4; uint8_t cl[19] = {}; Huff c;
            for (int i = 0; i < nc; i++) cl[ORD[i]] = uint8_t(bits(3));
            c.build(cl, 19);
            for (int i = 0; i < nl + nd;) {
                int s = c.get(bit), rep, v = 0;
                if (s < 16) { len[i++] = uint8_t(s); continue; }
                if (s == 16) { if (!i) throw Fail("DFLT table"); v = len[i - 1]; rep = 3 + bits(2); }
                else rep = s == 17 ? 3 + bits(3) : 11 + bits(7);
                if (i + rep > nl + nd) throw Fail("DFLT table");
                while (rep--) len[i++] = uint8_t(v);
            }
            l.build(len, nl); d.build(len + nl, nd);
        }
        while (true) {
            int s = l.get(bit);
            if (s == 256) break;
            if (s < 256) { if (o >= outN) throw Fail("DFLT too long"); out[o++] = uint8_t(s); continue; }
            s -= 257; if (s > 28) throw Fail("DFLT length");
            int n2 = LB[s] + bits(LE[s]), ds = d.get(bit); if (ds > 29) throw Fail("DFLT distance");
            size_t dist = size_t(DB[ds] + bits(DE[ds])); if (dist > o) throw Fail("DFLT distance");
            while (n2-- && o < outN) { out[o] = out[o - dist]; o++; }
        }
    }
    if (o < outN) throw Fail("DFLT data ended early");
}
inline uint32_t le32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24; }
inline bool isChunk(const uint8_t* p, size_t n) {
    return n >= 12 && (!memcmp(p, "LZ2K", 4) || !memcmp(p, "DFLT", 4) || !memcmp(p, "ZIPX", 4));
}
}  // namespace detail

// Undoes every layer of chunked compression / scrambling. Throws std::runtime_error on bad data.
inline Bytes unpack(Bytes z) {
    using namespace detail;
    for (int layer = 0; layer < 3 && isChunk(z.data(), z.size()); layer++) {
        Bytes out;
        for (size_t p = 0; p + 12 <= z.size();) {
            if (!isChunk(&z[p], z.size() - p)) throw Fail("unknown chunk inside archive");
            bool lz = !memcmp(&z[p], "LZ2K", 4), zx = !memcmp(&z[p], "ZIPX", 4);
            uint32_t a = le32(&z[p + 4]), b = le32(&z[p + 8]), zs = lz ? b : a, us = lz ? a : b;
            p += 12;
            if (zs > z.size() - p || us > (1u << 30)) throw Fail("damaged chunk");
            size_t at = out.size(); out.resize(at + us);
            if (zx) {
                if (zs != us) throw Fail("compressed ZIPX chunk");
                uint8_t key[4]; memcpy(key, &z[p - 8], 4);
                memcpy(out.data() + at, z.data() + p, us); rc4(key, 4, out.data() + at, us);
            } else if (zs == us) memcpy(out.data() + at, z.data() + p, us);
            else if (lz) lz2k(z.data() + p, zs, out.data() + at, us);
            else try { dflt(z.data() + p, zs, out.data() + at, us, false); } catch (Fail&) { dflt(z.data() + p, zs, out.data() + at, us, true); }
            p += zs;
        }
        z.swap(out);
    }
    return z;
}

// ---- Reading --------------------------------------------------------------------------------
struct Entry { uint64_t off; uint32_t zsize, size; };

class Archive {
    FILE* f_ = nullptr;
    std::map<uint32_t, Entry> byHash_;
    Bytes at(uint64_t off, uint64_t n) const {
        Bytes b(static_cast<size_t>(n));
#ifdef _WIN32
        if (_fseeki64(f_, int64_t(off), SEEK_SET)) throw std::runtime_error("seek failed");
#else
        if (fseeko(f_, off_t(off), SEEK_SET)) throw std::runtime_error("seek failed");
#endif
        if (n && fread(b.data(), 1, b.size(), f_) != b.size()) throw std::runtime_error("archive is cut short");
        return b;
    }
public:
    std::vector<std::string> names;  // only the paths the archive spells out
    uint32_t version = 0;
    Archive(const Archive&) = delete;
    Archive& operator=(const Archive&) = delete;
    ~Archive() { if (f_) fclose(f_); }
#ifdef _WIN32
    explicit Archive(const std::wstring& p, bool wantNames = false) : f_(_wfopen(p.c_str(), L"rb")) { load(wantNames); }
#else
    explicit Archive(const std::string& p, bool wantNames = false) : f_(fopen(p.c_str(), "rb")) { load(wantNames); }
#endif
private:
    void load(bool wantNames) {
        if (!f_) throw std::runtime_error("cannot open archive");
        try { parse(wantNames); } catch (...) { fclose(f_); f_ = nullptr; throw; }
    }
    void parse(bool wantNames) {
        Bytes top = at(0, 8);
        uint64_t off = detail::le32(&top[0]); uint32_t sz = detail::le32(&top[4]);
        if (off & 0x80000000) off = ((off ^ 0xffffffff) << 8) + 0x100;
        if (sz < 40 || sz > (512u << 20)) throw std::runtime_error("not a LEGO Worlds archive");
        Bytes h = at(off, sz);
        auto need = [&](size_t p, size_t n) { if (p > h.size() || n > h.size() - p) throw std::runtime_error("archive index is damaged"); };
        auto u16 = [&](size_t p) { need(p, 2); return uint32_t(h[p] << 8 | h[p + 1]); };
        auto u32 = [&](size_t p) { need(p, 4); return uint32_t(h[p]) << 24 | h[p + 1] << 16 | h[p + 2] << 8 | h[p + 3]; };
        if (memcmp(&h[4], ".CC40TAD", 8)) throw std::runtime_error("not a LEGO Worlds archive");
        version = 0u - u32(12);
        uint32_t minor = u32(16), files = u32(20), nodes = u32(24), nsz = u32(28), nodeSize = minor >= 2 ? 12 : 10;
        if (version != 11 && version != 10) throw std::runtime_error("unsupported archive version " + std::to_string(int(version)));
        size_t p = 32 + size_t(nsz) + 4, ents = p + size_t(nodes) * nodeSize;
        need(32, nsz); need(p, size_t(nodes) * nodeSize);
        // The game writes the 4 padding bytes before the nodes, BrickVault's reader folds them into the first node.
        size_t esz = version >= 11 && minor >= 2 ? 16 : 12;
        size_t t = ents; bool found = false;
        for (size_t d = 0; d <= 8 && !found; d += 2)
            if (u32(ents + d) == 0u - version && u32(ents + d + 4) == files) { t = ents + d; found = true; }
        if (!found) throw std::runtime_error("archive index is damaged");
        t += 8; size_t crc = t + size_t(files) * esz; need(t, size_t(files) * (esz + 4));
        for (uint32_t i = 0; i < files; i++) {
            Entry e; size_t q = t + i * esz;
            if (esz == 16) { e.off = uint64_t(u32(q)) << 32 | u32(q + 4); q += 8; } else { e.off = u32(q); q += 4; }
            e.zsize = u32(q); e.size = u32(q + 4) & 0x7fffffff;
            byHash_[u32(crc + i * 4)] = e;
        }
        if (!wantNames) return;
        std::vector<std::string> path(nodes);
        size_t nb = p;
        for (uint32_t i = 0; i < nodes; i++) {
            size_t q = nb + size_t(i) * nodeSize;
            uint32_t no = u32(q), par = u16(q + 4); std::string s;
            if (no != 0xffffffff && no < nsz) s = reinterpret_cast<const char*>(&h[32 + no]);
            path[i] = (par < i && !path[par].empty() ? path[par] + "\\" : "") + s;
            if (!path[i].empty() && has(path[i])) names.push_back(path[i]);
        }
    }
public:
    size_t count() const { return byHash_.size(); }
    bool has(const std::string& path) const { return byHash_.count(hashPath(path)) != 0; }
    Bytes raw(const std::string& path) const {
        auto it = byHash_.find(hashPath(path));
        if (it == byHash_.end()) throw std::runtime_error("not in archive: " + path);
        return at(it->second.off, it->second.zsize);
    }
    Bytes read(const std::string& path) const {
        Bytes b = unpack(raw(path)); uint32_t want = byHash_.at(hashPath(path)).size;
        if (b.size() > want) b.resize(want);
        return b;
    }
};

// ---- Writing --------------------------------------------------------------------------------
class Writer {
    std::map<std::string, Bytes> files_;
    struct Node { std::string name; std::map<std::string, int> kids; std::vector<int> order; int parent = 0, index = 0, file = -1; uint32_t minHash = 0xffffffff; };
public:
    void add(const std::string& path, Bytes data) { files_[norm(path)] = std::move(data); }
    void add(const std::string& path, const std::string& text) { add(path, Bytes(text.begin(), text.end())); }
    bool has(const std::string& path) const { return files_.count(norm(path)) != 0; }
    size_t count() const { return files_.size(); }
    const std::map<std::string, Bytes>& files() const { return files_; }

    Bytes build(const std::string& title) const {
        Bytes out(0x108, 0), h;
        auto le = [](Bytes& b, uint32_t v) { for (int i = 0; i < 4; i++) b.push_back(uint8_t(v >> (8 * i))); };
        auto be = [](Bytes& b, uint32_t v) { for (int i = 3; i >= 0; i--) b.push_back(uint8_t(v >> (8 * i))); };
        auto be16 = [](Bytes& b, uint32_t v) { b.push_back(uint8_t(v >> 8)); b.push_back(uint8_t(v)); };
        auto str = [](Bytes& b, const std::string& s) { b.insert(b.end(), s.begin(), s.end()); };
        auto put = [](Bytes& b, size_t p, uint32_t v) { for (int i = 0; i < 4; i++) b[p + i] = uint8_t(v >> (8 * (3 - i))); };
        std::string tag = "LWSM" + title; if (tag.size() > 0xf0) tag.resize(0xf0);
        memcpy(&out[8], tag.data(), tag.size());

        struct Rec { std::string path; uint32_t crc, size; uint64_t off; };
        std::vector<Rec> recs; std::map<std::string, uint64_t> at; std::map<std::pair<uint64_t, size_t>, std::string> first;
        for (auto& f : files_) {
            uint32_t n = uint32_t(f.second.size()); uint64_t sum = 0xcbf29ce484222325ull; for (uint8_t c : f.second) sum = (sum ^ c) * 0x100000001b3ull;
            // Files that are the same to the last byte share their place. New models all come with the same shaders.
            if (auto it = first.find({sum, f.second.size()}); n && it != first.end() && files_.at(it->second) == f.second) { recs.push_back({f.first, hashPath(f.first), n, at[it->second]}); continue; }
            le(out, n); le(out, 0); le(out, n); le(out, 0); le(out, 0); le(out, 0);
            recs.push_back({f.first, hashPath(f.first), n, out.size()}); at[f.first] = out.size(); first[{sum, f.second.size()}] = f.first;
            out.insert(out.end(), f.second.begin(), f.second.end());
            if (out.size() > 0x7fffffff) throw std::runtime_error("mod archive is too large");
        }
        std::sort(recs.begin(), recs.end(), [](const Rec& a, const Rec& b) { return a.crc < b.crc; });
        for (size_t i = 1; i < recs.size(); i++) if (recs[i].crc == recs[i - 1].crc) throw std::runtime_error("two files share a name hash: " + recs[i].path);

        std::vector<Node> nodes(1);
        for (size_t i = 0; i < recs.size(); i++) {
            int cur = 0; size_t s = 0; const std::string& path = recs[i].path;
            while (true) {
                nodes[cur].minHash = std::min(nodes[cur].minHash, recs[i].crc);
                size_t e = path.find('\\', s); std::string seg = path.substr(s, e == std::string::npos ? e : e - s);
                auto it = nodes[cur].kids.find(seg); int k;
                if (it == nodes[cur].kids.end()) {
                    k = int(nodes.size()); Node nn; nn.name = seg; nn.parent = cur; nodes.push_back(nn);
                    nodes[cur].kids[seg] = k; nodes[cur].order.push_back(k);
                } else k = it->second;
                cur = k;
                if (e == std::string::npos) break;
                s = e + 1;
            }
            nodes[cur].file = int(i); nodes[cur].minHash = std::min(nodes[cur].minHash, recs[i].crc);
        }
        if (nodes.size() > 0xffff) throw std::runtime_error("too many files for one mod archive");
        std::vector<int> flat;
        struct Walk { static void go(std::vector<Node>& n, int i, std::vector<int>& f) {
            n[i].index = int(f.size()); f.push_back(i);
            std::sort(n[i].order.begin(), n[i].order.end(), [&](int a, int b) { return n[a].minHash > n[b].minHash; });
            for (size_t k = 0; k < n[i].order.size(); k++) go(n, Walk::nth(n, i, k), f);
        } static int nth(std::vector<Node>& n, int i, size_t k) { return n[i].order[k]; } };
        Walk::go(nodes, 0, flat);

        be(h, 0); str(h, ".CC40TAD"); be(h, 0u - 11); be(h, 2); be(h, uint32_t(recs.size())); be(h, uint32_t(flat.size()));
        size_t nameSizeAt = h.size(); be(h, 0); size_t nameBase = h.size(); Bytes table;
        for (int i : flat) {
            const Node& n = nodes[i];
            be16(table, n.order.empty() ? 0 : uint32_t(nodes[n.order.back()].index));
            uint32_t prev = 0;
            if (i) { const auto& sib = nodes[n.parent].order; auto it = std::find(sib.begin(), sib.end(), i); if (it != sib.begin()) prev = uint32_t(nodes[*(it - 1)].index); }
            be16(table, prev);
            if (!i) { be(table, 0xffffffff); be(table, 0); continue; }
            be(table, uint32_t(h.size() - nameBase)); be16(table, uint32_t(nodes[n.parent].index)); be16(table, n.file < 0 ? 0 : uint32_t(n.file));
            for (char c : n.name) h.push_back(uint8_t(c >= 'A' && c <= 'Z' ? c + 32 : c));
            h.push_back(0); h.push_back(0);
        }
        be16(h, 0); put(h, nameSizeAt, uint32_t(h.size() - nameBase));
        h.insert(h.end(), table.begin(), table.end()); be(h, 0);
        be(h, 0u - 11); be(h, uint32_t(recs.size()));
        for (auto& r : recs) { be(h, uint32_t(r.off >> 32)); be(h, uint32_t(r.off)); be(h, r.size); be(h, r.size); }
        for (auto& r : recs) be(h, r.crc);
        be(h, 0); be(h, 0);  // no hash collisions
        str(h, "additionalcontent/opus_beetlejuice"); h.push_back(0); h.insert(h.end(), 16, 0);
        for (int k = 0; k < 4; k++) {
            str(h, "ROTV"); be(h, uint32_t(recs.size()));
            if (k < 2) h.insert(h.end(), 16 * recs.size(), 0);
            else if (k == 2) h.insert(h.end(), recs.size(), 0);
            else for (auto& r : recs) be(h, r.size);
        }
        put(h, 0, uint32_t(h.size() - 4));
        out.resize((out.size() + 0xff) & ~size_t(0xff));
        uint32_t ho = uint32_t((out.size() - 0x100) >> 8) ^ 0xffffffff, hs = uint32_t(h.size());
        for (int i = 0; i < 4; i++) { out[i] = uint8_t(ho >> (8 * i)); out[4 + i] = uint8_t(hs >> (8 * i)); }
        out.insert(out.end(), h.begin(), h.end());
        return out;
    }
};
}  // namespace dat
