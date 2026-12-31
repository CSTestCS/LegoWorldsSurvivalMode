// Notices when the game crashes: writes down where, and when it happened while the game was starting, lets the mod do less
// next time so the game starts again. Everything stays in the SurvivalMode folder: crash.txt, starting.txt and careful.txt.
#pragma once
#include <windows.h>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cwchar>
#include <filesystem>
#include <iterator>
#include <string>
#include "rules.h"

namespace crash {
enum Care { FULL, NO_BENDING, NOTHING };  // how much the mod leaves out. NOTHING also sets aside the models and characters made with the app
inline const char* const kCare[] = {"everything is on", "armor isn't shown on characters and the game's backpack isn't used", "Survival Mode and everything made with the app are off"};

struct State { wchar_t file[MAX_PATH + 32] = L"", starting[MAX_PATH + 32] = L""; std::atomic<int> count{0}; std::atomic<uintptr_t> seen[24] = {}; std::atomic<bool> startOver{false}; std::atomic<ULONGLONG> hit{0}; HANDLE hold = INVALID_HANDLE_VALUE; DWORD busy = TLS_OUT_OF_INDEXES; std::atomic<bool> full{false}; std::atomic<uintptr_t> mayFail{0}, instead{0}; };
inline State& state() { static State s; return s; }

// Only Windows' own calls and memory on the stack, because anything else may be what just broke.
struct Text {
    char b[4096]; int n = 0;
    void add(const char* f, ...) { va_list a; va_start(a, f); int k = vsnprintf(b + n, sizeof b - size_t(n), f, a); va_end(a); if (k > 0) n = std::min(int(sizeof b) - 1, n + k); }
    void place(uintptr_t at) {  // file name and distance from its start, never a folder
        HMODULE m = nullptr; wchar_t p[MAX_PATH] = L""; if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)at, &m) || !m) { add("%llx", (unsigned long long)at); return; }
        GetModuleFileNameW(m, p, MAX_PATH - 1); const wchar_t* s = wcsrchr(p, L'\\'); char name[200] = ""; WideCharToMultiByte(CP_UTF8, 0, s ? s + 1 : p, -1, name, sizeof name - 1, nullptr, nullptr); add("%s+%llx", name, (unsigned long long)(at - (uintptr_t)m));
    }
    void save(const wchar_t* file) const { HANDLE h = CreateFileW(file, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr); if (h == INVALID_HANDLE_VALUE) return; DWORD w; WriteFile(h, b, DWORD(n), &w, nullptr); CloseHandle(h); }
};
// A thread has used up its stack, mostly because functions keep calling each other. Next to nothing is left to work with, so
// nothing big is put on it, and the places it was called from are read straight from the stack.
inline LONG outOfStack(EXCEPTION_POINTERS* e) {
    State& s = state(); if (s.full.exchange(true)) return EXCEPTION_CONTINUE_SEARCH;
    static Text t; s.hit = GetTickCount64(); t.add("out of stack at "); t.place((uintptr_t)e->ExceptionRecord->ExceptionAddress); t.add("\r\n  on the stack");
    const uintptr_t* at = (const uintptr_t*)e->ContextRecord->Rsp; const uintptr_t* top = (const uintptr_t*)((NT_TIB*)NtCurrentTeb())->StackBase; int found = 0;
    for (int i = 0; i < 6000 && at + i < top && found < 48; i++) { HMODULE m = nullptr; if (at[i] < 0x10000 || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)at[i], &m) || !m) continue; found++; t.add(" "); t.place(at[i]); }
    t.add("\r\n"); t.save(s.file); return EXCEPTION_CONTINUE_SEARCH;
}
inline void keepRoom() { ULONG n = 0x10000; SetThreadStackGuarantee(&n); }  // for this thread, so that the above can run
// One place in the mod's own code that may find nothing where it looks, and where to go on then.
inline void expect(uintptr_t at, uintptr_t instead) { state().instead = instead; state().mayFail = at; }
inline LONG CALLBACK onException(EXCEPTION_POINTERS* e) {
    if (const uintptr_t at = state().mayFail; at && e->ContextRecord->Rip == at) { e->ContextRecord->Rip = state().instead; return EXCEPTION_CONTINUE_EXECUTION; }
    if (e->ExceptionRecord->ExceptionCode == EXCEPTION_STACK_OVERFLOW) return outOfStack(e);
    const DWORD code = e->ExceptionRecord->ExceptionCode; const uintptr_t at = (uintptr_t)e->ExceptionRecord->ExceptionAddress;
    if (code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_ILLEGAL_INSTRUCTION && code != EXCEPTION_INT_DIVIDE_BY_ZERO && code != EXCEPTION_PRIV_INSTRUCTION && code != EXCEPTION_IN_PAGE_ERROR) return EXCEPTION_CONTINUE_SEARCH;
    State& s = state(); if (TlsGetValue(s.busy)) return EXCEPTION_CONTINUE_SEARCH; for (auto& x : s.seen) if (x == at) return EXCEPTION_CONTINUE_SEARCH;
    const int n = s.count++; if (n >= int(std::size(s.seen))) return EXCEPTION_CONTINUE_SEARCH;
    s.seen[n] = at; s.hit = GetTickCount64(); TlsSetValue(s.busy, &s);
    Text t; SYSTEMTIME c; GetLocalTime(&c); t.add("%02d:%02d:%02d error %08lX at ", c.wHour, c.wMinute, c.wSecond, code); t.place(at);
    if (e->ExceptionRecord->NumberParameters >= 2) t.add(e->ExceptionRecord->ExceptionInformation[0] == 8 ? ", running %llx" : e->ExceptionRecord->ExceptionInformation[0] ? ", writing %llx" : ", reading %llx", (unsigned long long)e->ExceptionRecord->ExceptionInformation[1]);
    const CONTEXT& r = *e->ContextRecord; t.add("\r\n  rax %llx rbx %llx rcx %llx rdx %llx rsi %llx rdi %llx r8 %llx r9 %llx\r\n  called from", r.Rax, r.Rbx, r.Rcx, r.Rdx, r.Rsi, r.Rdi, r.R8, r.R9);
    CONTEXT w = r; if (!w.Rip) { SIZE_T got = 0; DWORD64 back = 0; if (ReadProcessMemory(GetCurrentProcess(), (void*)w.Rsp, &back, 8, &got) && got == 8) { w.Rip = back; w.Rsp += 8; t.add(" "); t.place(w.Rip); } }
    for (int i = 0; i < 24 && w.Rip; i++) {
        DWORD64 base = 0; RUNTIME_FUNCTION* f = RtlLookupFunctionEntry(w.Rip, &base, nullptr);
        if (f) { void* d = nullptr; DWORD64 frame = 0; RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, w.Rip, f, &w, &d, &frame, nullptr); }
        else { DWORD64 back = 0; SIZE_T got = 0; if (!ReadProcessMemory(GetCurrentProcess(), (void*)w.Rsp, &back, 8, &got) || got != 8) break; w.Rip = back; w.Rsp += 8; }
        if (!w.Rip) break;
        t.add(" "); t.place(w.Rip);
    }
    t.add("\r\n"); t.save(s.file); TlsSetValue(s.busy, nullptr); return EXCEPTION_CONTINUE_SEARCH;
}
inline int careIn(const std::filesystem::path& dir) { return std::clamp(atoi(sm::readFile(dir / L"careful.txt").c_str()), 0, int(NOTHING)); }

// At the very start. Returns how careful to be.
inline int begin(const std::filesystem::path& dir) {
    HMODULE stay; GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCWSTR)&onException, &stay);  // the game may close a library it only wanted to look at
    keepRoom(); std::error_code ec; State& s = state(); s.busy = TlsAlloc(); wcsncpy(s.file, (dir / L"crash.txt").c_str(), MAX_PATH + 31); wcsncpy(s.starting, (dir / L"starting.txt").c_str(), MAX_PATH + 31);
    // The file stays open while the game starts, so a second copy of the game can tell this one is still there.
    int care = careIn(dir); const bool there = std::filesystem::exists(dir / L"starting.txt", ec);
    s.hold = CreateFileW((dir / L"starting.txt").c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (s.hold == INVALID_HANDLE_VALUE) { *s.starting = 0; AddVectoredExceptionHandler(0, onException); return care; }
    const char note[] = "The game is starting. This file goes away once it runs.\r\n"; DWORD w; WriteFile(s.hold, note, sizeof note - 1, &w, nullptr);
    if (there) { care = std::min(care + 1, int(NOTHING)); sm::writeFile(dir / L"careful.txt", std::to_string(care)); }
    for (auto n : {L"log", L"crash"}) { auto now = dir / (std::wstring(n) + L".txt"), was = dir / (std::wstring(n) + L"_before.txt"); std::filesystem::remove(was, ec); std::filesystem::rename(now, was, ec); }
    AddVectoredExceptionHandler(0, onException); return care;
}
inline void started() { State& s = state(); if (*s.starting && !s.startOver.exchange(true)) { CloseHandle(s.hold); DeleteFileW(s.starting); } }  // it runs, or was closed in the normal way
// Once per picture. Some errors are expected and dealt with by the program itself, and then it simply goes on.
inline void alive(double running) {
    State& s = state(); const ULONGLONG hit = s.hit; if (hit && GetTickCount64() - hit > 5000 && s.hit.exchange(0)) { Text t; t.add("  the game went on after that\r\n"); t.save(s.file); }
    if (running > 30) started();
}
inline void closed() { const ULONGLONG hit = state().hit; if (!hit || GetTickCount64() - hit > 5000) started(); }  // after an error the game may still close itself tidily
}  // namespace crash
