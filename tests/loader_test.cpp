// Stands in for the game's start: something else has loaded Windows' own Direct3D first, as overlays do.
#include <windows.h>
#include <dinput.h>
#include <cstdio>
#include "../src/settings.h"
static int bad; static void check(bool ok, const char* what) { if (!ok) { printf("FAIL: %s\n", what); bad++; } }
int main(int argc, char**) {
    IDirectInput8W* di = nullptr; check(SUCCEEDED(DirectInput8Create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8W, (void**)&di, nullptr)) && di, "DirectInput works through the loader");
    if (argc > 1) {  // the DirectX 9 game
        settings::setDirectX(9); LoadLibraryW(L"d3d9.dll"); check(!GetModuleHandleW(L"d3d11.dll"), "nothing extra is loaded in DirectX 9 mode");
        HWND w = CreateWindowW(L"STATIC", L"game", WS_POPUP | WS_VISIBLE, 0, 0, 800, 600, nullptr, nullptr, nullptr, nullptr), box = nullptr; (void)w;
        for (int i = 0; i < 300 && !box; i++) { MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m); Sleep(50); box = FindWindowW(L"#32770", L"Survival Mode"); }
        check(box, "the player is told"); check(settings::directX() == 11, "the game is set to DirectX 11"); if (box) PostMessageW(box, WM_CLOSE, 0, 0);
    } else {
        wchar_t p[MAX_PATH]; GetSystemDirectoryW(p, MAX_PATH); wcscat(p, L"\\d3d11.dll"); LoadLibraryW(p);
        HMODULE m = LoadLibraryA("d3d11.dll"); FARPROC create = m ? GetProcAddress(m, "D3D11CreateDevice") : nullptr; HMODULE from = nullptr; GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)create, &from);
        check(create && from && GetProcAddress(from, "LWSM_MOD_MARKER"), "the game gets Survival Mode's Direct3D");
    }
    printf(bad ? "loader: %d FAILED\n" : "loader: all passed\n", bad); fflush(stdout); return bad;
}
