// The small dinput8.dll next to the game. LEGO Worlds loads it the moment it starts, before anything else can get in the
// way, and it brings in Survival Mode (d3d11.dll in the same folder). Every DirectInput call goes on to Windows' own file.
// If the game was started in its DirectX 9 mode, where Survival Mode can't draw, it says so and switches the game to 11.
#include <windows.h>
#include <cstdio>
#include "settings.h"

extern "C" __declspec(dllexport) const char LWSM_LOADER_MARKER[] = "LWSM_SURVIVAL_LOADER";  // Forge looks for this

static wchar_t g_folder[MAX_PATH];  // ends in a backslash
static FARPROC real(const char* name) {
    static HMODULE m; if (!m) { wchar_t p[MAX_PATH + 16]; GetSystemDirectoryW(p, MAX_PATH); wcscat(p, L"\\dinput8.dll"); m = LoadLibraryW(p); }
    return m ? GetProcAddress(m, name) : nullptr;
}
extern "C" HRESULT WINAPI Loader_DirectInput8Create(HINSTANCE a, DWORD b, REFIID c, LPVOID* d, LPUNKNOWN e) { auto f = (HRESULT(WINAPI*)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN))real("DirectInput8Create"); return f ? f(a, b, c, d, e) : E_FAIL; }
extern "C" HRESULT WINAPI Loader_DllGetClassObject(REFCLSID a, REFIID b, LPVOID* c) { auto f = (HRESULT(WINAPI*)(REFCLSID, REFIID, LPVOID*))real("DllGetClassObject"); return f ? f(a, b, c) : E_FAIL; }
extern "C" LPCVOID WINAPI Loader_GetdfDIJoystick() { auto f = (LPCVOID(WINAPI*)())real("GetdfDIJoystick"); return f ? f() : nullptr; }
extern "C" HRESULT WINAPI Loader_DllCanUnloadNow() { return S_FALSE; }
extern "C" HRESULT WINAPI Loader_DllRegisterServer() { return E_NOTIMPL; }
extern "C" HRESULT WINAPI Loader_DllUnregisterServer() { return E_NOTIMPL; }

static BOOL CALLBACK bigWindow(HWND w, LPARAM found) {
    DWORD id; RECT r; GetWindowThreadProcessId(w, &id); if (id == GetCurrentProcessId() && IsWindowVisible(w) && GetClientRect(w, &r) && r.right >= 600 && r.bottom >= 400) { *(HWND*)found = w; return FALSE; } return TRUE;
}
static DWORD WINAPI watch(LPVOID) {  // DirectX 9 mode: wait until the game itself is on screen, then explain
    for (int i = 0, seen = 0; i < 600; i++, Sleep(500)) {
        HWND w = nullptr; if (GetModuleHandleW(L"d3d9.dll")) EnumWindows(bigWindow, (LPARAM)&w);
        seen = w ? seen + 1 : 0; if (seen < 8) continue;
        settings::setDirectX(11);
        wchar_t p[MAX_PATH + 40]; wcscpy(p, g_folder); wcscat(p, L"SurvivalMode\\log.txt"); if (FILE* f = _wfopen(p, L"w")) { fputs("The game was started in DirectX 9 mode. It has been set to DirectX 11.\n", f); fclose(f); }
        MessageBoxW(nullptr, L"LEGO Worlds started in its DirectX 9 mode, where Survival Mode can't show.\n\nIt is set to DirectX 11 now. Close the game and start it again.", L"Survival Mode", MB_OK | MB_ICONINFORMATION | MB_TOPMOST | MB_SETFOREGROUND);
        break;
    }
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(self); DWORD n = GetModuleFileNameW(self, g_folder, MAX_PATH); if (!n || n >= MAX_PATH) return TRUE;
    wcsrchr(g_folder, L'\\')[1] = 0; if (wcslen(g_folder) > MAX_PATH - 40) return TRUE;
    wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH); exe[MAX_PATH - 1] = 0; _wcslwr(exe); const wchar_t* name = wcsrchr(exe, L'\\') ? wcsrchr(exe, L'\\') + 1 : exe;
    if (wcsncmp(name, L"lego_worlds", 11)) return TRUE;
    if (wcsstr(name, L"dx11")) { wchar_t p[MAX_PATH]; wcscpy(p, g_folder); wcscat(p, L"d3d11.dll"); LoadLibraryW(p); }
    else if (HANDLE t = CreateThread(nullptr, 0, watch, nullptr, 0, nullptr)) CloseHandle(t);
    return TRUE;
}
