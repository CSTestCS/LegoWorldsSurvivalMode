// Puts the mod's functions in front of the game's. Each of the game's functions starts with at least 14 bytes that work anywhere.
// They move to a copy, and a jump takes their place. If any of them isn't what it should be, nothing is touched.
#pragma once
#include "ingame.h"
#include <vector>

namespace patch {
struct Hook { uint32_t at; std::vector<uint8_t> start; void* mine; void** original; };
inline uint8_t* gameBase(bool* test = nullptr) {
    HMODULE exe = GetModuleHandleW(nullptr); void* image = (void*)GetProcAddress(exe, "SurvivalTestImage");  // only tests/fake_game.cpp has one
    if (test) *test = image != nullptr;
    return image ? *(uint8_t**)image : (uint8_t*)exe;
}
inline bool same(const uint8_t* at, const uint8_t* bytes, size_t n) { uint8_t have[32]; SIZE_T got = 0; return n <= sizeof have && ReadProcessMemory(GetCurrentProcess(), at, have, n, &got) && got == n && !memcmp(have, bytes, n); }
inline bool put(uint8_t* base, const std::vector<Hook>& hooks, const char* what) {
    for (auto& h : hooks) if (!same(base + h.at, h.start.data(), h.start.size())) { logLine("%s: the game's code at %x is different, so this is off", what, h.at); return false; }
    uint8_t* copy = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); if (!copy) return false;
    auto jump = [](uint8_t* at, const void* to) { const uint8_t op[6] = {0xFF, 0x25, 0, 0, 0, 0}; memcpy(at, op, 6); memcpy(at + 6, &to, 8); };
    for (auto& h : hooks) { *h.original = copy; memcpy(copy, h.start.data(), h.start.size()); jump(copy + h.start.size(), base + h.at + h.start.size()); copy += 64; }
    FlushInstructionCache(GetCurrentProcess(), nullptr, 0); size_t in = 0;
    for (auto& h : hooks) { DWORD old; uint8_t* at = base + h.at; if (!VirtualProtect(at, 14, PAGE_EXECUTE_READWRITE, &old)) break; jump(at, h.mine); VirtualProtect(at, 14, old, &old); FlushInstructionCache(GetCurrentProcess(), at, 14); in++; }
    logLine("%s hooks: %zu of %zu in place", what, in, hooks.size()); return in == hooks.size();
}
}  // namespace patch
