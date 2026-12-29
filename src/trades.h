// Gear from the game's own trader, for studs, and from friendly characters, for an item they ask for. Part of native.cpp.
//
// The trader fills six places with things to buy when they arrive. Some of the places that the game fills at random get gear. Buying,
// paying and the question before it are the game's own. Characters who want something have a list of groups: what they ask for and what
// they give. They take one when they appear. With some luck, what they give is gear, and they show it in their hands.
// Everything on offer is in a place of the backpack that waits for its owner. Once the game says the player has it, it is theirs.
#pragma once

namespace trades {
static constexpr uint32_t kPicture = 0x154D8D0; static constexpr uint8_t kPictureStart[] = {0x48, 0x89, 0x5C, 0x24, 0x10};  // the picture of an item, by name
static constexpr size_t kGroup = 0xC8;
static std::atomic<bool> g_trader, g_friends;
struct Node { Node *back, *next; const char* name; uint64_t length; uint64_t rest; uint8_t* type; };  // an item in a list of the game's
struct Offer { int stand; std::unique_ptr<uint8_t[]> group; Node first, item, last; };
static std::map<uint8_t*, std::vector<int>> g_wares; static std::map<uint8_t*, std::unique_ptr<Offer>> g_offers;  // by who has them. Game thread only

// Puts something new in a place of the backpack. price: what it costs in studs.
static uint8_t* make(int& stand, int& price, const char* who) {
    std::string type, label, like, model;
    { std::lock_guard<std::mutex> l(g_lock); stand = g_game.offer(rand(), rand() % 1000); if (stand < 0) return nullptr; const sm::Owned& o = g_game.waiting.back(); type = g_game.standOf(stand)->type; label = g_game.label(o); like = g_game.like[o.def]; model = g_game.modelOf(o); price = g_game.askingPrice(o); }
    uint8_t *t = typeOf(type), *list = global(kOwned); if (t && list) { takeAway(list, player(), t); if (become(t, like, model)) { show(t, label); static int told; if (told < 12) { told++; logLine("%s has a %s (%d studs)", who, label.c_str(), price); } return t; } }
    std::lock_guard<std::mutex> l(g_lock); g_game.withdraw(stand, 0); return nullptr;
}
static void withdraw(int stand) { std::lock_guard<std::mutex> l(g_lock); g_game.withdraw(stand, seconds() + 30); }  // it may just have been sold

// --- The trader -------------------------------------------------------------------------------------------------------------------
typedef void (*StockFn)(uint8_t*); static StockFn g_stock, g_closed;
static void leaves(uint8_t* trader) { auto it = g_wares.find(trader); if (it == g_wares.end()) return; for (int s : it->second) withdraw(s); g_wares.erase(it); }
static void stock(uint8_t* trader) {
    int want; { std::lock_guard<std::mutex> l(g_lock); if (!g_game.enabled) return; want = g_game.rates[sm::RATE_TRADER]; }
    uint8_t* bubble = look(trader, 0x118); if (!bubble || want <= 0) return;
    std::map<int, uint8_t*> places; uint8_t *n = look(look(bubble, 0x128 + 0x20), 8), *end = look(bubble, 0x128 + 0x28); for (int left = 12; n && n != end && left--; n = look(n, 8)) if (uint8_t* w = look(n, 0x10)) places[look<int>(w, 0x10)] = w;
    // The first three can be a heart, a gold brick and a character. Those stay.
    const bool fixed[3] = {!!look<uint8_t>(trader, 0x1AA), !!look<uint8_t>(trader, 0x1AC), look<int>(trader, 0x1B8) != 0x200}; int had = 0;
    for (auto it = places.rbegin(); it != places.rend() && had < want; ++it) {
        if (it->first < 3 && (it->first < 0 || fixed[it->first])) continue;
        int stand = -1, price = 0; uint8_t* type = make(stand, price, "the trader"); if (!type) break;
        g_wares[trader].push_back(stand); had++; uint8_t* w = it->second;
        *(uint8_t**)(w + 0xB0) = type; *(int*)(w + 0xB8) = *(int*)(w + 0xBC) = 1; *(int*)(w + 0xCC) = price;
        const char* name = (const char*)type + 0x10; const struct { const char* text; int16_t length, room; } s{name, int16_t(strlen(name) + 1), int16_t(strlen(name) + 1)}; call(kPicture, (const void*)&s, w + 0x30);
    }
    static bool told; if (!told) { told = true; logLine("the trader is there with %zu things, %d of them gear", places.size(), had); }
}
static void hkStock(uint8_t* trader) { leaves(trader); g_stock(trader); if (g_on && g_trader) safely("The trader's gear", [&] { stock(trader); }, &g_trader); }
static void hkClosed(uint8_t* trader) { leaves(trader); g_closed(trader); }

// --- Friendly characters ----------------------------------------------------------------------------------------------------------
typedef float (*ChooseFn)(uint8_t*); static ChooseFn g_choose; typedef uintptr_t (*GoFn)(uint8_t*); static GoFn g_go;
static void parts(uint8_t* wish) { auto it = g_offers.find(wish); if (it == g_offers.end()) return; withdraw(it->second->stand); if (look(wish, 0xF0) == it->second->group.get()) *(uint8_t**)(wish + 0xF0) = nullptr; g_offers.erase(it); }
static void choose(uint8_t* wish) {
    uint8_t* group = look(wish, 0xF0); if (!group || look<int>(group, 0xC0) <= 0 || look<int>(group, 0x88) <= 0) return;  // asks for nothing, or gives nothing
    { std::lock_guard<std::mutex> l(g_lock); if (!g_game.enabled || rand() % 100 >= g_game.rates[sm::RATE_FRIENDS]) return; }
    int stand = -1, price = 0; uint8_t* type = make(stand, price, "a character who wants something"); if (!type) return;
    auto o = std::make_unique<Offer>(); o->stand = stand; o->group = std::make_unique<uint8_t[]>(kGroup); memcpy(o->group.get(), group, kGroup);  // the list is the same for every character of the kind, so this one gets a copy
    const char* name = (const char*)type + 0x10; const uint64_t length = strlen(name) + 1;
    o->first = {nullptr, &o->item, nullptr, 0, 0, nullptr}; o->item = {&o->first, &o->last, name, length | length << 16, 0, type}; o->last = {&o->item, nullptr, nullptr, 0, 0, nullptr};
    Node *a = &o->first, *b = &o->last; memcpy(&o->group[0xB0], &a, 8); memcpy(&o->group[0xB8], &b, 8); const int one = 1; memcpy(&o->group[0xC0], &one, 4);
    *(uint8_t**)(wish + 0xF0) = o->group.get(); g_offers[wish] = std::move(o);
}
static float hkChoose(uint8_t* wish) { parts(wish); const float r = g_choose(wish); if (g_on && g_friends) safely("A character's gear", [&] { choose(wish); }, &g_friends); return r; }
static uintptr_t hkGo(uint8_t* wish) { const uintptr_t r = g_go(wish); parts(wish); return r; }

static void install(bool test) {
    if (!test && !patch::same(g_base + kPicture, kPictureStart, 5)) { logLine("trader: the game's code at %x is different, so gear isn't sold", kPicture); return; }
    g_trader = patch::put(g_base, {{0xC4BB10, {0x48, 0x8B, 0xC4, 0x55, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0xA8, 0x38, 0xF8, 0xFF, 0xFF}, (void*)hkStock, (void**)&g_stock}, {0xC4A1D0, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0xD9, 0x48, 0x81, 0xC1, 0xB8, 0x00, 0x00, 0x00}, (void*)hkClosed, (void**)&g_closed}}, "trader");
    g_friends = patch::put(g_base, {{0x15167D0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18}, (void*)hkChoose, (void**)&g_choose}, {0x15161B0, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8D, 0x99, 0x40, 0x01, 0x00, 0x00, 0x48, 0x8B, 0x13}, (void*)hkGo, (void**)&g_go}}, "trade");
}
}  // namespace trades
