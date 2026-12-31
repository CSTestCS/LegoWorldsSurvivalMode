// A stand-in for the game's trader and for characters who ask for an item, laid out the way the game's are, as far as the mod looks at them.
#pragma once
#include "fake_pickups.h"

namespace fake {
struct Ware { uint8_t b[0x180]; ItemType* type() { return of<ItemType*>(b, 0xB0); } int price() { return of<int>(b, 0xCC); } std::string picture() { const char* s = of<const char*>(b, 0x30); return s ? s : ""; } };
struct Row { Row *before, *next; void* item; };
struct Trader { uint8_t b[0x280] = {}, bubble[0x200] = {}; Ware wares[6] = {}; Row first, row[6], last; bool open = false; };
static void stock(Trader* t) {  // a heart, then the game's own things
    memset(t->wares, 0, sizeof t->wares); t->first = {nullptr, &t->row[0], nullptr}; for (int i = 0; i < 6; i++) { t->row[i] = {i ? &t->row[i - 1] : &t->first, i < 5 ? &t->row[i + 1] : &t->last, &t->wares[i]}; of<int>(t->wares[i].b, 0x10) = i; if (i) { of<void*>(t->wares[i].b, 0xB0) = typeNamed("Apple"); of<int>(t->wares[i].b, 0xCC) = 7; of<int>(t->wares[i].b, 0xB8) = 5; } } t->last = {&t->row[5], nullptr, nullptr};
    of<void*>(t->b, 0x118) = t->bubble; of<void*>(t->bubble, 0x148) = &t->first; of<void*>(t->bubble, 0x150) = &t->last; t->b[0x1AA] = 1; of<int>(t->b, 0x1B8) = 0x200; t->open = true;
}
static void closeTrader(uint8_t* part) { ((Trader*)(part - 0xB8))->open = false; }
static uint8_t pictureOf(const char** name, uint8_t* to) { FINE(typeNamed(*name)); *(const char**)to = *name; return 1; }
static bool buy(Ware& w) { if (!w.type() || coming(&owned[w.type()->b + 0x10]) >= 2) return false; void* nobody[4] = {}; collect(&owned, w.type(), nobody, 0); return true; }
// Someone who gives an apple for a hat, if they feel like it.
struct Wanted { Wanted *before, *next; const char* name; uint64_t length, rest; ItemType* type; };
struct Group { uint8_t b[0xD0] = {}; Wanted a[3], g[3]; Group() { for (auto* l : {a, g}) { l[0] = {nullptr, &l[1], nullptr, 0, 0, nullptr}; l[1] = {&l[0], &l[2], l == a ? "Hat" : "Apple", 6, 0, typeNamed(l == a ? "Hat" : "Apple")}; l[2] = {&l[1], nullptr, nullptr, 0, 0, nullptr}; } of<void*>(b, 0x78) = &a[0]; of<void*>(b, 0x80) = &a[2]; of<int>(b, 0x88) = 1; of<void*>(b, 0xB0) = &g[0]; of<void*>(b, 0xB8) = &g[2]; of<int>(b, 0xC0) = 1; } };
static Group* group; struct Wish { uint8_t b[0x180] = {}; };
static float chooseGroup(Wish* w) { of<void*>(w->b, 0xF0) = group->b; return .5f; }
static std::string gives(Wish* w) { uint8_t* g = of<uint8_t*>(w->b, 0xF0); if (!g) return ""; Wanted *n = of<Wanted*>(g, 0xB0)->next, *end = of<Wanted*>(g, 0xB8); std::string all; for (; n != end; n = n->next) { FINE(n->type == typeNamed(n->name)); all += (all.empty() ? "" : " ") + std::string(n->name); } FINE(of<Wanted*>(g, 0x78)->next->type == typeNamed("Hat")); return all; }
static uintptr_t wishGone(Wish* w) { return uintptr_t(w); }
static void buildTrades() {
    group = new Group; plant(0x154D8D0, {}, {}, (void*)pictureOf);
    plant(0xC4BB10, {0x48, 0x8B, 0xC4, 0x55, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0xA8, 0x38, 0xF8, 0xFF, 0xFF}, {0x41, 0x5F, 0x41, 0x5E, 0x41, 0x5D, 0x41, 0x5C, 0x5D}, (void*)stock);
    plant(0xC4A1D0, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0xD9, 0x48, 0x81, 0xC1, 0xB8, 0x00, 0x00, 0x00}, {0x48, 0x83, 0xC4, 0x30, 0x5B}, (void*)closeTrader);
    plant(0x15167D0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18}, {}, (void*)chooseGroup);
    plant(0x15161B0, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8D, 0x99, 0x40, 0x01, 0x00, 0x00, 0x48, 0x8B, 0x13}, {0x48, 0x83, 0xC4, 0x20, 0x5B}, (void*)wishGone);
}
}  // namespace fake
