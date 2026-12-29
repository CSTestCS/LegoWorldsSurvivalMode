// Controls: decides, before the game hears about it, whether a click with one of the game's tools is allowed.
//
// The game may read the mouse and keyboard in several ways, so every way goes through the same gate.
#include "ingame.h"
#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#include <xinput.h>

namespace input {
std::atomic<bool> active{false};
enum Button { LEFT, RIGHT, MIDDLE, JUMP, PAD_A, PAD_X, BUTTONS };
struct Hold { bool down = false, blocked = false; int tool = -1; double nextCharge = 0; };
static std::mutex g_gate; static Hold g_hold[BUTTONS]; static double g_lastJump = -9, g_lastRight = -9, g_ready; static double g_lastNote = -9;

static void refuse(const std::string& why) { double t = seconds(); if (t - g_lastNote > 1.5) { g_lastNote = t; g_game.messages.push_back(why); } }
static sm::Action actionOf(int b) { return b == RIGHT || b == PAD_X ? sm::REMOVE : b == MIDDLE ? sm::CLONE : sm::PLACE; }
static bool charge(int tool, int b) {
    std::string why; if (g_game.useTool(tool, actionOf(b), rand() % 100, why)) { active = true; return true; }
    refuse(why); return false;
}
// Called when a button goes down. True: the game may see it.
static bool allow(int b) {
    std::lock_guard<std::mutex> l(g_lock); double now = seconds(); Hold& h = g_hold[b]; h.tool = -1;
    if (g_menuOpen) return false;
    if (!g_game.enabled) return true;
    int tool = scene::activeTool();
    if (b == JUMP || (b == PAD_A && tool < 0)) { bool twice = now - g_lastJump < .9; g_lastJump = now; return !twice; }  // a second jump in the air is how the game takes off
    if (tool < 0) return true;
    if (b == RIGHT) { bool twice = now - g_lastRight < .45; g_lastRight = now; if (twice) return false; }
    if (now < g_ready) return false;  // still working
    double delay = g_game.toolDelay(tool); if (!charge(tool, b)) return false;
    g_ready = now + delay; h.tool = tool; h.nextCharge = now + std::max(delay, .35); return true;
}
// The one gate. Returns what the game is told.
static bool gate(int b, bool down) {
    std::lock_guard<std::mutex> l(g_gate); Hold& h = g_hold[b];
    if (down && !h.down) h.blocked = !allow(b);
    if (!down && h.down) h.blocked = false;
    h.down = down; return down && !h.blocked;
}
static int buttonOf(int vk) { return vk == VK_LBUTTON ? LEFT : vk == VK_RBUTTON ? RIGHT : vk == VK_MBUTTON ? MIDDLE : vk == VK_SPACE ? JUMP : -1; }

bool windowMessage(UINT m, WPARAM w) {
    switch (m) {
        case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: return !gate(LEFT, true);
        case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK: return !gate(RIGHT, true);
        case WM_MBUTTONDOWN: case WM_MBUTTONDBLCLK: return !gate(MIDDLE, true);
        case WM_KEYDOWN: return w == VK_SPACE && !gate(JUMP, true);
        case WM_LBUTTONUP: gate(LEFT, false); break;
        case WM_RBUTTONUP: gate(RIGHT, false); break;
        case WM_MBUTTONUP: gate(MIDDLE, false); break;
        case WM_KEYUP: if (w == VK_SPACE) gate(JUMP, false); break;
        case WM_KILLFOCUS: { std::lock_guard<std::mutex> l(g_gate); for (Hold& h : g_hold) h = {}; break; }
    }
    return false;
}
// Holding a button keeps the tool working, so it keeps costing. When it can't go on, the game sees the button released.
void frame(HWND window) {
    std::lock_guard<std::mutex> l(g_gate); double now = seconds();
    for (int b = 0; b < BUTTONS; b++) {
        Hold& h = g_hold[b];
        if (!h.down || h.blocked || h.tool < 0 || now < h.nextCharge) continue;
        bool ok; { std::lock_guard<std::mutex> g(g_lock); ok = !g_game.enabled || scene::activeTool() != h.tool || charge(h.tool, b); h.nextCharge = now + std::max(.1, g_game.toolDelay(h.tool)); }
        if (ok) continue;
        h.blocked = true; if (b <= MIDDLE) PostMessageW(window, b == LEFT ? WM_LBUTTONUP : b == RIGHT ? WM_RBUTTONUP : WM_MBUTTONUP, 0, 0);
    }
}

// --- Everything the game may use to read them -------------------------------------------------------------------------------
static decltype(&GetAsyncKeyState) g_async; static decltype(&GetKeyState) g_key; static decltype(&GetKeyboardState) g_keyboard; static decltype(&GetRawInputData) g_raw; static decltype(&GetRawInputBuffer) g_rawBuffer; static decltype(&GetProcAddress) g_proc;
typedef DWORD(WINAPI* XInputFn)(DWORD, XINPUT_STATE*); static XInputFn g_xinput;
static SHORT WINAPI hkAsync(int vk) { SHORT s = g_async(vk); int b = buttonOf(vk); return b < 0 ? s : gate(b, s & 0x8000) ? s : 0; }
static SHORT WINAPI hkKey(int vk) { SHORT s = g_key(vk); int b = buttonOf(vk); return b < 0 ? s : gate(b, s & 0x8000) ? s : SHORT(s & 1); }
static BOOL WINAPI hkKeyboard(PBYTE k) { BOOL r = g_keyboard(k); if (r) for (int vk : {VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_SPACE}) if (!gate(buttonOf(vk), k[vk] & 0x80)) k[vk] &= 0x7F; return r; }
static void filterRaw(RAWINPUT* r) {
    if (r->header.dwType == RIM_TYPEMOUSE) {
        USHORT& f = r->data.mouse.usButtonFlags; const struct { USHORT down, up; int b; } k[] = {{RI_MOUSE_LEFT_BUTTON_DOWN, RI_MOUSE_LEFT_BUTTON_UP, LEFT}, {RI_MOUSE_RIGHT_BUTTON_DOWN, RI_MOUSE_RIGHT_BUTTON_UP, RIGHT}, {RI_MOUSE_MIDDLE_BUTTON_DOWN, RI_MOUSE_MIDDLE_BUTTON_UP, MIDDLE}};
        for (auto& x : k) { if ((f & x.down) && !gate(x.b, true)) f = USHORT(f & ~x.down); if (f & x.up) gate(x.b, false); }
    } else if (r->header.dwType == RIM_TYPEKEYBOARD && r->data.keyboard.VKey == VK_SPACE) {
        bool down = !(r->data.keyboard.Flags & RI_KEY_BREAK); if (!gate(JUMP, down) && down) { r->data.keyboard.VKey = 0xFF; r->data.keyboard.MakeCode = 0; r->data.keyboard.Message = WM_NULL; }
    }
}
static UINT WINAPI hkRaw(HRAWINPUT h, UINT c, LPVOID d, PUINT n, UINT hs) { UINT r = g_raw(h, c, d, n, hs); if (d && c == RID_INPUT && r != UINT(-1) && r >= sizeof(RAWINPUTHEADER)) filterRaw((RAWINPUT*)d); return r; }
static UINT WINAPI hkRawBuffer(PRAWINPUT d, PUINT n, UINT hs) { UINT r = g_rawBuffer(d, n, hs); if (d && r != UINT(-1)) { RAWINPUT* p = d; for (UINT i = 0; i < r; i++) { filterRaw(p); p = (RAWINPUT*)((uintptr_t(p) + p->header.dwSize + 7) & ~uintptr_t(7)); } } return r; }
static DWORD WINAPI hkXInput(DWORD i, XINPUT_STATE* s) {
    DWORD r = g_xinput(i, s); if (r != ERROR_SUCCESS || !s || i) return r;
    if (!gate(PAD_A, s->Gamepad.wButtons & XINPUT_GAMEPAD_A)) s->Gamepad.wButtons = WORD(s->Gamepad.wButtons & ~XINPUT_GAMEPAD_A);
    if (!gate(PAD_X, s->Gamepad.wButtons & XINPUT_GAMEPAD_X)) s->Gamepad.wButtons = WORD(s->Gamepad.wButtons & ~XINPUT_GAMEPAD_X);
    return r;
}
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
    const struct { const char* n; void* mine; void** real; } k[] = {{"GetAsyncKeyState", (void*)hkAsync, (void**)&g_async}, {"GetKeyState", (void*)hkKey, (void**)&g_key}, {"GetKeyboardState", (void*)hkKeyboard, (void**)&g_keyboard}, {"GetRawInputData", (void*)hkRaw, (void**)&g_raw}, {"GetRawInputBuffer", (void*)hkRawBuffer, (void**)&g_rawBuffer}};
    for (auto& x : k) if (!strcmp(n, x.n)) { *x.real = (void*)p; return (FARPROC)x.mine; }
    return p;
}

typedef HRESULT(STDMETHODCALLTYPE* StateFn)(IDirectInputDevice8W*, DWORD, LPVOID); typedef HRESULT(STDMETHODCALLTYPE* DataFn)(IDirectInputDevice8W*, DWORD, LPDIDEVICEOBJECTDATA, LPDWORD, DWORD);
static StateFn g_state[2]; static DataFn g_data[2];
template <int K> static HRESULT STDMETHODCALLTYPE hkState(IDirectInputDevice8W* d, DWORD n, LPVOID p) {
    HRESULT hr = g_state[K](d, n, p); if (FAILED(hr) || !p) return hr;
    if (n == 256) { BYTE& s = ((BYTE*)p)[DIK_SPACE]; if (!gate(JUMP, s & 0x80)) s = 0; }
    else if (n == sizeof(DIMOUSESTATE) || n == sizeof(DIMOUSESTATE2)) for (int b = LEFT; b <= MIDDLE; b++) { BYTE& s = ((DIMOUSESTATE*)p)->rgbButtons[b]; if (!gate(b, s & 0x80)) s = 0; }
    return hr;
}
template <int K> static HRESULT STDMETHODCALLTYPE hkData(IDirectInputDevice8W* d, DWORD size, LPDIDEVICEOBJECTDATA p, LPDWORD n, DWORD f) {
    HRESULT hr = g_data[K](d, size, p, n, f); if (FAILED(hr) || !p || !n || (f & DIGDD_PEEK)) return hr;
    DIDEVCAPS c{}; c.dwSize = sizeof c; if (FAILED(d->GetCapabilities(&c))) return hr; int type = c.dwDevType & 0xFF;
    for (DWORD i = 0; i < *n; i++) { auto* e = (DIDEVICEOBJECTDATA*)((BYTE*)p + size_t(i) * size); int b = type == DI8DEVTYPE_MOUSE && e->dwOfs >= DWORD(DIMOFS_BUTTON0) && e->dwOfs <= DWORD(DIMOFS_BUTTON2) ? int(e->dwOfs - DIMOFS_BUTTON0) : type == DI8DEVTYPE_KEYBOARD && e->dwOfs == DIK_SPACE ? JUMP : -1; if (b >= 0 && !gate(b, e->dwData & 0x80)) e->dwData &= ~0x80u; }
    return hr;
}
static bool write(void** at, void* v) { DWORD old; if (!VirtualProtect(at, sizeof(void*), PAGE_READWRITE, &old)) return false; InterlockedExchangePointer(at, v); VirtualProtect(at, sizeof(void*), old, &old); return true; }
template <int K> static void hookDevice(IDirectInputDevice8W* d) { void** t = *(void***)d; if (g_state[K] || t[9] == (void*)hkState<0>) return; g_state[K] = (StateFn)t[9]; g_data[K] = (DataFn)t[10]; write(&t[9], (void*)hkState<K>); write(&t[10], (void*)hkData<K>); }
static void hookDirectInput() {  // all DirectInput devices of one kind share their functions, so any device will do
    static bool done = false; HMODULE m = GetModuleHandleW(L"dinput8.dll"); if (done || !m) return;
    done = true; auto create = (HRESULT(WINAPI*)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN))GetProcAddress(m, "DirectInput8Create"); if (!create) return;
    for (int wide = 0; wide < 2; wide++) {
        IDirectInput8W* di = nullptr; if (FAILED(create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION, wide ? IID_IDirectInput8W : IID_IDirectInput8A, (void**)&di, nullptr)) || !di) continue;
        IDirectInputDevice8W* d = nullptr; if (SUCCEEDED(di->CreateDevice(GUID_SysMouse, &d, nullptr)) && d) { if (wide) hookDevice<1>(d); else hookDevice<0>(d); d->Release(); }
        di->Release();
    }
    logLine("DirectInput is covered");
}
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
    hookDirectInput(); static bool done = false; if (done) return;
    done = true; auto* base = (uint8_t*)GetModuleHandleW(nullptr); auto* nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew); auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT]; if (!dir.VirtualAddress) return;
    std::string found;
    for (auto* i = (IMAGE_IMPORT_DESCRIPTOR*)(base + dir.VirtualAddress); i->Name; i++) {
        std::string lib = (char*)(base + i->Name); for (char& c : lib) c = char(tolower(c)); bool xi = !lib.compare(0, 6, "xinput");
        auto* names = (IMAGE_THUNK_DATA*)(base + (i->OriginalFirstThunk ? i->OriginalFirstThunk : i->FirstThunk)); auto* at = (IMAGE_THUNK_DATA*)(base + i->FirstThunk);
        for (; names->u1.AddressOfData; names++, at++) {
            bool byNumber = IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal); const char* n = byNumber ? "" : (const char*)((IMAGE_IMPORT_BY_NAME*)(base + names->u1.AddressOfData))->Name; void** slot = (void**)&at->u1.Function;
            const struct { const char* n; void* mine; void** real; } k[] = {{"GetAsyncKeyState", (void*)hkAsync, (void**)&g_async}, {"GetKeyState", (void*)hkKey, (void**)&g_key}, {"GetKeyboardState", (void*)hkKeyboard, (void**)&g_keyboard}, {"GetRawInputData", (void*)hkRaw, (void**)&g_raw}, {"GetRawInputBuffer", (void*)hkRawBuffer, (void**)&g_rawBuffer}, {"GetProcAddress", (void*)hkProc, (void**)&g_proc}, {"XInputGetState", (void*)hkXInput, (void**)&g_xinput}};
            for (auto& x : k) if (!strcmp(n, x.n) || (xi && byNumber && IMAGE_ORDINAL(names->u1.Ordinal) == 2 && !strcmp(x.n, "XInputGetState"))) { if (*slot != x.mine) *x.real = *slot; if (*slot == x.mine || write(slot, x.mine)) found += std::string(" ") + x.n; }
        }
    }
    logLine("input covered:%s", found.empty() ? " window messages only" : found.c_str());
}
}  // namespace input
