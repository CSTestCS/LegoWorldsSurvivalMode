// The game's character editor. It lists every part there is, with a padlock on what the player doesn't have. For the mod's parts that
// isn't enough: a part of one of the player's own characters is in the lists only once that character has been unlocked, and armor only
// in the materials the player has had it in, or that an unlocked character always wears it in. So before the editor shows its lists, what isn't the player's yet is taken out of them,
// and as soon as the editor is closed it is put back, so that the game always finds its lists the way it made them. Part of native.cpp.
#pragma once

namespace editor {
static std::atomic<bool> g_on{false};
static constexpr uint32_t kInsert = 0x1229CE0, kPart = 0x40; static constexpr size_t kPools[] = {0xF0, 0xF8, 0x100, 0x108}, kGrid = 0x158;
struct Out { uint8_t *list, *part; }; static std::vector<Out> g_out; static uint8_t* g_self; static double g_seen, g_next;  // the editor's thread, which is the game's
static std::set<int> g_people; static bool g_known;                                      // the player's own characters, as the game's lists name them
static std::string textOf(const void* p) { std::string s; if (p) for (size_t i = 0; i < 200; i++) { const char c = look<char>(p, i); if (!c) break; s += c; } return s; }

// What an entry of the lists is made of: a model that is put on, a picture on the body, or a model that is part of the body.
static std::string pathOf(uint8_t* res) {
    uint8_t *part = look(res, kPart), *table = look(part, 0); if (!table || table < g_base || table > g_base + 0x4000000) return "";
    const int kind = ((int (*)(void*))at<void**>(part, 0)[1])(part); return kind == 0 ? textOf(look(part, 0x28)) : kind == 1 ? textOf(look(part, 0x78)) : kind == 4 ? textOf(look(part, 0x10)) : "";
}
// The armor an entry stands for, or nothing.
static bool armorOf(const std::string& path, outfits::Row& r) { const size_t at = outfits::upper(path).rfind("SURVIVAL\\LWSM_"); return at != std::string::npos && outfits::find(path.substr(at + 14), r); }
static bool mine(uint8_t* res, const std::string& path) {
    if (outfits::upper(path).find("LWSM_") != std::string::npos) return true;
    if (!g_known) { std::lock_guard<std::mutex> l(g_lock); for (auto& n : g_game.names) g_people.insert(cd::nameHash(n.first)); g_known = !g_people.empty(); }
    int own = 0, left = 64; for (uint8_t* o = look(res, 0x68); o && left--; o = look(o, 0)) { if (!g_people.count(look<int>(o, 0x10))) return false; own++; } return own > 0;
}
// The Survivor is who the player starts as, so what they have on is there from the start.
static bool heros(uint8_t* res) { static const int hash = cd::nameHash("LWSM_survivor"); int left = 64; for (uint8_t* o = look(res, 0x68); o && left--; o = look(o, 0)) if (look<int>(o, 0x10) == hash) return true; return false; }
// The game asks whether the player has something: 0 yes, 1 it can be bought, 2 no.
typedef uint32_t (*StateFn)(uint8_t*); static StateFn g_state;
static uint32_t hkState(uint8_t* res) {
    if (!g_on || !res) return g_state(res);
    uint32_t r = 2; bool ours = false;
    if (!safely("The character editor", [&] {
        const std::string path = pathOf(res); if (!mine(res, path)) return;
        ours = true; outfits::Row row; if (armorOf(path, row)) { std::lock_guard<std::mutex> l(g_lock); r = g_game.acquired.count({row.def, row.material}) || g_game.shownBy(row.def, row.material) ? 0 : 2; return; }
        if (heros(res)) { r = 0; return; }
        res[0x18] &= uint8_t(~1);  // the game remembers a yes, but the next saved game may be another one
        r = g_state(res);
    }, &g_on) || !ours) return g_state(res);
    return r;
}
// A random look only has what the player has. The game goes through a whole list for that, and gives up if none of it is theirs.
typedef uint8_t* (*PickFn)(uint8_t**, void*, void*); static PickFn g_pick;
static uint8_t* hkPick(uint8_t** pool, void* kind, void* extra) {
    if (!g_on) return g_pick(pool, kind, extra);
    uint8_t* list = at<uint8_t* (*)(void*, void*, void*)>(at<uint8_t*>(pool, 0), 0x20)(pool, kind, extra); std::vector<uint8_t*> can; int left = 20000;
    for (uint8_t* p = look(list, 8); p && left--; p = look(p, 8)) if (hkState(p) == 0) can.push_back(p);
    return can.empty() ? nullptr : can[size_t(rand()) % can.size()];
}
static void unlink(uint8_t* list, uint8_t* p) {
    uint8_t *before = at<uint8_t*>(p, 0), *after = at<uint8_t*>(p, 8);
    *(uint8_t**)(before ? before + 8 : list + 8) = after; *(uint8_t**)(after ? after : list + 0x10) = before; memset(p, 0, 16); --*(int*)(list + 0x18);
}
static void putBack() { auto out = std::move(g_out); g_out.clear(); for (auto& o : out) call(kInsert, o.list, o.part); }
static void sort(uint8_t* self) {
    auto out = std::move(g_out); g_out.clear(); for (auto& o : out) if (hkState(o.part) == 0) call(kInsert, o.list, o.part); else g_out.push_back(o);
    std::set<uint8_t*> done; size_t gone = 0, shown = 0;
    for (size_t where : kPools) {
        uint8_t* pool = look(self, where); if (!pool || !done.insert(pool).second) continue;
        int lists = 500; for (uint8_t* list = look(pool, 0x10); list && lists--; list = look(list, 0x28)) {
            int left = 20000; for (uint8_t *p = look(list, 8), *next; p && left--; p = next) { next = look(p, 8); if (!mine(p, pathOf(p))) continue; if (hkState(p) != 0) { unlink(list, p); g_out.push_back({list, p}); gone++; } else shown++; }
        }
    }
    static int told; static size_t last = ~size_t(0); if (told < 20 && (gone || last != shown)) { told++; last = shown; logLine("the character editor shows %zu of the mod's parts, and %zu aren't the player's yet", shown, g_out.size()); }
}
// What the editor does all the time while it is open. When it is about to show something else it has no grid of parts, and then makes one from a list.
typedef uint32_t (*UpdateFn)(uint8_t*, double); static UpdateFn g_update;
static uint32_t hkUpdate(uint8_t* self, double step) {
    if (g_on) { const double now = seconds(); static uint8_t* grid; uint8_t* have = look(self, kGrid); const bool paused = now - g_seen > 1, fresh = self != g_self || paused || grid; g_seen = now; g_self = self; grid = have; if (paused || (!have && (fresh || now >= g_next))) { g_next = now + .5; safely("The character editor", [&] { sort(self); }, &g_on); } }
    return g_update(self, step);
}
static void frame() { if (g_out.empty() || seconds() - g_seen < 2) return; safely("The character editor", [] { putBack(); }, &g_on); g_out.clear(); }

static void install(bool test) {
    const uint8_t insert[] = {0x48, 0x89, 0x5C, 0x24, 0x08}; if (!test && !patch::same(g_base + kInsert, insert, 5)) { logLine("character editor: the game's code at %x is different, so this is off", kInsert); return; }
    g_on = patch::put(g_base, {{0x122C330, {0x40, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8B, 0xEC}, (void*)hkState, (void**)&g_state}, {0x122BED0, {0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x01}, (void*)hkPick, (void**)&g_pick},
        {0x807EE0, {0x40, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x70}, (void*)hkUpdate, (void**)&g_update}}, "character editor");
}
}  // namespace editor
