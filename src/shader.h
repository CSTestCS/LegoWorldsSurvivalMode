// Finds out from a compiled shader which slot one of its named constant buffers uses.
#pragma once
#include <cstdint>
#include <cstring>

namespace shader {
inline int slotOf(const void* code, size_t size, const char* name) {
    const uint8_t* d = (const uint8_t*)code; auto u32 = [&](size_t p) { uint32_t v = 0xffffffffu; if (p + 4 <= size && p + 4 > p) memcpy(&v, d + p, 4); return v; };
    if (!d || size < 32 || memcmp(d, "DXBC", 4)) return -1;
    for (uint32_t i = 0, n = u32(28); i < n && i < 64; i++) {
        size_t at = u32(32 + size_t(i) * 4); if (at + 8 > size || memcmp(d + at, "RDEF", 4)) continue;
        const size_t body = at + 8; const uint32_t count = u32(body + 8), first = u32(body + 12);
        for (uint32_t k = 0; k < count && k < 256; k++) {  // name, kind (0: constant buffer), return type, dimension, samples, slot, ...
            size_t b = body + first + size_t(k) * 32, text = body + u32(b), l = strlen(name) + 1; if (b + 32 > size) return -1;
            if (u32(b + 4) == 0 && text + l <= size && !memcmp(d + text, name, l)) return int(u32(b + 20));
        }
    }
    return -1;
}
}  // namespace shader
