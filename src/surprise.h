// The player's own characters can come with other gear now and then: a weapon, a helmet, a chestplate or leggings from a list, made of
// something from around there (rules.h decides). It is decided once for each of them, when they appear. Armor hangs on them the way the
// game hangs up everything a character has on, next to what they always wear, which is hidden meanwhile. A weapon is a place in the
// game's list of items that becomes that weapon, for as long as the character is there. Part of native.cpp, on the game's thread.
#pragma once

namespace surprise {
static constexpr uint32_t kLayersOf = 0xD2F1E0;
static std::atomic<bool> g_on{false}; static constexpr int kOwnPlaces = 120;  // beyond those that Forge gives out (content.h)
static constexpr struct { int piece, locator, layer, slot; } kSpots[] = {{models::HEAD, 3, 13, 0}, {models::TORSO, 9, 16, 1}, {models::LEG_RIGHT, 30, 17, 2}, {models::LEG_LEFT, 31, 17, 2}};
struct Worn {
    std::string file; int locator = 0, layer = 0, slot = 0, place = -1; uint8_t *thing = nullptr, *plan = nullptr; cape::Files files{}; double since = 0; bool failed = false;
    void begin() { files = {}; files.from = files.first; files.to = files.last; files.first[1] = files.last; files.last[0] = files.first; }
    bool read() { if (!files.count) return false; for (void** n = (void**)files.from[1]; n != files.to; n = (void**)n[1]) if (!call<uint8_t>(0x453E40, n + 2)) return false; return true; }
    void drop() { if (files.count) call(0xEE33E0, &files); files.count = 0; if (uint8_t* p = std::exchange(plan, nullptr)) ((void (*)(void*, int))at<void**>(p, 0)[0])(p, 1); }
};
struct Someone { std::string id; double since = 0, asked = 0; bool rolled = false; int stand = -1, tries = 0; sm::Owned has[sm::kKinds]; std::string type, label, like, model; std::vector<std::unique_ptr<Worn>> worn; uint8_t* body = nullptr; std::set<uint8_t*> hidden; };
static std::map<uint8_t*, Someone> g_all;                                               // by character

static void roll(uint8_t* who, Someone& s) {
    s.rolled = true; const float at_[3] = {look<float>(who, 0x180), look<float>(who, 0x184), look<float>(who, 0x188)}; bool any; { std::lock_guard<std::mutex> l(g_lock); auto c = g_game.chances.find(s.id); any = c != g_game.chances.end() && c->second.any(); } if (!any) return;
    const std::vector<int> around = terrain::around(at_); std::string what; std::lock_guard<std::mutex> l(g_lock); const sm::Chances& c = g_game.chances[s.id];
    for (size_t k = 0; k < sm::kKinds; k++) {
        std::pair<std::string, int> got; if (!g_game.chance(c, k, rand() % 100, unsigned(rand()), unsigned(rand()), around, got)) continue;
        sm::Owned o; o.def = got.first; o.material = got.second; const sm::ItemDef* d = g_game.def(o.def); if (!d) continue;
        if (d->slot == sm::WEAPON) {
            if (!g_game.droppable(*d) || !g_game.lend(o)) continue;
            s.stand = o.stand; s.type = g_game.standOf(o.stand)->type; s.label = g_game.label(o); s.like = g_game.like[o.def]; s.model = g_game.modelOf(o);
        } else for (auto& p : kSpots) if (p.slot == d->slot) { outfits::Row r; const std::string id = outfits::rowId(o.def, o.material, p.piece); if (!outfits::find(id, r)) continue; auto w = std::make_unique<Worn>(); w->file = "Chars\\Super_Character\\Survival\\LWSM_" + id; w->locator = p.locator; w->layer = p.layer; w->slot = p.slot; s.worn.push_back(std::move(w)); }
        s.has[k] = o; what += (what.empty() ? "" : ", ") + g_game.label(o);
    }
    static int told; if (!what.empty() && told < 20) { told++; logLine("%s comes with %s", s.id.c_str(), what.c_str()); }
}
// What the character always has where the new armor goes.
static bool covers(const Worn& w, uint8_t* p) { const int layer = look<int>(p, 0xB4); return w.slot == 0 ? layer == 12 || layer == 13 : w.slot == 1 ? layer == 16 || cape::isCape(p) : layer == 17; }
static void dress(uint8_t* who, Someone& s) {
    uint8_t *body = look(who, 0x80), *kind = body ? call<uint8_t*>(0xA08DC0, who) : nullptr, *pool = kind ? call<uint8_t*>(0xD34350, kind) : nullptr; if (!pool) return;
    if (body != s.body) { s.body = body; s.hidden.clear(); for (auto& w : s.worn) { w->thing = nullptr; w->drop(); } }
    std::set<int> taken; std::set<uint8_t*> there; each(body, 0x360, [&](uint8_t* p) { taken.insert(look<int>(p, 0x84)); there.insert(p); });
    for (auto& w : s.worn) {
        if (w->thing && !there.count(w->thing)) w->thing = nullptr;
        if (w->thing || w->failed) continue;
        if (!w->plan) {
            // The game has numbered places for this, and takes out what is in one when it puts something else there. Past the last of them nothing is taken out.
            int place = kOwnPlaces; each(pool, 0x100, [&](uint8_t* p) { if (const int n = look<int>(p, 8); n < 5000) place = std::max(place, n + 1); }); while (taken.count(place)) place++;
            uint8_t* d = call<uint8_t*>(0x12C390, memory(), size_t(0xD0), 16, 1, "", uintptr_t(0)); if (!d) return; static const float same[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
            call(0xCF2800, d, place); w->plan = d; w->place = place; d[0x24] = uint8_t(w->locator); memcpy(d + 0x28, &w->layer, 4); memcpy(d + 0x38, same, 64); call(0xD5EEE0, d, w->file.c_str(), outfits::g_object.c_str(), 0, (const char*)nullptr);
            w->begin(); ((void (*)(void*, void*, int))at<void**>(d, 0)[3])(d, &w->files, 0); w->since = seconds(); taken.insert(place); continue;
        }
        if (!w->read()) { if (seconds() - w->since > 30) { w->drop(); w->failed = true; static int told; if (told++ < 3) logLine("%s can't be loaded", w->file.c_str()); } continue; }
        uint8_t* made = nullptr; uint64_t how = 0; call(0x0EA580, &how, 0, 1); call(0xD2A850, w->plan, &how, 1); call(0xD134A0, body, &made, w->plan, 0.f); w->drop(); if (!made) { w->failed = true; continue; }
        w->thing = made; cape::release(made); call(0xD20830, body, w->layer, 1); static int told; if (told < 5) { told++; logLine("%s is on %s", w->file.c_str() + 21, s.id.c_str()); }
    }
    each(body, 0x360, [&](uint8_t* p) {
        bool hide = false; for (auto& w : s.worn) { if (p == w->thing) return; hide = hide || (w->thing && covers(*w, p)); }
        const uint8_t marks = look<uint8_t>(p, 0xB0); if (hide && !(marks & kHidden)) { p[0xB0] = marks | kHidden; s.hidden.insert(p); }
    });
}
// Everything on a character is in a layer, and each layer is on or off. Forge switches on the ones for armor in the characters it makes;
// this is for those from before that. The kind has it for whoever comes next, the body for who is there already.
static constexpr uint64_t kArmorLayers = 1ull << 10 | 1ull << 13 | 1ull << 16 | 1ull << 17;  // capes, on the head, the body and the legs
static void layers(uint8_t* who, const Someone& s) {
    uint8_t *body = look(who, 0x80), *kind = body ? call<uint8_t*>(0xA08DC0, who) : nullptr; if (!kind) return;
    uint64_t has = 0; each(body, 0x360, [&](uint8_t* p) { for (auto& w : s.worn) if (p == w->thing) return; const int l = look<int>(p, 0xB4); if (l >= 0 && l < 64) has |= 1ull << l; }); has &= kArmorLayers; if (!has) return;
    if (const uint64_t usual = look<uint64_t>(kind, 0x320); has & ~usual) { const uint64_t all = usual | has; memcpy(kind + 0x320, &all, 8); }
    const uint64_t off = has & ~call<uint64_t>(kLayersOf, body); for (int l = 0; l < 64; l++) if (off >> l & 1) { call(0xD20830, body, l, 1); static int told; if (told < 6) { told++; logLine("%s: what they wear in layer %d is shown", s.id.c_str(), l); } }
}
// Special hearts, the way the game's quests give them to someone. Their own file says so too, this is for when something else had the last word.
static constexpr uint32_t kAbility = 0xD8CD40, kAbilitiesOf = 0xEAE6F0, kOverhead = 0x2AA5544, kHeartKind = 0x12639A0; static std::atomic<bool> g_hearts{false}; static std::map<std::string, int> g_kinds;
static void heartsOf(uint8_t* who, const std::string& id) {
    auto k = g_kinds.find(id); if (k == g_kinds.end()) return; uint8_t* all = call<uint8_t*>(kAbilitiesOf, who); uint8_t* a = all ? call<uint8_t*>(kAbility, all, g_base + kOverhead, uintptr_t(0), uintptr_t(0)) : nullptr;
    static std::set<std::string> told; if (!a) { if (told.insert(id).second) logLine("%s has no hearts to show", id.c_str()); return; }
    const int is = look<int>(a, 0x240); if (is == k->second) return; call(kHeartKind, a, uintptr_t(k->second)); if (told.insert(id).second) logLine("%s has special hearts: %d, and before that %d", id.c_str(), k->second, is);
}
static void arm(uint8_t* who, Someone& s) {
    if (s.stand < 0 || s.tries > 5) return;
    uint8_t* type = typeOf(s.type); if (!type || inHand(who) == type || seconds() < s.asked) return;
    if (!become(type, s.like, s.model)) { s.tries = 99; return; }
    show(type, s.label); *(int*)(type + 0x47C) = kNotForSale; s.asked = seconds() + 4; s.tries++; ((void (*)(void*, void*, uintptr_t))(g_base + 0xB7EF40))(who, type, 1);
}
static void tick() {
    std::set<uint8_t*> there; const double now = seconds(); int left = 512;
    for (uint8_t* c = look(g_base, kCharacters); c && left--; c = look(c, 0x138)) {
        if (c == player()) continue;
        auto it = g_all.find(c); const std::string id = survive::ownOf(c); if (id.empty()) continue;
        if (it != g_all.end() && it->second.id != id) continue;                         // someone else in the same place in memory: the old one is let go below
        there.insert(c); Someone& s = g_all[c]; if (s.id.empty()) { s.id = id; s.since = now; }
        if (now - s.since < .5 || !look(c, 0x80)) continue;
        if (!s.rolled) { static std::set<std::string> told; if (told.insert(id).second) logLine("one of the player's own characters is nearby: %s", id.c_str()); roll(c, s); }
        layers(c, s); if (g_hearts) safely("Special hearts", [&] { heartsOf(c, id); }, &g_hearts);
        if (!s.worn.empty()) dress(c, s);
        arm(c, s);
    }
    for (auto it = g_all.begin(); it != g_all.end();) if (there.count(it->first)) ++it; else { for (auto& w : it->second.worn) w->drop(); if (it->second.stand >= 0) { std::lock_guard<std::mutex> l(g_lock); g_game.lent.erase(it->second.stand); } it = g_all.erase(it); }
}
// What everyone around has on, so that it does for them what it does for the player, and can stay behind when they are defeated: what the
// player's own characters always have or came with, and what anyone has in hand that is one of the game's weapons or tools.
static std::atomic<bool> g_knows{false}; struct Held { std::string type, def; int material = 0; }; static std::map<uint8_t*, Held> g_held;
static void know() {
    std::set<uint8_t*> there, seen; int left = 512; const double now = seconds();
    for (uint8_t* c = look(g_base, kCharacters); c && left--; c = look(c, 0x138)) {
        seen.insert(c); if (c == player() || !look(c, 0x80)) continue;
        uint8_t* hand = inHand(c); const std::string holds = hand ? nameOf(hand) : ""; sm::Kit k; auto s = g_all.find(c); if (s != g_all.end()) k.who = s->second.id;
        {
            std::lock_guard<std::mutex> l(g_lock); if (!k.who.empty()) if (auto usual = g_game.chances.find(k.who); usual != g_game.chances.end()) for (size_t i = 0; i < sm::kKinds; i++) if (!usual->second.wears[i].empty()) { k.gear[i].def = usual->second.wears[i]; k.gear[i].material = std::max(0, sm::findMaterial(usual->second.usual[i])); }
            if (s != g_all.end()) {
                bool on[sm::kKinds] = {}; for (auto& w : s->second.worn) if (w->thing) on[w->slot] = true;
                on[sm::WEAPON] = s->second.stand >= 0 && holds == s->second.type; for (size_t i = 0; i < sm::kKinds; i++) if (on[i]) k.gear[i] = s->second.has[i];
            }
        }
        if (k.gear[sm::WEAPON].def.empty() && !holds.empty()) {
            Held& h = g_held[c]; if (h.type != holds) {
                h = {holds, "", 0}; const float at_[3] = {look<float>(c, 0x180), look<float>(c, 0x184), look<float>(c, 0x188)}; std::vector<int> around; { std::lock_guard<std::mutex> l(g_lock); if (const sm::ItemDef* d = g_game.gearLike(holds); d && !sm::gamesTool(holds)) h.def = d->id; } if (!h.def.empty()) around = terrain::around(at_);
                std::lock_guard<std::mutex> l(g_lock); h.material = !around.empty() ? around[size_t(rand()) % around.size()] : g_game.anyMaterial(rand() % 1000);
            }
            if (!h.def.empty()) { k.gear[sm::WEAPON].def = h.def; k.gear[sm::WEAPON].material = h.material; }
        }
        if (!k.any()) continue;
        there.insert(c); int more = 0;
        {
            std::lock_guard<std::mutex> l(g_lock); sm::Kit& had = g_game.kits[c]; if (had.who != k.who) had = sm::Kit(); had.who = k.who; for (size_t i = 0; i < sm::kKinds; i++) had.gear[i] = k.gear[i];
            more = g_game.enabled ? g_game.mends(had, now) : 0;
        }
        if (more && survive::g_food) { const int hp = survive::health(c), top = survive::most(c); if (hp > 0 && hp < top) survive::heal(c, std::min(hp + more, top)); }
    }
    for (auto it = g_held.begin(); it != g_held.end();) if (there.count(it->first)) ++it; else it = g_held.erase(it);
    { std::lock_guard<std::mutex> l(g_lock); for (auto it = g_game.kits.begin(); it != g_game.kits.end();) if (there.count((uint8_t*)it->first)) ++it; else it = g_game.kits.erase(it); }
    { std::lock_guard<std::mutex> l(survive::g_paceM); for (auto it = survive::g_paces.begin(); it != survive::g_paces.end();) if (seen.count(it->first)) ++it; else it = survive::g_paces.erase(it); }
    if (survive::g_speed) for (uint8_t* c : seen) if (c != player() && survive::fasterBy(c) != survive::perkOf(c, sm::SWIFT)) survive::hkPaced(c);
}
static void frame() {
    static double next; const double now = seconds(); if (!player() || now < next) return;
    next = now + .2; if (g_on) safely("What characters come with", [] { tick(); }, &g_on);
    if (g_knows) if (!safely("What characters have on", [] { know(); }, &g_knows)) { std::lock_guard<std::mutex> l(g_lock); g_game.kits.clear(); }
}
static void install(bool test) {
    g_knows = true;
    for (auto& u : cape::kNeeds) if (!test && !patch::same(g_base + u.at, u.start, 5)) { logLine("characters' gear: the game's code at %x is different, so this is off", u.at); return; }
    const uint8_t start[5] = {0x48, 0x89, 0x5C, 0x24, 0x10}; if (!test && !patch::same(g_base + kLayersOf, start, 5)) { logLine("characters' gear: the game's code at %x is different, so this is off", kLayersOf); return; }
    g_on = true;
    { std::istringstream in(sm::readFile(g_dir / L"hearts.txt")); std::string id; int kind; while (in >> id >> kind) if (kind >= 3 && kind <= 5) g_kinds[id] = kind; }
    const uint8_t find[5] = {0xE9, 0xBB, 0xFE, 0xFF, 0xFF}, list[5] = {0x48, 0x8B, 0x81, 0x90, 0}, look_[5] = {0x48, 0x89, 0x5C, 0x24, 0x08}; g_hearts = test || (patch::same(g_base + kAbility, find, 5) && patch::same(g_base + kAbilitiesOf, list, 5) && patch::same(g_base + kHeartKind, look_, 5));
}
}  // namespace surprise
