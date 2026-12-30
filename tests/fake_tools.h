// A stand-in for the game's building tools, its take-off check and the owners of health, where the game has them.
#pragma once
#include "fake_items.h"

namespace fake {
struct Tool { uint8_t b[0x900]; int& doing() { return *(int*)(b + 0x838); } };
static uint8_t manager[0x8500], elsewhere[0x100]; static Tool lifter, builder, things, copier; static int acts, putDowns, pickUps, flights; static bool room = true, firstWorld = false, loadingWorld = false;
static void* managerOf(uint8_t* part) { return part == who + 0x378 ? manager : nullptr; }
static void (*meanwhile)();  // what else the game does while a tool is at work
static uint8_t act(Tool*, int, uint8_t) { acts++; if (meanwhile) meanwhile(); return 1; }
static uintptr_t place(Tool*, uint8_t* answer, uintptr_t, uintptr_t) { if (room) { putDowns++; answer[0] = 1; } return 1; }
static uint8_t removeThing(Tool*, void*, void*, uintptr_t) { pickUps++; return 1; }
static uintptr_t takeOff(void*, void*) { flights++; return 1; }
static uint8_t yes(void*) { return 1; }
static uint8_t isLoading(uint8_t* w) { return w == world + 0x800 && loadingWorld; }
static uint8_t isFirst(uint8_t* w) { return w == world + 0x800 + 0x1178 && firstWorld; }
static void* itself(void* owner) { return owner; }
static void* ownersCharacter(uint8_t* owner) { void* c; memcpy(&c, owner + 0x20, 8); return c; }
struct Owner { void** table; uint8_t b[0x18]; void* character; }; static Owner mine, theirs;

static void buildTools() {
    const std::initializer_list<int> back = {0x41, 0x5F, 0x41, 0x5E, 0x41, 0x5D, 0x41, 0x5C, 0x5D};
    plant(0x1009E10, {}, {}, (void*)isLoading); plant(0xFF94F0, {}, {}, (void*)isFirst); plant(0xFFFE10, {}, {}, (void*)managerOf); plant(0x5A81A0, {}, {}, (void*)itself); plant(0x6A2600, {}, {}, (void*)ownersCharacter);
    plant(0x10DD120, {0x48, 0x8B, 0xC4, 0x55, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0x68, 0xB8}, back, (void*)act);
    plant(0x10B8730, {0x48, 0x8B, 0xC4, 0x55, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0xA8, 0xD8, 0xFE, 0xFF, 0xFF}, back, (void*)place);
    plant(0x10B6270, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18}, {}, (void*)removeThing);
    plant(0x139B2B0, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x01, 0x48, 0x8B, 0xDA, 0xFF, 0x90, 0x70, 0x01, 0x00, 0x00}, {0x48, 0x83, 0xC4, 0x20, 0x5B}, (void*)takeOff);
    static void* table[4]; void* t = image + 0x10; (void)table; memcpy(who + 0x378, &t, 8);
    static void** owners = (void**)(image + 0x20000); owners[0x590 / 8] = image + 0x6A2600; mine = {owners, {}, who}; theirs = {owners, {}, other};
    auto put = [](size_t at, Tool* p) { memcpy(manager + at, &p, 8); }; put(0x8348, &lifter); put(0x8390, &builder); put(0x83A8, &things); put(0x83D8, &copier); *(int*)(manager + 0x120) = -1;
}
static void takeOutTool(int kind) { *(int*)(manager + 0x120) = kind; }
static bool use(Tool& t, int what = 0, bool hold = false) { return at<uint8_t (*)(Tool*, int, uint8_t)>(0x10DD120)(&t, what, hold); }
static bool putDown(Tool& t) { uint8_t answer[8] = {0, 0, 1}; at<uintptr_t (*)(Tool*, uint8_t*, uintptr_t, uintptr_t)>(0x10B8730)(&t, answer, 0, 0); return answer[0]; }
static bool pickUp(Tool& t) { return at<uint8_t (*)(Tool*, void*, void*, uintptr_t)>(0x10B6270)(&t, who, elsewhere, 0); }
static bool flies(void* c) { static void* table[0x200 / 8]; table[0x170 / 8] = (void*)yes; static void** system = table; return at<uintptr_t (*)(void*, void*)>(0x139B2B0)(&system, c) != 0; }
}  // namespace fake
