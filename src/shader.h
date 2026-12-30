// Finds out from a compiled shader what it is for: which slots its named inputs use, and what it writes.
#pragma once
#include <cstdint>
#include <cstring>
#include <string>

namespace shader {
struct Code {
    const uint8_t* d; size_t size;
    Code(const void* code, size_t n) : d((const uint8_t*)code), size(n) {}
    uint32_t u32(size_t p) const { uint32_t v = 0xffffffffu; if (p + 4 <= size && p + 4 > p) memcpy(&v, d + p, 4); return v; }
    size_t chunk(const char* tag) const {  // where its contents start, or 0
        if (!d || size < 32 || memcmp(d, "DXBC", 4)) return 0;
        for (uint32_t i = 0, n = u32(28); i < n && i < 64; i++) { size_t at = u32(32 + size_t(i) * 4); if (at + 8 <= size && at + 8 > at && !memcmp(d + at, tag, 4)) return at + 8; }
        return 0;
    }
    bool named(size_t at, const char* name) const { size_t l = strlen(name) + 1; return at + l <= size && at + l > at && !memcmp(d + at, name, l); }
};
// kind 0: a constant buffer. 2: a texture. -1 when the shader doesn't have it.
inline int slotOf(const void* code, size_t size, const char* name, uint32_t kind = 0) {
    Code c(code, size); const size_t body = c.chunk("RDEF"); if (!body) return -1;
    const uint32_t count = c.u32(body + 8), first = c.u32(body + 12);
    for (uint32_t k = 0; k < count && k < 256; k++) {  // name, kind, return type, dimension, samples, slot, ...
        size_t b = body + first + size_t(k) * 32; if (b + 32 > size) return -1;
        if (c.u32(b + 4) == kind && c.named(body + c.u32(b), name)) return int(c.u32(b + 20));
    }
    return -1;
}
// Which texture slots a shader looks at, one bit each.
inline uint16_t textures(const void* code, size_t size) {
    Code c(code, size); const size_t body = c.chunk("RDEF"); if (!body) return 0xffff;
    const uint32_t count = c.u32(body + 8), first = c.u32(body + 12); uint16_t r = 0;
    for (uint32_t k = 0; k < count && k < 256; k++) { size_t b = body + first + size_t(k) * 32; if (b + 32 > size) break; if (const uint32_t s = c.u32(b + 20); c.u32(b + 4) == 2 && s < 16) r |= uint16_t(1 << s); }
    return r;
}
inline int outputs(const void* code, size_t size) { Code c(code, size); const size_t b = c.chunk("OSGN"); uint32_t n = b ? c.u32(b) : 0; return n < 32 ? int(n) : 0; }

// Whether a vertex shader gives a pixel shader the light around, the spot as seen from the camera and the direction it faces, in the places
// where the game's solid pass has them.
inline bool solidOutputs(const void* code, size_t size) {
    Code c(code, size); const size_t b = c.chunk("OSGN"); if (!b) return false; const uint32_t n = c.u32(b); int found = 0;
    for (uint32_t k = 0; k < n && k < 32; k++) {  // name, number, special, type, register, mask
        const size_t e = b + 8 + size_t(k) * 24; const uint32_t at = c.u32(e + 16), mask = c.u32(e + 20) & 255; const bool place = c.named(b + c.u32(e), "SV_Position");
        if (at == 0 && (!place || mask != 15)) return false;
        if (at >= 1 && at <= 3 && (!c.named(b + c.u32(e), "TEXCOORD") || c.u32(e + 4) != at - 1 || mask != 7)) return false;
        found += at <= 3;
    }
    return found == 4;
}

// What a pixel shader is used for, and where it finds the light. Packed into one number: kind, then slot + 1 of each.
enum Kind { OTHER, SOLID, PLAIN };  // SOLID: writes color, direction and surface for the lighting that follows. PLAIN: writes finished colors
struct Pixel { uint8_t kind = OTHER, material = 0, lights = 0, misc = 0, sky = 0, fresh = 0; uint16_t textures = 0, bumps = 0; uint8_t shine = 0, spare = 0; };  // bumps: the slots of the pictures that tilt the surface, one bit each. shine: slot + 1 of how glossy each spot is
inline Pixel pixel(const void* code, size_t size) {
    Pixel p; auto at = [&](const char* n, uint32_t kind = 0) { int s = slotOf(code, size, n, kind); return uint8_t(s >= 0 && s < 14 ? s + 1 : 0); };
    p.lights = at("g_LightsPS_CB"); p.misc = at("g_MiscGroupPS_CB"); p.sky = at("sceneEnvmap_samplerCube", 2); p.material = at("g_MaterialPS_CB"); p.textures = textures(code, size); p.shine = at("specular_sampler", 2);
    for (const char* n : {"surface_sampler", "surface2_sampler", "surface3_sampler", "surface4_sampler"}) if (const int s = slotOf(code, size, n, 2); s >= 0 && s < 16) p.bumps |= uint16_t(1 << s);
    const int n = outputs(code, size);
    if (p.lights && p.misc && (n == 3 || n == 1)) p.kind = n == 3 ? SOLID : PLAIN;
    return p;
}
struct Vertex { uint8_t camera = 0, place = 0, bones = 0, lights = 0, misc = 0, solid = 0, fresh[2] = {}; };  // slot + 1 of each. solid: solidOutputs
inline Vertex vertex(const void* code, size_t size) {
    Vertex v; auto at = [&](const char* n) { int s = slotOf(code, size, n); return uint8_t(s >= 0 && s < 14 ? s + 1 : 0); };
    v.camera = at("g_CameraVS_CB"); v.place = at("g_InstanceVS_CB"); v.bones = at("g_SkinningVS_CB"); v.lights = at("g_LightsVS_CB"); v.misc = at("g_MiscGroup1VS_Frequent_CB"); v.solid = solidOutputs(code, size); return v;
}
}  // namespace shader
