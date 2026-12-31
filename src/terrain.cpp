// Terrain: counts the bricks that are really taken out of the world or put into it, whatever does it.
//
// The game stores the ground as columns of cells, a cell being one stud wide and one plate high. Everything that changes
// it ends in one function that rewrites part of a column. This file looks at the column before and after, so there is no
// guessing: the cell's own type says what it was made of. Three other functions tell who asked for the change, so that
// making the world, flowing lava and other players' work aren't counted.
//
// The places below belong to the last Steam version of the game. If the code there is different, nothing is touched.
#include "patch.h"
#include <map>
#include <unordered_map>

namespace terrain {
using sm::Cause;
struct Range { uint32_t from, to; Cause cause; };
static constexpr uint32_t kWorld = 0x2A99090, kSession = 0x2A9FC30, kAir = 0x33AD7A8;  // global variables
// Whoever isn't listed is one of the player's building tools. Of those only the Landscape Tool counts. The others are left alone (see hkPerform).
static constexpr Range kAskers[] = {
    {0xBD5DC0, 0xBD60EA, sm::BY_HAND},     // spade and pickaxe
    {0xBD71C0, 0xBD78C3, sm::BY_HAND},     // pneumatic hammer
    {0x1070290, 0x10715C0, sm::BY_FORCE},  // vehicles that dig, drill, flatten and mow
    {0x106F840, 0x106FAE4, sm::BY_FORCE},  // the trail they leave
    {0x118FE10, 0x11901C7, sm::BY_FORCE},  // every explosion
    {0x1188C80, 0x1188E9A, sm::BY_FORCE},  // things that dig where they hit
    {0x119B2D0, 0x119B58A, sm::BY_FORCE},  // paint bolts
    {0x1066470, 0x1066A4D, sm::BY_FORCE},  // things that put up a building where they land
    {0x1064EB0, 0x10652C5, sm::BY_FORCE},
    {0x10B1C60, 0x10B22C7, sm::BY_FORCE},
};
// These change the ground themselves instead of asking.
static constexpr Range kDirect[] = {
    {0x1070290, 0x10715C0, sm::BY_FORCE},  // vehicles
    {0x142B840, 0x142BD85, sm::BY_FORCE},  // big things that were thrown
    {0x10C17B0, 0x10C1926, sm::BY_TOOL}, {0x109D430, 0x109D932, sm::BY_TOOL}, {0x109F2F0, 0x109F7B2, sm::BY_TOOL},  // Build Tool
    {0x10D8D00, 0x10D9069, sm::BY_TOOL}, {0x113C430, 0x113C831, sm::BY_TOOL}, {0x10BE630, 0x10BEC56, sm::BY_TOOL},
};

static uint8_t* g_base; static bool g_active; static std::mutex g_mutex;  // g_mutex guards the two tables below
struct Asked { uint32_t id; uint8_t player; Cause cause; };
static std::unordered_map<void*, Asked> g_asked; static std::unordered_map<void*, Cause> g_jobs;

static const Cause* find(const Range* r, size_t n, void* from) { uint64_t at = uint64_t((uint8_t*)from - g_base); for (size_t i = 0; i < n; i++) if (at >= r[i].from && at < r[i].to) return &r[i].cause; return nullptr; }
template <class T> static T read(const void* p, size_t at) { T v; memcpy(&v, (const uint8_t*)p + at, sizeof v); return v; }

// --- What each cell type is made of -----------------------------------------------------------------------------------------
static int g_kind[256]; static uint32_t g_types; static uint8_t* g_table;  // guarded by g_lock
static void readTypes() {
    uint8_t* world = read<uint8_t*>(g_base, kWorld); if (!world) return;
    uint8_t* table = read<uint8_t*>(world, 0x488); uint32_t n = read<uint32_t>(world, 0x494); if (!table || n > 256 || (table == g_table && n == g_types)) return;
    g_table = table; g_types = n; std::fill(g_kind, g_kind + 256, -1); int known = 0; std::string odd;
    for (uint32_t i = 0; i < n; i++) {
        const char* s = read<const char*>(table + i * 0xD8, 0x28); static const char kPrefix[] = "CELLTYPE_MATERIAL_";
        if (!s || strncmp(s, kPrefix, sizeof kPrefix - 1)) continue;
        s += sizeof kPrefix - 1; int k = i == read<uint32_t>(g_base, kAir) ? -1 : sm::materialOfCell(s); g_kind[i] = k; if (k >= 0) known++; else if (odd.size() < 600) odd += std::string(" ") + s;
    }
    logLine("the game has %u kinds of terrain, %d of them are materials. Others:%s", n, known, odd.c_str());
}

// --- One change, from the first column to the last --------------------------------------------------------------------------
struct Change { Cause cause; bool strict = false, forget = false, free = false; std::vector<int> dug, laid; std::vector<int64_t> left; int refused = -1; const uint8_t* params = nullptr; std::vector<sm::Spot> spots; std::map<int, int> places; };
static thread_local Change* t_change; static thread_local const Cause* t_queued; static thread_local void* t_through;
struct Run { int top, base; uint8_t type; };
// The pieces of a column that touch lo to hi. The lowest isn't cut off at lo, because water put in the air pours down to the ground.
static void runs(const uint8_t* strip, int lo, int hi, std::vector<Run>& out) {
    out.clear(); const uint64_t* r = read<const uint64_t*>(strip, 0); int top = 0xFFF;
    for (int i = 0, n = read<uint16_t>(strip, 10); r && i < n && top >= lo; i++) { int base = int(r[i] >> 34 & 0xFFF); if (base <= hi) out.push_back({std::min(top, hi), base, uint8_t(r[i] >> 50)}); top = base - 1; }
}
// Where in the world something came out of the ground. A piece of ground knows which square of 32 by 32 columns it is, counted from a corner of
// the world, and a column its place within that. (What a change starts from is no help: most of them start from 0 and keep whole places in
// their list.) A few places per material are kept, picked evenly from all of them.
static constexpr float kStud = .08f, kPlate = .032f;
static bool column(const uint8_t* strip, const uint8_t* part, int& x, int& z, int& step) {
    const uint8_t* square = part ? read<const uint8_t*>(part, 0xA0) : nullptr; if (!square) return false;
    const uint8_t* first = read<const uint8_t*>(part, 0x68); if (!first || strip < first) return false;
    const int shift = part[0x20] & 7, wide = part[0x22]; const size_t at = size_t(strip - first) / 16; if (!wide || at >= size_t(wide) * part[0x21]) return false;
    step = 1 << shift; x = read<uint16_t>(square, 0x58) * 32 + int(at) / wide * step; z = read<uint16_t>(square, 0x5A) * 32 + int(at) % wide * step; return true;
}
// Undoing takes back what any of the game's tools did, but only the Landscape Tool costs and brings bricks. So it is remembered which cells
// that one changed last, 64 of a column in one number, and undoing only counts those.
static std::mutex g_markM; static std::unordered_map<uint64_t, uint64_t> g_marks; static std::atomic<bool> g_marked{false};
static uint64_t columnKey(const uint8_t* strip, const uint8_t* part) { int x, z, step; return column(strip, part, x, z, step) ? uint64_t(x) << 40 | uint64_t(z) << 16 : 1ull << 63 | uint64_t(uintptr_t(strip) & 0xFFFFFFFFFFFull) << 8; }
static int mark(uint64_t key, int base, int n, int how) {                                // how: 1 marks, 0 takes the mark away. Returns how many had one
    int had = 0; std::lock_guard<std::mutex> l(g_markM); if (how && g_marks.size() > 400000) g_marks.clear();
    for (int y = base; y < base + n;) {
        const int bit = y & 63, many = std::min(64 - bit, base + n - y); const uint64_t mask = (many == 64 ? ~0ull : (1ull << many) - 1) << bit; auto it = g_marks.find(key | uint64_t(y >> 6)); y += many;
        if (it != g_marks.end()) { had += __builtin_popcountll(it->second & mask); if (how) it->second |= mask; else if (!(it->second &= ~mask)) g_marks.erase(it); } else if (how) g_marks[key | uint64_t((y - many) >> 6)] = mask;
    }
    g_marked = !g_marks.empty(); return had;
}
static void remember(Change& c, int kind, const uint8_t* strip, const uint8_t* part, int y) {
    const int seen = c.places[kind]++; size_t to = c.spots.size(); if (seen >= sm::Survival::kPieces) { const int k = rand() % (seen + 1); if (k >= sm::Survival::kPieces) return; for (size_t i = 0, n = 0; i < c.spots.size(); i++) if (c.spots[i].material == kind && int(n++) == k) to = i; }
    int x = 0, z = 0, step = 1; const bool known = column(strip, part, x, z, step);
    const uint8_t *world = read<const uint8_t*>(g_base, kWorld), *loaded = world ? read<const uint8_t*>(world, 0x280) : nullptr; const int half = (loaded ? read<uint16_t>(loaded, 0x1190) : 4000) >> 1;
    sm::Spot s; s.material = kind; s.known = known; s.at[0] = (float(x - half * 32) + step * .5f) * kStud; s.at[1] = float(y) * kPlate; s.at[2] = (float(z - half * 32) + step * .5f) * kStud;
    if (to < c.spots.size()) c.spots[to] = s; else c.spots.push_back(s);
}
typedef int (*WriteFn)(uint8_t*, void*, void*, const uint8_t*, int, uint8_t, uint8_t); static WriteFn g_write;
static int hkWrite(uint8_t* strip, void* terrain, void* part, const uint8_t* span, int mode, uint8_t a, uint8_t b) {
    Change* c = t_change; if (!c || !strip || !span) return g_write(strip, terrain, part, span, mode, a, b);
    static thread_local std::vector<Run> before, after; const uint8_t air = uint8_t(read<uint32_t>(g_base, kAir)), wanted = span[9]; int lo = read<uint16_t>(span, 0), hi = std::min(lo + read<uint16_t>(span, 2) - 1, 0xFFE), k = wanted == air ? -1 : g_kind[wanted];
    if (hi < lo) return g_write(strip, terrain, part, span, mode, a, b);
    if (c->forget) { const int done = g_write(strip, terrain, part, span, mode, a, b); if (done) mark(columnKey(strip, (const uint8_t*)part), lo, hi - lo + 1, 0); return done; }
    runs(strip, lo, hi, before); const uint64_t key = columnKey(strip, (const uint8_t*)part);
    // Out of bricks: the column stays as it is, the same answer the game gives itself for ground that can't be changed.
    if (c->strict && k >= 0 && c->left[size_t(k)] <= 0) { for (auto& r : before) if (r.type != wanted) c->refused = k; return 0; }
    int changed = g_write(strip, terrain, part, span, mode, a, b); if (!changed) return changed;
    runs(strip, lo, hi, after);
    for (size_t i = 0, j = 0; i < before.size() && j < after.size();) {
        const Run &x = before[i], &y = after[j]; int n = std::min(x.top, y.top) - std::max(x.base, y.base) + 1;
        if (n > 0 && x.type != y.type) {
            int was = x.type == air ? -1 : g_kind[x.type], is = y.type == air ? -1 : g_kind[y.type]; const bool undo = c->cause == sm::BY_UNDO; const int base = std::max(x.base, y.base), had = mark(key, base, n, c->cause == sm::BY_TOOL && !c->free), top_ = base + n - 1; if (undo) n = had;
            if (was >= 0 && (y.type == air || undo)) { c->dug[size_t(was)] += n; if (!undo) remember(*c, was, strip, (const uint8_t*)part, top_ - n / 2); }                            // painting over something doesn't free it, undoing the paint does
            if (is >= 0 && (undo ? x.type == air : c->cause == sm::BY_TOOL)) { c->laid[size_t(is)] += n; c->left[size_t(is)] -= n; }
        }
        if (x.base >= y.base) i++; else j++;
        if (x.base == y.base) j++;
    }
    return changed;
}

// A change can also be tried out on a copy, for a preview. What it is done to is either the world or its loaded terrain.
static bool realGround(const uint8_t* params) {
    uint8_t *world = read<uint8_t*>(g_base, kWorld), *on = read<uint8_t*>(params, 8); if (!world || !on) return false;
    uint8_t* loaded = read<uint8_t*>(world, 0x280); return on == world + 0xA8 || (loaded && on == loaded + 0x70);
}
typedef uintptr_t (*PerformFn)(void*, uint8_t*, void*); static PerformFn g_perform;
static uintptr_t hkPerform(void* palette, uint8_t* params, void* locks) {
    const Cause* direct = find(kDirect, std::size(kDirect), __builtin_return_address(0)); Cause cause{}; bool ours = direct; if (direct) cause = *direct;
    else { std::lock_guard<std::mutex> l(g_mutex); auto it = g_jobs.find(params - 0x48); if (it != g_jobs.end()) { ours = true; cause = it->second; } }
    if (!ours || t_change || !realGround(params)) return g_perform(palette, params, locks);
    { std::unique_lock<std::mutex> l(g_lock); if (!g_game.enabled) { l.unlock(); { std::lock_guard<std::mutex> m(g_markM); g_marks.clear(); g_marked = false; } return g_perform(palette, params, locks); } }  // the game's own business, and it takes a while
    if (cause == sm::BY_TOOL && native::usedTool() != sm::LANDSCAPE) {  // one of the other building tools. It is only noted where, if the Landscape Tool did anything before
        if (!g_marked) return g_perform(palette, params, locks);
        Change c{}; c.cause = cause; c.forget = true; t_change = &c; const uintptr_t r = g_perform(palette, params, locks); t_change = nullptr; return r;
    }
    Change c{}; c.cause = cause; c.params = params; bool& free = c.free;
    {
        std::lock_guard<std::mutex> l(g_lock);
        readTypes(); size_t n = sm::gMaterials.size(); c.dug.resize(n); c.laid.resize(n); c.left = g_game.cells;
        // With other people in the world, everyone's copy has to stay the same, so there a change is never cut short.
        uint8_t* session = read<uint8_t*>(g_base, kSession); free = g_game.worksForFree(native::usedTool(), rand() % 100); c.strict = cause == sm::BY_TOOL && !free && !(session && session[0x5A18]);
    }
    t_change = &c; uintptr_t r = g_perform(palette, params, locks); t_change = nullptr;
    std::lock_guard<std::mutex> l(g_lock); if (free && cause == sm::BY_TOOL) std::fill(c.laid.begin(), c.laid.end(), 0);
    g_game.terrainChanged(cause, c.dug, c.laid, c.refused, native::usedTool(), seconds(), rand() % 1000, rand(), c.spots); return r;
}

// --- Who asked ---------------------------------------------------------------------------------------------------------------
typedef uintptr_t (*AddFn)(void*, void*, uint8_t**, uint8_t); static AddFn g_add;
static uintptr_t hkAdd(void* queue, void* change, uint8_t** out, uint8_t fresh) {
    void* from = t_through ? t_through : __builtin_return_address(0); int type = read<int>(change, 0); uintptr_t r = g_add(queue, change, out, fresh);
    const Cause* c = find(kAskers, std::size(kAskers), from); Cause cause = type == 0x26 ? sm::BY_UNDO : c ? *c : sm::BY_TOOL;
    if (*out) { std::lock_guard<std::mutex> l(g_mutex); if (g_asked.size() > 4096) g_asked.clear(); g_asked[*out] = {read<uint32_t>(*out, 0x348), (*out)[0x368], cause}; }
    return r;
}
typedef uintptr_t (*WrapFn)(void*, void*); static WrapFn g_wrap;
static uintptr_t hkWrap(void* queue, void* change) { t_through = __builtin_return_address(0); uintptr_t r = g_wrap(queue, change); t_through = nullptr; return r; }
typedef uintptr_t (*QueuedFn)(void*, uint8_t*); static QueuedFn g_queued;
static uintptr_t hkQueued(void* queue, uint8_t* item) {
    Cause c{}; bool ours = false; { std::lock_guard<std::mutex> l(g_mutex); auto it = g_asked.find(item); if (it != g_asked.end() && it->second.id == read<uint32_t>(item, 0x348) && it->second.player == item[0x368]) { ours = true; c = it->second.cause; } }
    t_queued = ours ? &c : nullptr; uintptr_t r = g_queued(queue, item); t_queued = nullptr; return r;
}
typedef void* (*JobFn)(void*, void*, void*); static JobFn g_job;
static void* hkJob(void* job, void* palette, void* params) {
    const Cause* c = t_queued ? t_queued : find(kDirect, std::size(kDirect), __builtin_return_address(0));
    { std::lock_guard<std::mutex> l(g_mutex); if (g_jobs.size() > 4096) g_jobs.clear(); if (c) g_jobs[job] = *c; else g_jobs.erase(job); }  // the memory of an old job is used again
    return g_job(job, palette, params);
}

// --- What is there -------------------------------------------------------------------------------------------------------------
// The game tells what kind of cell is at a place in the world. This looks at the surface at a number of places nearby.
static constexpr uint32_t kCellAt = 0xFEE210; static std::atomic<bool> g_look;
std::vector<int> around(const float* place) {
    std::vector<int> found; if (!g_look) return found;
    uint8_t* world = read<uint8_t*>(g_base, kWorld); if (!world || !read<uint8_t*>(world, 0x280)) return found;
    int kinds[256]; { std::lock_guard<std::mutex> l(g_lock); readTypes(); std::copy(g_kind, g_kind + 256, kinds); }
    if (!g_table) return found;
    const uint32_t air = read<uint32_t>(g_base, kAir);
    for (int i = 0; i < 24; i++) {
        const float turn = float(i) * 2.4f, away = .25f + float(i) * .2f; alignas(16) float at[4] = {place[0] + std::sin(turn) * away, place[1] + 1.5f, place[2] + std::cos(turn) * away, 1};
        for (int down = 0; down < 40; down++, at[1] -= .1f) {
            if (at[1] < 0) break;
            const uint32_t cell = uint32_t(((int (*)(void*, const float*))(g_base + kCellAt))(world, at)); if (cell == air || cell > 255) continue;
            if (const int k = kinds[cell]; k >= 0) { if (std::find(found.begin(), found.end(), k) == found.end()) found.push_back(k); break; }
        }
    }
    return found;
}

// Nothing solid is there, as far as that is known.
bool isFree(const float* place) {
    if (!g_look) return true;
    uint8_t* world = read<uint8_t*>(g_base, kWorld); if (!world || !read<uint8_t*>(world, 0x280)) return true;
    alignas(16) const float at[4] = {place[0], place[1], place[2], 1}; return uint32_t(((int (*)(void*, const float*))(g_base + kCellAt))(world, at)) == read<uint32_t>(g_base, kAir);
}

// --- Putting the hooks in ----------------------------------------------------------------------------------------------------
bool active() { return g_active; }
void install() {
    static std::atomic<bool> done; if (done.exchange(true)) return;
    g_base = patch::gameBase();
    const std::vector<patch::Hook> hooks = {
        {0x11008C0, {0x4C, 0x89, 0x44, 0x24, 0x18, 0x48, 0x89, 0x54, 0x24, 0x10, 0x48, 0x89, 0x4C, 0x24, 0x08}, (void*)hkWrite, (void**)&g_write},
        {0x10EA2A0, {0x48, 0x8B, 0xC4, 0x55, 0x48, 0x8D, 0x68, 0xA1, 0x48, 0x81, 0xEC, 0xD0, 0, 0, 0}, (void*)hkPerform, (void**)&g_perform},
        {0x1165AC0, {0x48, 0x8B, 0xC4, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x40}, (void*)hkAdd, (void**)&g_add},
        {0x1165DD0, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x41, 0xB1, 0x01, 0x48, 0xC7, 0x44, 0x24, 0x40, 0, 0, 0, 0}, (void*)hkWrap, (void**)&g_wrap},
        {0x1161D10, {0x48, 0x8B, 0xC4, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x40}, (void*)hkQueued, (void**)&g_queued},
        {0x11F9310, {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x48, 0x08, 0x56, 0x57, 0x41, 0x54, 0x41, 0x56, 0x41, 0x57}, (void*)hkJob, (void**)&g_job},
    };
    g_active = patch::put(g_base, hooks, "terrain");
    const uint8_t cellAt[] = {0x48, 0x8B, 0xC4, 0x57, 0x48}; g_look = patch::same(g_base + kCellAt, cellAt, sizeof cellAt);
}
}  // namespace terrain
