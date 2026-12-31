// A stand-in for the game's terrain: columns of cells, changed by functions that start with the same bytes, sit at the same
// places and hand work to each other and to a second thread the way the game's do.
#pragma once
#include <windows.h>
#include <atomic>
#include <cstring>
#include <thread>
#include <vector>

extern "C" __declspec(dllexport) uint8_t* SurvivalTestImage; uint8_t* SurvivalTestImage;
namespace fake {
enum { AIR, STONE, GRASS, LAVA, ODD, TYPES }; enum { SPHERE = 1, UNDO = 0x26 };
static uint8_t* image; static uint8_t *world, *session; static char table[TYPES * 0xD8];
struct Column { uint64_t* runs; uint16_t size, count; uint32_t pad; uint64_t room[64]; };
struct Write { Column* column; int base, height; uint8_t type; int x = -1, z = 0; };  // x, z: where the column is, in cells from where the change starts
typedef std::vector<Write> Palette;
struct Item { uint8_t bytes[0x500]; Palette palette; }; struct Job { uint8_t bytes[0x298]; Palette palette; };
static std::atomic<Job*> waiting{nullptr}; static std::atomic<bool> stop; static std::thread worker;

static std::vector<uint8_t> cells(const Column& c) { std::vector<uint8_t> v(4096); int top = 0xFFF; for (int i = 0; i < c.count; i++) { int base = int(c.runs[i] >> 34 & 0xFFF); for (int y = base; y <= top; y++) v[size_t(y)] = uint8_t(c.runs[i] >> 50); top = base - 1; } return v; }
static void store(Column& c, const std::vector<uint8_t>& v) { c.runs = c.room; c.count = 0; for (int y = 0xFFF; y >= 0; y--) if (!y || v[size_t(y - 1)] != v[size_t(y)]) c.room[c.count++] = uint64_t(y) << 34 | uint64_t(v[size_t(y)]) << 50; }
static int write(Column* c, void*, void*, const uint8_t* span, int, uint8_t, uint8_t) { uint16_t y, h; memcpy(&y, span, 2); memcpy(&h, span + 2, 2); auto v = cells(*c); int n = 0; for (int i = y; i < y + h; i++) if (v[size_t(i)] != span[9]) { v[size_t(i)] = span[9]; n++; } store(*c, v); return n; }
template <class F> static F at(uint32_t rva) { return (F)(image + rva); }
// The world is made of squares of 32 by 32 columns, and every square knows which one it is. Changes start from 0: their list has whole places.
static int origin[3];  // where in the world the next change is, in cells
static uintptr_t perform(Palette* p, uint8_t*, void*) { for (auto& w : *p) { uint8_t square[0x100] = {}, whole[0x80] = {}; if (w.x >= 0) { int x = origin[0] + w.x, z = origin[2] + w.z; const uint16_t at[2] = {uint16_t(x >> 5), uint16_t(z >> 5)}; memcpy(whole + 0x58, at, 4); { void* of = whole; memcpy(square + 0xA0, &of, 8); } square[0x21] = square[0x22] = 32; const uint8_t* first = (uint8_t*)w.column - ((x & 31) * 32 + (z & 31)) * 16; memcpy(square + 0x68, &first, 8); } uint8_t span[0x20] = {}; uint16_t y = uint16_t(w.base), h = uint16_t(w.height); memcpy(span, &y, 2); memcpy(span + 2, &h, 2); span[9] = w.type; at<decltype(&write)>(0x11008C0)(w.column, nullptr, w.x >= 0 ? square : nullptr, span, 0, 0, 0); } return 0; }
static void* makeJob(Job* j, Palette* p, uint8_t* params) { memcpy(j->bytes + 0x48, params, 0x1B0); j->palette = *p; return j; }
static uintptr_t queued(void*, Item* i) { Job* j = new Job{}; at<void* (*)(Job*, Palette*, uint8_t*)>(0x11F9310)(j, &i->palette, i->bytes + 0x190); waiting = j; while (waiting) Sleep(1); delete j; return 0; }
static uint32_t nextId = 7; static Palette* wanted;
static uintptr_t add(void*, uint8_t*, Item** out, uint8_t) { Item* i = new Item{}; i->palette = *wanted; { void* on = nextId % 2 ? world + 0xA8 : world + 0x870; memcpy(i->bytes + 0x198, &on, 8); } memcpy(i->bytes + 0x348, &nextId, 4); nextId++; *out = i; return 0; }
typedef uintptr_t (*AddFn)(void*, uint8_t*, Item**, uint8_t); static Item* lastItem;
static uintptr_t wrap(void* q, uint8_t* change) { return at<AddFn>(0x1165AC0)(q, change, &lastItem, 1); }

// The real first bytes, then code that takes them back and goes on to the stand-in.
static void plant(uint32_t rva, std::initializer_list<int> first, std::initializer_list<int> undo, void* to) {
    uint8_t* p = image + rva; for (int b : first) *p++ = uint8_t(b); for (int b : undo) *p++ = uint8_t(b); const uint8_t j[6] = {0xFF, 0x25, 0, 0, 0, 0}; memcpy(p, j, 6); memcpy(p + 6, &to, 8);
}
// Calls a function from inside another one, so that the return address is there.
static void* from(uint32_t caller, uint32_t target) {
    uint8_t* p = image + caller + 0x40; const uint8_t c[] = {0x48, 0x83, 0xEC, 0x28, 0xFF, 0x15, 2, 0, 0, 0, 0xEB, 8}, e[] = {0x48, 0x83, 0xC4, 0x28, 0xC3}; void* t = image + target; memcpy(p, c, 12); memcpy(p + 12, &t, 8); memcpy(p + 20, e, 5); return p;
}
static void build() {
    image = (uint8_t*)VirtualAlloc(nullptr, 0x33E0000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); SurvivalTestImage = image; { const uint8_t each[] = {0xF6, 0x43, 0x18, 0x01, 0x74, 0x1E, 0x4D, 0x85, 0xFF, 0x0F, 0x84, 0x97, 0, 0, 0}; memcpy(image + 0xFF250, each, sizeof each); }
    plant(0x11008C0, {0x4C, 0x89, 0x44, 0x24, 0x18, 0x48, 0x89, 0x54, 0x24, 0x10, 0x48, 0x89, 0x4C, 0x24, 0x08}, {}, (void*)write);
    plant(0x10EA2A0, {0x48, 0x8B, 0xC4, 0x55, 0x48, 0x8D, 0x68, 0xA1, 0x48, 0x81, 0xEC, 0xD0, 0, 0, 0}, {0x48, 0x81, 0xC4, 0xD0, 0, 0, 0, 0x5D}, (void*)perform);
    for (uint32_t rva : {0x1165AC0, 0x1161D10}) plant(rva, {0x48, 0x8B, 0xC4, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x40}, {0x48, 0x83, 0xC4, 0x40, 0x41, 0x5F, 0x41, 0x5E, 0x41, 0x5D, 0x41, 0x5C, 0x5F}, rva == 0x1165AC0 ? (void*)add : (void*)queued);
    plant(0x1165DD0, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x41, 0xB1, 0x01, 0x48, 0xC7, 0x44, 0x24, 0x40, 0, 0, 0, 0}, {0x48, 0x83, 0xC4, 0x20, 0x5B}, (void*)wrap);
    plant(0x11F9310, {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x48, 0x08, 0x56, 0x57, 0x41, 0x54, 0x41, 0x56, 0x41, 0x57}, {0x41, 0x5F, 0x41, 0x5E, 0x41, 0x5C, 0x5F, 0x5E}, (void*)makeJob);
    // The one place where the game shows a picture, as a function of its own: show(chain).
    const uint8_t shows[] = {0x48, 0x83, 0xEC, 0x28, 0xEB, 4, 0xCC, 0xCC, 0xCC, 0xCC, 0x33, 0xD2, 0x48, 0x8B, 0x01, 0x45, 0x33, 0xC0, 0xFF, 0x50, 0x40, 0x48, 0x83, 0xC4, 0x28, 0xC3}; memcpy(image + 0xA9670, shows, sizeof shows);
    world = (uint8_t*)calloc(1, 0x3000); session = (uint8_t*)calloc(1, 0x6000); *at<uint8_t**>(0x2A99090) = world; { void* g = world + 0x800; memcpy(world + 0x280, &g, 8); *(uint16_t*)(world + 0x800 + 0x1190) = 200; } *at<uint8_t**>(0x2A9FC30) = session; *at<uint32_t*>(0x33AD7A8) = AIR;
    static const char* names[TYPES] = {"CELLTYPE_MATERIAL_Air", "CELLTYPE_MATERIAL_Stone", "CELLTYPE_MATERIAL_Grass_Plains", "CELLTYPE_MATERIAL_Lava", "CELLTYPE_MATERIAL_Qwerty"};
    for (int i = 0; i < TYPES; i++) memcpy(table + i * 0xD8 + 0x28, &names[i], 8);
    void* t = table; memcpy(world + 0x488, &t, 8); *(uint32_t*)(world + 0x494) = TYPES;
    worker = std::thread([] { while (!stop) { if (Job* j = waiting) { at<uintptr_t (*)(Palette*, uint8_t*, void*)>(0x10EA2A0)(&j->palette, j->bytes + 0x48, nullptr); waiting = nullptr; } Sleep(1); } });
}
// One change that goes through the queue. caller 0: a building tool. bare: not through the wrapper.
static void change(uint32_t caller, Palette p, int type = SPHERE, bool bare = false) {
    uint8_t c[0x380] = {}; memcpy(c, &type, 4); wanted = &p; lastItem = nullptr; uint32_t entry = bare ? 0x1165AC0 : 0x1165DD0; void* fn = caller ? from(caller, entry) : image + entry;
    if (bare) ((AddFn)fn)(nullptr, c, &lastItem, 1); else ((uintptr_t(*)(void*, uint8_t*))fn)(nullptr, c);
    at<uintptr_t (*)(void*, Item*)>(0x1161D10)(nullptr, lastItem); delete lastItem;
}
static uint8_t* ground() { return world + 0x800; }
static void remote(Palette p) { Item* i = new Item{}; i->palette = p; i->bytes[0x368] = 2; { void* on = world + 0xA8; memcpy(i->bytes + 0x198, &on, 8); } at<uintptr_t (*)(void*, Item*)>(0x1161D10)(nullptr, i); delete i; }
static void direct(uint32_t caller, Palette p, bool preview = false) { static uint8_t params[0x200]; void* on = preview ? params : ground() + 0x70; memcpy(params + 8, &on, 8); auto fn = (uintptr_t(*)(Palette*, uint8_t*, void*))(caller ? from(caller, 0x10EA2A0) : image + 0x10EA2A0); fn(&p, params, nullptr); }
static HRESULT show(void* chain) { return at<HRESULT (*)(void*)>(0xA9670)(chain); }
static void end() { stop = true; worker.join(); }
}  // namespace fake
