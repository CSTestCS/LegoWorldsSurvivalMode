// The game's own side of the mod's gear: the backpack, the chests, what drops into the world (pickups.h), who the player is, and what
// the player's character wears.
//
// Forge adds places to the game's list of items (standins.txt), as many as the game has numbers for. The rules decide what is in
// which. This file passes that on: it turns a place into the item it holds, with the function the game itself has for making one
// kind of item from another, and shows it in the backpack under its name. Empty places are out of sight.
// Taking an item out of the backpack arms the player or puts armor on, and chests give items like these.
// The game's building tools are here too: which one is out, whether it may be used, and what is picked up and put down with them.
//
// The places below belong to the last Steam version of the game. If the code there is different, nothing is touched. Should one
// of the game's functions fail when it is used from here, this part switches itself off and the game goes on.
#include "capes.h"
#include "cd.h"
#include "copies.h"
#include "patch.h"
#include <map>
#include <memory>
#include <utility>
#include <unordered_map>

namespace native {
static uint8_t* g_base; static std::atomic<bool> g_on; static std::atomic<int> g_request{-1};
template <class T> static T at(const void* p, size_t offset) { T v; memcpy(&v, (const uint8_t*)p + offset, sizeof v); return v; }
template <class T = uint8_t*> static T global(uint32_t where) { return at<T>(g_base, where); }
template <class R = uintptr_t, class... A> static R call(uint32_t where, A... a) { return ((R(*)(A...))(g_base + where))(a...); }

// The functions used from here, with how each starts.
static constexpr struct { uint32_t at; uint8_t start[5]; } kUsed[] = {
    {0x522300, {0x40, 0x53, 0x48, 0x83, 0xEC}}, {0x6958E0, {0x48, 0x89, 0x5C, 0x24, 0x08}}, {0x6A74D0, {0x40, 0x53, 0x48, 0x83, 0xEC}}, {0x6A7F80, {0x40, 0x53, 0x48, 0x83, 0xEC}}, {0x138F9B0, {0x4C, 0x89, 0x44, 0x24, 0x18}},
    {0x6F5010, {0x48, 0x8B, 0x41, 0x20, 0x4C}}, {0x1391D60, {0x48, 0x89, 0x5C, 0x24, 0x08}}, {0x0B0170, {0x48, 0x89, 0x74, 0x24, 0x18}}, {0x1392200, {0x40, 0x53, 0x48, 0x83, 0xEC}},
    {0x696870, {0x89, 0x54, 0x24, 0x10, 0x48}}, {0x6A1BD0, {0x48, 0x85, 0xD2, 0x74, 0x49}}, {0x6E68D0, {0x40, 0x55, 0x56, 0x48, 0x83}}, {0xD34350, {0x48, 0x8B, 0x81, 0xE8, 0x00}},
    {0xA08DC0, {0x40, 0x53, 0x48, 0x83, 0xEC}}, 
    {0x75D350, {0x48, 0x8B, 0xC4, 0x57, 0x41}}, {0x789070, {0x40, 0x53, 0x48, 0x83, 0xEC}}, {0x1153D0, {0x48, 0x83, 0xEC, 0x38, 0x48}}, {0x109230, {0x40, 0x57, 0x48, 0x83, 0xEC}},
    {0x12C390, {0x48, 0x89, 0x5C, 0x24, 0x08}}, {0x5A81A0, {0x40, 0x53, 0x48, 0x83, 0xEC}}, {0x0F79E0, {0x48, 0x85, 0xD2, 0x0F, 0x84}},
};
static constexpr uint32_t kThing = 0x5A81A0;  // what a part belongs to, if that is a thing in the world
static constexpr uint32_t kItems = 0x2AA0880, kOwned = 0x2AA1B48, kPeople = 0x2AADE80, kTags = 0x2AAF1D4, kRoom = 0x2107A84, kRecords = 0x2AA8F84, kPlayers = 0x2A98D38, kCharacters = 0x2ACF3B8;  // global variables
static constexpr int kNotForSale = 0x7FFFFF00;                                          // an extra the player doesn't have: the game leaves it out of the backpack

// --- Going on when something fails ----------------------------------------------------------------------------------------------
static std::atomic<DWORD> g_guarded; static void* g_back[5];
static void __attribute__((noinline, noreturn)) goBack() { __builtin_longjmp(g_back, 1); }
static LONG CALLBACK onError(EXCEPTION_POINTERS* e) {
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION || g_guarded != GetCurrentThreadId()) return EXCEPTION_CONTINUE_SEARCH;
    e->ContextRecord->Rip = (DWORD64)goBack; e->ContextRecord->Rsp = (e->ContextRecord->Rsp & ~DWORD64(15)) - 0x108; return EXCEPTION_CONTINUE_EXECUTION;
}
// Runs f, which calls into the game. g_lock isn't held meanwhile: the game may come back to the mod. only: what is switched off if it
// fails, instead of everything.
template <class F> static bool __attribute__((noinline)) safely(const char* what, F&& f, std::atomic<bool>* only = nullptr) {
    const DWORD me = GetCurrentThreadId(); if (g_guarded == me) { f(); return true; }
    for (DWORD none = 0; !g_guarded.compare_exchange_weak(none, me); none = 0) Sleep(0);
    if (__builtin_setjmp(g_back)) { g_guarded = 0; if (only) { *only = false; logLine("%s failed, so that is off until the next start", what); return false; } g_on = false; scene::playerAt(nullptr); logLine("%s failed, so the game's backpack isn't used until the next start", what); return false; }
    f(); g_guarded = 0; return true;
}

// --- The game's things ------------------------------------------------------------------------------------------------------------
// Each of the two players controls something, and the game asks that for the character it is: a vehicle or a menu isn't one. Then the last
// one still counts, as long as the game has it in its list of characters. The first player comes first. Game thread only.
static std::atomic<uint8_t*> g_who; static bool g_riding;  // riding: the player controls something else at the moment
static uint8_t* player() { return g_who; }
template <class T = uint8_t*> static T look(const void* p, size_t offset) { T v{}; SIZE_T n = 0; return uintptr_t(p) > 0xFFFF && ReadProcessMemory(GetCurrentProcess(), (const uint8_t*)p + offset, &v, sizeof v, &n) && n == sizeof v ? v : T{}; }
static uint8_t* findPlayer() {
    uint8_t *all = look(g_base, kPlayers), *found = nullptr; std::vector<uint8_t*> maybe;
    for (size_t i = 0; all && i < 2; i++) {
        uint8_t *controls = look(look(all, 0xA8 + i * 8), 0xD0), *table = look(controls, 0), *ask = look(table, 0x590); if (!ask || ask < g_base || ask > g_base + 0x4000000) continue;
        uint8_t* c = nullptr; safely("Finding the player", [&] { c = ((uint8_t*(*)(void*))ask)(controls); }); if (c) maybe.push_back(c);
    }
    if (uint8_t* last = g_who) maybe.push_back(last);
    const size_t asked = maybe.size() - !!g_who.load(); size_t best = maybe.size(); int left = 4096; for (uint8_t* c = look(g_base, kCharacters); c && left-- && best; c = look(c, 0x138)) for (size_t i = 0; i < best; i++) if (maybe[i] == c) { found = c; best = i; }
    g_riding = found && best >= asked;
    return found;
}
static std::unordered_map<std::string, uint8_t*> g_types;  // game thread only. Items stay where they are once the game has read its list
static uint8_t* typeOf(const std::string& name) { auto it = g_types.find(name); if (it != g_types.end()) return it->second; uint8_t* t = global(kItems) ? call<uint8_t*>(0x522300, global(kItems), name.c_str()) : nullptr; if (t) g_types[name] = t; return t; }
static std::string nameOf(const uint8_t* type) { char n[33] = {}; for (size_t i = 0; type && i < 32; i++) if (!(n[i] = look<char>(type, 0x10 + i))) break; return n; }
// How the player stands with an item or character: 0 unknown, 1 discovered, 2 owned, 3 owned and new.
static int stateOf(uint8_t* list, const char* name, uint8_t** entry = nullptr) { uint8_t* e = call<uint8_t*>(0x6958E0, list, name); if (entry) *entry = e; return e ? call<int>(0x6A74D0, e, 0) : 0; }
// The game keeps two of these for everything: how it is, and how it is going to be once the player was told. It tells them about everything
// where the two differ ("new item!"), and makes them the same after that, which takes it a moment.
static int comingOf(uint8_t* list, const char* name) { uint8_t* e = call<uint8_t*>(0x6958E0, list, name); return e ? std::max(call<int>(0x6A74D0, e, 0), call<int>(0x6A7F80, e, 0)) : 0; }
// The player has it. Quietly: they had it all along, so both change at once and there is nothing to tell. It isn't marked as new either.
static void give(uint8_t* list, uint8_t* type, bool quietly) { alignas(16) uint8_t nobody[0x20] = {}; call(0x138F9B0, list, type, (void*)nobody, uintptr_t(quietly)); if (!quietly) return;
    uint8_t* e = nullptr; if (stateOf(list, (const char*)type + 0x10, &e) < 2 && e) { call(0x6F5010, e, 0, 1, 0); call(0x6F5010, e, 2, 1, 0); }  // it was about to be told
    call(0x1392200, list, type);
}
static uint8_t* carried(uint8_t* who, uint8_t* type) { uint8_t* m = at<uint8_t*>(who, 0x780); return m ? call<uint8_t*>(0x696870, m, at<int>(type, 0x448), 0, uintptr_t(1), uintptr_t(0)) : nullptr; }
static void putAway(uint8_t* who, uint8_t* entry) { uint8_t* m = at<uint8_t*>(who, 0x780); call(0x6A1BD0, m, entry); call(0x6E68D0, m, entry, 0x21); }
static std::unordered_map<uint8_t*, std::string> g_named, g_is;  // the name of each place now, and what it is
static void show(uint8_t* type, const std::string& label) {
    std::string& have = g_named[type]; if (have != label) { call(0x0B0170, type + 0x58, label.c_str()); have = label; }
    *(int*)(type + 0x47C) = -1;
}
static void lose(uint8_t* list, uint8_t* who, uint8_t* type) {
    uint8_t* entry = nullptr; if (stateOf(list, (const char*)type + 0x10, &entry) < 2 || !entry) return;
    if (uint8_t* c = who ? carried(who, type) : nullptr; c && c[0x94] == 3) putAway(who, c);
    call(0x6F5010, entry, 0, 1, 0); call(0x1391D60, list, entry);  // 1: at once
}
static void takeAway(uint8_t* list, uint8_t* who, uint8_t* type) {
    lose(list, who, type);
    *(int*)(type + 0x47C) = kNotForSale;
}
// The game's own way to get and give back memory, for what a kind of item owns.
static uint8_t* memory() { return call<uint8_t*>(0x109230, call<uint8_t*>(0x1153D0)); }
static void replace(uint8_t* type, size_t where, const uint8_t* with, size_t bytes, int align) {
    uint8_t *old = at<uint8_t*>(type, where), *mine = nullptr; if (with && bytes) { mine = call<uint8_t*>(0x12C390, memory(), bytes, align, 1, "", uintptr_t(0)); if (mine) memcpy(mine, with, bytes); }
    *(uint8_t**)(type + where) = mine; if (old) call(0x0F79E0, memory(), old, uintptr_t(0));
}
// Turns a place into something that is used like another item, with a model file of its own. This is what the game does when its list
// says that one item is like another (its "reference"). A place keeps its name and number. Its picture is a file of its own as well.
static bool become(uint8_t* type, const std::string& like, const std::string& model) {
    std::string& is = g_is[type]; const std::string want = like + "|" + model, picture = copies::pictureOf(model); if (is == want) return true;
    uint8_t* from = typeOf(like); if (!from || from == type) return false;
    alignas(16) uint8_t as[0x490]; memcpy(as, from, sizeof as);
    const char* object = at<const char*>(type, 0x430); const std::string mine = object ? object : ""; const int pictures = at<int>(type, 0x46C) >> 3 & 7;
    std::vector<std::string> files; std::vector<uint8_t> rows(size_t(pictures) * 0x90 + 1); const uint8_t* have = at<const uint8_t*>(type, 0x440);
    for (int i = 0; i < pictures; i++) { const char* f = have ? at<const char*>(have, size_t(i) * 0x90) : nullptr; files.push_back(picture.empty() ? f ? f : "" : picture); }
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
// For the log: how many characters carry a weapon Forge made for them, and how many of those have it in hand.
static void armed(int& with, int& out) {
    int left = 512; for (uint8_t* c = look(g_base, kCharacters); c && left--; c = look(c, 0x138)) {
        uint8_t* m = look(c, 0x780); int more = 64; bool has = false, holds = false;
        for (uint8_t* e = look(m, 0xD0); e && more--; e = look(e, 8)) for (uint8_t* x = e; x && more--; x = look(x, 0x80)) { char name[11] = {}; SIZE_T n = 0; uint8_t* type = look(look(x, 0x20), 0x1D0); if (type && ReadProcessMemory(GetCurrentProcess(), type + 0x10, name, 10, &n) && !strcmp(name, "LWSM_hold_")) { has = true; holds = holds || look<uint8_t>(x, 0x94) == 3; } }
        with += has; out += has && holds;
    }
}
// Hair and hats don't show through a helmet, nor capes and wings through a chestplate. Everything a character has on is a part in a list,
// each in a named place, and each has a mark that keeps the game from drawing it. The marks come off again as soon as the armor is gone.
static constexpr uint8_t kHidden = 4;
static int hides(const std::string& place) {  // 1: a helmet, 2: a chestplate, 0: nothing
    auto has = [&](const char* what) { return place.find(what) != place.npos; };
    return has("Hat") || has("Hair") ? 1 : has("Cape") || has("Torso_Attachment") || has("Wings") ? 2 : 0;
}
#include "outfits.h"
template <class F> static void each(const void* list, size_t head, F&& f) { int left = 200; for (uint8_t* n = look(list, head); n && left--; n = look(n, 0)) if (uint8_t* item = look(n, 0x10)) f(item); }
#include "wearcape.h"
static void cover(uint8_t* who, bool head, bool back) {
    static std::set<uint8_t*> hidden; static uint8_t *owner, *pool; static std::map<int, int> places; if (!head && !back && hidden.empty()) return;
    uint8_t* body = look(who, 0x80); if (body != owner) { hidden.clear(); owner = body; pool = nullptr; } if (!body) return;
    if (!pool) {
        safely("What the character has on", [&] { uint8_t* kind = call<uint8_t*>(0xA08DC0, who); pool = kind ? call<uint8_t*>(0xD34350, kind) : nullptr; }); if (!pool) return;
        places.clear(); std::string all; each(pool, 0x100, [&](uint8_t* p) { char name[40] = {}; if (const char* n = look<const char*>(p, 0x10)) for (size_t i = 0; i + 1 < sizeof name; i++) if (!(name[i] = look<char>(n, i))) break; if (int by = hides(name)) { places[look<int>(p, 8)] = by; all += std::string(all.empty() ? "" : ", ") + name; } });
        static int told; if (told < 5) { told++; logLine("armor covers these places of the character: %s", all.empty() ? "none" : all.c_str()); }
    }
    std::set<uint8_t*> still; each(body, 0x360, [&](uint8_t* p) {
        if (cape::ours(p) || look(p, 0x10) == nullptr) return;
        const int place = look<int>(p, 0x84); auto by = places.find(place); const int kind = by != places.end() ? by->second : cape::isCape(p) ? 2 : 0; if (!kind) return;
        const uint8_t marks = look<uint8_t>(p, 0xB0); const bool ours = hidden.count(p), hide = kind == 1 ? head : back;
        if (hide) { if (!(marks & kHidden)) { p[0xB0] = marks | kHidden; still.insert(p); static int told; if (told < 5) { told++; logLine("hidden under the %s: place %d", kind == 1 ? "helmet" : "chestplate", place); } } else if (ours) still.insert(p); }
        else if (ours) p[0xB0] = marks & uint8_t(~kHidden);
    });
    hidden = still;
}

static int kindNow();  // which building tool is out, by the game's own number

// --- A few times a second ---------------------------------------------------------------------------------------------------------
struct Item { int number, state; std::string type, label, like, model; bool isNew = false; };  // state: 0 not there, 1 in a chest or in the world, 2 owned
static void tick(uint8_t* who) {
    std::vector<Item> items; std::set<std::string> people, unlocked, patterns; std::vector<int> picked, shown; int held = -1, there = 0, mine = 0, inside = 0; int lost = 0; int request = g_request.exchange(-1);
    {
        std::lock_guard<std::mutex> l(g_lock); if (g_game.stands.empty()) return;
        g_game.expire(seconds());
        std::unordered_map<int, std::pair<int, const sm::Owned*>> have; if (g_game.enabled) { for (auto& o : g_game.waiting) have[o.stand] = {1, &o}; for (auto& o : g_game.bag) have[o.stand] = {2, &o}; for (auto& x : g_game.dropped) have.erase(x.stand); }  // what is about to drop isn't the player's any more, and nothing to pick up yet
        for (auto& s : g_game.stands) { auto h = have.find(s.number); if (h != have.end()) if (const sm::ItemDef* d = g_game.def(h->second.second->def); d && g_game.locked(*d)) h = have.end();
            if (h == have.end()) items.push_back({s.number, 0, s.type, "", "", ""}); else { const sm::Owned& o = *h->second.second; const std::string m = g_game.modelOf(o); auto k = g_game.like.find(o.def); items.push_back({s.number, !m.empty() && k != g_game.like.end() ? h->second.first : 0, s.type, g_game.label(o), k != g_game.like.end() ? k->second : "", m, o.isNew}); } }
        patterns = g_game.patterns;
        for (auto& d : g_game.defs) people.insert(d.owners.begin(), d.owners.end());
        for (auto& n : g_game.names) people.insert(n.first);
    }
    uint8_t *list = global(kOwned), *folk = global(kPeople); if (!list) return;
    uint8_t* hand = inHand(who);
    { static std::string last; static int told; const std::string now = hand ? std::string((const char*)hand + 0x10, strnlen((const char*)hand + 0x10, 32)) : ""; if (now != last) { last = now; if (told < 40 && sm::gamesTool(now)) { told++; logLine("the player holds %s, building tool %d", now.c_str(), kindNow()); } } }
    for (auto& i : items) {
        uint8_t* type = typeOf(i.type); if (!type) continue;
        there++; if (!i.state) { takeAway(list, who, type); uint8_t* entry = nullptr; stateOf(list, (const char*)type + 0x10, &entry); keepOut(entry); continue; }
        if (type == hand && g_is[type] != i.like + "|" + i.model) { if (g_is[type].empty() && i.state == 2) request = i.number; if (uint8_t* c = carried(who, type); c && c[0x94] == 3) putAway(who, c); hand = nullptr; }  // what was in this place is gone, or the game kept it in hand from last time
        if (!become(type, i.like, i.model)) { takeAway(list, who, type); lost++; continue; }
        uint8_t* entry = nullptr; show(type, i.label); const bool owned = stateOf(list, (const char*)type + 0x10, &entry) >= 2; keepOut(entry);
        if (i.state == 1) { if (owned || type == hand || carried(who, type)) picked.push_back(i.number); }
        else if (!owned) {  // the game forgets the mod's items with every world, so only what the player has just got is news
            static std::map<int, double> since; const bool told = i.isNew && comingOf(list, (const char*)type + 0x10) >= 2; if (!told) since[i.number] = seconds();
            if (!told || seconds() - since[i.number] > 8) { give(list, type, !i.isNew || told); stateOf(list, (const char*)type + 0x10, &entry); keepOut(entry); static int said; if (said < 40) { said++; logLine(i.isNew && !told ? "%s is new" : "%s is back in the backpack", i.label.c_str()); } }
        } else if (i.isNew) shown.push_back(i.number);
        if (i.state == 2) { mine++; inside += stateOf(list, (const char*)type + 0x10) >= 2; }
        if (type == hand) held = i.number;
        if (i.number == request && i.state == 2) ((void (*)(void*, void*, uintptr_t))(g_base + 0xB7EF40))(who, type, 1);
    }
    for (auto& p : patterns) if (uint8_t* type = typeOf(p)) { uint8_t* entry = nullptr; stateOf(list, p.c_str(), &entry); keepOut(entry); *(int*)(type + 0x47C) = kNotForSale; }
    if (folk) for (auto& p : people) if (stateOf(folk, p.c_str()) >= 2) unlocked.insert(p);
    static bool told; if (!told) { told = true; logLine("the game's backpack is in use: %d of %zu places there, %zu of %zu characters with gear unlocked", there, items.size(), unlocked.size(), people.size()); }
    static int count = -1, times; if (count != mine * 1000 + inside && times < 40) { count = mine * 1000 + inside; times++; logLine("%d of the player's %d weapons and pieces of armor are in the backpack", inside, mine); }
    if (static int seen; seen < 5) { int with = 0, out = 0; armed(with, out); if (with > seen) { seen = with; logLine("%d of the player's own characters nearby carry a weapon, %d have it in hand", with, out); } }
    static bool missed; if (lost && !missed) { missed = true; logLine("%d items have nothing to be like in this game", lost); }
    std::lock_guard<std::mutex> l(g_lock); if (folk) { g_game.unlocked = unlocked; g_game.locksKnown = true; }
    for (int n : picked) g_game.pickedUp(n);
    for (int n : shown) for (auto& o : g_game.bag) if (o.stand == n) o.isNew = false;
    g_game.held(held);
}

// --- The game's building tools --------------------------------------------------------------------------------------------------
// Every character that can build has a manager with one tool of each kind, and the number of the kind that is out. All tools do their
// work through one function, which may answer that nothing happened. That is where the rules say no: the game hears every click.
static constexpr uint32_t kManager = 0xFFFE10;
static std::atomic<uint8_t*> g_manager; static std::atomic<bool> g_tools, g_flying; static std::atomic<int> g_tool{-1}, g_used{-1}; static std::atomic<double> g_usedAt{-99};
static constexpr struct { uint32_t at; int slot; } kTools[] = {  // where the manager has it, by kind
    {0x8348, sm::LANDSCAPE}, {0x8348, sm::LANDSCAPE}, {0x8348, sm::LANDSCAPE}, {0x8360, sm::LANDSCAPE}, {0x8360, sm::LANDSCAPE}, {0x8378, sm::LANDSCAPE}, {0x8378, sm::LANDSCAPE},
    {0x8390, sm::BUILD}, {0x83A8, sm::DISCOVER}, {0x83C0, sm::BUILD}, {0x83D8, sm::COPY}, {0x83F0, sm::PAINT}, {0x8408, sm::BUILD}};
static int kindOut(uint8_t* manager) { const int k = manager ? look<int>(manager, 0x120) : -1; return k >= 0 && k < int(std::size(kTools)) ? k : -1; }
static uint8_t* toolOut(uint8_t* manager, int kind) { return kind < 0 ? nullptr : look(manager, kTools[kind].at); }
static int kindNow() { return kindOut(g_manager); }
// What the tool for things is doing: 0 puts down something new from the discoveries, 1 moves what is there. The rest is for what
// the player takes out of the backpack, which isn't the Discovery Tool as far as the player is concerned.
static int doing(uint8_t* tool) { return look<int>(tool, 0x838); }
static void followTools(uint8_t* who) {
    uint8_t *m = nullptr, *part = who + 0x378, *table = look(part, 0); if (table > g_base && table < g_base + 0x4000000) safely("The tools", [&] { m = call<uint8_t*>(kManager, part); });
    const int kind = kindOut(m); int slot = kind < 0 ? -1 : kTools[kind].slot; if (slot == sm::DISCOVER && doing(toolOut(m, kind)) > 1) slot = -1;
    g_manager = m; if (g_tool.exchange(slot) != slot) { static int told; if (told < 40) { told++; logLine("tool: %s (%d)", slot < 0 ? "none" : sm::kSlotIds[slot], kind); } }
}
// The slot of a tool, if it is the one in the player's hands. Other people in the world have tools too.
static int slotOf(uint8_t* tool) { if (!g_on || !g_tools) return -1; uint8_t* m = g_manager; const int kind = kindOut(m); return kind >= 0 && tool && toolOut(m, kind) == tool ? kTools[kind].slot : -1; }
static void refuse(const std::string& why) { static double next; const double now = seconds(); if (now >= next) { next = now + 2; g_game.messages.push_back(why); } }  // g_lock held
// With survival mode off, every tool goes straight to the game: nothing is asked, counted or slowed down. g_lock is never held while the
// game works: it has other threads change the ground, and those come by the mod as well.
static bool surviving() { std::lock_guard<std::mutex> l(g_lock); return g_game.enabled; }
// For the log: what each tool answers, once for every different answer.
static uint8_t answered(uint8_t* tool, int what, uint8_t done, bool on) {
    static std::set<int> told; const int kind = kindOut(g_manager), how = kind == 8 ? doing(tool) & 7 : 0, key = ((kind + 1) * 8 + (what & 7)) * 64 + how * 4 + !!done * 2 + on;
    if (told.size() < 60 && told.insert(key).second) logLine("tool %d (%d) is used for %d: %s, survival mode is %s", kind, how, what, done ? "it works" : "nothing happens", on ? "on" : "off");
    return done;
}
typedef uint8_t (*UseFn)(uint8_t*, int, uint8_t); static UseFn g_use;
static uint8_t hkUse(uint8_t* tool, int what, uint8_t hold) {  // what: 0 does the work, 2 ends it. Asked again every frame while the button is held
    const int slot = slotOf(tool); if (slot < 0) return g_use(tool, what, hold);
    const bool on = surviving(); if (!on || slot == sm::DISCOVER) return answered(tool, what, g_use(tool, what, hold), on);
    static double asked = -9, ready; const double now = seconds();
    {
        std::lock_guard<std::mutex> l(g_lock); std::string why; if (what != 2 && !g_game.hasTool(slot, why)) { refuse(why); return 0; }
        if (what == 0) { const bool held = now - asked < .12; asked = now; if (held && now < ready) return 0; }  // a new click always counts
    }
    g_used = slot; g_usedAt = now; const uint8_t done = answered(tool, what, g_use(tool, what, hold), true);
    if (done && what == 0) { std::lock_guard<std::mutex> l(g_lock); ready = now + g_game.toolDelay(slot); if (slot == sm::COPY) g_game.wearTool(slot, now, rand() % 100); }
    return done;
}
// The first three worlds of a new game teach how it is played. Their quests have the player find creatures and things and put some of them
// down again, so the Discovery Tool does there what it always does. The game asks itself the same, for quests that wait until later.
static constexpr uint32_t kLoading = 0x1009E10, kFirst = 0xFF94F0; static std::atomic<bool> g_firsts;
static bool firstWorld() {
    uint8_t* world = g_firsts ? look(global(0x2A99090), 0x280) : nullptr; bool yes = false;
    if (world) safely("Which world this is", [&] { yes = !call<uint8_t>(kLoading, world) && call<uint8_t>(kFirst, world + 0x1178); }, &g_firsts);
    static bool told; if (yes && !told) { told = true; logLine("one of the first worlds: things can be put down freely"); } return yes;
}
typedef uintptr_t (*PlaceFn)(uint8_t*, uint8_t*, uintptr_t, uintptr_t); static PlaceFn g_place;
static uintptr_t hkPlace(uint8_t* tool, uint8_t* answer, uintptr_t c, uintptr_t d) {
    if (slotOf(tool) != sm::DISCOVER || doing(tool) != 0 || !surviving() || firstWorld()) return g_place(tool, answer, c, d);
    { std::lock_guard<std::mutex> l(g_lock); std::string why; if (!g_game.canPlace(why)) { refuse(why); answer[2] = 0; return 0; } }
    const uintptr_t r = g_place(tool, answer, c, d); if (answer[0]) { std::lock_guard<std::mutex> l(g_lock); g_game.moved(false, seconds(), rand() % 100); }
    return r;
}
typedef uint8_t (*RemoveFn)(uint8_t*, uintptr_t, uintptr_t, uintptr_t); static RemoveFn g_remove;
static uint8_t hkRemove(uint8_t* tool, uintptr_t b, uintptr_t thing, uintptr_t d) {
    if (slotOf(tool) != sm::DISCOVER || !surviving() || firstWorld()) return g_remove(tool, b, thing, d);
    { std::lock_guard<std::mutex> l(g_lock); std::string why; if (!g_game.canPickUp(why)) { refuse(why); return 0; } }
    const uint8_t done = g_remove(tool, b, thing, d); if (done) { std::lock_guard<std::mutex> l(g_lock); g_game.moved(true, seconds(), rand() % 100); }
    return done;
}
// The game asks whether a character takes off. Mounts and everyone else still do.
typedef uintptr_t (*FlyFn)(void*, uint8_t*); static FlyFn g_fly;
static uintptr_t hkFly(void* system, uint8_t* who) {
    if (g_on && who && who == player() && surviving()) return 0;
    return g_fly(system, who);
}
static void installTools(bool test) {
    const uint8_t loading[] = {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x89, 0xA0}, first[] = {0x8B, 0x89, 0x4C, 0x01, 0, 0, 0xE9}; g_firsts = test || (patch::same(g_base + kLoading, loading, sizeof loading) && patch::same(g_base + kFirst, first, sizeof first)); if (!g_firsts) logLine("the first worlds: the game's code is different, so they are like the others");
    const uint8_t manager[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x01, 0xFF, 0x90, 0xE8, 0, 0, 0};
    if (!test && !patch::same(g_base + kManager, manager, sizeof manager)) logLine("tools: the game's code at %x is different, so this is off", kManager);
    else g_tools = patch::put(g_base, {{0x10DD120, {0x48, 0x8B, 0xC4, 0x55, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0x68, 0xB8}, (void*)hkUse, (void**)&g_use}, {0x10B8730, {0x48, 0x8B, 0xC4, 0x55, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0xA8, 0xD8, 0xFE, 0xFF, 0xFF}, (void*)hkPlace, (void**)&g_place},
        {0x10B6270, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18}, (void*)hkRemove, (void**)&g_remove}}, "tools");
    if (sm::readFile(g_dir / L"forge.txt").find("flying=1") != std::string::npos) logLine("flying stays, as chosen in Survival Forge");
    else g_flying = patch::put(g_base, {{0x139B2B0, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x01, 0x48, 0x8B, 0xDA, 0xFF, 0x90, 0x70, 0x01, 0x00, 0x00}, (void*)hkFly, (void**)&g_fly}}, "flying");
}
int tool() { return g_on && g_tools ? int(g_tool) : -1; }
int usedTool() { const int now = tool(); return now >= 0 && now != sm::DISCOVER ? now : seconds() - g_usedAt < 5 ? int(g_used) : -1; }
bool toolsActive() { return g_on && g_tools; }
bool flyingActive() { return g_on && g_flying; }

#include "pickups.h"
#include "trades.h"
#include "survive.h"
#include "surprise.h"
#include "customizer.h"

// --- What the mod is in front of --------------------------------------------------------------------------------------------------
// The game does this once each time the world moves on, before its characters do.
typedef void (*FrameFn)(float); static FrameFn g_frame;
static void hkFrame(float step) {
    if (g_on) {
        static uint8_t* last; static double since, next, first; const double now = seconds(); uint8_t* who = findPlayer(); g_who = who; if (!first) first = now;
        static bool told, missed; if (who && !told) { told = true; logLine("the player's character is found"); }
        if (!who && !told && !missed && now - first > 60) { missed = true; uint8_t* all = look(g_base, kPlayers); logLine("the player's character isn't found yet (players %d, first %d, controls %d, characters %d)", !!all, !!look(all, 0xA8), !!look(look(all, 0xA8), 0xD0), !!look(g_base, kCharacters)); }
        if (who != last) { last = who; since = now; if (!who) scene::playerAt(nullptr); }
        if (who) { bool head, back; { std::lock_guard<std::mutex> l(g_lock); head = g_game.enabled && scene::covered(models::HEAD); back = g_game.enabled && (scene::covered(models::TORSO) || cape::fromArmor()); } cover(who, head, back); }
        if (who) { const float p[3] = {look<float>(who, 0x180), look<float>(who, 0x184), look<float>(who, 0x188)}; scene::playerAt(p); }
        if (who && g_tools) followTools(who); else { g_manager = nullptr; g_tool = -1; }
        if (g_on && who && now - since > 5 && now >= next) { next = now + .25; safely("The backpack", [&] { tick(who); }); }
        static double cloth; if (cape::g_on && who && now - since > 3 && now >= cloth) { cloth = now + .1; safely("Capes", [&] { cape::tick(who); }, &cape::g_on); }
    }
    drops::frame(g_on ? player() : nullptr, g_riding);
    if (g_on) { survive::frame(player()); surprise::frame(); editor::frame(); }
    g_frame(step);
}
// The health of anything is kept by a part that knows whose it is, and that can be asked for its character.
bool hasPlayer() { return g_on && g_who; }
int isPlayers(const void* health, sm::Spot* where, std::string* own) {
    if (!g_on || !g_who) return -1;
    uint8_t *owner = look(health, 0x30), *table = look(owner, 0), *who = nullptr; if (!table || table < g_base || table > g_base + 0x4000000) return -1;
    if (!safely("Finding whose health it is", [&] { uint8_t* thing = call<uint8_t*>(kThing, owner); if (thing) who = at<uint8_t* (*)(void*)>(at<uint8_t*>(thing, 0), 0x590)(thing); })) return -1;
    if (who && own) safely("Whose health it is", [&] { *own = survive::ownOf(who); });
    if (who && where) { for (size_t i = 0; i < 3; i++) where->at[i] = look<float>(who, 0x180 + i * 4); where->at[1] += .2f; where->known = true; }
    return who && who == player();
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
    uint8_t* theirs = g_loot(list, b, c, d); if (!g_on) return theirs; drops::g_inside = nameOf(theirs);
    const std::string name = theirs ? std::string((const char*)theirs + 0x10, strnlen((const char*)theirs + 0x10, 32)) : ""; std::string type, label, like, model;
    {
        std::lock_guard<std::mutex> l(g_lock); bool gear = false; for (auto& x : g_game.defs) gear = gear || (x.game && x.source == name);
        const int odds = g_game.rates[sm::RATE_CHESTS]; if (theirs && (!odds || (!gear && rand() % 100 >= odds))) return theirs;
        const int n = g_game.chestLoot(rand(), rand() % 1000); if (n < 0) return theirs;
        const sm::Stand* s = g_game.standOf(n); type = s->type; const sm::Owned& o = g_game.waiting.back(); label = g_game.label(o); like = g_game.like[o.def]; model = g_game.modelOf(o);
    }
    uint8_t* mine = nullptr; safely("A chest", [&] { mine = typeOf(type); if (!mine) return; takeAway(list, player(), mine); if (!become(mine, like, model)) { mine = nullptr; return; } show(mine, label); });
    static int told; if (mine && told < 10) { told++; logLine("a chest has a %s in it", label.c_str()); }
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
    for (int i = all - mine; i < all; i++) *(int*)(types + size_t(i) * 0x490 + 0x47C) = kNotForSale;  // out of sight until the player has them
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
    copies::Name n; if (!path) return g_find(disk, path, where, archive);
    if (outfits::Asked a; outfits::parse(path->text, a) || outfits::parseSheet(path->text, a)) { const Path p{a.stored.c_str(), int16_t(a.stored.size() + 1), int16_t(a.stored.size() + 1), 0}; return g_find(disk, &p, where, archive); }
    if (!copies::parse(path->text, n) && !copies::parsePicture(path->text, n)) return g_find(disk, path, where, archive);
    std::string stored(path->text, n.from); stored += path->text + n.to; const Path p{stored.c_str(), int16_t(stored.size() + 1), int16_t(stored.size() + 1), 0}; return g_find(disk, &p, where, archive);
}
// The picture of an item in its material, as a file of the size that is stored: the one in the backpack, or the one on its model.
static bool picture(int copy, bool model, size_t from, uint8_t* to, size_t n) {
    static std::mutex m; static std::map<int, tex::Bytes> all[2]; std::lock_guard<std::mutex> l(m); auto& made = all[model]; auto it = made.find(copy);
    if (it == made.end()) {
        sm::ItemDef d; int material = -1; { std::lock_guard<std::mutex> g(g_lock); for (auto& k : g_game.looks) if (k.second == copy) if (const sm::ItemDef* x = g_game.def(k.first.first)) { d = *x; material = k.first.second; } }
        if (outfits::Row row; material < 0 && model && outfits::byMark(copy, row)) { std::lock_guard<std::mutex> g(g_lock); if (const sm::ItemDef* x = g_game.def(row.def)) { d = *x; material = row.material; } }
        if (material < 0) return false;
        if (made.size() > (model ? 60 : 600)) made.clear();
        it = made.emplace(copy, model ? scene::skinFile(d, material, copy) : scene::pictureFile(d, material)).first; static bool told[2]; if (!told[model]) { told[model] = true; logLine("the game reads its first picture %s (%s in %s, %zu bytes)", model ? "on a model" : "of an item", d.name.c_str(), sm::gMaterials[size_t(material)].name.c_str(), it->second.size()); }
    }
    if (it->second.empty() || from > it->second.size()) return false;
    memcpy(to, &it->second[from], std::min(n, it->second.size() - from)); return true;
}
// The game reads from a file in an archive. It knows its own name and how far it is.
static std::map<int, sm::Shape> g_stored;  // filled before the first of these
typedef int64_t (*ReadFn)(uint8_t*, uint8_t*, uintptr_t); static ReadFn g_read;
static int64_t hkRead(uint8_t* file, uint8_t* to, uintptr_t most) {
    const int64_t got = g_read(file, to, most); copies::Name n; if (got <= 0 || at<void*>(file, 0x138)) return got;
    const char* name = at<const char*>(file, 0x18); const uint8_t* entry = at<const uint8_t*>(file, 0x130); if (!entry) return got;
    if (copies::parsePicture(name, n)) { if (const int64_t past = at<int64_t>(entry, 0x10) - at<int64_t>(entry, 8); past >= got) picture(n.copy, false, size_t(past - got), to, size_t(got)); return got; }
    outfits::Asked a; if (outfits::parseSheet(name, a)) { if (const int64_t past = at<int64_t>(entry, 0x10) - at<int64_t>(entry, 8); past >= got) outfits::icon(a.row, a.name.copy, size_t(past - got), to, size_t(got)); return got; }
    if (outfits::parse(name, a)) n = a.name; else if (!copies::parse(name, n)) return got;
    auto s = g_stored.find(n.model); if (s == g_stored.end()) return got;
    const int64_t end = at<int64_t>(entry, 0x10) - at<int64_t>(entry, 8); if (end < got) return got;
    const size_t from = size_t(end - got), upTo = size_t(end); const auto& marks = s->second.marks; copies::fill(s->second, n, from, to, size_t(got));
    // The picture starts where the first mark is. The distance to the second one tells that it has the size that is expected.
    if (n.textures && marks.size() > 1 && marks[1] - marks[0] == size_t(models::kSkin) * models::kSkin / 2) if (const size_t at = std::max(from, marks[0]); at < upTo) picture(n.copy, true, 128 + at - marks[0], to + (at - from), upTo - at);
    static std::atomic<bool> told; if (n.textures && !told.exchange(true)) logLine("the game has read its first copy of a model");
    return got;
}

bool active() { return g_on; }
bool traderSells() { return g_on && trades::g_trader; }
bool friendsTrade() { return g_on && trades::g_friends; }
void hold(int stand) { g_request = stand; }
void eat(const std::string& type) { std::lock_guard<std::mutex> l(survive::g_m); survive::g_wanted = type; }
std::vector<std::pair<std::string, std::string>> lacking() { std::lock_guard<std::mutex> l(survive::g_m); return survive::g_lacking; }
void find(const std::vector<std::string>& ids) { std::lock_guard<std::mutex> l(survive::g_m); survive::g_find = ids; }
bool eats() { return g_on && survive::g_food; }
bool mends() { return g_on && survive::g_mend; }
bool inLava() { return survive::t_lava; }
// The game has a number for the saved game that is played, and a bit for each that there is.
int slot(bool* saved) {
    if (!g_on) return -2;
    const uint8_t* core = look(g_base, 0x29ED498); const int n = core ? look<int>(core, 0x158) : -1; const uint32_t all = look<uint32_t>(core, 0x144); if (saved) for (int i = 0; i < 4; i++) saved[i] = core && (all >> i & 1); return n >= 0 && n < 4 ? n : n == -1 ? -1 : -3;
}
// The game's character editor looks for an icon by its name, on sheets that it has a fixed list of. The mod's names are on the mod's
// own sheets. One function gets the sheet's file, the other a sheet that is loaded.
static std::map<std::string, std::string> g_icons;  // name -> file
static const char* sheetOf(const char* name) {
    if (!name || (name[0] | 32) != 'l' || (name[1] | 32) != 'w') return nullptr;
    static thread_local std::string row; row = outfits::sheet(name); if (!row.empty()) return row.c_str();
    std::string n = name; for (char& c : n) c = char(std::toupper(uint8_t(c))); auto it = g_icons.find(n); if (it == g_icons.end()) return nullptr;
    return it->second.c_str();
}
static const char* spriteOf(const char* name) { static const char kRow[] = "LWSM_ROW."; for (size_t i = 0; kRow[i]; i++) if (std::toupper(uint8_t(name[i])) != kRow[i]) return name; return "LWSM_ROW"; }  // what it is called on that sheet
static void iconShown(const char* name, bool there) { static int told; if (told < 4) { told++; logLine("the character editor's icon %s is %s", name, there ? "there" : "missing"); } }
typedef uint8_t (*IconFn)(void*, const char*, const char*); static IconFn g_icon;
static uint8_t hkIcon(void* to, const char* file, const char* name) { const char* mine = sheetOf(name); if (!mine) return g_icon(to, file, name); const uint8_t r = g_icon(to, mine, spriteOf(name)); iconShown(name, r); return r; }
typedef uint8_t (*SpriteFn)(void*, void**, const char*); static SpriteFn g_sprite;
static uint8_t hkSprite(void* to, void** sheet, const char* name) { const char* mine = sheetOf(name); if (!mine) return g_sprite(to, sheet, name); const uint8_t r = g_icon(to, mine, spriteOf(name)); iconShown(name, r); return r; }

void install(bool backpack) {
    static std::atomic<bool> done; if (done.exchange(true)) return;
    bool test = false; g_base = patch::gameBase(&test);
    if (test || patch::same(g_base + 0x6958E0, kUsed[1].start, 5)) patch::put(g_base, {{0x138F790, {0x48, 0x8B, 0xC4, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x50}, (void*)hkRecords, (void**)&g_records}}, "item");
    if (!backpack) return;
    for (auto& u : kUsed) if (!test && !patch::same(g_base + u.at, u.start, 5)) { logLine("backpack: the game's code at %x is different, so this is off", u.at); return; }
    const std::vector<uint8_t> frame = {0x48, 0x8B, 0xC4, 0x55, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0x68, 0xA1};
    const sm::Standins in = sm::standinsFromText(sm::readFile(g_dir / L"standins.txt")); for (auto& i : in.icons) g_icons[i.first] = "icons\\LWSM\\parts" + std::to_string(i.second) + ".tsh";
    for (auto& s : in.shapes) g_stored[s.number] = s;
    for (auto& s : in.bases) g_stored[s.number] = s;
    outfits::load(in);
    AddVectoredExceptionHandler(0, onError);
    g_on = patch::put(g_base, {{0xA22FE0, {0x48, 0x8B, 0xC4, 0x55, 0x48, 0x8D, 0x68, 0xA1, 0x48, 0x81, 0xEC, 0x90, 0x00, 0x00, 0x00}, (void*)hkFrame, (void**)&g_frame}, {0xB7EF49, frame, (void*)hkTake, (void**)&g_take}, {0x1390840, frame, (void*)hkLoot, (void**)&g_loot},
        {0x1A2940, {0x4C, 0x89, 0x4C, 0x24, 0x20, 0x4C, 0x89, 0x44, 0x24, 0x18, 0x53, 0x55, 0x56, 0x41, 0x54}, (void*)hkFind, (void**)&g_find}, {0x1AE900, {0x40, 0x55, 0x56, 0x57, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x40, 0x48, 0xC7, 0x44, 0x24, 0x28, 0xFE, 0xFF, 0xFF, 0xFF}, (void*)hkRead, (void**)&g_read}}, "backpack");
    if (g_on) { installTools(test); drops::install(test); cape::install(test); trades::install(test); survive::install(test); surprise::install(test); editor::install(test); }
    if (g_on && (!g_icons.empty() || !in.bases.empty())) patch::put(g_base, {{0x52A5F0, {0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x70}, (void*)hkIcon, (void**)&g_icon}, {0x52A3F0, {0x40, 0x53, 0x56, 0x57, 0x48, 0x83, 0xEC, 0x70, 0x49, 0x8B, 0xF0, 0x48, 0x8B, 0xFA, 0x48, 0x8B, 0xD9}, (void*)hkSprite, (void**)&g_sprite}}, "icon");
}
}  // namespace native
