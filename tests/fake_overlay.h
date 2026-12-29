// A stand-in for another program's overlay, such as Steam's. It puts a jump at the start of Windows' own Present and takes
// over the window's messages. After drawing it looks Present up in the swap chain's table and calls that, unless it finds itself there.
#pragma once
#include <windows.h>
#include <d3d11.h>
#include <cstdio>
#include <cstring>

namespace overlay {
typedef HRESULT(STDMETHODCALLTYPE* PresentFn)(IDXGISwapChain*, UINT, UINT);
static uint8_t* target; static uint8_t start[14], jump[14]; static int pictures, messages; static WNDPROC before;
// How a loop between the two shows, before the stack runs out for real.
struct Level { Level() { if (++now() > 200) { printf("ENDLESS LOOP between the overlay and the mod\n"); fflush(stdout); TerminateProcess(GetCurrentProcess(), 4); } } ~Level() { --now(); } static int& now() { static int n; return n; } };
static void put(const uint8_t* b) { DWORD old; VirtualProtect(target, 14, PAGE_EXECUTE_READWRITE, &old); memcpy(target, b, 14); VirtualProtect(target, 14, old, &old); FlushInstructionCache(GetCurrentProcess(), target, 14); }
static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) { Level l; messages++; return CallWindowProcW(before, w, m, a, b); }
static HRESULT STDMETHODCALLTYPE present(IDXGISwapChain* c, UINT sync, UINT flags) {
    Level l; pictures++; DXGI_SWAP_CHAIN_DESC d; c->GetDesc(&d);
    if (auto now = (WNDPROC)GetWindowLongPtrW(d.OutputWindow, GWLP_WNDPROC); now != proc) { before = now; SetWindowLongPtrW(d.OutputWindow, GWLP_WNDPROC, (LONG_PTR)proc); }
    PresentFn next = (PresentFn)(*(void***)c)[8]; if ((uint8_t*)next != target) return next(c, sync, flags);
    put(start); HRESULT hr = next(c, sync, flags); put(jump); return hr;
}
static void install(void* windowsPresent) { target = (uint8_t*)windowsPresent; memcpy(start, target, 14); const uint8_t j[6] = {0xFF, 0x25, 0, 0, 0, 0}; void* to = (void*)present; memcpy(jump, j, 6); memcpy(jump + 6, &to, 8); put(jump); }
}  // namespace overlay
