// Puts the mod's functions in front of the game's. Each of the game's functions starts with at least 14 bytes that work anywhere.
// They move to a copy, and a jump takes their place. If any of them isn't what it should be, nothing is touched.
#pragma once
#include "ingame.h"
#include <tlhelp32.h>
#include <vector>

namespace patch {
struct Hook { uint32_t at; std::vector<uint8_t> start; void* mine; void** original; };
inline uint8_t* gameBase(bool* test = nullptr) {
    HMODULE exe = GetModuleHandleW(nullptr); void* image = (void*)GetProcAddress(exe, "SurvivalTestImage");  // only tests/fake_game.cpp has one
    if (test) *test = image != nullptr;
    return image ? *(uint8_t**)image : (uint8_t*)exe;
}
inline bool same(const uint8_t* at, const uint8_t* bytes, size_t n) { uint8_t have[32]; SIZE_T got = 0; return n <= sizeof have && ReadProcessMemory(GetCurrentProcess(), at, have, n, &got) && got == n && !memcmp(have, bytes, n); }
inline void write(uint8_t* site, const uint8_t* bytes, int n) {
    // Stop the other threads so none of them runs a half-written instruction.
    std::vector<HANDLE> stopped;
    for (int attempt = 0; attempt < 50; attempt++) {
        bool inside = false;
        stopped.clear();
        stopped.reserve(1024);
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        std::vector<DWORD> ids;
        THREADENTRY32 te{}; te.dwSize = sizeof te;
        for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te))
            if (te.th32OwnerProcessID == GetCurrentProcessId() && te.th32ThreadID != GetCurrentThreadId()) ids.push_back(te.th32ThreadID);
        CloseHandle(snap);
        if (ids.size() > stopped.capacity()) stopped.reserve(ids.size());
        // No memory allocation between here and ResumeThread: a stopped thread may hold the heap lock.
        for (DWORD id : ids) {
            HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, id);
            if (!h) continue;
            if (SuspendThread(h) == (DWORD)-1) { CloseHandle(h); continue; }
            stopped.push_back(h);
            CONTEXT c; c.ContextFlags = CONTEXT_CONTROL;
            if (GetThreadContext(h, &c) && c.Rip > (DWORD64)site && c.Rip < (DWORD64)site + n) inside = true;
        }
        if (!inside) {
            DWORD old;
            if (VirtualProtect(site, n, PAGE_EXECUTE_READWRITE, &old)) {
                memcpy(site, bytes, n);
                VirtualProtect(site, n, old, &old);
                FlushInstructionCache(GetCurrentProcess(), site, n);
            }
        }
        for (HANDLE h : stopped) { ResumeThread(h); CloseHandle(h); }
        if (!inside) return;
        Sleep(1);
    }
}
inline bool put(uint8_t* base, const std::vector<Hook>& hooks, const char* what) {
    for (auto& h : hooks) if (!same(base + h.at, h.start.data(), h.start.size())) { logLine("%s: the game's code at %x is different, so this is off", what, h.at); return false; }
    uint8_t* copy = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); if (!copy) return false;
    auto jump = [](uint8_t* at, const void* to) { const uint8_t op[6] = {0xFF, 0x25, 0, 0, 0, 0}; memcpy(at, op, 6); memcpy(at + 6, &to, 8); };
    for (auto& h : hooks) { *h.original = copy; memcpy(copy, h.start.data(), h.start.size()); jump(copy + h.start.size(), base + h.at + h.start.size()); copy += 64; }
    FlushInstructionCache(GetCurrentProcess(), nullptr, 0); size_t in = 0;
    for (auto& h : hooks) { uint8_t code[14]; jump(code, h.mine); write(base + h.at, code, 14); in += same(base + h.at, code, 14); }
    logLine("%s hooks: %zu of %zu in place", what, in, hooks.size()); return in == hooks.size();
}
}  // namespace patch
