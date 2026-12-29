// Keeps the game still while the mod's menu is open, and listens for the key that opens it. Outside the menu every key and
// button goes to the game untouched. What the tools may do is decided in native.cpp, inside the game.
//
// The game may read the mouse and keyboard in several ways, so each of them is covered.
#include "ingame.h"
#include <xinput.h>

namespace input {
static decltype(&GetAsyncKeyState) g_async; static decltype(&GetKeyState) g_key; static decltype(&GetKeyboardState) g_keyboard; static decltype(&GetRawInputBuffer) g_rawBuffer; static decltype(&GetProcAddress) g_proc;
typedef DWORD(WINAPI* XInputFn)(DWORD, XINPUT_STATE*); static XInputFn g_xinput;
static SHORT WINAPI hkAsync(int vk) { const SHORT s = g_async(vk); return g_menuOpen ? 0 : s; }
static SHORT WINAPI hkKey(int vk) { const SHORT s = g_key(vk); return g_menuOpen ? SHORT(s & 1) : s; }
static BOOL WINAPI hkKeyboard(PBYTE k) { const BOOL r = g_keyboard(k); if (r && g_menuOpen) for (int i = 0; i < 256; i++) k[i] &= 1; return r; }
static UINT WINAPI hkRawBuffer(PRAWINPUT d, PUINT n, UINT hs) { const UINT r = g_rawBuffer(d, n, hs); return d && g_menuOpen && r != UINT(-1) ? 0 : r; }
static DWORD WINAPI hkXInput(DWORD i, XINPUT_STATE* s) { const DWORD r = g_xinput(i, s); if (r == ERROR_SUCCESS && s && g_menuOpen) s->Gamepad = {}; return r; }
static decltype(&DispatchMessageA) g_dispatchA; static decltype(&DispatchMessageW) g_dispatchW;
static LRESULT WINAPI hkDispatchA(const MSG* m) { LRESULT r; return m && filterMessage(*m, r) ? r : g_dispatchA(m); }
static LRESULT WINAPI hkDispatchW(const MSG* m) { LRESULT r; return m && filterMessage(*m, r) ? r : g_dispatchW(m); }
static HMODULE g_ours;
static FARPROC WINAPI hkProc(HMODULE m, LPCSTR n) {
    FARPROC p = g_proc(m, n); if (!p) return p;
    if (uintptr_t(n) >= 0x10000 && !strncmp(n, "D3D11Create", 11) && m != g_ours) {  // another program opened Windows' own Direct3D first, and the game got that one
        wchar_t f[MAX_PATH] = L""; GetModuleFileNameW(m, f, MAX_PATH); f[MAX_PATH - 1] = 0; const wchar_t* file = wcsrchr(_wcslwr(f), L'\\');
        if (file && !wcscmp(file, L"\\d3d11.dll")) if (FARPROC ours = g_proc(g_ours, n)) { logLine("the game was about to skip the mod, corrected"); return ours; }
    }
    bool xi = false; if (uintptr_t(n) < 0x10000) xi = uintptr_t(n) == 2 || uintptr_t(n) == 100; else xi = !strcmp(n, "XInputGetState");
    if (xi) { wchar_t f[MAX_PATH] = L""; GetModuleFileNameW(m, f, MAX_PATH); if (!wcsstr(_wcslwr(f), L"xinput")) return p; g_xinput = (XInputFn)p; return (FARPROC)hkXInput; }
    if (uintptr_t(n) < 0x10000) return p;
    const struct { const char* n; void* mine; void** real; } k[] = {{"GetAsyncKeyState", (void*)hkAsync, (void**)&g_async}, {"GetKeyState", (void*)hkKey, (void**)&g_key}, {"GetKeyboardState", (void*)hkKeyboard, (void**)&g_keyboard}, {"GetRawInputBuffer", (void*)hkRawBuffer, (void**)&g_rawBuffer}};
    for (auto& x : k) if (!strcmp(n, x.n)) { *x.real = (void*)p; return (FARPROC)x.mine; }
    return p;
}

static bool write(void** at, void* v) { DWORD old; if (!VirtualProtect(at, sizeof(void*), PAGE_READWRITE, &old)) return false; InterlockedExchangePointer(at, v); VirtualProtect(at, sizeof(void*), old, &old); return true; }
// Runs before the game's own code does.
void early(HMODULE self) {
    g_ours = self; auto* base = (uint8_t*)GetModuleHandleW(nullptr); auto* nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew); auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT]; if (!dir.VirtualAddress) return;
    for (auto* i = (IMAGE_IMPORT_DESCRIPTOR*)(base + dir.VirtualAddress); i->Name; i++) {
        if (!i->OriginalFirstThunk) continue;
        auto* names = (IMAGE_THUNK_DATA*)(base + i->OriginalFirstThunk); auto* at = (IMAGE_THUNK_DATA*)(base + i->FirstThunk);
        for (; names->u1.AddressOfData; names++, at++) if (!(names->u1.Ordinal & IMAGE_ORDINAL_FLAG64) && !strcmp((char*)((IMAGE_IMPORT_BY_NAME*)(base + names->u1.AddressOfData))->Name, "GetProcAddress") && at->u1.Function != (ULONGLONG)hkProc) { g_proc = (decltype(g_proc))at->u1.Function; write((void**)&at->u1.Function, (void*)hkProc); }
    }
}
void hook() {
    static int next = 0; if (next++ % 120) return;  // again now and then: some libraries load later
    static bool done = false; if (done) return;
    done = true; auto* base = (uint8_t*)GetModuleHandleW(nullptr); auto* nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew); auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT]; if (!dir.VirtualAddress) return;
    std::string found;
    for (auto* i = (IMAGE_IMPORT_DESCRIPTOR*)(base + dir.VirtualAddress); i->Name; i++) {
        std::string lib = (char*)(base + i->Name); for (char& c : lib) c = char(tolower(c)); bool xi = !lib.compare(0, 6, "xinput");
        auto* names = (IMAGE_THUNK_DATA*)(base + (i->OriginalFirstThunk ? i->OriginalFirstThunk : i->FirstThunk)); auto* at = (IMAGE_THUNK_DATA*)(base + i->FirstThunk);
        for (; names->u1.AddressOfData; names++, at++) {
            bool byNumber = IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal); const char* n = byNumber ? "" : (const char*)((IMAGE_IMPORT_BY_NAME*)(base + names->u1.AddressOfData))->Name; void** slot = (void**)&at->u1.Function;
            const struct { const char* n; void* mine; void** real; } k[] = {{"GetAsyncKeyState", (void*)hkAsync, (void**)&g_async}, {"GetKeyState", (void*)hkKey, (void**)&g_key}, {"GetKeyboardState", (void*)hkKeyboard, (void**)&g_keyboard}, {"GetRawInputBuffer", (void*)hkRawBuffer, (void**)&g_rawBuffer}, {"GetProcAddress", (void*)hkProc, (void**)&g_proc}, {"DispatchMessageA", (void*)hkDispatchA, (void**)&g_dispatchA}, {"DispatchMessageW", (void*)hkDispatchW, (void**)&g_dispatchW}, {"XInputGetState", (void*)hkXInput, (void**)&g_xinput}};
            for (auto& x : k) if (!strcmp(n, x.n) || (xi && byNumber && IMAGE_ORDINAL(names->u1.Ordinal) == 2 && !strcmp(x.n, "XInputGetState"))) { if (*slot != x.mine) *x.real = *slot; if (*slot == x.mine || write(slot, x.mine)) found += std::string(" ") + x.n; }
        }
    }
    logLine("input covered:%s", found.empty() ? " window messages only" : found.c_str());
}
}  // namespace input
