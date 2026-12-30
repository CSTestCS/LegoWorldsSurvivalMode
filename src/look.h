// How materials look on gear: the colors, glow, metal and movement the game gives them on the ground and on painted bricks.
// The in-game mod draws gear with these shaders in place of the game's, and the app uses the same material code for its preview.
#pragma once
#include "rules.h"

namespace look {
// What a material needs, as the shaders read it.
inline constexpr int kPieces = int(sm::kExtras) + 1;
struct Piece { float a[3], glow, b[3], metal, flows, shine, spare[2]; };
struct Made { Piece of[kPieces]; float side, time, own, spare; };  // side: how many pieces share one side of the picture. own: 1 when the gloss of the game's own model isn't known
inline Made madeFrom(const std::vector<int>& materials, float time, bool own) {
    Made k{}; k.side = float(sm::sideOf(materials.size())); k.time = time; k.own = own;
    for (size_t n = 0; n < size_t(kPieces); n++) { const sm::Material& m = sm::gMaterials[size_t(std::clamp(materials[n < materials.size() ? n : 0], 0, sm::materialCount() - 1))]; Piece& p = k.of[n]; for (int i = 0; i < 3; i++) { p.a[i] = m.rgb[i]; p.b[i] = m.rgb2[i]; } p.glow = sm::glowOf(m); p.metal = sm::metalOf(m); p.flows = m.flows; p.shine = sm::shineOf(m); }
    return k;
}

// The picture of gear says in its see-through channel how much of a spot is the material (models::skin writes it).
inline const char* const kMaterial = R"(
cbuffer Made : register(b13) { float4 madeOf[48]; float madeSide, madeTime, madeOwn, madeSpare; };
static float3 madeA, madeB; static float madeGlow, madeMetal, madeFlows, madeShine;
// What an item is made of at this spot of its picture: every piece of it has its own part of the picture. Comes before everything else.
void madeAt(float2 uv) { float2 q = floor(frac(uv) * madeSide); int i = int(q.y * madeSide + q.x + .5) * 3; madeA = madeOf[i].rgb; madeGlow = madeOf[i].a; madeB = madeOf[i + 1].rgb; madeMetal = madeOf[i + 1].a; madeFlows = madeOf[i + 2].x; madeShine = madeOf[i + 2].y; }
// The picture at a spot, without anything of the pieces next to it, however small it is on the screen.
float4 madeSample(Texture2D t, SamplerState s, float2 uv) {
    if (madeSide < 1.5) return t.Sample(s, uv);
    float w, h; t.GetDimensions(w, h); float2 dx = ddx(uv), dy = ddy(uv); float level = max(0, ceil(.5 * log2(max(max(dot(dx, dx), dot(dy, dy)) * w * w, 1e-6)))), rim = min(.5 / madeSide, .5 * exp2(level) / w); float2 at = floor(uv * madeSide) / madeSide;
    return t.SampleGrad(s, clamp(uv, at + rim, at + 1 / madeSide - rim), dx, dy);
}
float dots(float2 p) { p = frac(p * float2(.1031, .11369)); p += dot(p, p.yx + 19.19); return frac((p.x + p.y) * p.x); }
float waves(float2 p) { float2 i = floor(p), f = frac(p); f = f * f * (3 - 2 * f); return lerp(lerp(dots(i), dots(i + float2(1, 0)), f.x), lerp(dots(i + float2(0, 1)), dots(i + 1), f.x), f.y); }
// at: the place on the model, in the units of the preview. Many models have their picture in one single point, so its coordinates say nothing.
// Returns the color, how much of the spot is the material, and the light it gives off. Colors are as the game stores them.
float3 made(float4 t, float3 at, out float amount, out float3 light) {
    amount = saturate((1 - t.a) * 255 / 95); float3 c = t.rgb; float pulse = 1;
    if (madeFlows > 0) {
        float2 p = float2(at.x * 1.7 + at.z * 1.3, at.y * 1.7 - at.z * .9 + at.x * .4); float n = waves(p + float2(madeTime * .35, madeTime * .22)) * .6 + waves(p * 2.3 - float2(madeTime * .27, madeTime * .4)) * .4; n = saturate((n - .5) * 2.2 + .5);
        c *= lerp(1, lerp(madeA, madeB, n) / max((madeA + madeB) * .5, .03), amount); pulse = .65 + .7 * n;
    }
    light = c * c * madeGlow * amount * pulse; return c;
}
)";

// The game's own arithmetic for solid models, with the material added.
inline const char* const kGame = R"(
cbuffer Camera : register(b0) { float4 cam[14]; }; cbuffer Place : register(b1) { float4 place[4]; }; cbuffer Around : register(b2) { float4 around[7]; }; cbuffer Misc : register(b3) { float4 misc[4]; };
struct Pix { float4 p : SV_Position; float3 around : TEXCOORD0; float3 view : TEXCOORD1; float3 n : TEXCOORD2; float2 uv : TEXCOORD3; float3 c : COLOR0; float3 at : TEXCOORD4; };
float3 spot(float3 p) { return p.x * place[0].xyz + p.y * place[1].xyz + p.z * place[2].xyz + place[3].xyz - cam[13].xyz; }
Pix vs(float3 p : POSITION, float3 n : NORMAL, float2 uv : TEXCOORD0) {
    Pix o; float3 w = spot(p); o.p = w.x * cam[0] + w.y * cam[1] + w.z * cam[2] + cam[3]; o.view = w.x * cam[4].xyz + w.y * cam[5].xyz + w.z * cam[6].xyz + cam[7].xyz;
    n = n * 2.00787401 - 1; float3 m = normalize(n.x * place[0].xyz + n.y * place[1].xyz + n.z * place[2].xyz); float4 one = float4(m, 1), two = m.yzzx * m.xyzz;
    o.around = max(0, float3(dot(around[0], one), dot(around[1], one), dot(around[2], one)) + float3(dot(around[3], two), dot(around[4], two), dot(around[5], two)) + around[6].xyz * (m.x * m.x - m.y * m.y));
    o.n = normalize(m.x * cam[4].xyz + m.y * cam[5].xyz + m.z * cam[6].xyz); o.uv = uv; o.c = saturate(misc[1].xyz); o.at = p / .0876; return o;
}
float4 depth(float3 p : POSITION) : SV_Position { float3 w = spot(p); return w.x * cam[0] + w.y * cam[1] + w.z * cam[2] + cam[3]; }

cbuffer Material : register(b4) { float4 mat[29]; }; cbuffer Lights : register(b5) { float4 sun[5]; }; cbuffer Eye : register(b6) { float4 eye[18]; };
TextureCube sky : register(t0); Texture2D sheet : register(t1); SamplerState clean : register(s0);
struct Lit { float3 color, albedo, n; float s, rough; float glows, metal; };
Lit shade(Pix i, bool hasSky, float4 sample) {  // after madeAt
    Lit o; float amount; float3 light, c = made(sample, i.at, amount, light) * i.c;
    float specular = .8, power = 40, rough = .35, strength = 1, base = .04, keep = 0; if (madeOwn < .5) { specular = mat[4].x; power = mat[6].x; rough = mat[6].z; strength = mat[6].w; base = mat[11].y; keep = mat[20].y; }
    const float metal = madeMetal * amount; rough = lerp(rough, 1 - madeShine, amount * .6); base = max(base, metal * .75); specular = max(specular, metal);
    float3 n = normalize(i.n), v = normalize(-i.view), r = v - n * 2 * dot(n, v); float facing = saturate(dot(n, v));
    float a = saturate(dot(sun[2].xyz, n)), b = saturate(dot(sun[3].xyz, n)); float3 direct = i.around + sun[0].xyz * a + sun[1].xyz * b;
    float3 shine = (sun[0].xyz * pow(max(dot(-r, sun[2].xyz), 1e-7), power) * a + sun[1].xyz * pow(max(dot(-r, sun[3].xyz), 1e-7), power) * b) * sun[4].w * strength;
    if (hasSky) { float3 d = -r.x * eye[2].xyz - r.y * eye[3].xyz - r.z * eye[4].xyz, e = sky.SampleLevel(clean, d, rough * 9).xyz; e = e * e * sun[4].xyz; shine += e * e; }
    float f = facing * pow(1 - facing, 6.3) * (1 - base) * 7.5 + base, k = 1 - .7 * rough; o.s = saturate(f * k * specular); shine *= lerp(1, c * c * 1.4, metal);
    o.color = c * c * lerp(1 - f * k, 1, keep) * direct + shine * o.s; o.color = (o.color + light) * eye[5].y;
    o.albedo = c; o.n = n; o.rough = rough; o.glows = saturate(madeGlow * amount); o.metal = metal; return o;
}
Lit shade(Pix i, bool hasSky) { madeAt(i.uv); return shade(i, hasSky, madeSample(sheet, clean, i.uv)); }
struct Solid { float4 a : SV_Target0, b : SV_Target1, c : SV_Target2; };
Solid finish(Lit l) {
    Solid o; float m = min(255, ceil(sqrt(max(max(l.color.r, l.color.g), max(l.color.b, 1e-5))) * 45.0780563)), q = m * .0221837424; o.a = float4(l.color / (q * q), m / 255);
    o.b = float4(sqrt(max(1 - min(abs(l.n.xy), 1), 1.53787e-5)) * (l.n.xy >= 0 ? 1 : -1) * .5 + .5, l.s, l.rough);
    o.c = float4(l.albedo, ((l.glows > .5 ? 0 : 128) + (l.n.z > 0 ? 64 : 0)) / 255.0); return o;
}
Solid solid(Pix i) { return finish(shade(i, true)); }
Solid solidDark(Pix i) { return finish(shade(i, false)); }
// The game's own cape, which it moves and places itself: only what it is made of is ours. It comes without the place on the model, so that
// is worked out backwards from where it is seen. Goes with every shader of the game that has these first outputs (shader.h).
struct Cloth { float4 p : SV_Position; float3 around : TEXCOORD0; float3 view : TEXCOORD1; float3 n : TEXCOORD2; };
Solid cloth(Cloth h, bool hasSky) {
    Pix i = (Pix)0; i.around = h.around; i.view = h.view; i.n = dot(normalize(h.n), normalize(-h.view)) < -.2 ? -h.n : h.n; i.c = 1; i.uv = 0;
    float3 v = h.view - cam[7].xyz, w = float3(dot(v, cam[4].xyz), dot(v, cam[5].xyz), dot(v, cam[6].xyz)) + cam[13].xyz - place[3].xyz; i.at = float3(dot(w, place[0].xyz), dot(w, place[1].xyz), dot(w, place[2].xyz)) / max(dot(place[0].xyz, place[0].xyz), 1e-6) / .0876;
    madeAt(i.uv); float mix = madeFlows > 0 ? .5 : saturate((waves(float2(i.at.x + i.at.z, i.at.y) * 2.5 + 40) - .5) * 1.6 + .5); return finish(shade(i, hasSky, float4(lerp(madeA, madeB, mix), .5)));
}
Solid clothSolid(Cloth h) { return cloth(h, true); }
Solid clothDark(Cloth h) { return cloth(h, false); }
float4 plain(Pix i) : SV_Target { float3 c = shade(i, false).color; return float4(eye[5].w > 0 ? sqrt(c) : c, 1); }
)";
}  // namespace look
