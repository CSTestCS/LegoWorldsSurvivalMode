// A stand-in for the game's loose models, its loading of models in the background and its items that drop.
#pragma once
#include "fake_items.h"

namespace fake {
static constexpr int kRoom = 48; static uint8_t loose[kRoom][0x410], partKinds[0x280], land[0x200], disk[0x40], sounds[0x40]; static int jingles, badCalls, asked; static bool missing, noRoom, brokenParts;
struct File { std::string path; int wait = 3; }; struct Handle { File* file; File* job; }; static std::vector<Handle*> loading; static std::set<std::string> loadedFiles;
#define FINE(x) ((x) ? (void)0 : (void)(badCalls++, printf("FAIL pickups: %s\n", #x)))
static void makeRequest(uint8_t* r, const char* path) { FINE(uintptr_t(r) % 16 == 0); strcpy((char*)r + 0x40, path); r[0x19] = 0; r[8] = 0x77; }
static void endRequest(uint8_t* r) { FINE(r[8] == 0x77); r[8] = 0; }
static void askFor(void* mgr, void* zero, uint8_t* what, uintptr_t d, void* e, Handle* to) { FINE(mgr == disk && !zero && !d && !e && what[0] == 0x77 && what[0x11] == 0x13 && !to->file && !to->job); asked++; to->job = new File{(char*)what + 0x38}; loading.push_back(to); }
static uint8_t isLoaded(Handle* h) { if (((void**)h)[1] == &reads) return isRead((void**)h); return !h->job && h->file; }
static void* sceneOf(Handle* h) { return h->file; }
static void letFileGo(Handle* h) { *h = {}; }
static uint8_t findShape(File* f, void** out, const char* name, uint8_t zero) { FINE(!out[0] && !out[1] && !zero); if (strcmp(name, "item")) return 0; out[0] = f; out[1] = f; return 1; }
static uint8_t isShape(void** s) { return s[0] != nullptr; }
template <class T> static T& of(uint8_t* p, size_t where) { return *(T*)(p + where); }
static void newParams(uint8_t* p) { FINE(uintptr_t(p) % 16 == 0); memset(p + 0xB0, 0, 0x200); }
static void fromKind(uint8_t* p, void* kind) { FINE(kind == partKinds); memset(p, 0, 0xB0); of<int>(p, 0x48) = -1; of<float>(p, 0x30) = -5; of<float>(p, 0x34) = .75f; of<float>(p, 0x1FC) = 3.4e38f; of<float>(p, 0x23C) = 1; }
static void endParams(uint8_t* p) { FINE(of<int>(p, 0x4C) == 0x214); of<int>(p, 0x4C) = 0; }
static uint8_t* dropPart(uint8_t* p, void* where) {
    if (brokenParts) return *(uint8_t* volatile*)0x40;
    FINE(where == land + 0x100); if (noRoom) return nullptr;
    void** shape = of<void**>(p, 0x38); const float *at_ = of<const float*>(p, 8), *v = of<const float*>(p, 0x10); FINE(shape && shape[0] && uintptr_t(at_) % 16 == 0 && v[1] > 0 && of<float>(p, 0x188) > 0);
    for (auto& x : loose) if (!of<void*>(x, 0x28)) { memset(x, 0, sizeof x); of<void*>(x, 0x28) = shape[0]; memcpy(x + 0x60, at_, 12); memcpy(x + 0x70, v, 12); memcpy(x + 0x300, v, 12); of<float>(x, 0xEC) = of<float>(p, 0x1FC); of<int>(x, 0x110) = of<int>(p, 0x4C); of<void*>(x, 0x1A0) = of<void*>(p, 0x80); return x; }
    return nullptr;
}
static void removePart(uint8_t* x, int why, uint8_t now) { if (!of<void*>(x, 0x28)) return; FINE(!now); if (auto gone = of<void (*)(uint8_t*, int)>(x, 0x1A0)) { of<void*>(x, 0x1A0) = nullptr; gone(x, why); } of<void*>(x, 0x28) = nullptr; }
static void* worldOf(uint8_t* c) { FINE(c == who); return land; }
static float frameTime() { return .016f; }
static void playSound(void* s, void* c, const int16_t* id, const float* at_, void* e, float loud, float pitch, uint8_t h, int i) { FINE(s == sounds && c == land + 0x100 && *id == 321 && at_[3] == 1 && !e && loud > 0 && pitch > .5f && !h && !i); jingles++; }
// Items: the maker puts one in the world, and it gets a push.
// An item is laid out as in the game: its kind at 1D0, who has it at 308, its body at 338, and at 440 bits that say what may be done with
// it. 80 is what brings up the button. A handle to it is empty once it is gone. What the player owns only changes when the game is told.
static uint8_t keeper[0x10]; static int taken; static std::vector<void**> refs; static void* itself3(void* i) { return i; } static void touch(void*) {}
struct Real {
    alignas(16) uint8_t b[0x500] = {}, body[0x400] = {}, phys[8] = {};
    Real(ItemType* t, const float* at_) { static void* ways[0x400 / 8]; ways[0x308 / 8] = (void*)itself3; static void* acts_[0x200 / 8]; acts_[0x1F8 / 8] = (void*)touch; void *w = ways, *a = acts_, *p = phys, *bd = body; memcpy(b, &w, 8); memcpy(phys, &a, 8); memcpy(body + 0x360, &p, 8); memcpy(b + 0x1D0, &t, 8); memcpy(b + 0x338, &bd, 8); of<uint16_t>(b, 0x440) = 0x8080; memcpy(body + 0x60, at_, 12); of<uint32_t>(body, 0x154) = 3; }
    ~Real() { for (void** r : refs) if (*r == b) *r = nullptr; } Real(const Real&) = delete;
    bool button() { return of<uint16_t>(b, 0x440) & 0x80; }
};
struct Item3 { std::string type; float at[3]; bool pushed; std::shared_ptr<Real> real; }; static std::vector<Item3> lying; static bool noItems;
static void refer(void** ref, void* item) { FINE(!ref[0]); ref[0] = item; refs.push_back(ref); } static void unrefer(void** ref, void* none) { FINE(!none); auto r = std::find(refs.begin(), refs.end(), ref); FINE(r != refs.end()); if (r != refs.end()) refs.erase(r); ref[0] = nullptr; }
static Item3* itemAt(void* b) { for (auto& i : lying) if (i.real->b == b) return &i; return nullptr; }
static void outOfWorld(void* k, void* b) { FINE(k == keeper && itemAt(b) && of<float>((uint8_t*)b, 0x484) == -1); for (size_t i = 0; i < lying.size(); i++) if (lying[i].real->b == b) { lying.erase(lying.begin() + long(i)); taken++; break; } }
static bool buttons() { for (auto& i : lying) if (i.real->button()) return true; return false; }
static void* makeItem(void* m, void* world, ItemType* t, void* d, uint8_t e, const float* at_) { FINE(m == image + 0x30000 && world == land && !d && !e && uintptr_t(at_) % 16 == 0); if (noItems) return nullptr; lying.push_back({t->b + 0x10, {at_[0], at_[1], at_[2]}, false, std::make_shared<Real>(t, at_)}); return lying.back().real->b; }
static void* keeperOf() { return keeper; }
static void push(void* k, void* b, const float* v) { Item3* i = itemAt(b); FINE(k == keeper && i && v[1] > 0); if (i) i->pushed = true; }
static void moment(float);
// A chest: whoever opens it holds up what is in it, and then it is theirs.
struct Chest { alignas(16) uint8_t b[0x70]; int amount[0x50 / 4]; }; static int sprayed, handed;
static void spray(uint8_t* e, int lo, int hi, int n, bool) { FINE(lo == 10 && hi == 20 && n == 100 && of<void*>(e, 0x38) == who); sprayed++; }
static void hand(uint8_t* e) { sprayed++; handed++; void* nobody[4] = {}; collect(&owned, of<ItemType*>(e, 0x50), nobody, 0); }
static void openChest(ItemType* what) { Chest c{}; of<void*>(c.b, 0x28) = c.amount; of<void*>(c.b, 0x38) = who; of<void*>(c.b, 0x50) = what; c.amount[0x48 / 4] = 10; c.amount[0x4C / 4] = 20; ((void (*)(uint8_t*))(image + 0xB9E3F0))(c.b); }

static void buildPickups() {
    const std::pair<uint32_t, void*> all[] = {{0x44F600, (void*)makeRequest}, {0x450440, (void*)endRequest}, {0x455C90, (void*)askFor}, {0x453E40, (void*)isLoaded}, {0x453AB0, (void*)sceneOf}, {0x4522C0, (void*)letFileGo}, {0x1F5710, (void*)findShape}, {0x1F5650, (void*)isShape},
        {0xE450B0, (void*)newParams}, {0xE4ADE0, (void*)fromKind}, {0xE4DE60, (void*)dropPart}, {0x58E6C0, (void*)endParams}, {0xE76020, (void*)removePart}, {0x796310, (void*)worldOf}, {0x7B2CC0, (void*)frameTime}, {0x7D6FB0, (void*)playSound}, {0xC8E520, (void*)keeperOf}, {0xC8EAF0, (void*)push}, {0xC8E330, (void*)outOfWorld}, {0x5A4CA0, (void*)refer}, {0xA1B540, (void*)unrefer}};
    for (auto& f : all) plant(f.first, {}, {}, f.second);
    plant(0xB9E720, {}, {}, (void*)spray);
    plant(0xB9E3F0, {0x40, 0x57, 0x48, 0x83, 0xEC, 0x60, 0x48, 0xC7, 0x44, 0x24, 0x30, 0xFE, 0xFF, 0xFF, 0xFF}, {0x48, 0x83, 0xC4, 0x60, 0x5F}, (void*)hand);
    auto put = [](void* to, void* p) { memcpy(to, &p, 8); }; put(image + 0x2A8D2D8, disk); put(image + 0x2B06B48, partKinds); put(image + 0x2B06208, loose); *(int*)(image + 0x28E3A0C) = kRoom; put(image + 0x2A98F58, sounds); *(int16_t*)(image + 0x2114704) = 321; put(land + 0x1C0, land + 0x100);
    passing = moment; static void* ways[0x200 / 8]; ways[0x1A8 / 8] = (void*)makeItem; put(image + 0x30000, ways); put(image + 0x2AA19D8, image + 0x30000);
}
// A moment passes: files arrive, and what is loose falls to the ground, gets older and disappears in the end.
static void moment(float dt) {
    for (size_t i = 0; i < loading.size();) { Handle* h = loading[i]; if (h->job && --h->job->wait <= 0) { std::string at = h->job->path; for (char& c : at) c = c == '\\' ? '/' : char(tolower(c)); h->file = missing || at.compare(0, 17, "chars/misc/lwsm/m") ? nullptr : h->job; if (h->file) loadedFiles.insert(h->file->path); h->job = nullptr; loading.erase(loading.begin() + long(i)); } else i++; }
    // Whatever was given another speed than it dropped with goes where that takes it.
    for (auto& i : lying) if (of<uint32_t>(i.real->body, 0x114) & 4) { FINE(!(of<uint32_t>(i.real->body, 0x154) & 1) && of<int>(i.real->body, 0x138) == 0x2000 && !i.real->button()); for (size_t k = 0; k < 3; k++) of<float>(i.real->body, 0x60 + k * 4) += of<float>(i.real->body, 0x70 + k * 4) * .05f; }
    for (auto& x : loose) if (of<void*>(x, 0x28)) { if (memcmp(x + 0x70, x + 0x300, 12)) for (size_t k = 0; k < 3; k++) of<float>(x, 0x60 + k * 4) += of<float>(x, 0x70 + k * 4) * .05f; of<float>(x, 0xE8) += dt; if ((of<float>(x, 0xEC) -= dt) <= 0) removePart(x, 0, 0); }
}
static int lyingBricks() { int n = 0; for (auto& x : loose) n += of<void*>(x, 0x28) != nullptr; return n; }
}  // namespace fake
