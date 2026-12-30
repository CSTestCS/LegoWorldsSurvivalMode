// What makes surviving harder and what helps: food, wounds that don't heal by themselves, what the player's armor can do, and characters
// that have to be earned. Part of native.cpp. Everything here is on the game's thread.
#pragma once

namespace survive {
static std::atomic<bool> g_food{false}, g_mend{false}, g_lava{false}, g_speed{false}, g_jump{false}, g_gifts{false}, g_locks{false};
static thread_local bool t_lava;
static constexpr uint32_t kHealth = 0xEAF8D0, kMost = 0xEAFF40, kSetHealth = 0xEBB8F0, kButtons = 0xEB0170, kSpeed = 0xEB5AA0, kNames = 0x2A995E8, kNumber = 0x60DBB0, kFind = 0xC884C0, kUnlock = 0xC86BE0, kGifts = 0x2A98F48;
static constexpr uint32_t kHits[] = {0x33D0168, 0x33D0170, 0x2AAB818};                   // the buttons that swing what is in hand
static int health(uint8_t* who) { return int8_t(call<char>(kHealth, who)); }
static int most(uint8_t* who) { return int8_t(call<char>(kMost, who)); }
static void heal(uint8_t* who, int to) { call(kSetHealth, who, uintptr_t(uint8_t(to))); }

// --- Food -------------------------------------------------------------------------------------------------------------------------
static std::mutex g_m; static std::string g_wanted;                                      // what the player chose in the menu. g_m guards it
static std::string nameOf(const uint8_t* type) { char n[33] = {}; for (size_t i = 0; type && i < 32; i++) if (!(n[i] = look<char>(type, 0x10 + i))) break; return n; }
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
static void food(uint8_t* who) {
    std::string want; { std::lock_guard<std::mutex> l(g_m); want.swap(g_wanted); } if (!want.empty()) if (uint8_t* t = typeOf(want)) eatOne(who, t);
    uint8_t* hand = inHand(who); static uint8_t* seen; static bool eats; if (hand != seen) { seen = hand; const std::string n = nameOf(hand); std::lock_guard<std::mutex> l(g_lock); eats = hand && g_game.foods.count(n); }
    const bool hit = pressed(who); if (eats && hit && !g_menuOpen) { eatOne(who, hand); seen = nullptr; }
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
static int perkOf(int which) { std::lock_guard<std::mutex> l(g_lock); return g_game.perk(which); }
// The game writes how fast a character moves next to where it is moved, but only what differs from the usual. What was there before the
// armor is remembered, so that nothing adds up.
static struct { uint8_t* on = nullptr; float was[3] = {}, made[3] = {}; } g_pace;
typedef uintptr_t (*SpeedFn)(uint8_t*); static SpeedFn g_paced;
static uintptr_t hkPaced(uint8_t* who) {
    if (!g_on || !g_speed || !who || who != player()) return g_paced(who);
    uint8_t* move = look(who, 0xA0); if (move && move == g_pace.on) for (size_t i = 0; i < 3; i++) if (look<float>(move, 0x290 + i * 4) == g_pace.made[i]) memcpy(move + 0x290 + i * 4, &g_pace.was[i], 4);
    const uintptr_t r = g_paced(who); move = look(who, 0xA0); g_pace.on = move; if (!move) return r;
    const float f = 1 + float(perkOf(sm::SWIFT)) / 100; for (size_t i = 0; i < 3; i++) { const float v = look<float>(move, 0x290 + i * 4); g_pace.was[i] = g_pace.made[i] = v; if (f > 1 && v > 0 && v < 1000) { g_pace.made[i] = v * f; memcpy(move + 0x290 + i * 4, &g_pace.made[i], 4); } }
    return r;
}
typedef float (*JumpFn)(uint8_t*, char); static JumpFn g_leap;
static float hkLeap(uint8_t* who, char plain) { const float v = g_leap(who, plain); if (!g_on || !g_jump || !who || who != player() || !(v > 0 && v < 1000)) return v; return v * (1 + float(perkOf(sm::LEAP)) / 100); }
// Two are abilities the game has itself, and gives to some of its characters.
struct Gift { int perk; const char* name; alignas(16) uint8_t handle[0x100]; bool on; }; static Gift g_all[] = {{sm::DOUBLE_JUMP, "Double_Jump", {}, false}, {sm::WATER, "WalkOnWaterAbility", {}, false}};
static void gifts(uint8_t* who) {
    static uint8_t* had; if (who != had) { for (auto& g : g_all) if (g.on) { call(0xD79710, (void*)g.handle); g.on = false; } had = who; }
    for (auto& g : g_all) {
        const bool want = who && perkOf(g.perk) > 0; if (want == g.on) continue;
        if (!want) { call(0xD79710, (void*)g.handle); g.on = false; continue; }
        uint8_t* all = global(kGifts); void** ref = all ? call<void**>(0xD8C080, all, g.name) : nullptr; static int told; if (!ref || !*ref) { if (told < 2) { told++; logLine("this game has no ability %s", g.name); } g_gifts = false; return; }
        memset(g.handle, 0, sizeof g.handle); call(0xEA9290, who, (void*)g.handle, (void*)ref, uintptr_t(0), uintptr_t(0)); g.on = true; if (told < 6) { told++; logLine("the player's armor gives them %s", g.name); }
    }
}
static void pace(uint8_t* who) { static int last = 0; static uint8_t* of; const int now = perkOf(sm::SWIFT); if (now != last || (who != of && now)) { last = now; of = who; hkPaced(who); } }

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
static void people() {
    uint8_t* folk = global(kPeople); if (!folk) return;
    numbers(); std::set<std::string> met, theirs; std::vector<std::pair<int, bool>> give;
    std::map<std::string, sm::Locked> locks; std::set<std::string> earned, seen; { std::lock_guard<std::mutex> l(g_lock); locks = g_game.locks; earned = g_game.earned; seen = g_game.met; }
    for (auto& n : g_numbers) { const int s = stateOf(folk, n.second.c_str()); if (s >= 1) met.insert(n.second); if (s >= 2) theirs.insert(n.second); auto k = locks.find(n.second); if (s < 2 && k != locks.end() && earned.count(n.second) && (s == 1 || seen.count(n.second) || !k->second.how.find)) give.push_back({n.first, s == 0}); }
    for (auto& g : give) { alignas(16) uint8_t nobody[0x20] = {}; if (g.second) call(kFind, folk, g.first, 1, (void*)nobody); memset(nobody, 0, sizeof nobody); const std::string& id = g_numbers[g.first]; if (stateOf(folk, id.c_str()) < 2) call(kUnlock, folk, g.first, 1, (void*)nobody); const int now = stateOf(folk, id.c_str()); static std::set<std::string> told; if (now >= 2) theirs.insert(id); if (told.insert(id).second) logLine(now >= 2 ? "%s is unlocked" : "%s should be unlocked, but the game says no (%d)", id.c_str(), now); }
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
// Its quests can't go on without a pig, a chicken and the Discovery Tool. Should one of them be nowhere to be found, the player can get it
// from the menu. A creature is found the way the game does it: everything that waits for that, quests too, hears of it.
static constexpr uint32_t kSay = 0x0FF150, kFound = 0x2AC5630, kFoundData = 0x17E56F0; static const char kDiscoveryTool[] = "ModelCannon"; static std::atomic<bool> g_first{false};
static constexpr struct { const char *id, *name; } kCreatures[] = {{"Pig", "Pig"}, {"Chicken", "Chicken"}};
static std::vector<std::pair<std::string, std::string>> g_lacking; static std::vector<std::string> g_find;    // g_m guards them
static void say(int number, int what) {                                                   // what: 0 found, 1 unlocked
    struct alignas(16) { void* table; int from, a; int number, what; uint8_t always, b[7]; void* nobody[3]; void* c; } data = {g_base + kFoundData, -1, 0, number, what, 1, {}, {}, nullptr}; static_assert(sizeof data == 0x40 && offsetof(decltype(data), number) == 0x10 && offsetof(decltype(data), always) == 0x18 && offsetof(decltype(data), nobody) == 0x20);
    call(kSay, g_base + kFound, uintptr_t(0), (void*)&data);
}
static void first(uint8_t* who) {
    uint8_t *folk = global(kPeople), *names = global(kNames), *list = global(kOwned); if (!folk || !names || !list) return;
    std::vector<std::string> all; { std::lock_guard<std::mutex> l(g_m); all.swap(g_find); }
    for (auto& want : all) if (want == kDiscoveryTool) { if (uint8_t* type = typeOf(want); type && stateOf(list, want.c_str()) < 2) { alignas(16) uint8_t nobody[0x20] = {}; call(0x138F9B0, list, type, (void*)nobody, uintptr_t(0)); call(0x1392200, list, type); const int now = stateOf(list, want.c_str()); logLine("the player gets the Discovery Tool: %d", now); std::lock_guard<std::mutex> l(g_lock); g_game.messages.push_back(now >= 2 ? "The Discovery Tool is in your backpack" : "The game didn't take the Discovery Tool"); }
        if (uint8_t* type = typeOf(want); who && type && inHand(who) != type && stateOf(list, want.c_str()) >= 2) { ((void (*)(void*, void*, uintptr_t))(g_base + 0xB7EF40))(who, type, 1); logLine("the player takes out the Discovery Tool from the menu"); } }
    else for (auto& c : kCreatures) if (want == c.id) if (const int n = call<int>(kNumber, names, c.id); n >= 0) {
        const int was = stateOf(folk, c.id); if (was < 1) say(n, 0); alignas(16) uint8_t nobody[0x20] = {}; if (stateOf(folk, c.id) < 1) call(kFind, folk, n, 1, (void*)nobody);
        const int found = stateOf(folk, c.id); if (found < 2) say(n, 1);                  // the quest has the player put some down, and that takes more than having seen one
        const int now = stateOf(folk, c.id); logLine("the player finds a %s from the menu: %d, %d, now %d", c.id, was, found, now); std::lock_guard<std::mutex> l(g_lock); g_game.messages.push_back(now >= 1 ? "Discovered: " + std::string(c.name) : "The game didn't take the " + std::string(c.name));
    }
    std::vector<std::pair<std::string, std::string>> lacks; for (auto& c : kCreatures) if (call<int>(kNumber, names, c.id) >= 0 && stateOf(folk, c.id) < 2) lacks.push_back({c.id, c.name});
    if (uint8_t* type = who ? typeOf(kDiscoveryTool) : nullptr; type && (stateOf(list, kDiscoveryTool) < 2 || (inHand(who) != type && firstWorld()))) lacks.push_back({kDiscoveryTool, "Discovery Tool"});
    std::lock_guard<std::mutex> l(g_m); g_lacking = std::move(lacks);
}

static void frame(uint8_t* who) {
    static uint8_t* last; static double since; const double now = seconds(); if (who != last) { last = who; since = now; } if (!who || now - since < 3) return;
    bool on; { std::lock_guard<std::mutex> l(g_lock); on = g_game.enabled; }
    if (g_food && on) safely("Eating", [&] { food(who); }, &g_food);
    static double next, slow; if (now < next) return;
    next = now + .25; if (g_food && on) safely("Healing", [&] { drip(who); }, &g_food);
    if (g_speed) safely("The player's speed", [&] { pace(who); }, &g_speed);
    if (g_gifts) safely("Abilities", [&] { gifts(who); }, &g_gifts);
    if (g_first) { static double check; static bool asked; { std::lock_guard<std::mutex> l(g_m); asked = !g_find.empty(); } if (asked || now >= check) { check = now + 1; safely("The first world", [&] { first(who); }, &g_first); } }
    if (now < slow) return;
    slow = now + 1; if (g_food) safely("The player's food", [] { larder(); }, &g_food);
    static bool packs = true; static std::atomic<bool> works{true}; if (packs && on) { safely("What is in the backpack", [] { pack(); }, &works); packs = works; }
    if (g_locks) safely("The player's characters", [] { people(); }, &g_locks);
}
// What the Discovery Tool is aimed at has been judged by the game: 5 is "discover it now", 3 "once its quest is done" and 4 "later", which
// is what it says of creatures that attack, too. This function only makes the sound for it, and everything else goes by what the tool keeps.
// It is called from one place, which has the tool in rbx.
asm(".text\n.globl lwsm_aimedStub\nlwsm_aimedStub:\n mov %rbx, %r9\n jmp lwsm_aimed\n"); extern "C" void lwsm_aimedStub();
extern "C" __attribute__((used)) void lwsm_aimed(uint8_t* who, int state, uint8_t* sound, uint8_t* tool) {
    bool free = false; { std::lock_guard<std::mutex> l(g_lock); free = !g_game.enabled && g_game.openTool; } const int said = state; if (free && (state == 3 || state == 4)) { state = 5; memcpy(tool + 0x58, &state, 4); }
    static std::set<std::tuple<int, int, int>> told; uint8_t* thing = call<uint8_t*>(0x5A4CD0, tool + 0x40); const uint8_t* entry = thing ? look(thing, 0x4C0) : nullptr; const int number = entry ? look<int16_t>(entry, 0x20) : -1;
    if (told.size() < 60 && told.insert({number, said, state}).second) logLine("the Discovery Tool is aimed at number %d: the game says %d%s", number, said, state != said ? ", but the mod lets it go on" : "");
    if (sound) call(0xC88B00, sound, state == 5 ? 2 : 0, ((void* (*)(void*))at<void**>(who, 0)[9])(who), 0);
}
static void install(bool test) {
    struct Need { uint32_t at; uint8_t start[5]; }; auto fits = [&](std::initializer_list<Need> list, const char* what) { for (auto& u : list) if (!test && !patch::same(g_base + u.at, u.start, 5)) { logLine("%s: the game's code at %x is different, so this is off", what, u.at); return false; } return true; };
    g_food = fits({{kHealth, {0x48, 0x8B, 0x89, 0x20, 0x03}}, {kMost, {0x48, 0x8B, 0x89, 0x20, 0x03}}, {kSetHealth, {0x48, 0x8B, 0x89, 0x20, 0x03}}, {kButtons, {0x48, 0x89, 0x5C, 0x24, 0x08}}}, "food");
    if (g_food) g_mend = patch::put(g_base, {{0x12B3690, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20}, (void*)hkMend, (void**)&g_mended}}, "healing");
    g_lava = patch::put(g_base, {{0xBF2D10, {0x48, 0x8B, 0xC4, 0x57, 0x41, 0x56, 0x41, 0x57, 0x48, 0x81, 0xEC, 0xC0, 0, 0, 0}, (void*)hkBurn, (void**)&g_burn}}, "lava");
    g_speed = patch::put(g_base, {{kSpeed, {0x48, 0x8B, 0xC4, 0x55, 0x57, 0x41, 0x54, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0x68, 0xA1}, (void*)hkPaced, (void**)&g_paced}}, "speed");
    g_jump = patch::put(g_base, {{0xEAFA50, {0x48, 0x8B, 0xC4, 0x57, 0x48, 0x81, 0xEC, 0x80, 0, 0, 0, 0x48, 0xC7, 0x40, 0x98, 0xFE, 0xFF, 0xFF, 0xFF}, (void*)hkLeap, (void**)&g_leap}}, "jump");
    g_gifts = fits({{0xD8C080, {0x40, 0x53, 0x48, 0x83, 0xEC}}, {0xEA9290, {0x48, 0x89, 0x54, 0x24, 0x10}}, {0xD79710, {0x40, 0x57, 0x48, 0x83, 0xEC}}}, "abilities");
    static void* was; patch::put(g_base, {{0xC859C0, {0x4D, 0x85, 0xC0, 0x74, 0x35, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x01, 0x49, 0x8B, 0xD8}, (void*)lwsm_aimedStub, &was}}, "Discovery Tool");
    g_first = fits({{kNumber, {0x40, 0x53, 0x48, 0x83, 0xEC}}, {kFind, {0x48, 0x8B, 0xC4, 0x4C, 0x89}}, {kSay, {0x40, 0x55, 0x56, 0x57, 0x41}}}, "help with the first world");
    g_locks = fits({{kNumber, {0x40, 0x53, 0x48, 0x83, 0xEC}}, {kFind, {0x48, 0x8B, 0xC4, 0x4C, 0x89}}, {kUnlock, {0x4C, 0x89, 0x4C, 0x24, 0x20}}}, "unlocking") && patch::put(g_base, {{0xC86F30, {0x48, 0x89, 0x5C, 0x24, 0x18, 0x48, 0x89, 0x74, 0x24, 0x20, 0x57, 0x48, 0x83, 0xEC, 0x40}, (void*)hkEvent, (void**)&g_event}}, "unlocking");
}
}  // namespace survive
