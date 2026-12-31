// The game tells its parts about everything that happens, and each part says what it wants to hear. When one of them is gone but still
// on the list, the game calls something that isn't there any more, and crashes. Every one on the list is looked at before the game turns
// to it: it has to be something of the game's. One that isn't is passed over, as if it hadn't wanted to hear of this. Part of native.cpp.
#pragma once

namespace listeners {
static constexpr uint32_t kEach = 0x0FF250, kAsk = 0x0FF25F, kTell = 0x0FF274, kNext = 0x0FF2F6;  // in the game's loop over the list
static struct { volatile LONG gone; LONG pad; uint8_t *entry, *event; } g_seen;
static void frame() {
    static LONG told; const LONG n = g_seen.gone; if (n == told || told >= 10) return;
    told = n; std::string name; if (const char* s = look<const char*>(g_seen.entry, 0x20); (uint8_t*)s > g_base) for (size_t i = 0; i < 80; i++) { const char c = look<char>(s, i); if (c < 32 || c > 126) break; name += c; }
    logLine("something that is gone was still on the game's list, and was passed over (%s, %llx, %d so far)", name.empty() ? "?" : name.c_str(), (unsigned long long)(g_seen.event - g_base), int(n));
}
static void install(bool test) {
    uint32_t size = 0x33E0000; if (!test) size = look<uint32_t>(g_base, size_t(look<uint32_t>(g_base, 0x3C)) + 0x50); if (!size) return;
    uint8_t* code = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); if (!code) return;
    size_t n = 0; std::vector<std::pair<size_t, int>> open; size_t label[3] = {};                   // 0 tell, 1 next, 2 gone
    auto put = [&](std::initializer_list<int> b) { for (int x : b) code[n++] = uint8_t(x); }; auto number = [&](const void* p, size_t bytes) { memcpy(code + n, p, bytes); n += bytes; };
    auto to = [&](int op, int where) { put({op, 0}); open.push_back({n, where}); }; auto away = [&](uint32_t at) { put({0xFF, 0x25, 0, 0, 0, 0}); uint8_t* p = g_base + at; number(&p, 8); };
    // rbx: the entry in the list. rcx, rax and rdx are free here.
    put({0x48, 0x8B, 0x4B, 0x10, 0xF6, 0xC1, 0x07}); to(0x75, 2); put({0x48, 0x85, 0xC9}); to(0x74, 2);  // who it is
    const size_t reads = n; put({0x48, 0x8B, 0x01, 0xA8, 0x07}); to(0x75, 2);                             // its table of functions
    put({0x48, 0xBA}); number(&g_base, 8); put({0x48, 0x29, 0xD0, 0x48, 0x3D}); number(&size, 4); to(0x73, 2);  // is in the game itself
    put({0xF6, 0x43, 0x18, 0x01}); to(0x74, 0); put({0x4D, 0x85, 0xFF}); to(0x74, 1); away(kAsk);         // from here on it is what the game does
    label[0] = n; away(kTell);
    label[2] = n; void* seen = &g_seen; put({0x48, 0xB8}); number(&seen, 8); put({0xF0, 0xFF, 0x00, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x68, 0x10});
    label[1] = n; away(kNext);
    for (auto& o : open) code[o.first - 1] = uint8_t(label[o.second] - o.first);
    crash::expect((uintptr_t)code + reads, (uintptr_t)code + label[2]);                                   // the memory may not even be there any more
    static void* unused; patch::put(g_base, {{kEach, {0xF6, 0x43, 0x18, 0x01, 0x74, 0x1E, 0x4D, 0x85, 0xFF, 0x0F, 0x84, 0x97, 0x00, 0x00, 0x00}, code, &unused}}, "listeners");
}
}  // namespace listeners
