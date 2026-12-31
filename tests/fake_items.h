// A stand-in for the game's items, backpack, chests and the player's character: functions at the places where the game has
// them, on objects laid out the way the game's are, as far as the mod looks at them.
#pragma once
#include "fake_terrain.h"
#include <map>
#include <string>

namespace fake {
struct ItemType { char b[0x490]; }; struct Entry { uint8_t b[0x1C] = {}; int package = 0; std::string name; int state = 0, next = -1, waits = 0; Entry() {} Entry(const char* n, int s) : name(n), state(s) {} };
struct Block { int first; int pad; ItemType* types; int count; };
typedef std::map<std::string, Entry> List;
static std::vector<ItemType> types; static List owned, people; static int blocks; static uint8_t who[0x3000]; static bool broken; static std::string chest = "Apple";
struct Held { uint8_t b[0x100]; ItemType* type; uint8_t item[0x200]; }; static Held* first; static uint8_t bag[0x200];
// What a character has on: parts in named places, each with a mark that says whether it is drawn.
struct Node { Node *next, *before; void* item; }; struct Place { void* a; int id; int pad; const char* name; }; struct Part { uint8_t b[0x100]; bool hidden() const { return b[0xB0] & 4; } };
static uint8_t body[0x400], kind[0x400]; static Part hat, hair, cape, neck, torso, boots[2];  // boots: what a character of the player's own always has on, past the places that have a name
static void dress(uint8_t* owner = nullptr) {
    static const struct { Part* p; int id; const char* name; } all[] = {{&torso, 2, "Torso"}, {&hat, 4, "Hat(FaceTexAnims)"}, {&hair, 5, "SkinnedHair"}, {&cape, 7, "Cape"}, {&neck, 9, "Neck"}}; static Node a[6], b[7]; static Place places[6] = {{}, {}, {}, {}, {}, {nullptr, 31, 0, "Torso_Attachment"}}; a[5] = {nullptr, nullptr, &places[5]};  // nothing is in the last one
    for (int i = 0; i < 5; i++) { places[i] = {nullptr, all[i].id, 0, all[i].name}; a[i] = {&a[i + 1], nullptr, &places[i]}; b[i] = {&b[i + 1], nullptr, all[i].p}; memset(all[i].p->b, 0, 0x100); void* o = owner ? owner : body; memcpy(all[i].p->b + 0x10, &o, 8); memcpy(all[i].p->b + 0x84, &all[i].id, 4); all[i].p->b[0xB0] = 0x40; }
    { const int four = 4, ten = 10; memcpy(cape.b + 0x80, &four, 4); cape.b[0xB1] = 9; memcpy(cape.b + 0xB4, &ten, 4); }
    for (int i = 0; i < 2; i++) { b[5 + i] = {i ? nullptr : &b[6], nullptr, &boots[i]}; memset(boots[i].b, 0, 0x100); void* o = owner ? owner : body; const int id = 100 + i, layer = 17; memcpy(boots[i].b + 0x10, &o, 8); memcpy(boots[i].b + 0x84, &id, 4); boots[i].b[0xB0] = 0x40; boots[i].b[0xB1] = uint8_t(30 + i); memcpy(boots[i].b + 0xB4, &layer, 4); }
    void *x = a, *y = b; memcpy(kind + 0x100, &x, 8); memcpy(body + 0x360, &y, 8);
}

// Hanging a small character on another one, the way the game does it: a plan, which reads its files for a while, and then what is made from it.
struct Hung : Part { void* inner[0x20] = {}; uint8_t model[0x200] = {}; float tint[4] = {.5f, .5f, .5f, 1}; std::string file; float offset[16]; int refs = 0; Node node{}; };
static void* memoryOf(const void* p, size_t at) { void* v; memcpy(&v, (const uint8_t*)p + at, 8); return v; }
static uint8_t defs[8][0xD0]; static std::string wrongCape; static int plans, hangs, reads, polls, tints, handles; static bool capeOn = true, slowFiles; static Hung* hung; static void* planWays[8]; static void* thingWays[8]; static uint8_t* planDone;
static void* placeOf(void*, int id) {  // what the outfit has in a place
    static const char* const names[] = {"Torso", "Hat", "Hair", "CAPE_RED", "x\\LWSM_pack"}; static const int ids[] = {2, 4, 5, 7, 9}; for (int i = 0; i < 5; i++) if (ids[i] == id) { if (i == 3 && !capeOn) return nullptr; uint8_t* d = defs[i]; const int type = i == 3 ? 4 : 0, layer = i == 3 ? 10 : 12; d[0x24] = 9; memcpy(d + 0x20, &type, 4); memcpy(d + 0x28, &layer, 4); memcpy(d + 0x78, &names[i], 8); return d; } return nullptr; }
static void give(void* h, void* p, int);
static void endPlan(void* d, int free) { plans--; if (!free) wrongCape = "plan kept"; char* n = (char*)memoryOf(d, 0x78); ::free(n); give(&blocks, d, 0); }
static void readFiles(void* d, void** list, int) {  // behind what is in the list already, in front of its last end
    reads++; polls = 0; handles++; void** n = (void**)calloc(1, 0x20); n[2] = d; n[3] = &reads; void** last = (void**)list[5]; void** before = (void**)last[0]; last[0] = n; n[0] = before; before[1] = n; n[1] = last; ++*(int*)(list + 6); }
static uint8_t isRead(void**) { return !slowFiles && ++polls > 3; }
static void emptyList(void** list) { void** last = (void**)list[5]; for (void** n = (void**)((void**)list[4])[1]; n != last;) { void** next = (void**)n[1]; free(n); handles--; n = next; } ((void**)list[4])[1] = last; last[0] = list[4]; *(int*)(list + 6) = 0; }
static void* newPlan(void* d, int place) { memset(d, 0, 0xD0); plans++; planWays[0] = (void*)endPlan; planWays[3] = (void*)readFiles; void* w = planWays; memcpy(d, &w, 8); memcpy((uint8_t*)d + 0x18, &place, 4); return d; }
static void setPlan(void* d, const char* file, const char* object, int type, const char* anim) { if (anim || (type ? object || type != 4 : !object || strcmp(object, "LWSM_worn"))) wrongCape = "what it is"; char* f = _strdup(file); memcpy((uint8_t*)d + 0x78, &f, 8); memcpy((uint8_t*)d + 0x20, &type, 4); }
static void* options(uint32_t* o, uint32_t a, uint32_t b) { o[0] = a; o[1] = b; return o; }
static void preparePlan(uint8_t* d, void*, int) { if (polls <= 3) wrongCape = "used before its files are read"; planDone = d; }
static void releaseThing(Hung* h) { if (!--h->refs) { if (hung == h) hung = nullptr; delete h; } }
static void unlink(uint8_t* b, Hung* h) { void* p = b + 0x360; for (Node* n; memcpy(&n, p, 8), n; p = &n->next) if (n == &h->node) { memcpy(p, &n->next, 8); return; } }
static Hung** makeThing(uint8_t* b, Hung** out, uint8_t* d, float) {
    *out = nullptr; if (planDone != d) return out; Hung* h = new Hung; memset(h->b, 0, sizeof h->b); thingWays[3] = (void*)releaseThing; void* w = thingWays; memcpy(h->b, &w, 8); memcpy(h->b + 0x10, &b, 8); memcpy(h->b + 0x80, d + 0x20, 4); memcpy(h->b + 0x84, d + 0x18, 4); h->b[0xB1] = d[0x24]; memcpy(h->b + 0xB4, d + 0x28, 4);
    void* in = h->inner; memcpy(h->b + 0xA8, &in, 8); in = h->model; h->inner[0x88 / 8] = in; h->model[0xA0] = 3; in = h->tint; memcpy(h->model + 0x160, &in, 8); h->file = (char*)memoryOf(d, 0x78); memcpy(h->offset, d + 0x38, 64); h->refs = 2; hangs++; hung = h;
    void* p = b + 0x360; for (Node* n; memcpy(&n, p, 8), n; p = &n->next) { int at; memcpy(&at, (uint8_t*)n->item + 0x84, 4); if (!memcmp(&at, d + 0x18, 4)) wrongCape = "the place is taken"; } h->node = {nullptr, nullptr, h}; Node* n = &h->node; memcpy(p, &n, 8); *out = h; return out; }
static int layerOn; static std::map<void*, uint64_t> layersOn; static void showLayer(void* body, int layer, bool on) { layerOn = on ? layer : -1; uint64_t& m = layersOn[body]; m = on ? m | 1ull << layer : m & ~(1ull << layer); } static uint64_t layersOf(void* body) { return layersOn[body]; }
static Hung** takeThing(uint8_t* b, Hung** out, int place) { *out = nullptr; int at; Node* n; memcpy(&n, b + 0x360, 8); for (; n; n = n->next) { memcpy(&at, (uint8_t*)n->item + 0x84, 4); Hung* h = (Hung*)(Part*)n->item; if (at == place && (at > 9 || n == &h->node)) { unlink(b, h); *out = h; break; } } if (!*out) wrongCape = "nothing there"; return out; }
static void setTint(uint8_t* model, const float* to) { if (uintptr_t(to) & 15) wrongCape = "alignment"; tints++; memcpy(memoryOf(model, 0x160), to, 16); }

static ItemType* typeNamed(const std::string& n) { for (auto& t : types) if (n == t.b + 0x10) return &t; return nullptr; }
static std::string label(const char* n) { const char* s; memcpy(&s, typeNamed(n)->b + 0x58, 8); return s ? s : ""; }
static bool visible(const char* n) { int v; memcpy(&v, typeNamed(n)->b + 0x47C, 4); return v == -1; }
static int have(const char* n) { auto it = owned.find(n); return it == owned.end() ? 0 : it->second.state; }
static ItemType* findType(void*, const char* n) { return typeNamed(n); }
static Entry* find(List* l, const char* n) { if (broken) return *(Entry* volatile*)0x30; auto it = l->find(n); return it == l->end() ? nullptr : &it->second; }
static int state(Entry* e) { return e->state; }
// The game tells the player about everything that is going to be different from what it is, and only then it is.
static std::map<std::string, int> news; static int coming(Entry* e) { return e->next < 0 ? e->state : e->next; }
static void change(Entry* e, int to, int atOnce) { if (coming(e) == to && !atOnce) return; if (e->state == to) return; e->next = to; e->waits = 0; if (atOnce) { e->state = to; e->next = -1; } }
static void tellNews(List& l) { for (auto& e : l) if (e.second.next >= 0 && ++e.second.waits > 2) { if (e.second.next >= 2) news[e.first]++; e.second.state = e.second.next; e.second.next = -1; } }
static void collect(List* l, ItemType* t, void** who, uint8_t atOnce) { if (*who || who[1] || who[2]) return;  // the game reads who it was from here
    Entry& e = (*l)[t->b + 0x10]; e.name = t->b + 0x10; if (e.state < 2 && coming(&e) < 2) change(&e, 3, atOnce); }
static void notNew(List* l, ItemType* t) { auto it = l->find(t->b + 0x10); if (it != l->end() && it->second.state == 3) it->second.state = 2; }
static void forget(Entry* e, int to, int atOnce, int) { change(e, to, atOnce); }
static void erase(List*, Entry*) {}  // counts what is new
// Loading: a record for every item, from room for a number of them. The game crashes when there is none left.
static Block block, extra; static void makeRecords(List* l, int part) { Block& b = part ? extra : block; int &room = *(int*)(image + 0x2107A84), &used = *(int*)(image + 0x2AA8F84); for (int i = 0; i < b.count; i++) { if (used >= room) *(volatile int*)0x14 = 0; used++; const char* n = b.types[i].b + 0x10; if (!l->count(n)) (*l)[n] = {n, 0}; } }
static int saved() { int n = 0; for (auto& e : owned) n += e.second.package == 0; return n; }
static int records, savedOnes; static void loadItems(int room) {  // how many got a record, and how many of those go into saved games
    List kept = owned; owned.clear(); *(int*)(image + 0x2107A84) = room; *(int*)(image + 0x2AA8F84) = 100; auto make = at<void (*)(List*, int)>(0x138F790); make(&owned, 0); make(&owned, 1); records = int(owned.size()); savedOnes = saved(); for (auto& e : kept) owned[e.first] = e.second; if (block.count != int(types.size())) records = -1;
}
static void setText(char** s, const char* t) { *s = _strdup(t); }
// Memory, and making one kind of item from another: the parts of it the game itself does.
static void* heap() { return &blocks; }
static void* heapOf(void* h) { return h; }
static void* take(void* h, size_t n, int align, int one, const char* name, uint16_t zero) { if (h != &blocks || one != 1 || !name || zero || (align != 4 && align != 16)) return nullptr; blocks++; return _aligned_malloc(n, 16); }
static void give(void* h, void* p, int) { if (h == &blocks && p) { blocks--; _aligned_free(p); } }
template <class T> static T& in(ItemType* t, size_t where) { return *(T*)(t->b + where); }
static int cleared; static void clearFound(ItemType*) { cleared++; }
static void copyType(ItemType* t, ItemType* from) {
    in<char*>(t, 0x428) = _strdup(in<char*>(from, 0x428)); in<char*>(t, 0x430) = _strdup(in<char*>(from, 0x430)); in<char*>(t, 0x58) = _strdup(in<char*>(from, 0x58)); if (in<int>(from, 0x46C) & 7) in<void*>(t, 0x438) = in<void*>(from, 0x438);
    const int n = in<int>(from, 0x46C) >> 3 & 7; char* rows = (char*)calloc(size_t(n) + 1, 0x90); for (int i = 0; i < n; i++) { char* f; memcpy(&f, in<char*>(from, 0x440) + i * 0x90, 8); f = _strdup(f); memcpy(rows + i * 0x90, &f, 8); } in<char*>(t, 0x440) = rows; in<int>(t, 0x46C) = in<int>(from, 0x46C);
    in<int>(t, 0x70) = in<int>(from, 0x70); in<int>(t, 0x47C) = in<int>(from, 0x47C); from->b[0x268] = 1;  // the game starts using one of the things it has
}
static std::string text(const char* n, size_t where) { const char* s = in<char*>(typeNamed(n), where); return s ? s : ""; }
static std::string picture(const char* n) { ItemType* t = typeNamed(n); char* f; memcpy(&f, in<char*>(t, 0x440), 8); return (in<int>(t, 0x46C) >> 3 & 7) == 1 ? f : ""; }
// A place is used like the sword now, in every way, and shares no memory with it.
static bool likeSword(const char* n) {
    ItemType *t = typeNamed(n), *s = typeNamed("Sword"); return in<int>(t, 0x70) == 77 && in<void*>(t, 0x200) != in<void*>(s, 0x200) && in<void*>(t, 0x450) != in<void*>(s, 0x450) && !memcmp(in<void*>(t, 0x200), in<void*>(s, 0x200), 6) && !memcmp(in<void*>(t, 0x450), in<void*>(s, 0x450), 40)
        && !memcmp(t->b + 0x208, s->b + 0x208, 0x1C) && t->b[0x460] == 1 && t->b[0x461] == 0 && t->b[0x462] == char(0xFF) && t->b[0x463] == char(0xFF) && !in<void*>(t, 0x438) && in<float>(t, 0x88) == 2.5f && in<int>(t, 0xA4) == 5 && in<int>(t, 0x1F0) == 6 && in<int>(t, 0x23C) == 0x70008 && t->b[0x244] == 9 && s->b[0x268] == 1;
}
static Held* carried(void*, int id, int, uintptr_t, uintptr_t) { for (Held* h = first; h; memcpy(&h, h->b + 8, 8)) { int i; memcpy(&i, h->type->b + 0x448, 4); if (i == id) return h; } return nullptr; }
static void* away(void*, Held* h) { return h; }
static void finish(void*, Held* h, int) { h->b[0x94] = 1; }
static uintptr_t takeOut(uint8_t* c, ItemType* t, uint8_t keep) {
    if (c != who) { uint8_t* b; memcpy(&b, c + 0x780, 8); Held* h = new Held{}; h->type = t; void* i = h->item; memcpy(h->b + 0x20, &i, 8); memcpy(h->item + 0x1D0, &t, 8); h->b[0x94] = 3; memcpy(b + 0xD0, &h, 8); return 1; }
    int id; memcpy(&id, t->b + 0x448, 4); Held* h = carried(nullptr, id, 0, 0, 0);
    if (h && h->b[0x94] == 3) { if (!keep) h->b[0x94] = 1; return 1; }
    for (Held* x = first; x; memcpy(&x, x->b + 8, 8)) x->b[0x94] = 1;
    if (!h) { h = new Held{}; h->type = t; memcpy(h->b + 8, &first, 8); void* i = h->item; memcpy(h->b + 0x20, &i, 8); memcpy(h->item + 0x1D0, &t, 8); first = h; memcpy(bag + 0xD0, &first, 8); }
    h->b[0x94] = 3; return 1;
}
// Icons on sheets: which sheet each was looked for on.
static std::string iconFile, iconName; static uint8_t findIcon(void* to, const char* file, const char* name) { iconFile = file; iconName = name; return to != nullptr; }
static uint8_t findSprite(void* to, void** sheet, const char* name) { iconFile = sheet ? "loaded" : ""; iconName = name; return to != nullptr; }
static bool icon(const char* name, bool loaded, const char* file) { int to = 0; void* sheet = &to; iconFile = iconName = ""; const bool r = loaded ? at<uint8_t (*)(void*, void**, const char*)>(0x52A3F0)(&to, &sheet, name) : at<uint8_t (*)(void*, const char*, const char*)>(0x52A5F0)(&to, "icons\\customiserparts\\icontpage_hat.tsh", name); return r && iconName == name && iconFile == file; }
static float moved; static void update(float dt) { moved += dt; }
static ItemType* loot(void*) { return chest.empty() ? nullptr : typeNamed(chest); }
static void* kindOf(void*) { return kind; }
static void* partsOf(void* k) { return k; }
static float *const at3 = (float*)(who + 0x180);
// The game asks what a player controls for the character that is. In a vehicle there is none.
static uint8_t controls[0x100], pad[0x300], pads[0x100], other[0x3000]; static bool driving; static void* characterOf(uint8_t* c) { void* p; memcpy(&p, c + 0x20, 8); return driving ? nullptr : p; }

// The files in the game's archives. A model comes in two: the shape with the id of its texture, and the texture with its id and its picture.
static const std::vector<uint8_t>& empty() { static const std::vector<uint8_t> d = [] { tex::Image im; im.w = im.h = models::kPicture; im.px.assign(size_t(im.w) * size_t(im.h) * 4, 0); return tex::encodeDds(im, true); }(); return d; }
static constexpr size_t kPic = 272;  // where the picture starts, its header included. The mark comes after the header
static std::vector<uint8_t> stored(bool textures) { std::vector<uint8_t> d(700); if (textures) { tex::Image im; im.w = im.h = models::kSkin; im.px.assign(size_t(im.w) * size_t(im.h) * 4, 190); const auto p = tex::encodeDds(im, false, 104); d.resize(kPic + p.size() + 40); memcpy(&d[kPic], p.data(), p.size()); for (size_t i = 0; i < 40; i++) d[kPic + p.size() + i] = uint8_t(i + 1); } for (size_t i = 0; i < (textures ? kPic : d.size()); i++) d[i] = uint8_t(i * 7 + 3); for (int i = 0; i < 16; i++) d[size_t(textures ? 21 : 333) + size_t(i)] = uint8_t(i == 2 ? 0 : 0x90 + i); return d; }
static std::string lastFound; static bool findFile(void*, const char** path, void*, void*) { lastFound = *path; const std::string& p = lastFound; return strlen(*path) + 1 == *(uint16_t*)(path + 1) && (p == "CHARS\\MISC\\ITEMS\\LWSM\\M104_DX11.GSC" || p == "CHARS\\MISC\\ITEMS\\LWSM\\M104_DX11.NXG_TEXTURES" || p == "chars/misc/items/lwsm/m104_dx11.nxg_textures" || p == "ICONS\\LWSM\\I_DX11.TEX" || p == "ICONS\\APPLE_DX11.TEX" || p == "CHARS\\SUPER_CHARACTER\\SURVIVAL\\LWSM\\M130_DX11.GSC" || p == "CHARS\\SUPER_CHARACTER\\SURVIVAL\\LWSM\\M130_DX11.NXG_TEXTURES" || p == "icons\\LWSM\\ROW_DX11.TSH"); }
struct FileEntry { void* archive; int64_t first, now; int size; }; struct Archived { uint8_t b[0x18] = {}; const char* name; uint8_t c[0x110] = {}; FileEntry* entry; void* packed = nullptr; }; static_assert(offsetof(Archived, name) == 0x18 && offsetof(Archived, entry) == 0x130 && offsetof(Archived, packed) == 0x138);
static const std::vector<uint8_t>& iconSheet() { static const std::vector<uint8_t> d = [] { tex::Image im; im.w = im.h = 256; im.px.assign(256 * 256 * 4, 0); auto p = tex::encodeCutout(im); p.insert(p.begin(), 200, uint8_t(3)); return p; }(); return d; }
static int64_t readFile(Archived* f, uint8_t* to, uintptr_t most) { static const std::vector<uint8_t> shape = stored(false), skin = stored(true); const auto& d = strstr(f->name, ".TSH") ? iconSheet() : strstr(f->name, "_DX11.TEX") ? empty() : strstr(f->name, "TEX") || strstr(f->name, "tex") ? skin : shape; const int64_t n = std::min(int64_t(most), f->entry->first + int64_t(d.size()) - f->entry->now); if (n > 0) memcpy(to, &d[size_t(f->entry->now - f->entry->first)], size_t(n)); f->entry->now += n; return n; }
// What the game has in memory once it has loaded this file, `piece` bytes at a time.
static std::vector<uint8_t> load(const std::string& path, size_t piece) {
    struct { const char* p; uint16_t n, room; } name{path.c_str(), uint16_t(path.size() + 1), uint16_t(path.size() + 1)}; uint64_t a[4], b; std::vector<uint8_t> d, part(piece); if (!at<bool (*)(void*, void*, void*, void*)>(0x1A2940)(nullptr, &name, a, &b)) return d;
    FileEntry e{nullptr, 5000, 5000, int(path.find(".TSH") != path.npos ? iconSheet().size() : path.find("_DX11.TEX") != path.npos ? empty().size() : stored(path.find("TEX") != path.npos || path.find("tex") != path.npos).size())}; Archived f; f.name = path.c_str(); f.entry = &e; for (int64_t n; (n = at<int64_t (*)(Archived*, uint8_t*, uintptr_t)>(0x1AE900)(&f, part.data(), piece)) > 0;) d.insert(d.end(), part.begin(), part.begin() + n); return d;
}

static bool moreItems;
// Quests. They ask whether the player has something, someone who wants a thing looks for it, and a quest may take it. A candle does for a torch.
static struct { void* a; uint8_t* next; uint32_t pad; uint32_t hash; } torches = {nullptr, nullptr, 0, 'T'}; static uint32_t hashOf(const char* n, uint32_t) { return uint8_t(n[0]); } static void* setOf(void*, const uint32_t* h) { return *h == 'C' ? &torches : nullptr; }
static ItemType* byHash(void*, const uint32_t* h) { for (auto& t : types) if (uint8_t(t.b[0x10]) == *h && (*h == 'T' || *h == 'L')) return &t; return nullptr; }
static uint8_t ownsIt(List* l, ItemType* t, uintptr_t) { auto it = l->find(t->b + 0x10); return it != l->end() && it->second.state >= 2; }
static uint8_t wants(uint8_t*, uint8_t*) { return have("Torch") >= 2; } static uintptr_t takesIt(List* l, ItemType* t, uintptr_t, uintptr_t) { auto it = l->find(t->b + 0x10); if (it == l->end() || it->second.state < 2) return 0; l->erase(it); return 1; }
// Something that needs a lamp, and uses it up. What it needs is a list: next one at 0x18, a number for the item at 0x48.
static uint8_t need[0x60]; static uint8_t* needOf(uint8_t*, const uint32_t* what) { return *what == 'i' ? need : nullptr; }
static uintptr_t needs(uint8_t*, uint8_t*, uint8_t*, int* state, uint8_t* ask) { *state = 1; auto it = owned.find("Lamp"); if (it == owned.end() || it->second.state < 2) return 0; owned.erase(it); *state = 0; *ask = 0; return 0; }
static void buildItems() {
    std::vector<std::string> all = {"Apple", "Sword", "Hat", "ModelCannon", "LWSM_like_001"}; if (moreItems) for (const char* n : {"Lamp", "Torch", "Grenade", "Candle"}) all.insert(all.begin(), n); for (int i = 1; i <= 60; i++) { char n[32]; snprintf(n, sizeof n, "LWSM_place_%03d", i); all.push_back(n); }
    for (auto& name : all) { const char* n = name.c_str(); ItemType t{}; in<char*>(&t, 0x428) = _strdup("LWSM\\M100"); in<char*>(&t, 0x430) = _strdup("item"); char *rows = (char*)calloc(1, 0x90), *f = _strdup((std::string("Icons/") + n).c_str()); memcpy(rows, &f, 8); in<char*>(&t, 0x440) = rows; in<int>(&t, 0x46C) = 8; in<int>(&t, 0x1F0) = 0x3B; memset(t.b + 0x460, 255, 10);
        if (name == "Sword") { static uint16_t tags[3] = {7, 0xFFFF, 9}; static int table[10] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10}; static char* other = _strdup("Blade"); in<void*>(&t, 0x200) = tags; t.b[0x208 + 1] = 5; t.b[0x216 + 1] = 7; in<void*>(&t, 0x450) = table; t.b[0x460] = 1; t.b[0x461] = 0; t.b[0x462] = char(0x81); in<void*>(&t, 0x438) = &other; in<int>(&t, 0x46C) = 8 | 1; in<int>(&t, 0x70) = 77; in<float>(&t, 0x88) = 2.5f; in<int>(&t, 0xA4) = 5; in<int>(&t, 0x1F0) = 6; in<int>(&t, 0x23C) = 0x70008; t.b[0x244] = 9; } strcpy(t.b + 0x10, n); int id = 100 + int(types.size()), v = -1; memcpy(t.b + 0x448, &id, 4); memcpy(t.b + 0x47C, &v, 4); types.push_back(t); }
    owned["Apple"] = {"Apple", 2}; owned["LWSM_place_005"] = {"LWSM_place_005", 2}; people["LWSM_kai"] = {"LWSM_kai", 1};  // a sword that isn't the player's any more, and someone who was seen but not bought
    const std::initializer_list<int> frame = {0x48, 0x8B, 0xC4, 0x55, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0x68, 0xA1}, back = {0x41, 0x5F, 0x41, 0x5E, 0x41, 0x5D, 0x41, 0x5C, 0x5D};
    plant(0xA22FE0, {0x48, 0x8B, 0xC4, 0x55, 0x48, 0x8D, 0x68, 0xA1, 0x48, 0x81, 0xEC, 0x90, 0x00, 0x00, 0x00}, {0x48, 0x81, 0xC4, 0x90, 0x00, 0x00, 0x00, 0x5D}, (void*)update);
    plant(0xB7EF49, frame, back, (void*)takeOut); plant(0x1390840, frame, back, (void*)loot); const uint8_t start[9] = {0x48, 0x85, 0xC9, 0x0F, 0x84, 0x8C, 3, 0, 0}; memcpy(image + 0xB7EF40, start, 9); image[0xB7F2D5] = 0xC3;
    plant(0x1A2940, {0x4C, 0x89, 0x4C, 0x24, 0x20, 0x4C, 0x89, 0x44, 0x24, 0x18, 0x53, 0x55, 0x56, 0x41, 0x54}, {0x41, 0x5C, 0x5E, 0x5D, 0x5B}, (void*)findFile);
    plant(0x1AE900, {0x40, 0x55, 0x56, 0x57, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x40, 0x48, 0xC7, 0x44, 0x24, 0x28, 0xFE, 0xFF, 0xFF, 0xFF}, {0x48, 0x83, 0xC4, 0x40, 0x41, 0x5F, 0x41, 0x5E, 0x5F, 0x5E, 0x5D}, (void*)readFile);
    plant(0x52A5F0, {0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x70}, {0x48, 0x83, 0xC4, 0x70, 0x5F}, (void*)findIcon); plant(0x52A3F0, {0x40, 0x53, 0x56, 0x57, 0x48, 0x83, 0xEC, 0x70, 0x49, 0x8B, 0xF0, 0x48, 0x8B, 0xFA, 0x48, 0x8B, 0xD9}, {0x48, 0x83, 0xC4, 0x70, 0x5F, 0x5E, 0x5B}, (void*)findSprite);
    const std::pair<uint32_t, void*> rest[] = {{0x522300, (void*)findType}, {0x6958E0, (void*)find}, {0x6A74D0, (void*)state}, {0x6A7F80, (void*)coming}, {0x138F9B0, (void*)collect}, {0x6F5010, (void*)forget}, {0x1391D60, (void*)erase}, {0x0B0170, (void*)setText}, {0x1392200, (void*)notNew},
        {0x696870, (void*)carried}, {0x6A1BD0, (void*)away}, {0x6E68D0, (void*)finish}, {0xD34350, (void*)partsOf}, {0xA08DC0, (void*)kindOf}, {0x75D350, (void*)copyType}, {0x789070, (void*)clearFound}, {0x1153D0, (void*)heap}, {0x109230, (void*)heapOf}, {0x12C390, (void*)take}, {0x0F79E0, (void*)give},
        {0xD2D750, (void*)placeOf}, {0xCF2800, (void*)newPlan}, {0xD5EEE0, (void*)setPlan}, {0x0EA580, (void*)options}, {0xD2A850, (void*)preparePlan}, {0xEE33E0, (void*)emptyList}, {0xD134A0, (void*)makeThing}, {0xD20830, (void*)showLayer}, {0xD2F1E0, (void*)layersOf}, {0xD1B030, (void*)takeThing}, {0xCE8310, (void*)setTint}};
    for (auto& r : rest) plant(r.first, {}, {}, r.second);
    plant(0x138F790, {0x48, 0x8B, 0xC4, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x50}, {0x48, 0x83, 0xC4, 0x50, 0x41, 0x5F, 0x41, 0x5E, 0x41, 0x5D, 0x41, 0x5C, 0x5F}, (void*)makeRecords);
    auto put = [](void* to, void* p) { memcpy(to, &p, 8); }; static uint8_t list[0x200]; static Block* both[2] = {&extra, &block}; extra = {1000, 0, types.data(), 1}; block = {0, 0, types.data(), int(types.size())}; put(list + 0xB0, both); list[0xBC] = 2; put(image + 0x2AA0880, list); image[0x2AAF1D4] = 20; put(image + 0x2AA1B48, &owned); put(image + 0x2AADE80, &people);
    static void* ways[0x600 / 8]; ways[0x590 / 8] = image + 0x6A25E0; plant(0x6A25E0, {}, {}, (void*)characterOf);
    put(controls, ways); put(controls + 0x20, who); put(pad + 0xD0, controls); put(pads + 0xA8, pad); put(image + 0x2A98D38, pads); put(image + 0x2ACF3B8, other); put(other + 0x138, who); put(who + 0x80, body); put(who + 0x780, bag); dress();
}
static void (*passing)(float);  // what else happens as time passes
static bool step() { moved = 0; tellNews(owned); if (passing) passing(.25f); at<void (*)(float)>(0xA22FE0)(.25f); return moved == .25f; }
static void pick(const char* n) { at<uintptr_t (*)(void*, void*, uintptr_t)>(0xB7EF40)(who, typeNamed(n), 0); }
static std::string open() { ItemType* t = at<ItemType* (*)(void*)>(0x1390840)(&owned); return t ? t->b + 0x10 : ""; }
static std::string inHand() { for (Held* h = first; h; memcpy(&h, h->b + 8, 8)) if (h->b[0x94] == 3) return h->type->b + 0x10; return ""; }
}  // namespace fake
