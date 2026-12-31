// What makes surviving harder and what helps: food, wounds that don't heal by themselves, what the player's armor can do, and characters
// that have to be earned. Part of native.cpp. Everything here is on the game's thread.
#pragma once

namespace survive {
static std::atomic<bool> g_food{false}, g_mend{false}, g_lava{false}, g_speed{false}, g_jump{false}, g_gifts{false}, g_locks{false};
static std::atomic<bool> g_fights{false}; static thread_local bool t_lava, t_hit; static thread_local uint8_t* t_by;  // someone is being hit right now, and by whom
static constexpr uint32_t kHealth = 0xEAF8D0, kMost = 0xEAFF40, kSetHealth = 0xEBB8F0, kButtons = 0xEB0170, kSpeed = 0xEB5AA0, kNames = 0x2A995E8, kNumber = 0x60DBB0, kFind = 0xC884C0, kGifts = 0x2A98F48;
static constexpr uint32_t kHits[] = {0x33D0168, 0x33D0170, 0x2AAB818};                   // the buttons that swing what is in hand
static int health(uint8_t* who) { return int8_t(call<char>(kHealth, who)); }
static int most(uint8_t* who) { return int8_t(call<char>(kMost, who)); }
static void heal(uint8_t* who, int to) { call(kSetHealth, who, uintptr_t(uint8_t(to))); }

// --- Food -------------------------------------------------------------------------------------------------------------------------
static std::mutex g_m; static std::string g_wanted;                                      // what the player chose in the menu. g_m guards it
// "APPLE_GREEN" and "AppleGreen" are "Apple green".
static std::string spoken(const std::string& id) {
    std::string o; for (size_t i = 0; i < id.size(); i++) { const char c = id[i]; const bool big = c >= 'A' && c <= 'Z'; if (c == '_' || c == '-' || c == ' ') { if (!o.empty() && o.back() != ' ') o += ' '; continue; } if (big && i && id[i - 1] >= 'a' && id[i - 1] <= 'z') o += ' '; o += char(o.empty() ? toupper(uint8_t(c)) : tolower(uint8_t(c))); } return o;
}
static bool pressed(uint8_t* who) {
    static bool down; bool now = false; uint8_t *pad = call<uint8_t*>(kButtons, who), *table = look(pad, 0); if (!table || table < g_base || table > g_base + 0x4000000) return false;
    for (uint32_t b : kHits) if (global(b)) now = now || ((uint8_t (*)(void*, const void*, uintptr_t))at<void**>(pad, 0)[4])(pad, g_base + b, 0);
    const bool fresh = now && !down; down = now; return fresh;
}
// One of it is eaten: it is gone from the player's hand and backpack.
static void eatOne(uint8_t* who, uint8_t* type) {
    uint8_t* list = global(kOwned); const std::string name = nameOf(type); uint8_t* entry = nullptr; if (!list || stateOf(list, name.c_str(), &entry) < 2 || !entry) { if (type != inHand(who)) return; }
    const int hp = health(who); int to; { std::lock_guard<std::mutex> l(g_lock); to = g_game.eat(name, hp, most(who)); if (to >= 0) g_game.messages.push_back("You ate the " + spoken(name)); } if (to < 0) return;
    heal(who, to); if (uint8_t* c = carried(who, type); c && c[0x94] == 3) putAway(who, c);
    if (entry && stateOf(list, name.c_str(), &entry) >= 2) { lose(list, who, type); }
    static int told; if (told < 5) { told++; logLine("the player eats %s: %d of %d health, now %d", name.c_str(), hp, most(who), health(who)); }
}
static bool g_hit;                                                                       // the player has just swung what they hold
static void food(uint8_t* who) {
    std::string want; { std::lock_guard<std::mutex> l(g_m); want.swap(g_wanted); } if (!want.empty()) if (uint8_t* t = typeOf(want)) eatOne(who, t);
    uint8_t* hand = inHand(who); static uint8_t* seen; static bool eats; if (hand != seen) { seen = hand; const std::string n = nameOf(hand); std::lock_guard<std::mutex> l(g_lock); eats = hand && g_game.foods.count(n); }
    if (eats && g_hit && !g_menuOpen) { eatOne(who, hand); seen = nullptr; }
}
static void larder() {
    uint8_t* list = global(kOwned); if (!list) return;
    std::vector<std::string> all; { std::lock_guard<std::mutex> l(g_lock); for (auto& f : g_game.foods) all.push_back(f.first); }
    std::vector<std::pair<std::string, std::string>> have; for (auto& f : all) if (typeOf(f) && stateOf(list, f.c_str()) >= 2) have.push_back({f, spoken(f)});
    std::lock_guard<std::mutex> l(g_lock); g_game.larder = std::move(have);
}
// Everything in the game's backpack that is the game's own. What belongs to a DLC comes back by itself, so that stays out of this.
static void pack() {
    uint8_t *list = global(kOwned), *items = global(kItems); if (!list || !items) return;
    std::vector<std::pair<std::string, std::string>> have; const int blocks = std::clamp(look<int>(items, 0xBC), 0, 64); uint8_t* all = look(items, 0xB0);
    for (int i = 0; i < blocks; i++) {
        uint8_t *block = look(all, size_t(i) * 8), *types = look(block, 8); const int n = std::clamp(look<int>(block, 0x10), 0, 5000); if (!types) continue;
        for (int k = 0; k < n; k++) { const char* name = (const char*)types + size_t(k) * 0x490 + 0x10; if (!memcmp(name, "LWSM_", 5) || !name[0] || sm::gamesTool(name)) continue; uint8_t* entry = nullptr; if (stateOf(list, name, &entry) >= 2 && entry && !at<int>(entry, 0x1C)) { const std::string id = nameOf((const uint8_t*)name - 0x10); have.push_back({id, spoken(id)}); } }
    }
    std::sort(have.begin(), have.end(), [](auto& a, auto& b) { return a.second < b.second; }); std::lock_guard<std::mutex> l(g_lock); g_game.pack = std::move(have);
}
// --- The game's own items -----------------------------------------------------------------------------------------------------------
// What the game lets the player have, it lets them have for good. In survival mode that is swapped for gear of the same kind, which is
// made of something and wears out. The rules remember what it was. With survival mode off the player has all of it back.
static constexpr uint32_t kOwns = 0x13910D0, kAsks = 0x15154D0, kTakes = 0x1391E50, kSets = 0x2AA5B60, kSet = 0x693A50, kByHash = 0x7859B0, kHash = 0x0DE060;
static std::atomic<bool> g_swaps{false}; static std::map<std::string, double> g_lent;    // those that someone asks for right now, and until when the player has them back. Game thread only
static bool has(uint8_t* list, uint8_t* type, uint8_t** entry = nullptr) { return stateOf(list, (const char*)type + 0x10, entry) >= 2; }
static void giveBack(uint8_t* list, uint8_t* type) { give(list, type, true); }
static bool keptBack(const std::string& id) { std::lock_guard<std::mutex> l(g_lock); auto t = g_game.theirs.find(id); return g_game.enabled && t != g_game.theirs.end() && t->second == sm::Survival::TAKEN && g_game.gearFor(id) >= 0; }
static void swap(uint8_t* who) {
    uint8_t* list = global(kOwned); if (!list) return;
    bool on, fresh; std::vector<std::string> all; std::map<std::string, int> theirs; std::map<std::string, bool> back;
    { std::lock_guard<std::mutex> l(g_lock); on = g_game.enabled; fresh = g_game.fresh; if (fresh) g_lent.clear(); theirs = g_game.theirs; if (on) for (auto& d : g_game.defs) if (d.game && !d.source.empty()) all.push_back(d.source); }
    if (!on) {
        int n = 0; for (auto& t : theirs) if (uint8_t* type = t.second == sm::Survival::BACK ? nullptr : typeOf(t.first)) { if (!has(list, type)) giveBack(list, type); n++; std::lock_guard<std::mutex> l(g_lock); if (t.second == sm::Survival::DUE) g_game.theirs.erase(t.first); else g_game.theirs[t.first] = sm::Survival::BACK; g_game.dirty = true; }
        g_lent.clear(); if (n) logLine("survival mode is off: the player has %d of the game's own things back", n);
        std::lock_guard<std::mutex> l(g_lock); g_game.fresh = false; return;
    }
    const float at_[3] = {look<float>(who, 0x180), look<float>(who, 0x184), look<float>(who, 0x188)}; const std::vector<int> around = terrain::around(at_); uint8_t* hand = inHand(who); int done = 0, made = 0; bool more = false; std::string what;
    for (auto& id : all) {
        uint8_t* type = typeOf(id); if (!type) continue;
        uint8_t* entry = nullptr; const bool have = has(list, type, &entry);
        if (auto lent = g_lent.find(id); lent != g_lent.end()) {
            if (!have) { g_lent.erase(lent); logLine("%s was given away", id.c_str()); std::lock_guard<std::mutex> l(g_lock); g_game.traded(id); }
            else if (seconds() > lent->second) { g_lent.erase(lent); lose(list, who, type); }
            continue;
        }
        auto t = theirs.find(id); const int was = t == theirs.end() ? 0 : t->second;
        if (!have && was != sm::Survival::DUE) { if (was == sm::Survival::BACK) { std::lock_guard<std::mutex> l(g_lock); g_game.theirs.erase(id); g_game.dirty = true; } continue; }
        static std::set<std::string> stays; if (stays.count(id)) continue;
        int how; { std::lock_guard<std::mutex> l(g_lock); how = g_game.swaps(id, entry && at<int>(entry, 0x1C) > 0); } if (!how) continue;
        if (++done > 12) { more = true; break; }
        const bool held = type == hand; if (have) lose(list, who, type); if (has(list, type)) { stays.insert(id); logLine("%s can't be taken from the player", id.c_str()); continue; }
        std::lock_guard<std::mutex> l(g_lock); g_game.theirs[id] = sm::Survival::TAKEN; g_game.dirty = true; if (how < 2) continue;
        const int i = g_game.receive(id, around, unsigned(rand()) * 32768u + unsigned(rand())); if (i < 0) continue;
        made++; what = g_game.label(g_game.bag[size_t(i)]); if (held) { g_game.bring(i); g_request = g_game.bag[size_t(i)].stand; }
        static int told; if (told < 40) { told++; logLine("the game's %s becomes a %s", id.c_str(), what.c_str()); }
    }
    std::lock_guard<std::mutex> l(g_lock); if (!more) g_game.fresh = false; if (made == 1) g_game.messages.push_back("You got a " + what + "!"); else if (made) g_game.messages.push_back(std::to_string(made) + " of your things are survival gear now");
}
// Things that count as the same for the game, by its own list of those.
static std::vector<std::string> sameAs(const char* name) {
    std::vector<std::string> v{name}; uint8_t *sets = global(kSets), *items = global(kItems); if (!sets || !items) return v;
    uint32_t hash = call<uint32_t>(kHash, name, 0x811C9DC5u); int left = 200; for (uint8_t* n = call<uint8_t*>(kSet, sets, (void*)&hash); n && left--; n = look(n, 8)) if (uint8_t* type = call<uint8_t*>(kByHash, items, (void*)(n + 0x14))) v.push_back(nameOf(type));
    return v;
}
// Quests ask whether the player has something. What was swapped for gear counts, as long as the player still has the gear.
typedef uint8_t (*OwnsFn)(uint8_t*, uint8_t*, uintptr_t); static OwnsFn g_owns;
extern "C" __attribute__((used, noinline)) uint8_t lwsm_owns(uint8_t* list, uint8_t* type, uintptr_t strict) {
    const uint8_t r = g_owns(list, type, strict); const uint32_t from = uint32_t((uint8_t*)__builtin_return_address(0) - g_base); if (r || !g_on || !g_swaps || !type || from < 0x14E0000 || from >= 0x1560000) return r;
    bool yes = false; safely("What a quest asks for", [&] { for (auto& id : sameAs((const char*)type + 0x10)) yes = yes || keptBack(id); }, &g_swaps); return yes;
}
// Someone who wants something looks at what the player has, to take it. Then it has to be there: the player has it back for that long.
static void lend(uint8_t* list, const std::string& id, double t) { uint8_t* type = typeOf(id); if (!type) return; if (!has(list, type)) { giveBack(list, type); logLine("someone asks for %s", id.c_str()); } g_lent[id] = seconds() + t; }
typedef uint8_t (*AsksFn)(uint8_t*, uint8_t*); static AsksFn g_asks;
static uint8_t hkAsks(uint8_t* wish, uint8_t* who) {
    if (g_on && g_swaps && who && who == player()) safely("What someone wants", [&] {
        uint8_t *list = global(kOwned), *group = look(wish, 0xF0), *n = look(look(group, 0x78), 8), *end = look(group, 0x80); int left = 32; if (!list || !group) return;
        for (; n && n != end && left--; n = look(n, 8)) {
            const char* name = look<const char*>(n, 0x10); if (!name) continue;
            std::string kept; bool there = false; for (auto& id : sameAs(name)) { if (uint8_t* type = typeOf(id); type && has(list, type)) { there = true; if (auto l = g_lent.find(id); l != g_lent.end()) l->second = seconds() + 60; } else if (kept.empty() && keptBack(id)) kept = id; }
            if (!there && !kept.empty()) lend(list, kept, 60);
        }
    }, &g_swaps);
    return g_asks(wish, who);
}
typedef uintptr_t (*TakesFn)(uint8_t*, uint8_t*, uintptr_t, uintptr_t); static TakesFn g_takes;
static uintptr_t hkTakes(uint8_t* list, uint8_t* type, uintptr_t c, uintptr_t d) { if (g_on && g_swaps && type) safely("What a quest takes", [&] { if (const std::string id = nameOf(type); keptBack(id)) lend(list, id, 5); }, &g_swaps); return g_takes(list, type, c, d); }
// Doors, machines and the like that only work with something the player has, and take it. Gear of that kind does as well.
static constexpr uint32_t kNeeds = 0xB8E880, kValue = 0xD8D6A0;
typedef uintptr_t (*NeedsFn)(uint8_t*, uint8_t*, uint8_t*, int*, uint8_t*); static NeedsFn g_needs;
static uintptr_t hkNeeds(uint8_t* self, uint8_t* who, uint8_t* values, int* state, uint8_t* ask) {
    if (g_on && g_swaps && who && who == player()) safely("What something needs", [&] {
        uint32_t what = call<uint32_t>(kHash, "item_requirement", 0x811C9DC5u); uint8_t *list = global(kOwned), *items = global(kItems); std::string mine; int left = 32; if (!list || !items) return;
        for (uint8_t* n = call<uint8_t*>(kValue, values, (void*)&what); n && left--; n = look(n, 0x18)) if (uint8_t* type = call<uint8_t*>(kByHash, items, (void*)(n + 0x48))) {
            if (has(list, type)) return;
            const std::string id = nameOf(type); std::lock_guard<std::mutex> l(g_lock); if (mine.empty() && g_game.enabled && g_game.gearFor(id) >= 0) mine = id;
        }
        if (!mine.empty()) lend(list, mine, 5);
    }, &g_swaps);
    return g_needs(self, who, values, state, ask);
}
// Some characters can only be hurt by some things, which the game knows by name. The player's gear has names of the mod's, so it is asked
// about as what it is like, as what it is and as what it is made of.
static constexpr uint32_t kHurts = 0xC083C0, kApply = 0xC08270;
typedef uint8_t (*HurtsFn)(uint8_t*, const char*, uintptr_t, uint8_t*, uint8_t*); static HurtsFn g_hurts; static std::atomic<bool> g_rules{false};
static uint8_t hkHurts(uint8_t* addon, const char* lines, uintptr_t exact, uint8_t* hit, uint8_t* item) {
    uint8_t r = g_hurts(addon, lines, exact, hit, item); if (r || !item || !g_on || !g_rules) return r;
    safely("What hurts someone", [&] {
        const std::string id = nameOf(look(look(item, 0x20), 0x1D0)); if (id.compare(0, 10, "LWSM_place")) return; std::vector<std::string> names;
        { std::lock_guard<std::mutex> l(g_lock); for (auto& s : g_game.stands) if (s.type == id) names = g_game.countsAs(s.number); }
        for (auto& n : names) {
            alignas(16) static thread_local uint8_t type[0x200], row[0x200], thing[0x40]; if (n.size() + 0x11 > sizeof type) continue; memcpy(type + 0x10, n.c_str(), n.size() + 1); void *t = type, *w = row; memcpy(row + 0x1D0, &t, 8); memcpy(thing + 0x20, &w, 8);
            if (g_hurts(addon, lines, exact, hit, thing)) { r = 1; static int told; if (told < 20) { told++; logLine("a hit counts as one with %s", n.c_str()); } return; }
        }
        // The lines with parts of names come last. After them it is what everything else does, which the game only asks of its own weapons.
        if (uint8_t* data = (exact & 0xFF) ? nullptr : look(addon, 0xC0)) if (const int rest = look<int>(data, 0x48); rest != -1) { call(kApply, addon, hit, uintptr_t(uint32_t(rest))); r = 1; }
    }, &g_rules);
    return r;
}
// Health comes back bit by bit with some armor, or when an enemy falls.
static void drip(uint8_t* who) {
    { std::lock_guard<std::mutex> l(g_lock); if (g_game.healing <= 0) return; }
    const int hp = health(who), top = most(who); const bool more = hp > 0 && hp < top; { std::lock_guard<std::mutex> l(g_lock); g_game.healing = more ? g_game.healing - 1 : 0; } if (more) heal(who, hp + 1);
}
// The game lets everyone heal a while after they were hurt. In survival mode the player doesn't.
typedef uint8_t (*MendFn)(uint8_t*); static MendFn g_mended;
static uint8_t hkMend(uint8_t* self) { if (g_on && g_mend) if (uint8_t* who = look(self, 0x68); who && who == player()) { std::lock_guard<std::mutex> l(g_lock); if (g_game.enabled) return 1; } return g_mended(self); }

// --- What armor can do ------------------------------------------------------------------------------------------------------------
typedef uintptr_t (*LavaFn)(uint8_t*, void*, void*); static LavaFn g_burn;
static uintptr_t hkBurn(uint8_t* self, void* event, void* data) { const bool was = t_lava; t_lava = true; const uintptr_t r = g_burn(self, event, data); t_lava = was; return r; }
static int perkOf(uint8_t* who, int which) { const bool mine = who && who == player(); std::lock_guard<std::mutex> l(g_lock); return mine ? g_game.perk(which) : g_game.perk(g_game.outfit(who), which); }
// Everyone who hits someone else does it by this: with a weapon, a bolt, bare hands or an explosion.
typedef uintptr_t (*HitFn)(uint8_t*, uint8_t*, int, uintptr_t, int, int, void*); static HitFn g_strike;
static uintptr_t hkStrike(uint8_t* by, uint8_t* to, int much, uintptr_t kind, int a, int b, void* c) {
    const bool was = t_hit; uint8_t* before = t_by; t_hit = true; t_by = by; const uintptr_t r = g_strike(by, to, much, kind, a, b, c); t_hit = was; t_by = before; return r;
}
// The game writes how fast a character moves next to where it is moved, but only what differs from the usual. What was there before the
// armor is remembered, so that nothing adds up.
struct Pace { uint8_t* on = nullptr; int faster = 0; float was[3] = {}, made[3] = {}; }; static std::mutex g_paceM; static std::map<uint8_t*, Pace> g_paces;  // by character. g_paceM guards it
typedef uintptr_t (*SpeedFn)(uint8_t*); static SpeedFn g_paced;
static int fasterBy(uint8_t* who) { std::lock_guard<std::mutex> l(g_paceM); auto it = g_paces.find(who); return it == g_paces.end() ? 0 : it->second.faster; }
static uintptr_t hkPaced(uint8_t* who) {
    if (!g_on || !g_speed || !who) return g_paced(who);
    const int faster = perkOf(who, sm::SWIFT); Pace p; { std::lock_guard<std::mutex> l(g_paceM); auto it = g_paces.find(who); if (it != g_paces.end()) { p = it->second; g_paces.erase(it); } } if (!faster && !p.on) return g_paced(who);
    uint8_t* move = look(who, 0xA0); if (move && move == p.on) for (size_t i = 0; i < 3; i++) if (look<float>(move, 0x290 + i * 4) == p.made[i]) memcpy(move + 0x290 + i * 4, &p.was[i], 4);
    const uintptr_t r = g_paced(who); move = look(who, 0xA0); if (!move || !faster) return r;
    p.on = move; p.faster = faster; for (size_t i = 0; i < 3; i++) { const float v = look<float>(move, 0x290 + i * 4); p.was[i] = p.made[i] = v; if (v > 0 && v < 1000) { p.made[i] = v * (1 + float(faster) / 100); memcpy(move + 0x290 + i * 4, &p.made[i], 4); } }
    std::lock_guard<std::mutex> l(g_paceM); g_paces[who] = p; return r;
}
typedef float (*JumpFn)(uint8_t*, char); static JumpFn g_leap;
static float hkLeap(uint8_t* who, char plain) { const float v = g_leap(who, plain); if (!g_on || !g_jump || !who || !(v > 0 && v < 1000)) return v; return v * (1 + float(perkOf(who, sm::LEAP)) / 100); }
// Two are abilities the game has itself, and gives to some of its characters.
static constexpr struct { int perk; const char* name; } kGiven[] = {{sm::DOUBLE_JUMP, "Double_Jump"}, {sm::WATER, "WalkOnWaterAbility"}};
struct Gift { alignas(16) uint8_t handle[0x100] = {}; }; static std::map<std::pair<uint8_t*, int>, Gift> g_given;  // by character and perk. A handle stays where it is
static void gifts(uint8_t* mine) {
    std::vector<uint8_t*> all{mine}; { std::lock_guard<std::mutex> l(g_lock); for (auto& k : g_game.kits) if (k.first != mine) all.push_back((uint8_t*)k.first); } std::set<std::pair<uint8_t*, int>> want;
    for (uint8_t* who : all) for (int i = 0; i < 2; i++) if (perkOf(who, kGiven[i].perk) > 0) want.insert({who, i});
    for (auto it = g_given.begin(); it != g_given.end();) if (want.count(it->first)) ++it; else { call(0xD79710, (void*)it->second.handle); it = g_given.erase(it); }
    for (auto& w : want) if (!g_given.count(w)) {
        const char* name = kGiven[w.second].name; uint8_t* list = global(kGifts); void** ref = list ? call<void**>(0xD8C080, list, name) : nullptr; static int told; if (!ref || !*ref) { if (told < 2) { told++; logLine("this game has no ability %s", name); } g_gifts = false; return; }
        Gift& g = g_given[w]; call(0xEA9290, w.first, (void*)g.handle, (void*)ref, uintptr_t(0), uintptr_t(0)); if (told < 6) { told++; logLine("%s gear gives them %s", w.first == mine ? "the player's" : "someone's", name); }
    }
}
static void pace(uint8_t* who) { static int last = 0; static uint8_t* of; const int now = perkOf(who, sm::SWIFT); if (now != last || (who != of && now)) { last = now; of = who; hkPaced(who); } }

// --- Characters that have to be earned -----------------------------------------------------------------------------------------------
static std::map<int, std::string> g_numbers;                                             // the player's own characters, by their number in the game's list
// The game keeps a character's entry of that list with the character, and with the kind of body they have. The number is 16 bits wide.
static std::string ownOf(uint8_t* who) {
    for (int from = 0; from < 2; from++) { const uint8_t* entry = from ? look(look(call<uint8_t*>(0xA08DC0, who), 0x348), 0x10) : look(who, 0x4C0); if (!entry) continue; auto it = g_numbers.find(look<int16_t>(entry, 0x20)); if (it != g_numbers.end()) return it->second; }
    return "";
}
static void numbers() {
    if (!g_numbers.empty()) return;
    std::map<std::string, std::string> all; { std::lock_guard<std::mutex> l(g_lock); all = g_game.names; } uint8_t* names = global(kNames); if (!names) return;
    for (auto& n : all) if (const int i = call<int>(kNumber, names, n.first.c_str()); i >= 0) g_numbers[i] = n.first;
}
// Finding or unlocking someone is something the game says to everyone who listens, and the list of who is unlocked is one of those.
static constexpr uint32_t kSay = 0x0FF150, kFound = 0x2AC5630, kFoundData = 0x17E56F0;
static void say(int number, int what) {                                                   // what: 0 found, 1 unlocked
    struct alignas(16) { void* table; int from, a; int number, what; uint8_t always, b[7]; void* nobody[3]; void* c; } data = {g_base + kFoundData, -1, 0, number, what, 1, {}, {}, nullptr}; static_assert(sizeof data == 0x40 && offsetof(decltype(data), number) == 0x10 && offsetof(decltype(data), always) == 0x18 && offsetof(decltype(data), nobody) == 0x20);
    call(kSay, g_base + kFound, uintptr_t(0), (void*)&data);
}
static void people() {
    uint8_t* folk = global(kPeople); if (!folk) return;
    numbers(); std::set<std::string> met, theirs; std::vector<std::pair<int, bool>> give;
    std::map<std::string, sm::Locked> locks; std::set<std::string> earned, seen; { std::lock_guard<std::mutex> l(g_lock); locks = g_game.locks; earned = g_game.earned; seen = g_game.met; }
    for (auto& n : g_numbers) { const int s = stateOf(folk, n.second.c_str()); if (s >= 1) met.insert(n.second); if (s >= 2) theirs.insert(n.second); auto k = locks.find(n.second); if (s < 2 && k != locks.end() && earned.count(n.second) && (s == 1 || seen.count(n.second) || !k->second.how.find)) give.push_back({n.first, s == 0}); }
    for (auto& g : give) { const std::string& id = g_numbers[g.first]; if (g.second) say(g.first, 0); if (comingOf(folk, id.c_str()) < 2) say(g.first, 1); const int now = comingOf(folk, id.c_str()); static std::map<std::string, int> tries; if (now >= 2) theirs.insert(id); if (++tries[id] == (now >= 2 ? 1 : 4)) logLine(now >= 2 ? "%s is unlocked" : "%s should be unlocked, but the game says no (%d)", id.c_str(), now); }
    std::lock_guard<std::mutex> l(g_lock); for (auto& m : met) if (g_game.met.insert(m).second) g_game.dirty = true;
    for (auto& t : theirs) g_game.unlocked.insert(t);
}
// The game is about to unlock someone, because they were found, or paid for. Not before what the player asked for is done.
typedef uintptr_t (*EventFn)(uint8_t*, void***, uint8_t*); static EventFn g_event;
static uintptr_t hkEvent(uint8_t* folk, void*** event, uint8_t* data) {
    bool no = false; if (g_on && g_locks) safely("Unlocking a character", [&] {
        if (!((uint8_t (*)(void*, void*))(*event)[0])(event, g_base + 0x2AC5630) || at<int>(data, 0x14) != 1) return;
        if (folk != global(kPeople)) return;
        numbers(); auto n = g_numbers.find(at<int>(data, 0x10)); if (n == g_numbers.end() || call<int>(kNumber, global(kNames), n->second.c_str()) != n->first) return;  // everyone else in the list, animals too, is the game's own business
        std::lock_guard<std::mutex> l(g_lock); if (g_game.mayUnlock(n->second)) return;
        no = true; if (g_game.met.insert(n->second).second) g_game.dirty = true; const auto p = g_game.progress(n->second); refuse("To unlock " + g_game.names[n->second] + ", " + g_game.task(n->second) + (p.second > 1 ? " (" + std::to_string(p.first) + " of " + std::to_string(p.second) + ")" : ""));
    }, &g_locks);
    return no ? 0 : g_event(folk, event, data);
}

// --- The first world --------------------------------------------------------------------------------------------------------------------
// Its quests can't go on without a pig and a chicken. Should one of them be nowhere to be found, the player can get it from the menu. It is
// found the way the game does it: everything that waits for that, quests too, hears of it.
static std::atomic<bool> g_first{false};
static constexpr struct { const char *id, *name; } kCreatures[] = {{"Pig", "Pig"}, {"Chicken", "Chicken"}};
static std::vector<std::pair<std::string, std::string>> g_lacking; static std::vector<std::string> g_find;    // g_m guards them
static void first() {
    uint8_t *folk = global(kPeople), *names = global(kNames); if (!folk || !names) return;
    std::vector<std::string> all; { std::lock_guard<std::mutex> l(g_m); all.swap(g_find); }
    for (auto& want : all) for (auto& c : kCreatures) if (want == c.id) if (const int n = call<int>(kNumber, names, c.id); n >= 0) {
        const int was = comingOf(folk, c.id); if (was < 1) say(n, 0); alignas(16) uint8_t nobody[0x20] = {}; if (comingOf(folk, c.id) < 1) call(kFind, folk, n, 1, (void*)nobody);
        const int found = comingOf(folk, c.id); if (found < 2) say(n, 1);                  // the quest has the player put some down, and that takes more than having seen one
        const int now = comingOf(folk, c.id); logLine("the player finds a %s from the menu: %d, %d, now %d", c.id, was, found, now); std::lock_guard<std::mutex> l(g_lock); g_game.messages.push_back(now >= 1 ? "Discovered: " + std::string(c.name) : "The game didn't take the " + std::string(c.name));
    }
    std::vector<std::pair<std::string, std::string>> lacks; for (auto& c : kCreatures) if (call<int>(kNumber, names, c.id) >= 0 && stateOf(folk, c.id) < 2) lacks.push_back({c.id, c.name});
    std::lock_guard<std::mutex> l(g_m); g_lacking = std::move(lacks);
}

static void frame(uint8_t* who) {
    static uint8_t* last; static double since; const double now = seconds(); if (who != last) { last = who; since = now; } if (!who || now - since < 3) return;
    bool on; { std::lock_guard<std::mutex> l(g_lock); on = g_game.enabled; }
    if (g_food && on) safely("What the player does", [&] { g_hit = pressed(who); if (g_hit && !g_menuOpen) { std::lock_guard<std::mutex> l(g_lock); g_game.used(now); } }, &g_food);
    if (g_food && on) safely("Eating", [&] { food(who); }, &g_food);
    static double next, slow; if (now < next) return;
    next = now + .25; if (g_food && on) safely("Healing", [&] { drip(who); }, &g_food);
    if (g_speed) safely("The player's speed", [&] { pace(who); }, &g_speed);
    if (g_gifts) safely("Abilities", [&] { gifts(who); }, &g_gifts);
    if (g_first) { static double check; static bool asked; { std::lock_guard<std::mutex> l(g_m); asked = !g_find.empty(); } if (asked || now >= check) { check = now + 1; safely("The first world", [] { first(); }, &g_first); } }
    if (now < slow) return;
    slow = now + 1; if (g_food) safely("The player's food", [] { larder(); }, &g_food);
    if (g_swaps) safely("The game's own items", [&] { swap(who); }, &g_swaps);
    static bool packs = true; static std::atomic<bool> works{true}; if (packs && on) { safely("What is in the backpack", [] { pack(); }, &works); packs = works; }
    if (g_locks) safely("The player's characters", [] { people(); }, &g_locks);
}
static void install(bool test) {
    struct Need { uint32_t at; uint8_t start[5]; }; auto fits = [&](std::initializer_list<Need> list, const char* what) { for (auto& u : list) if (!test && !patch::same(g_base + u.at, u.start, 5)) { logLine("%s: the game's code at %x is different, so this is off", what, u.at); return false; } return true; };
    g_food = fits({{kHealth, {0x48, 0x8B, 0x89, 0x20, 0x03}}, {kMost, {0x48, 0x8B, 0x89, 0x20, 0x03}}, {kSetHealth, {0x48, 0x8B, 0x89, 0x20, 0x03}}, {kButtons, {0x48, 0x89, 0x5C, 0x24, 0x08}}}, "food");
    if (g_food) g_mend = patch::put(g_base, {{0x12B3690, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20}, (void*)hkMend, (void**)&g_mended}}, "healing");
    g_lava = patch::put(g_base, {{0xBF2D10, {0x48, 0x8B, 0xC4, 0x57, 0x41, 0x56, 0x41, 0x57, 0x48, 0x81, 0xEC, 0xC0, 0, 0, 0}, (void*)hkBurn, (void**)&g_burn}}, "lava");
    g_speed = patch::put(g_base, {{kSpeed, {0x48, 0x8B, 0xC4, 0x55, 0x57, 0x41, 0x54, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0x68, 0xA1}, (void*)hkPaced, (void**)&g_paced}}, "speed");
    g_fights = patch::put(g_base, {{0x614190, {0x48, 0x8B, 0xC4, 0x55, 0x53, 0x56, 0x57, 0x48, 0x8D, 0xA8, 0x88, 0xFD, 0xFF, 0xFF}, (void*)hkStrike, (void**)&g_strike}}, "who hits whom");
    g_jump = patch::put(g_base, {{0xEAFA50, {0x48, 0x8B, 0xC4, 0x57, 0x48, 0x81, 0xEC, 0x80, 0, 0, 0, 0x48, 0xC7, 0x40, 0x98, 0xFE, 0xFF, 0xFF, 0xFF}, (void*)hkLeap, (void**)&g_leap}}, "jump");
    g_swaps = fits({{kSet, {0x44, 0x8B, 0x02, 0x8B, 0x91}}, {kByHash, {0x4C, 0x8B, 0x15, 0xC9, 0xAE}}, {kHash, {0x4C, 0x8B, 0xC1, 0x48, 0x85}}, {kValue, {0x4C, 0x8B, 0x49, 0x28, 0x4D}}}, "the game's own items") && patch::put(g_base, {{kOwns, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x56, 0x57, 0x41, 0x56}, (void*)lwsm_owns, (void**)&g_owns},
        {kAsks, {0x40, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x81, 0xF0, 0, 0, 0}, (void*)hkAsks, (void**)&g_asks}, {kTakes, {0x4C, 0x89, 0x44, 0x24, 0x18, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56}, (void*)hkTakes, (void**)&g_takes},
        {kNeeds, {0x48, 0x89, 0x5C, 0x24, 0x20, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x50}, (void*)hkNeeds, (void**)&g_needs}}, "item swap");
    g_rules = fits({{kApply, {0x40, 0x53, 0x48, 0x83, 0xEC}}}, "special hearts") && patch::put(g_base, {{kHurts, {0x40, 0x55, 0x57, 0x41, 0x54, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x45, 0x33, 0xE4}, (void*)hkHurts, (void**)&g_hurts}}, "special hearts");
    g_gifts = fits({{0xD8C080, {0x40, 0x53, 0x48, 0x83, 0xEC}}, {0xEA9290, {0x48, 0x89, 0x54, 0x24, 0x10}}, {0xD79710, {0x40, 0x57, 0x48, 0x83, 0xEC}}}, "abilities");
    g_first = fits({{kNumber, {0x40, 0x53, 0x48, 0x83, 0xEC}}, {kFind, {0x48, 0x8B, 0xC4, 0x4C, 0x89}}, {kSay, {0x40, 0x55, 0x56, 0x57, 0x41}}}, "help with the first world");
    g_locks = fits({{kNumber, {0x40, 0x53, 0x48, 0x83, 0xEC}}, {kFind, {0x48, 0x8B, 0xC4, 0x4C, 0x89}}, {kSay, {0x40, 0x55, 0x56, 0x57, 0x41}}}, "unlocking") && patch::put(g_base, {{0xC86F30, {0x48, 0x89, 0x5C, 0x24, 0x18, 0x48, 0x89, 0x74, 0x24, 0x20, 0x57, 0x48, 0x83, 0xEC, 0x40}, (void*)hkEvent, (void**)&g_event}}, "unlocking");
}
}  // namespace survive
