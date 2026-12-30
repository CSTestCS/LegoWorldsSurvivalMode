// A stand-in for the rest of what the mod uses of the game: health, food, abilities, the character editor, who has been found, other
// characters with things of their own on, and the number of the saved game.
#pragma once
#include "../src/cd.h"
#include "fake_pickups.h"
#include "fake_tools.h"

namespace fake {
// The saved game that is played, and which there are.
static uint8_t core[0x200]; static void slot(int n, int there) { memcpy(core + 0x158, &n, 4); memcpy(core + 0x144, &there, 4); }
static Held* handOf(uint8_t* c) { uint8_t *b, *h; memcpy(&b, c + 0x780, 8); memcpy(&h, b + 0xD0, 8); return (Held*)h; }

// Health. Lava hurts in the way everything does.
static int (*getHealth)(); static void (*setHealth)(int); static int clicks, mended, burned; static bool clicking;
static char healthOf(uint8_t* c) { return char(c == who ? getHealth() : 4); }
static char mostOf(uint8_t*) { return 12; }
static void giveHealth(uint8_t* c, uint8_t to) { FINE(c == who); setHealth(int8_t(to)); }
static uint8_t* buttonsOf(uint8_t* c) { FINE(c == who); static void* p; void* t = image + 0x31000; memcpy(&p, &t, 8); return (uint8_t*)&p; }
static uint8_t isPressed(void*, const uint8_t* which, uintptr_t) { clicks++; return clicking && which == image + 0x33D0168; }
static uint8_t mend(void*) { mended++; return 1; }
static uintptr_t burn(void*, void*, void*) { burned++; setHealth(getHealth() - 4); return 7; }

// How fast and how high.
static uint8_t moves[0x400]; static uintptr_t speedOf(uint8_t* c) { for (int i = 0; i < 3; i++) { const float v = i == 2 ? 3.4e38f : 10.f; if (c == who) memcpy(moves + 0x290 + i * 4, &v, 4); } return 5; }
static float jumpOf(uint8_t*, char) { return 8; }
static float speed() { float v; memcpy(&v, moves + 0x290, 4); return v; }
static uint8_t gifts[0x40]; static std::map<void*, std::string> given; struct Ability { const char* name; }; static Ability doubleJump{"Double_Jump"}, onWater{"WalkOnWaterAbility"};
static void* abilityNamed(void* all, const char* n) { FINE(all == gifts); static Ability* a = &doubleJump; static Ability* b = &onWater; return !strcmp(n, a->name) ? (void*)&a : !strcmp(n, b->name) ? (void*)&b : nullptr; }
static void giveAbility(uint8_t* c, uint8_t* handle, Ability** a, uintptr_t x, uintptr_t y) { FINE(c == who && !x && !y && !given.count(handle)); given[handle] = (*a)->name; }
static void takeAbility(uint8_t* handle) { FINE(given.erase(handle) == 1); }

// The player's own characters: a number in the game's list each. Finding one of them is an event.
static uint8_t folkNames[0x40]; static const char* const kFolk[] = {"Cowboy", "LWSM_kai", "LWSM_zed", "LWSM_rex", "Pig", "Chicken"}; static int events, unlocks; static std::string heard;
static int numberOf(void* l, const char* n) { FINE(l == folkNames); for (int i = 0; i < 6; i++) if (!strcmp(kFolk[i], n)) return 100 + i; return -1; }
static void discover(List* l, int n, int, void** nobody) { FINE(l == &people && !*nobody); Entry& e = people[kFolk[n - 100]]; e.name = kFolk[n - 100]; e.state = std::max(e.state, 1); }
static void unlockOne(List* l, int n, int, void** nobody) { FINE(l == &people && !*nobody && n >= 100); }  // only the numbers of the collection: who is unlocked changes with the event
static bool said;
static uintptr_t onEvent(List*, void***, uint8_t* data) { int n, what; memcpy(&n, data + 0x10, 4); memcpy(&what, data + 0x14, 4); if (n >= 104) heard += std::string(kFolk[n - 100]) + (what ? " unlocked, " : " found, "); else if (!said) events++; else if (what) unlocks++; if ((n >= 104 || said) && !what) { Entry& e = people[kFolk[n - 100]]; e.name = kFolk[n - 100]; FINE(e.state < 1); e.state = 1; } if (what == 1) { Entry& e = people[kFolk[n - 100]]; e.name = kFolk[n - 100]; e.state = 3; } return 1; }
static uint8_t isEvent(void*, void* kind) { return kind == image + 0x2AC5630; }
static uintptr_t finding(int n) { static void* e; void* t = image + 0x31100; memcpy(&e, &t, 8); uint8_t d[0x20] = {}; const int one = 1; memcpy(d + 0x10, &n, 4); memcpy(d + 0x14, &one, 4); return at<uintptr_t (*)(List*, void*, void*)>(0xC86F30)(&people, &e, d); }

// Whatever happens to the list is said to everyone who listens.
static void sayIt(uint8_t* channel, uintptr_t none, uint8_t* data) { int from; memcpy(&from, data + 8, 4); void *table, *nobody; memcpy(&table, data, 8); memcpy(&nobody, data + 0x20, 8); FINE(channel == image + 0x2AC5630 && !none && table == image + 0x17E56F0 && from == -1 && data[0x18] == 1 && !nobody); static void* e; void* t = image + 0x31100; memcpy(&e, &t, 8); said = true; at<uintptr_t (*)(List*, void*, void*)>(0xC86F30)(&people, &e, data); said = false; }

// The character editor: lists of parts, in order, and a grid that is made of one of them when there is none.
struct Owns { Owns* next; void* a; int who; }; struct PartInfo { void* table; uint8_t b[0x100]; };
struct Res { Res *before = nullptr, *next = nullptr; void* list = nullptr; uint8_t flags[0x28] = {}; PartInfo* part = nullptr; uint8_t c[0x20] = {}; Owns* owners = nullptr; std::string path; int order = 0; };
static_assert(offsetof(Res, flags) == 0x18 && offsetof(Res, part) == 0x40 && offsetof(Res, owners) == 0x68);
struct ResList { void* a; Res *first, *last; int count, pad; void* b; ResList* next; }; struct Pool { void* table; void* a; ResList* first; }; static_assert(offsetof(ResList, next) == 0x28);
static ResList hats, bodies; static Pool hatPool, bodyPool; static uint8_t editor[0x200]; static std::vector<Res*> shown; static int inserted;
static int kindOfPart(PartInfo* p) { int k; memcpy(&k, (uint8_t*)p + 8, 4); return k; }
static Res* addPart(ResList& l, const std::string& path, int kind, std::initializer_list<const char*> owners) {
    auto* r = new Res; r->path = path; r->order = l.count; r->part = new PartInfo{}; void* t = image + 0x31200; memcpy(r->part, &t, 8); memcpy((uint8_t*)r->part + 8, &kind, 4); const char* s = r->path.c_str(); memcpy((uint8_t*)r->part + (kind == 0 ? 0x28 : kind == 1 ? 0x78 : 0x10), &s, 8);
    for (const char* o : owners) r->owners = new Owns{r->owners, nullptr, cd::nameHash(o)};
    r->before = l.last; if (l.last) l.last->next = r; else l.first = r; l.last = r; l.count++; return r;
}
static uint32_t stateOfPart(Res* r) { if (r->flags[0] & 1) return 0; if (!r->owners) return 2; for (Owns* o = r->owners; o; o = o->next) for (auto& p : people) if (cd::nameHash(p.first) == o->who && p.second.state >= 2) { r->flags[0] |= 1; return 0; } return 2; }
static void insertPart(ResList* l, Res* r) { FINE(!r->before && !r->next); inserted++; Res* at_ = l->first; while (at_ && at_->order < r->order) at_ = at_->next; r->next = at_; r->before = at_ ? at_->before : l->last; (r->before ? r->before->next : l->first) = r; (at_ ? at_->before : l->last) = r; l->count++; }
static ResList* listOf(Pool* p, void*, void*) { return p->first; }
static Res* pickPart(Pool*, void*, void*) { return nullptr; }
static uint32_t showParts(uint8_t* self, double) { void* grid; memcpy(&grid, self + 0x158, 8); if (!grid) { shown.clear(); for (Res* r = hats.first; r; r = r->next) shown.push_back(r); grid = self; memcpy(self + 0x158, &grid, 8); } return 3; }
static void turnPage() { memset(editor + 0x158, 0, 8); }
static bool whole(const ResList& l) { int n = 0; Res* last = nullptr; for (Res* r = l.first; r; r = r->next) { if (r->before != last || (last && last->order >= r->order)) return false; last = r; n++; } return n == l.count && l.last == last; }
static bool offers(const Res* r) { return std::find(shown.begin(), shown.end(), r) != shown.end(); }

// Other characters, each with a body, clothes and hands of their own.
struct Folk { uint8_t c[0x3000] = {}, body[0x400] = {}, bag[0x200] = {}; Part hat{}, legs{}, torso{}; Node n[3]{}; }; static uint8_t folkKind[0x400], folkBody[0x40], folkDef[0x40]; static std::vector<std::unique_ptr<Folk>> crowd;
static void* kindOfAny(uint8_t* c) { return c == who || c == other ? kind : folkKind; }
static void gather(int n, int number) {  // the list of characters: `other`, the player, and then these
    const int16_t numbers[2] = {int16_t(number), 7}; memcpy(folkDef + 0x20, numbers, 4); void *d = folkDef, *b_ = folkBody; memcpy(folkBody + 0x10, &d, 8); memcpy(folkKind + 0x348, &b_, 8); const uint64_t usual = 1 | 1 << 5 | 1 << 12; memcpy(folkKind + 0x320, &usual, 8); void* l; memcpy(&l, kind + 0x100, 8); memcpy(folkKind + 0x100, &l, 8); crowd.clear(); void* next = nullptr;
    for (int i = 0; i < n; i++) { auto f = std::make_unique<Folk>(); void *b = f->body, *g = f->bag; memcpy(f->c + 0x80, &b, 8); memcpy(f->c + 0x780, &g, 8); memcpy(f->c + 0x138, &next, 8); if (i % 2) memcpy(f->c + 0x4C0, &d, 8); layersOn[f->body] = usual; next = f->c;
        Part* p[] = {&f->torso, &f->hat, &f->legs}; const int layer[] = {5, 12, 17}, id[] = {2, 4, 6}; for (int k = 0; k < 3; k++) { memcpy(p[k]->b + 0xB4, &layer[k], 4); memcpy(p[k]->b + 0x84, &id[k], 4); f->n[k] = {k < 2 ? &f->n[k + 1] : nullptr, nullptr, p[k]}; } void* first_ = &f->n[0]; memcpy(f->body + 0x360, &first_, 8); crowd.push_back(std::move(f)); }
    memcpy(who + 0x138, &next, 8);
}
static std::vector<Hung*> hungOn(Folk& f) { std::vector<Hung*> r; Node* n; memcpy(&n, f.body + 0x360, 8); for (; n; n = n->next) if (n->item != &f.hat && n->item != &f.legs && n->item != &f.torso) r.push_back((Hung*)(Part*)n->item); return r; }
static int cellAt(void* w, const float* at_) { FINE(w == world && uintptr_t(at_) % 16 == 0); return at_[1] < at3[1] + .2f ? STONE : AIR; }

// The Discovery Tool is aimed at someone, and the game has judged it. The tool is in rbx there, as in the game.
extern "C" void fake_aim(void* who, int state, void* sound, void* tool, void* code); static uint8_t scanner[0x100]; static int beeps, beep = -1; static bool toldRight = true;
asm(".text\n.globl fake_aim\nfake_aim:\n push %rbx\n mov %r9, %rbx\n sub $0x20, %rsp\n call *0x50(%rsp)\n add $0x20, %rsp\n pop %rbx\n ret\n");
static void* voiceOf(void* c) { return (uint8_t*)c + 5; } static void playIt(void* s, int which, void* v, int zero) { toldRight = toldRight && s == scanner + 0x80 && v == who + 5 && !zero; beeps++; beep = which; } static void* aimedAt(void** ref) { return *ref; }
static int aim(void* at_, int state) { static void* ways[10] = {}; ways[9] = (void*)voiceOf; void *w = ways, *old; memcpy(&old, who, 8); memcpy(who, &w, 8); memcpy(scanner + 0x40, &at_, 8); memcpy(scanner + 0x58, &state, 4); fake_aim(who, state, scanner + 0x80, scanner, image + 0xC859C0); memcpy(who, &old, 8); int now; memcpy(&now, scanner + 0x58, 4); return now; }
// Hearts over a character, and what they let hurt them: gold things here. Everything else takes nothing.
static uint8_t overhead[0x300]; static int heartsSet; static void* abilitiesOf(uint8_t* c) { return c; } static void* addonOf(void* c, void* id, uintptr_t, uintptr_t) { FINE(id == image + 0x2AA5544); return c == who ? nullptr : overhead; }
static void setHearts(uint8_t* a, int kind) { FINE(a == overhead); memcpy(a + 0x240, &kind, 4); heartsSet++; } static int applied = -1; static void applyHit(void*, void*, int much) { applied = much; }
static uint8_t hurtsIt(void* a, const char* list, uintptr_t exact, void* hit, uint8_t* item) { uint8_t *row, *type; memcpy(&row, item + 0x20, 8); memcpy(&type, row + 0x1D0, 8); if ((exact & 0xFF) && !strcmp(list, "AddItem") && (!strcmp((char*)type + 0x10, "LWSM_made_Lava") || !strcmp((char*)type + 0x10, "Sword"))) { applyHit(a, hit, 3); return 1; } return 0; }
static int strike(const char* type) {  // what the game does when someone like that is hit with a thing
    uint8_t addon[0x200] = {}, data[0x100] = {}, row[0x200] = {}, item[0x40] = {}; const int none = 0; memcpy(data + 0x48, &none, 4); void *d = data, *r = row, *t = typeNamed(type); memcpy(addon + 0xC0, &d, 8); memcpy(item + 0x20, &r, 8); memcpy(row + 0x1D0, &t, 8); applied = -1;
    auto f = at<uint8_t (*)(void*, const char*, uintptr_t, void*, uint8_t*)>(0xC083C0); if (!f(addon, "AddItem", 1, addon, item)) f(addon, "AddItemRange", 0, addon, item); return applied;
}
static void buildLife(int (*get)(), void (*set)(int)) {
    getHealth = get; setHealth = set; auto put = [](void* to, const void* p) { memcpy(to, &p, 8); }; auto way = [](uint32_t table, int n, uint32_t code, void* f) { plant(code, {}, {}, f); void* p = image + code; memcpy(image + table + n * 8, &p, 8); };
    slot(0, 1); put(image + 0x29ED498, core); put(image + 0x2A995E8, folkNames); put(image + 0x2A98F48, gifts); put(image + 0x33D0168, image); put(who + 0xA0, moves); speedOf(who);
    way(0x31000, 4, 0x32000, (void*)isPressed); way(0x31100, 0, 0x32020, (void*)isEvent); way(0x31200, 1, 0x32040, (void*)kindOfPart); way(0x31300, 4, 0x32060, (void*)listOf);
    const std::initializer_list<int> all = {0x41, 0x5F, 0x41, 0x5E, 0x41, 0x5D, 0x41, 0x5C, 0x5F, 0x5E, 0x5D};
    for (auto& f : std::initializer_list<std::pair<uint32_t, void*>>{{0xEAF8D0, (void*)healthOf}, {0xEAFF40, (void*)mostOf}, {0xEBB8F0, (void*)giveHealth}, {0xEB0170, (void*)buttonsOf}, {0xD8C080, (void*)abilityNamed}, {0xEA9290, (void*)giveAbility}, {0xD79710, (void*)takeAbility}, {0x60DBB0, (void*)numberOf}, {0xC884C0, (void*)discover}, {0xC86BE0, (void*)unlockOne}, {0x0FF150, (void*)sayIt}, {0x1229CE0, (void*)insertPart}, {0xA08DC0, (void*)kindOfAny}}) plant(f.first, {}, {}, f.second);
    plant(0xC859C0, {0x4D, 0x85, 0xC0, 0x74, 0x32, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x01, 0x49, 0x8B, 0xD8}, {}, (void*)playIt); plant(0xC88B00, {}, {}, (void*)playIt); plant(0x5A4CD0, {}, {}, (void*)aimedAt);
    plant(0xD8CD40, {}, {}, (void*)addonOf); plant(0xEAE6F0, {}, {}, (void*)abilitiesOf); plant(0x12639A0, {}, {}, (void*)setHearts); plant(0xC08270, {}, {}, (void*)applyHit);
    plant(0xC083C0, {0x40, 0x55, 0x57, 0x41, 0x54, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x45, 0x33, 0xE4}, {0x48, 0x83, 0xC4, 0x20, 0x41, 0x5F, 0x41, 0x5E, 0x41, 0x5C, 0x5F, 0x5D}, (void*)hurtsIt);
    put(image + 0x2AA5B60, image); for (auto& f : std::initializer_list<std::pair<uint32_t, void*>>{{0x1391370, (void*)counted}, {0x693A50, (void*)setOf}, {0x7859B0, (void*)byHash}, {0x0DE060, (void*)hashOf}}) plant(f.first, {}, {}, f.second);
    plant(0x13910D0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x56, 0x57, 0x41, 0x56}, {0x41, 0x5E, 0x5F, 0x5E}, (void*)ownsIt); plant(0x15154D0, {0x40, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x81, 0xF0, 0, 0, 0}, {0x48, 0x83, 0xC4, 0x28, 0x41, 0x5F, 0x5E}, (void*)wants);
    plant(0x1391E50, {0x4C, 0x89, 0x44, 0x24, 0x18, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56}, {0x41, 0x5E, 0x41, 0x5D, 0x41, 0x5C, 0x5F, 0x5E, 0x5D}, (void*)takesIt);
    plant(0xFEE210, {0x48, 0x8B, 0xC4, 0x57, 0x48, 0x83, 0xEC, 0x70}, {0x48, 0x83, 0xC4, 0x70, 0x5F}, (void*)cellAt);
    plant(0x12B3690, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20}, {0x48, 0x83, 0xC4, 0x20, 0x5F}, (void*)mend);
    plant(0xBF2D10, {0x48, 0x8B, 0xC4, 0x57, 0x41, 0x56, 0x41, 0x57, 0x48, 0x81, 0xEC, 0xC0, 0, 0, 0}, {0x48, 0x81, 0xC4, 0xC0, 0, 0, 0, 0x41, 0x5F, 0x41, 0x5E, 0x5F}, (void*)burn);
    plant(0xEB5AA0, {0x48, 0x8B, 0xC4, 0x55, 0x57, 0x41, 0x54, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0x68, 0xA1}, {0x41, 0x5F, 0x41, 0x5E, 0x41, 0x5C, 0x5F, 0x5D}, (void*)speedOf);
    plant(0xEAFA50, {0x48, 0x8B, 0xC4, 0x57, 0x48, 0x81, 0xEC, 0x80, 0, 0, 0, 0x48, 0xC7, 0x40, 0x98, 0xFE, 0xFF, 0xFF, 0xFF}, {0x48, 0x81, 0xC4, 0x80, 0, 0, 0, 0x5F}, (void*)jumpOf);
    plant(0xC86F30, {0x48, 0x89, 0x5C, 0x24, 0x18, 0x48, 0x89, 0x74, 0x24, 0x20, 0x57, 0x48, 0x83, 0xEC, 0x40}, {0x48, 0x83, 0xC4, 0x40, 0x5F}, (void*)onEvent);
    plant(0x122C330, {0x40, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8B, 0xEC}, all, (void*)stateOfPart);
    plant(0x122BED0, {0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x01}, {0x48, 0x83, 0xC4, 0x28, 0x41, 0x5F, 0x41, 0x5E, 0x41, 0x5D, 0x41, 0x5C}, (void*)pickPart);
    plant(0x807EE0, {0x40, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x70}, {0x48, 0x83, 0xC4, 0x70, 0x41, 0x5F, 0x41, 0x5E, 0x41, 0x5D, 0x41, 0x5C, 0x5F, 0x5E, 0x5D}, (void*)showParts);
    hats.next = nullptr; hatPool = {image + 0x31300, nullptr, &hats}; bodyPool = {image + 0x31300, nullptr, &bodies}; put(editor + 0xF0, &hatPool); put(editor + 0xF8, &hatPool); put(editor + 0x100, &bodyPool);
}
static uint32_t edit() { return at<uint32_t (*)(uint8_t*, double)>(0x807EE0)(editor, 0); }
}  // namespace fake
