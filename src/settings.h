// The game keeps its choice between DirectX 9 and 11 in the registry. Survival Mode only works with 11.
#pragma once
#include <windows.h>

namespace settings {
inline const wchar_t* const kKey = L"SOFTWARE\\Warner Bros. Interactive Entertainment\\LEGO_Worlds";
inline int directX() { DWORD v = 0, n = sizeof v; return RegGetValueW(HKEY_CURRENT_USER, kKey, L"DirectX", RRF_RT_REG_DWORD, nullptr, &v, &n) == ERROR_SUCCESS ? int(v) : 0; }  // 0: never chosen
inline bool setDirectX(int version) { DWORD v = DWORD(version); return RegSetKeyValueW(HKEY_CURRENT_USER, kKey, L"DirectX", REG_DWORD, &v, sizeof v) == ERROR_SUCCESS; }
}
