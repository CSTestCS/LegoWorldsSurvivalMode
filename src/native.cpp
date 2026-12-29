// The game's own side of the mod's gear: the backpack, the chests, who the player is, and what the player's character wears.
//
// Forge adds places to the game's list of items (standins.txt), as many as the game has numbers for. The rules decide what is in
// which. This file passes that on: it turns a place into the item it holds, with the function the game itself has for making one
// kind of item from another, and shows it in the backpack under its name. Empty places are out of sight.
// Taking an item out of the backpack arms the player or puts armor on, and chests give items like these.
//
// The places below belong to the last Steam version of the game. If the code there is different, nothing is touched. Should one
// of the game's functions fail when it is used from here, this part switches itself off and the game goes on.
#include "copies.h"
#include "patch.h"
#include <map>
#include <unordered_map>

namespace native {
static uint8_t* g_base; static std::atomic<bool> g_on; static std::atomic<int> g_request{-1};
template <class T> static T at(const void* p, size_t offset) { T v; memcpy(&v, (const uint8_t*)p + offset, sizeof v); return v; }
template <class T = uint8_t*> static T global(uint32_t where) { return at<T>(g_base, where); }
template <class R = uintptr_t, class... A> static R call(uint32_t where, A... a) { return ((R(*)(A...))(g_base + where))(a...); }

// The functions used from here, with how each starts.
static constexpr struct { uint32_t at; uint8_t start[5]; } kUsed[] = {
    {0x522300, {0x40, 0x53, 0x48, 0x83, 0xEC}}, {0x6958E0, {0x48, 0x89, 0x5C, 0x24, 0x08}}, {0x6A74D0, {0x40, 0x53, 0x48, 0x83, 0xEC}}, {0x138F9B0, {0x4C, 0x89, 0x44, 0x24, 0x18}},
    {0x6F5010, {0x48, 0x8B, 0x41, 0x20, 0x4C}}, {0x1391D60, {0x48, 0x89, 0x5C, 0x24, 0x08}}, {0x0B0170, {0x48, 0x89, 0x74, 0x24, 0x18}}, {0x1392200, {0x40, 0x53, 0x48, 0x83, 0xEC}},
    {0x696870, {0x89, 0x54, 0x24, 0x10, 0x48}}, {0x6A1BD0, {0x48, 0x85, 0xD2, 0x74, 0x49}}, {0x6E68D0, {0x40, 0x55, 0x56, 0x48, 0x83}}, {0xD34350, {0x48, 0x8B, 0x81, 0xE8, 0x00}},
    {0xA08DC0, {0x40, 0x53, 0x48, 0x83, 0xEC}}, {0xD22950, {0x40, 0x57, 0x48, 0x83, 0xEC}}, {0xD24F70, {0x4C, 0x8B, 0xDC, 0x57, 0x48}}, {0xD2F1E0, {0x48, 0x89, 0x5C, 0x24, 0x10}},
    {0x75D350, {0x48, 0x8B, 0xC4, 0x57, 0x41}}, {0x789070, {0x40, 0x53, 0x48, 0x83, 0xEC}}, {0x1153D0, {0x48, 0x83, 0xEC, 0x38, 0x48}}, {0x109230, {0x40, 0x57, 0x48, 0x83, 0xEC}},
    {0x12C390, {0x48, 0x89, 0x5C, 0x24, 0x08}}, {0x0F79E0, {0x48, 0x85, 0xD2, 0x0F, 0x84}},
};
static constexpr uint32_t kItems = 0x2AA0880, kOwned = 0x2AA1B48, kPeople = 0x2AADE80, kTags = 0x2AAF1D4, kRoom = 0x2107A84, kRecords = 0x2AA8F84;  // global variables
static constexpr int kNotForSale = 0x7FFFFF00;                                          // an extra the player doesn't have: the game leaves it out of the backpack

// --- Going on when something fails ----------------------------------------------------------------------------------------------
static std::atomic<DWORD> g_guarded; static void* g_back[5];
static void __attribute__((noinline, noreturn)) goBack() { __builtin_longjmp(g_back, 1); }
static LONG CALLBACK onError(EXCEPTION_POINTERS* e) {
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION || g_guarded != GetCurrentThreadId()) return EXCEPTION_CONTINUE_SEARCH;
    e->ContextRecord->Rip = (DWORD64)goBack; e->ContextRecord->Rsp = (e->ContextRecord->Rsp & ~DWORD64(15)) - 0x108; return EXCEPTION_CONTINUE_EXECUTION;
}
// Runs f, which calls into the game. g_lock isn't held meanwhile: the game may come back to the mod.
template <class F> static bool __attribute__((noinline)) safely(const char* what, F&& f) {
    const DWORD me = GetCurrentThreadId(); if (g_guarded == me) { f(); return true; }
    for (DWORD none = 0; !g_guarded.compare_exchange_weak(none, me); none = 0) Sleep(0);
    if (__builtin_setjmp(g_back)) { g_guarded = 0; g_on = false; scene::playerAt(nullptr); logLine("%s failed, so the game's backpack isn't used until the next start", what); return false; }
    f(); g_guarded = 0; return true;
}

// --- The game's things ------------------------------------------------------------------------------------------------------------
static uint8_t* player() {
    static std::atomic<uint8_t*> found; static std::atomic<double> until; const double now = seconds(); if (now < until) return found;
    until = now + .05; uintptr_t p = 0; SIZE_T n = 0; auto peek = [&](uintptr_t a) { return a > 0xFFFF && ReadProcessMemory(GetCurrentProcess(), (void*)a, &p, 8, &n) && n == 8; };
    bool ok = peek(uintptr_t(g_base) + 0x2AB3750); for (uintptr_t s : {0x278, 0x8, 0x128, 0x78, 0x50, 0x8}) ok = ok && peek(p + s);
    return found = ok && p > 0xFFFF ? (uint8_t*)p : nullptr;
}
static std::unordered_map<std::string, uint8_t*> g_types;  // game thread only. Items stay where they are once the game has read its list
static uint8_t* typeOf(const std::string& name) { auto it = g_types.find(name); if (it != g_types.end()) return it->second; uint8_t* t = global(kItems) ? call<uint8_t*>(0x522300, global(kItems), name.c_str()) : nullptr; if (t) g_types[name] = t; return t; }
// How the player stands with an item or character: 0 unknown, 1 discovered, 2 owned, 3 owned and new.
static int stateOf(uint8_t* list, const char* name, uint8_t** entry = nullptr) { uint8_t* e = call<uint8_t*>(0x6958E0, list, name); if (entry) *entry = e; return e ? call<int>(0x6A74D0, e, 0) : 0; }
static uint8_t* carried(uint8_t* who, uint8_t* type) { uint8_t* m = at<uint8_t*>(who, 0x780); return m ? call<uint8_t*>(0x696870, m, at<int>(type, 0x448), 0, uintptr_t(1), uintptr_t(0)) : nullptr; }
static void putAway(uint8_t* who, uint8_t* entry) { uint8_t* m = at<uint8_t*>(who, 0x780); call(0x6A1BD0, m, entry); call(0x6E68D0, m, entry, 0x21); }
static std::unordered_map<uint8_t*, std::string> g_named, g_is;  // the name of each place now, and what it is
static void show(uint8_t* type, const std::string& label) {
    std::string& have = g_named[type]; if (have != label) { call(0x0B0170, type + 0x58, label.c_str()); have = label; }
    *(int*)(type + 0x47C) = -1;
}
static void takeAway(uint8_t* list, uint8_t* who, uint8_t* type) {
    uint8_t* entry = nullptr; if (stateOf(list, (const char*)type + 0x10, &entry) >= 2 && entry) {
        if (uint8_t* c = who ? carried(who, type) : nullptr; c && c[0x94] == 3) putAway(who, c);
        call(0x6F5010, entry, 0, 0, 0); call(0x1391D60, list, entry);
    }
    *(int*)(type + 0x47C) = kNotForSale;
}
// The game's own way to get and give back memory, for what a kind of item owns.
static uint8_t* memory() { return call<uint8_t*>(0x109230, call<uint8_t*>(0x1153D0)); }
static void replace(uint8_t* type, size_t where, const uint8_t* with, size_t bytes, int align) {
    uint8_t *old = at<uint8_t*>(type, where), *mine = nullptr; if (with && bytes) { mine = call<uint8_t*>(0x12C390, memory(), bytes, align, 1, "", uintptr_t(0)); if (mine) memcpy(mine, with, bytes); }
    *(uint8_t**)(type + where) = mine; if (old) call(0x0F79E0, memory(), old, uintptr_t(0));
}
// Turns a place into something that is used like another item, with a model file of its own. This is what the game does when its list
// says that one item is like another (its "reference"). A place keeps its name, number and picture file.
static bool become(uint8_t* type, const std::string& like, const std::string& model) {
    std::string& is = g_is[type]; const std::string want = like + "|" + model; if (is == want) return true;
    uint8_t* from = typeOf(like); if (!from || from == type) return false;
    alignas(16) uint8_t as[0x490]; memcpy(as, from, sizeof as);
    const char* object = at<const char*>(type, 0x430); const std::string mine = object ? object : ""; const int pictures = at<int>(type, 0x46C) >> 3 & 7;
    std::vector<std::string> files; std::vector<uint8_t> rows(size_t(pictures) * 0x90 + 1); const uint8_t* have = at<const uint8_t*>(type, 0x440);
    for (int i = 0; i < pictures; i++) { const char* f = have ? at<const char*>(have, size_t(i) * 0x90) : nullptr; files.push_back(f ? f : ""); }
    for (int i = 0; i < pictures; i++) { const char* f = files[size_t(i)].c_str(); memcpy(&rows[size_t(i) * 0x90], &f, 8); }
    auto put = [&](size_t where, const void* p) { memcpy(as + where, &p, 8); }; put(0x428, model.c_str()); put(0x430, mine.c_str()); put(0x438, nullptr); put(0x440, rows.data());
    *(int*)(as + 0x46C) = (at<int>(as, 0x46C) & ~0x3F) | pictures << 3;
    call(0x789070, type); call(0x75D350, type, as);
    for (size_t held : {0x250, 0x268, 0x280}) from[held] = as[held];  // the game may have started using these
    // The game fills these in itself after that.
    int last = -1; for (int t = 0, all = std::min(at<int>(g_base, kTags), 112); t < all; t++) if (from[0x208 + t / 8] >> (t & 7) & 1) last = std::max(last, from[0x216 + t / 8] - 7 + (t & 7));
    replace(type, 0x200, at<const uint8_t*>(from, 0x200), size_t(last + 1) * 2, 4); memcpy(type + 0x208, from + 0x208, 0x1C);
    last = -1; for (size_t k = 0; k < 10; k++) { const int8_t row = int8_t(from[0x460 + k]); type[0x460 + k] = uint8_t(row < 0 ? -1 : row); last = std::max(last, int(row)); }
    replace(type, 0x450, at<const uint8_t*>(from, 0x450), size_t(last + 1) * 20, 16);
    memcpy(type + 0x88, from + 0x88, 4); memcpy(type + 0xA0, from + 0xA0, 16); memcpy(type + 0x1F0, from + 0x1F0, 4); memcpy(type + 0x23C, from + 0x23C, 4); type[0x244] = from[0x244];
    g_named.erase(type); is = want; return true;
}
// The game keeps a thousand records of what the player has in each of its saved games. The places stay out of that: like anything
// that belongs to no part of the game, which is what -1 says here, they aren't counted or saved. The mod has its own list. (A saved game only has room for the thousand.)
static void keepOut(uint8_t* entry) { if (entry && at<int>(entry, 0x1C) == 0) *(int*)(entry + 0x1C) = -1; }
static uint8_t* inHand(uint8_t* who) {
    uint8_t* m = at<uint8_t*>(who, 0x780); int left = 64;
    for (uint8_t* e = m ? at<uint8_t*>(m, 0xD0) : nullptr; e && left--; e = at<uint8_t*>(e, 8)) for (uint8_t* c = e; c && left--; c = at<uint8_t*>(c, 0x80)) if (c[0x94] == 3) if (uint8_t* item = at<uint8_t*>(c, 0x20)) return at<uint8_t*>(item, 0x1D0);
    return nullptr;
}
// Hair and hats don't show through a helmet, nor capes and backpacks through a chestplate. What was hidden comes back afterwards.
static void cover(uint8_t* who, bool head, bool back) {
    static std::map<uint8_t*, uintptr_t> hidden; if (!head && !back && hidden.empty()) return;
    uint8_t *body = at<uint8_t*>(who, 0x80), *kind = body ? call<uint8_t*>(0xA08DC0, who) : nullptr, *parts = kind ? call<uint8_t*>(0xD34350, kind) : nullptr; if (!parts) return;
    std::map<uint8_t*, uintptr_t> still;
    for (const char* name : {"Hat", "Hair", "Cape", "Torso_Attachment", "Neck"}) {
        const int id = call<int>(0xD22950, parts, name); if (id < 0) continue;
        void* held[4] = {}; call(0xD24F70, body, (void*)held, id); uint8_t* p = (uint8_t*)held[0]; if (!p) continue;
        if (uint8_t* part = at<uint8_t*>(p, 0xA8)) {
            const bool hide = name[0] == 'H' ? head : back; auto set = (uintptr_t(*)(void*, uintptr_t))at<void*>(at<void*>(part, 0), 0x18); const uintptr_t mask = call(0xD2F1E0, part); auto was = hidden.find(part);
            if (hide) { still[part] = mask ? mask : was != hidden.end() ? was->second : 0; if (mask) set(part, 0); }
            else if (was != hidden.end() && !mask && was->second) set(part, was->second);
        }
        ((uintptr_t(*)(void*))at<void*>(at<void*>(p, 0), 0x18))(p);  // done with it
    }
    hidden = still;
}

// --- A few times a second ---------------------------------------------------------------------------------------------------------
struct Item { int number, state; std::string type, label, like, model; };  // state: 0 not there, 1 handed out by a chest, 2 owned
static void tick(uint8_t* who) {
    std::vector<Item> items; std::set<std::string> people, unlocked, patterns; std::vector<int> picked; int held = -1, there = 0; int lost = 0; bool head, back; int request = g_request.exchange(-1);
    {
        std::lock_guard<std::mutex> l(g_lock); if (g_game.stands.empty()) return;
        std::unordered_map<int, std::pair<int, const sm::Owned*>> have; if (g_game.enabled) { for (auto& o : g_game.waiting) have[o.stand] = {1, &o}; for (auto& o : g_game.bag) have[o.stand] = {2, &o}; }
        for (auto& s : g_game.stands) { auto h = have.find(s.number); if (h != have.end()) if (const sm::ItemDef* d = g_game.def(h->second.second->def); d && g_game.locked(*d)) h = have.end();
            if (h == have.end()) items.push_back({s.number, 0, s.type, "", "", ""}); else { const sm::Owned& o = *h->second.second; const std::string m = g_game.modelOf(o); auto k = g_game.like.find(o.def); items.push_back({s.number, !m.empty() && k != g_game.like.end() ? h->second.first : 0, s.type, g_game.label(o), k != g_game.like.end() ? k->second : "", m}); } }
        patterns = g_game.patterns;
        for (auto& d : g_game.defs) people.insert(d.owners.begin(), d.owners.end());
        head = g_game.enabled && scene::wearing(models::HEAD); back = g_game.enabled && scene::wearing(models::TORSO);
    }
    uint8_t *list = global(kOwned), *folk = global(kPeople); if (!list) return;
    uint8_t* hand = inHand(who);
    for (auto& i : items) {
        uint8_t* type = typeOf(i.type); if (!type) continue;
        there++; if (!i.state) { takeAway(list, who, type); uint8_t* entry = nullptr; stateOf(list, (const char*)type + 0x10, &entry); keepOut(entry); continue; }
        if (type == hand && g_is[type] != i.like + "|" + i.model) { if (g_is[type].empty() && i.state == 2) request = i.number; if (uint8_t* c = carried(who, type); c && c[0x94] == 3) putAway(who, c); hand = nullptr; }  // what was in this place is gone, or the game kept it in hand from last time
        if (!become(type, i.like, i.model)) { takeAway(list, who, type); lost++; continue; }
        uint8_t* entry = nullptr; show(type, i.label); const bool owned = stateOf(list, (const char*)type + 0x10, &entry) >= 2; keepOut(entry);
        if (i.state == 1) { if (owned) picked.push_back(i.number); }
        else if (!owned) { call(0x138F9B0, list, type, uintptr_t(0), uintptr_t(0)); call(0x1392200, list, type); stateOf(list, (const char*)type + 0x10, &entry); keepOut(entry); }
        if (type == hand) held = i.number;
        if (i.number == request && i.state == 2) ((void (*)(void*, void*, uintptr_t))(g_base + 0xB7EF40))(who, type, 1);
    }
    for (auto& p : patterns) if (uint8_t* type = typeOf(p)) { uint8_t* entry = nullptr; stateOf(list, p.c_str(), &entry); keepOut(entry); *(int*)(type + 0x47C) = kNotForSale; }
    if (folk) for (auto& p : people) if (stateOf(folk, p.c_str()) >= 2) unlocked.insert(p);
    cover(who, head, back);
    static bool told; if (!told) { told = true; logLine("the game's backpack is in use: %d of %zu places there, %zu of %zu characters with gear unlocked", there, items.size(), unlocked.size(), people.size()); }
    static bool missed; if (lost && !missed) { missed = true; logLine("%d items have nothing to be like in this game", lost); }
    std::lock_guard<std::mutex> l(g_lock); if (folk) { g_game.unlocked = unlocked; g_game.locksKnown = true; }
    for (int n : picked) g_game.pickedUp(n);
    g_game.held(held);
}

// --- What the mod is in front of --------------------------------------------------------------------------------------------------
// The game does this for every character each time the world moves on.
typedef uintptr_t (*UpdateFn)(uintptr_t, uint8_t*, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t); static UpdateFn g_update;
static uintptr_t hkUpdate(uintptr_t a, uint8_t* who, uintptr_t c, uintptr_t d, uintptr_t e, uintptr_t f, uintptr_t g, uintptr_t h) {
    if (g_on && who && who == player()) {
        static uint8_t* last; static double since, next; const double now = seconds(); if (who != last) { last = who; since = now; }
        safely("Finding the player", [&] { alignas(16) float p[4] = {}; ((void (*)(void*, float*))at<void*>(at<void*>(who, 0), 0xA8))(who, p); scene::playerAt(p); });
        if (g_on && now - since > 5 && now >= next) { next = now + .25; safely("The backpack", [&] { tick(who); }); }
    }
    return g_update(a, who, c, d, e, f, g, h);
}
// The player picked an item in the backpack.
typedef uintptr_t (*TakeFn)(uint8_t*, uint8_t*, uintptr_t); static TakeFn g_take;
static uintptr_t hkTake(uint8_t* who, uint8_t* type, uintptr_t keep) {
    if (g_on && type && who == player()) {
        const std::string name((const char*)type + 0x10, strnlen((const char*)type + 0x10, 32)); std::lock_guard<std::mutex> l(g_lock);
        for (auto& s : g_game.stands) if (s.type == name) { const int i = g_game.indexOf(s.number); const sm::ItemDef* d = i < 0 ? nullptr : g_game.def(g_game.bag[size_t(i)].def); if (d && d->slot < sm::WEAPON) { g_game.toggleWorn(i); return 0; } if (d) g_game.held(s.number); break; }
    }
    return g_take(who, type, keep);
}
// A chest asks for something the player doesn't have yet.
typedef uint8_t* (*LootFn)(uint8_t*, uintptr_t, uintptr_t, uintptr_t); static LootFn g_loot;
static uint8_t* hkLoot(uint8_t* list, uintptr_t b, uintptr_t c, uintptr_t d) {
    uint8_t* theirs = g_loot(list, b, c, d); if (!g_on) return theirs;
    const std::string name = theirs ? std::string((const char*)theirs + 0x10, strnlen((const char*)theirs + 0x10, 32)) : ""; std::string type, label, like, model;
    {
        std::lock_guard<std::mutex> l(g_lock); bool gear = false; for (auto& x : g_game.defs) gear = gear || (x.game && x.source == name);
        if (theirs && !gear && rand() % 100 >= 45) return theirs;
        const int n = g_game.chestLoot(rand(), rand() % 1000); if (n < 0) return theirs;
        const sm::Stand* s = g_game.standOf(n); type = s->type; const sm::Owned& o = g_game.waiting.back(); label = g_game.label(o); like = g_game.like[o.def]; model = g_game.modelOf(o);
    }
    uint8_t* mine = nullptr; safely("A chest", [&] { mine = typeOf(type); if (!mine) return; takeAway(list, player(), mine); if (!become(mine, like, model)) { mine = nullptr; return; } show(mine, label); });
    static int told; if (mine && told < 10) { told++; logLine("a chest gives a %s", label.c_str()); }
    return mine ? mine : theirs;
}

// While it loads, the game makes a record for everything a player can have, in each part of the game: items, creatures, gold bricks and
// so on. The room for those is a number in one of its settings files, which Forge raises, and the game crashes when it is used up. So
// this looks first. Without enough room, or without the backpack, the mod's items get no record, and then the game leaves them alone.
static constexpr int kOthers = 900;  // for what comes after the items
typedef void (*RecordsFn)(uint8_t*, uintptr_t); static RecordsFn g_records;
static void hkRecords(uint8_t* list, uintptr_t part) {
    uint8_t *items = int(part) ? nullptr : global(kItems), *block = nullptr, *types = nullptr; int all = 0, mine = 0;
    if (items) for (int i = 0; i < at<int>(items, 0xBC) && !block; i++) if (uint8_t* b = at<uint8_t*>(at<uint8_t*>(items, 0xB0), size_t(i) * 8); at<int>(b, 0) == 0) block = b;
    if (block) { types = at<uint8_t*>(block, 8); all = at<int>(block, 0x10); while (types && mine < all && !memcmp(types + size_t(all - 1 - mine) * 0x490 + 0x10, "LWSM_", 5)) mine++; }  // the game's list ends with them
    if (!mine) return g_records(list, part);
    const int room = global<int>(kRoom), left = room - global<int>(kRecords);
    if (!g_on || left < mine + kOthers) {
        *(int*)(block + 0x10) = all - mine; g_records(list, part); *(int*)(block + 0x10) = all;
        logLine("%d items of the mod are left out of the game's list, because %s (%d of %d records free)", mine, g_on ? "there is no room for them" : "its backpack isn't used", left, room); g_on = false; return;
    }
    g_records(list, part); int out = 0; for (int i = all - mine; i < all; i++) if (uint8_t* entry = call<uint8_t*>(0x6958E0, list, types + size_t(i) * 0x490 + 0x10)) { keepOut(entry); out += at<int>(entry, 0x1C) == -1; }
    logLine("the game has loaded its items: %d, and %d of the mod's, %d of them kept out of saved games (%d of %d records free)", all - mine, mine, out, room - global<int>(kRecords), room);
}

// The game looks a file up in its archives. A copy of one of the mod's models gets the stored file.
struct Path { const char* text; int16_t length, room; uint32_t rest; };
typedef uintptr_t (*FindFn)(void*, const Path*, void*, void*); static FindFn g_find;
static uintptr_t hkFind(void* disk, const Path* path, void* where, void* archive) {
    copies::Name n; if (!path || !copies::parse(path->text, n)) return g_find(disk, path, where, archive);
    std::string stored(path->text, n.from); stored += path->text + n.to; const Path p{stored.c_str(), int16_t(stored.size() + 1), int16_t(stored.size() + 1), 0}; return g_find(disk, &p, where, archive);
}
// The game reads from a file in an archive. It knows its own name and how far it is.
static std::map<int, sm::Shape> g_stored;  // filled before the first of these
typedef int64_t (*ReadFn)(uint8_t*, uint8_t*, uintptr_t); static ReadFn g_read;
static int64_t hkRead(uint8_t* file, uint8_t* to, uintptr_t most) {
    const int64_t got = g_read(file, to, most); copies::Name n; if (got <= 0 || at<void*>(file, 0x138) || !copies::parse(at<const char*>(file, 0x18), n)) return got;
    auto s = g_stored.find(n.model); const uint8_t* entry = at<const uint8_t*>(file, 0x130); if (s == g_stored.end() || !entry) return got;
    const int64_t end = at<int64_t>(entry, 0x10) - at<int64_t>(entry, 8); if (end >= got) copies::fill(s->second, n, size_t(end - got), to, size_t(got));
    static std::atomic<bool> told; if (n.textures && !told.exchange(true)) logLine("the game has read its first copy of a model");
    return got;
}

bool active() { return g_on; }
void hold(int stand) { g_request = stand; }
void install(bool backpack) {
    static std::atomic<bool> done; if (done.exchange(true)) return;
    bool test = false; g_base = patch::gameBase(&test);
    if (test || patch::same(g_base + 0x6958E0, kUsed[1].start, 5)) patch::put(g_base, {{0x138F790, {0x48, 0x8B, 0xC4, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x50}, (void*)hkRecords, (void**)&g_records}}, "item");
    if (!backpack) return;
    for (auto& u : kUsed) if (!test && !patch::same(g_base + u.at, u.start, 5)) { logLine("backpack: the game's code at %x is different, so this is off", u.at); return; }
    const std::vector<uint8_t> frame = {0x48, 0x8B, 0xC4, 0x55, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0x68, 0xA1};
    for (auto& s : sm::standinsFromText(sm::readFile(g_dir / L"standins.txt")).shapes) g_stored[s.number] = s;
    AddVectoredExceptionHandler(0, onError);
    g_on = patch::put(g_base, {{0x5FF680, {0x48, 0x89, 0x4C, 0x24, 0x08, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57}, (void*)hkUpdate, (void**)&g_update}, {0xB7EF49, frame, (void*)hkTake, (void**)&g_take}, {0x1390840, frame, (void*)hkLoot, (void**)&g_loot},
        {0x1A2940, {0x4C, 0x89, 0x4C, 0x24, 0x20, 0x4C, 0x89, 0x44, 0x24, 0x18, 0x53, 0x55, 0x56, 0x41, 0x54}, (void*)hkFind, (void**)&g_find}, {0x1AE900, {0x40, 0x55, 0x56, 0x57, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x40, 0x48, 0xC7, 0x44, 0x24, 0x28, 0xFE, 0xFF, 0xFF, 0xFF}, (void*)hkRead, (void**)&g_read}}, "backpack");
}
}  // namespace native
