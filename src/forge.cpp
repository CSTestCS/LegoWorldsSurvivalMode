// Survival Forge: installs the mod into LEGO Worlds and creates gear, character parts and characters for it.
#include <windows.h>
#include <commdlg.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <shellapi.h>
#include <shlobj.h>
#include <cstdio>
#include <future>
#include <thread>
#include <utility>
#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_MAX_DIMENSIONS 8192
#include "stb_image.h"
#undef STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#include "settings.h"
#include "crash.h"
#include <tlhelp32.h>
#include <fstream>
#include "studio.h"
#include "look.h"

using sm::fs::path; using namespace studio;
static HWND g_window;
static ID3D11Device* g_dev; static ID3D11DeviceContext* g_ctx; static IDXGISwapChain* g_chain; static ID3D11RenderTargetView* g_backView;

static std::string utf8(const std::wstring& w) {
    std::string s(WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr), 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), (int)s.size(), nullptr, nullptr);
    return s;
}
static std::wstring wide(const std::string& s) {
    std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0), 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), (int)w.size());
    return w;
}
static std::string g_message; static bool g_messageBad;
static void say(const std::string& m, bool bad = false) { g_message = m; g_messageBad = bad; }

// ---------------------------------------------------------------- 3D preview

static Mat lookAt(Vec eye, Vec at) {
    Vec z = norm(eye - at), x = norm(cross({0, 1, 0}, z)), y = cross(z, x);
    return {{{x.x, y.x, z.x, 0}, {x.y, y.y, z.y, 0}, {x.z, y.z, z.z, 0}, {-dot(x, eye), -dot(y, eye), -dot(z, eye), 1}}};
}
static Mat perspective(float fovDeg, float aspect, float n, float f) {
    float h = 1 / std::tan(fovDeg * 3.14159265f / 360);
    return {{{h / aspect, 0, 0, 0}, {0, h, 0, 0}, {0, 0, f / (n - f), -1}, {0, 0, n * f / (n - f), 0}}};
}

struct Constants { Mat mvp, world; float color[4], halo[4], opts[4], eye[4]; };
static const char* const kArmorNames[] = {"Helmet", "Chest armor", "Leg armor"};
static const char kShader[] = R"(
cbuffer C : register(b0) { row_major float4x4 mvp, world; float4 color, halo, opts, eye; };
Texture2D tex : register(t0); SamplerState smp : register(s0);
struct V { float4 pos : SV_Position; float3 w : W; float3 n : N; float2 uv : T; float4 c : C; };
V vs(float3 p : P, float3 n : N, float2 uv : T, float4 c : C) { V o; o.c = c; if (halo.x > 0) { float3 d = mul(float4(n, 0), world).xyz; p += n * halo.x / max(dot(d, d), 1e-8) * length(n) * length(d); } o.pos = mul(float4(p, 1), mvp); if (halo.x > 0) { float w = o.pos.w; o.pos.z = w * 1.00025 * (1 - .05 / (w + .6)); } o.w = mul(float4(p, 1), world).xyz; o.n = mul(float4(n, 0), world).xyz; o.uv = uv; return o; }
float facing0(float3 n, float3 e) { return saturate(dot(normalize(n), e)); }
float4 shaded(V i) {
    if (eye.w < 0.5 && fmod(floor(i.pos.x) + floor(i.pos.y), 2) < 1) discard;  // glass
    float3 base = color.rgb;
    if (opts.x > 0.5) { float4 t = tex.Sample(smp, i.uv); if (color.a < 0.5) base = t.rgb * color.rgb; else if (opts.w > 0.5) base = lerp(base, t.rgb, t.a); else { clip(t.a - 0.1); base = t.rgb * color.rgb; } }
    base *= i.c.rgb;
    float3 n = normalize(i.n), e = normalize(eye.xyz - i.w);
    if (dot(n, e) < 0) n = -n;
    float3 l = normalize(float3(0.45, 0.8, 0.6));
    float light = 0.42 + 0.62 * saturate(dot(n, l)) + 0.12 * saturate(dot(n, float3(-0.7, 0.1, 0.3)));
    float spec = pow(saturate(dot(n, normalize(l + e))), 40) * opts.z;
    if (opts.y > 0.5) {  // made of one of the game's materials
        madeAt(i.uv); float amount; float3 glow, c = made(madeSample(tex, smp, i.uv), i.w, amount, glow); if (halo.x > 0) { clip(dot(normalize(i.n), e)); return float4(sqrt(saturate(glow)) * halo.y * pow(facing0(i.n, e), 2), 0); } float metal = madeMetal * amount, facing = saturate(dot(n, e)); float3 r = reflect(-e, n);
        float3 around = lerp(float3(.08, .09, .12), float3(.95, 1, 1.05), smoothstep(-.35, .75, r.y)); around *= around;
        float edge = lerp(.04, .8, metal) + pow(1 - facing, 4) * .35 * madeShine * amount; float3 lit = c * light; lit *= lit * lerp(1, .35, metal);
        lit += (around * lerp(.35, 1, madeShine) + pow(saturate(dot(n, normalize(l + e))), lerp(12, 90, madeShine)) * 1.4) * edge * madeShine * lerp(1, c * c * 1.6, metal) + glow;
        float top = max(lit.r, max(lit.g, lit.b)); if (top > 1) lit = lerp(lit / top, 1, saturate((top - 1) * .02));  // brighter than the screen can show: the color stays
        return float4(sqrt(saturate(lit)), 1);
    }
    if (color.a < 0.5) { float a = tex.Sample(smp, i.uv).a; clip(a - 0.004); return float4(saturate(base * light + spec * a), a); }  // a face: only its lines, over the head
    return float4(saturate(base * light + spec), 1);
}
float4 ps(V i) : SV_Target {  // halo.z: how solid a see-through model is
    float4 c = shaded(i); return halo.z > 0 ? c * halo.z : c;
})";
static ID3D11VertexShader* g_vs; static ID3D11PixelShader* g_ps; static ID3D11InputLayout* g_layout; static ID3D11Buffer *g_cb, *g_madeCb;
static ID3D11SamplerState* g_sampler; static ID3D11RasterizerState* g_raster; static ID3D11DepthStencilState *g_depthOn, *g_depthSame; static ID3D11BlendState *g_over, *g_unseen;

template <class T> static void drop(T*& p) { if (p) p->Release(); p = nullptr; }
struct GpuMesh {
    ID3D11Buffer* vb = nullptr; UINT count = 0; Vec lo, hi;
    void set(const Mesh& m) {
        drop(vb); count = (UINT)m.size(); bounds(m, lo, hi);
        D3D11_BUFFER_DESC d{(UINT)(m.size() * sizeof(Vertex)), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0}; D3D11_SUBRESOURCE_DATA s{m.data(), 0, 0};
        if (FAILED(g_dev->CreateBuffer(&d, &s, &vb))) count = 0;
    }
};
struct Target {
    int size = 0; ID3D11Texture2D *color = nullptr, *depth = nullptr; ID3D11RenderTargetView* rtv = nullptr; ID3D11DepthStencilView* dsv = nullptr; ID3D11ShaderResourceView* srv = nullptr;
    void ensure(int s) {
        if (s == size) return;
        drop(color); drop(depth); drop(rtv); drop(dsv); drop(srv); size = s;
        D3D11_TEXTURE2D_DESC d{(UINT)s, (UINT)s, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE, 0, 0};
        g_dev->CreateTexture2D(&d, nullptr, &color); g_dev->CreateRenderTargetView(color, nullptr, &rtv); g_dev->CreateShaderResourceView(color, nullptr, &srv);
        d.Format = DXGI_FORMAT_D32_FLOAT; d.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        g_dev->CreateTexture2D(&d, nullptr, &depth); g_dev->CreateDepthStencilView(depth, nullptr, &dsv);
    }
};
static bool initRenderer() {
    ID3DBlob *v = nullptr, *p = nullptr, *e = nullptr;
    const std::string code = std::string(look::kMaterial) + kShader;
    if (FAILED(D3DCompile(code.data(), code.size(), nullptr, nullptr, nullptr, "vs", "vs_4_0", 0, 0, &v, &e)) || FAILED(D3DCompile(code.data(), code.size(), nullptr, nullptr, nullptr, "ps", "ps_4_0", 0, 0, &p, &e))) return false;
    g_dev->CreateVertexShader(v->GetBufferPointer(), v->GetBufferSize(), nullptr, &g_vs);
    g_dev->CreatePixelShader(p->GetBufferPointer(), p->GetBufferSize(), nullptr, &g_ps);
    const D3D11_INPUT_ELEMENT_DESC l[] = {{"P", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"N", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"T", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"C", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 32, D3D11_INPUT_PER_VERTEX_DATA, 0}};
    g_dev->CreateInputLayout(l, 4, v->GetBufferPointer(), v->GetBufferSize(), &g_layout);
    v->Release(); p->Release();
    D3D11_BUFFER_DESC cb{sizeof(Constants), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0}; g_dev->CreateBuffer(&cb, nullptr, &g_cb); cb.ByteWidth = sizeof(look::Made); g_dev->CreateBuffer(&cb, nullptr, &g_madeCb);
    D3D11_SAMPLER_DESC s{}; s.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_WRAP; s.MaxLOD = D3D11_FLOAT32_MAX; g_dev->CreateSamplerState(&s, &g_sampler);
    D3D11_RASTERIZER_DESC r{}; r.FillMode = D3D11_FILL_SOLID; r.CullMode = D3D11_CULL_NONE; r.DepthClipEnable = TRUE; g_dev->CreateRasterizerState(&r, &g_raster);
    D3D11_DEPTH_STENCIL_DESC d{}; d.DepthEnable = TRUE; d.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL; d.DepthFunc = D3D11_COMPARISON_LESS; g_dev->CreateDepthStencilState(&d, &g_depthOn); d.DepthFunc = D3D11_COMPARISON_LESS_EQUAL; g_dev->CreateDepthStencilState(&d, &g_depthSame);
    D3D11_BLEND_DESC o{}; o.RenderTarget[0] = {TRUE, D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD, D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD, D3D11_COLOR_WRITE_ENABLE_ALL}; g_dev->CreateBlendState(&o, &g_over); o = {}; g_dev->CreateBlendState(&o, &g_unseen);
    return g_over && g_unseen && g_depthSame && g_vs && g_ps && g_layout && g_cb && g_madeCb && g_sampler && g_raster && g_depthOn;
}

// ---------------------------------------------------------------- what is being edited

// Another model on the one that is edited, or a cape. Goes with the extra of the same place in the list.
struct Addition { std::string fbx, png, waiting; Mesh shape; uint64_t hash = 0; GpuMesh mesh; tex::Image picture; ID3D11ShaderResourceView* made = nullptr; std::string madeKey; ~Addition() { drop(mesh.vb); drop(made); } };
// One of these for gear and one for character parts.
struct Editor {
    sm::ItemDef def; std::string id;     // id is empty until first saved. Parts only use the name and the alignment.
    std::string pool;                    // set for parts: the kind of part
    std::string fbx, png;                // file contents, copied into the game folder on save
    Mesh shape; GpuMesh mesh; ID3D11ShaderResourceView *texture = nullptr, *made = nullptr; std::string madeKey;
    content::NewPart print; std::string backPng; tex::Image picture, backPicture; ID3D11ShaderResourceView *shown = nullptr, *shownBack = nullptr; bool reprint = false;  // pictures on the body
    uint64_t shapeHash = 0; std::string waiting;                 // a model of the game's that can't be read yet
    std::vector<std::unique_ptr<Addition>> more;                 // def.extras has where they go and what they are made of
    int material = 0; bool unsaved = false;
    bool limb() const { return !pool.empty() && print.model; }                        // a head, a body, arms, hands, hips or legs with a shape of their own
    bool flat() const { return !pool.empty() && !content::spotFor(pool) && !limb(); }  // a picture printed on the body
    Fit fit() const { return pool.empty() ? fitFor(def.slot) : fitFor(pool); }
} g_gear, g_part;
static Editor* g_edit = &g_gear;
// Something that moves with the bones: how it looks at rest, and in the pose shown last.
struct Soft { Mesh rest; std::vector<rig::Weight> weights; GpuMesh now; unsigned pose = 0; };
struct BodyPart { GpuMesh mesh; std::string pool; float color[3]; Soft soft; };
static rig::Skeleton g_bones; static std::vector<Mat> g_pose; static unsigned g_poseNumber = 0;  // no pose: standing, as every model is made
static std::vector<BodyPart> g_body;
static const sm::Material& madeOf(int m) { return sm::gMaterials[size_t(std::clamp(m, 0, sm::materialCount() - 1))]; }
static int metal() { return std::max(0, sm::findMaterial("LegoBrick_Metal_SilverMetallic")); }

// Prints the picture straight onto a side of the body, the way the game's own torso and leg pictures are laid out.
static void project(Mesh& m, float x0, float x1, float top, float bottom, float v0, bool mirror) { for (auto& v : m) { v.u = std::clamp((v.p.x - x0) / (x1 - x0), 0.f, 1.f); if (mirror) v.u = 1 - v.u; v.v = std::clamp(v0 + (top - v.p.y) / (top - bottom) * (1 - v0), 0.f, 1.f); } }
static bool g_realBody = false;
static void buildBody(const std::vector<body::Piece>& real) {
    for (auto& b : g_body) { drop(b.mesh.vb); drop(b.soft.now.vb); }
    g_body.clear(); g_body.reserve(40); g_realBody = !real.empty();
    auto add = [](const char* pool, float r, float g, float b, auto&& f) { Mesh m; g_body.emplace_back(); f(m); auto& x = g_body.back(); x.mesh.set(m); x.pool = pool; x.color[0] = r; x.color[1] = g; x.color[2] = b; };
    auto eyes = [](Mesh& m) { for (float x : {-.2f, .2f}) prism(m, {x, 4.05f, .55f}, {.05f, .07f, .03f}); prism(m, {0, 3.75f, .575f}, {.17f, .025f, .02f}); };
    if (g_realBody) {  // the game's own minifigure, exactly as the game has it
        for (auto& p : real) {
            std::string n = p.pool; bool skin = n.find("Head") != n.npos || n.find("Hand") != n.npos, legs = n == "Hips" || n.find("Leg") != n.npos;
            add(p.pool, skin ? .95f : legs ? .12f : .75f, skin ? .78f : legs ? .25f : .15f, skin ? .2f : legs ? .6f : .13f, [&](Mesh& m) { for (uint32_t i : p.mesh.idx) { auto& v = p.mesh.verts[i]; m.push_back({onMannequin({v.p.x, v.p.y, v.p.z}), {v.n.x, v.n.y, -v.n.z}, v.u, v.v}); } g_body.back().soft.rest = m; });
            for (uint32_t i : p.mesh.idx) g_body.back().soft.weights.push_back(p.weights[i]);
        }
        add("FaceTex", .95f, .78f, .2f, [](Mesh& m) { faceShell(m); });
        add("DefaultFace", .08f, .08f, .08f, eyes); return;
    }
    add("Head Front", .95f, .78f, .2f, [](Mesh& m) { cylinder(m, {0, 3.25f, 0}, .3f, .2f); cylinder(m, {0, 3.42f, 0}, .5f, .08f, .58f); cylinder(m, {0, 3.5f, 0}, .58f, .85f); cylinder(m, {0, 4.35f, 0}, .58f, .08f, .5f); cylinder(m, {0, 4.43f, 0}, .29f, .18f); });
    add("FaceTex", .95f, .78f, .2f, [](Mesh& m) { cylinder(m, {0, 3.5f, 0}, .585f, .85f, -1, -.9f, .9f, false); for (auto& v : m) { v.u *= .25f; v.v *= .25f; } });
    add("DefaultFace", .08f, .08f, .08f, eyes);
    for (int back = 0; back < 2; back++) add(back ? "Body Back" : "Body Front", .75f, .15f, .13f, [&](Mesh& m) { prism(m, {0, 2.6f, back ? -.225f : .225f}, {.913f, .68f, .225f}, .78f); project(m, -.913f, .913f, 3.28f, 1.92f, .19f, back); });
    add("Right Arm", .75f, .15f, .13f, [](Mesh& m) { for (float x : {-1.0f, 1.0f}) { Mesh a; prism(a, {x * 1.02f, 2.75f, .04f}, {.2f, .45f, .26f}); prism(a, {x * 1.18f, 2.25f, .36f}, {.19f, .2f, .36f}); for (auto& v : a) { v.u = std::clamp(.15f + (v.p.z + .3f) * .55f, 0.f, 1.f); v.v = std::clamp((3.2f - v.p.y) / 1.3f, 0.f, 1.f); } m.insert(m.end(), a.begin(), a.end()); } });
    add("Right Hand", .95f, .78f, .2f, [](Mesh& m) { Vec h = handSpot(); for (float x : {-1.f, 1.f}) prism(m, {h.x * -x, h.y, h.z}, {.15f, .17f, .2f}); });
    add("Hips", .12f, .25f, .6f, [](Mesh& m) { prism(m, {0, 1.72f, 0}, {.9f, .2f, .44f}); });
    add("Right Leg", .12f, .25f, .6f, [](Mesh& m) { for (float x : {-.46f, .46f}) { Mesh a; prism(a, {x, .8f, 0}, {.43f, .74f, .44f}); prism(a, {x, .16f, .28f}, {.43f, .16f, .6f}); project(a, x - .43f, x + .43f, 1.54f, 0, .1f, false); m.insert(m.end(), a.begin(), a.end()); } });
}

static ID3D11ShaderResourceView* makeTexture(const tex::Image& im) {
    D3D11_TEXTURE2D_DESC d{(UINT)im.w, (UINT)im.h, 0, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET, 0, D3D11_RESOURCE_MISC_GENERATE_MIPS};
    ID3D11Texture2D* t = nullptr; ID3D11ShaderResourceView* v = nullptr;
    if (im.w > 0 && SUCCEEDED(g_dev->CreateTexture2D(&d, nullptr, &t))) { g_ctx->UpdateSubresource(t, 0, nullptr, im.px.data(), im.w * 4, 0); g_dev->CreateShaderResourceView(t, nullptr, &v); t->Release(); if (v) g_ctx->GenerateMips(v); }
    return v;
}
static uint64_t hashOf(const Mesh& m) { uint64_t h = 0xcbf29ce484222325ull; const uint32_t* p = (const uint32_t*)m.data(); for (size_t i = 0; i < m.size() * sizeof(Vertex) / 4; i++) h = (h ^ p[i]) * 0x100000001b3ull; return h; }
static void setShape(Editor& e, const Mesh& m) { e.shape = m; e.shapeHash = hashOf(m); if (m.empty()) { drop(e.mesh.vb); e.mesh.count = 0; } else e.mesh.set(m); }
// A face for the preview: one alone goes into the first corner of a sheet, and see-through means nothing at all of its color.
static ID3D11ShaderResourceView* makeFace(tex::Image im) {
    if (im.w < 1) return nullptr;
    if (!content::isSheet(im)) { tex::Image one = tex::resize(im, 256, 256); im.w = im.h = 1024; im.px.assign(1024 * 1024 * 4, 0); for (size_t y = 0; y < 256; y++) memcpy(&im.px[y * 4096], &one.px[y * 1024], 1024); }
    for (size_t i = 0; i + 3 < im.px.size(); i += 4) for (size_t k = 0; k < 3; k++) im.px[i + k] = uint8_t(im.px[i + k] * im.px[i + 3] / 255);
    return makeTexture(im);
}
static bool sitsOnHead(const Editor& e) { return e.pool.empty() ? e.def.slot == sm::HEAD : e.pool == "Hat" || e.pool == "Hair"; }
static float fittedSize(const Editor& e, Vec size, bool both) {
    if (e.limb()) return std::clamp(limbScale(e.pool, both, size), .0001f, 1000.f);  // as tall as the game's own
    // Helmets are matched by depth, so horns, plumes and crests don't shrink the part that covers the head.
    return std::clamp(e.fit().size / (sitsOnHead(e) && size.z > .2f ? size.z : std::max({size.x, size.y, size.z, 1e-6f})), .0001f, 1000.f);
}
static void fitModel() {
    Editor& e = *g_edit; if (!e.def.model.empty() && e.pool.empty()) { e.def.scale = 1; for (int i = 0; i < 3; i++) e.def.pos[i] = e.def.rot[i] = 0; return; }  // where the game has it
    Vec size = e.mesh.hi - e.mesh.lo; for (int i = 0; i < 3; i++) e.def.pos[i] = e.def.rot[i] = 0;
    e.def.scale = fittedSize(e, size, e.print.both);
    if (e.pool.empty() && sitsOnHead(e)) e.def.pos[1] = .35f;  // on the head, clear of the face
}
static bool useModel(const std::string& bytes, bool fit) {
    Mesh m; std::string err; if (!loadFbx(bytes, m, err)) { say(err, true); return false; }
    setShape(*g_edit, m); g_edit->fbx = bytes; g_edit->def.model.clear(); g_edit->waiting.clear(); if (fit) { g_edit->print.both = g_edit->limb() && limbs::paired(g_edit->pool) && looksPaired(m); fitModel(); if (g_edit->print.head() || g_edit->pool == "Head Front") g_edit->print.face = g_edit->png.empty(); }
    return true;
}
static bool useTexture(const std::string& bytes, bool back = false) {
    tex::Image im = loadPng(bytes); auto* t = makeTexture(im);
    if (!t) { say(im.w ? "This image is too big for your graphics card." : std::string("This PNG couldn't be read: ") + stbi_failure_reason(), true); return false; }
    if (back) { t->Release(); g_edit->backPng = bytes; g_edit->backPicture = std::move(im); }
    else { drop(g_edit->texture); g_edit->texture = t; g_edit->png = bytes; g_edit->picture = std::move(im); }
    g_edit->reprint = true; return true;
}
// Something from the game as the model of an item. The game's files may still be on their way.
static void wantModel(Editor& e) { e.waiting = e.def.model; }
static std::shared_ptr<World> worldNow();
static bool takeModel(Editor& e) {
    auto w = worldNow(); if (e.waiting.empty() || !w) return true;
    std::string want = std::move(e.waiting); e.waiting.clear();
    try { Mesh m; tex::Image im; gameShape(w->files, w->catalog, *w->finder, want, fitFor(e.def.slot).anchor, m, im); setShape(e, m); if (e.png.empty()) { drop(e.texture); e.texture = makeTexture(im); e.picture = std::move(im); } return true; }
    catch (std::exception& x) { say(std::string("This model can't be used: ") + x.what(), true); return false; }
}
static bool setExtra(Addition& a, const std::string& bytes, std::string& err) { Mesh m; if (!loadFbx(bytes, m, err)) return false; a.fbx = bytes; a.hash = hashOf(m); a.mesh.set(m); a.shape = std::move(m); return true; }
static bool paintExtra(Addition& a, const std::string& bytes) { tex::Image im = loadPng(bytes); if (!im.w) return false; a.png = bytes; a.picture = std::move(im); a.madeKey.clear(); return true; }
// Capes for the extras that have one, as soon as the game's files are read. The ones that can't be used go.
static void takeCapes(Editor& e) {
    auto w = worldNow(); if (!w) return;
    for (size_t i = 0; i < e.more.size();) {
        Addition& a = *e.more[i]; if (a.waiting.empty()) { i++; continue; }
        try { Mesh m; tex::Image im; gameShape(w->files, w->catalog, *w->finder, std::exchange(a.waiting, {}), e.fit().anchor, m, im); a.hash = hashOf(m); a.mesh.set(m); a.shape = std::move(m); a.picture = std::move(im); a.madeKey.clear(); i++; }
        catch (std::exception& x) { say(std::string("This cape can't be used: ") + x.what(), true); e.more.erase(e.more.begin() + long(i)); e.def.extras.erase(e.def.extras.begin() + long(i)); }
    }
}
static void startExtras(Editor& e, const std::string& id, const path& folder) {
    e.more.clear(); for (size_t i = 0; i < e.def.extras.size();) {
        auto a = std::make_unique<Addition>(); const sm::Extra& x = e.def.extras[i]; std::string err; const std::string name = id + "." + std::to_string(x.number);
        if (!x.model.empty()) a->waiting = x.model; else if (!setExtra(*a, sm::readFile(folder / (name + ".fbx")), err)) { say("One of its models can't be used. " + err, true); e.def.extras.erase(e.def.extras.begin() + long(i)); continue; }
        if (std::string p = x.model.empty() ? sm::readFile(folder / (name + ".png")) : ""; !p.empty()) paintExtra(*a, p);
        e.more.push_back(std::move(a)); i++;
    }
    takeCapes(e);
}
static void start(Editor& e, const std::string& id, const path& folder) {
    g_edit = &e; drop(e.texture); drop(e.made); drop(e.shown); drop(e.shownBack); e.fbx.clear(); e.png.clear(); e.backPng.clear(); e.picture = {}; e.backPicture = {}; e.waiting.clear(); e.id = id; e.unsaved = false; setShape(e, {}); e.more.clear(); if (id.empty() || e.def.game) e.def.extras.clear();
    if (e.pool.empty()) setShape(e, simpleShape(e.def));
    if (id.empty()) return;
    std::string f = sm::readFile(folder / (id + ".fbx")), p = sm::readFile(folder / (id + ".png"));
    if (!f.empty()) useModel(f, false);
    if (!p.empty()) useTexture(p);
    if (e.pool.empty() && f.empty() && !e.def.model.empty()) { wantModel(e); takeModel(e); }
    if (std::string b = e.pool.empty() ? "" : sm::readFile(folder / (id + ".back.png")); !b.empty()) useTexture(b, true);
    startExtras(e, id, folder);
}
static void startItem(const sm::ItemDef& d, const std::string& id, const path& folder) { g_gear.def = d; start(g_gear, id, folder); }
static const char* const kNewNames[sm::SLOT_COUNT] = {"Custom Helmet", "Custom Chestplate", "Custom Leggings", "Custom Weapon"};
static void newItem() { sm::ItemDef d; d.name = kNewNames[d.slot]; d.custom = true; d.bends = sm::bendsUsually(d.slot); startItem(d, "", {}); }
static void startGear(const sm::ItemDef& d);
static void startPart(const content::NewPart& p, const std::string& id, const path& folder) {
    sm::ItemDef d; d.name = p.name; d.scale = p.scale; for (int i = 0; i < 3; i++) { d.pos[i] = p.pos[i]; d.rot[i] = p.rot[i]; }
    d.materialTint = 0; d.extras = p.extras; g_part.def = d; g_part.print = p; g_part.pool = p.pool; start(g_part, id, folder);
}
static void importFile(const path& p) {
    std::string ext = utf8(p.extension().wstring()); for (char& c : ext) c = (char)tolower(c);
    std::string bytes = sm::readFile(p);
    if (g_edit == &g_gear && g_gear.def.game) newItem();  // the game's own models stay as they are
    if (bytes.empty()) say("Couldn't open " + utf8(p.filename().wstring()), true);
    if (ext == ".fbx" && !bytes.empty() && g_edit->flat() && limbs::isPool(g_edit->pool)) { g_edit->print.model = true; g_edit->def.scale = 1; }  // a print becomes the real thing
    if (bytes.empty()) {}
    else if (ext == ".fbx" && g_edit->flat()) say("This kind of part is a picture. Import a .png, or pick a 3D kind of part first.", true);
    else if (ext == ".fbx") { if (useModel(bytes, true)) { g_edit->unsaved = true; say("Model imported. Use Position, Rotation and Size to line it up."); } }
    else if (ext == ".png") { if (useTexture(bytes)) { g_edit->unsaved = true; const bool head = g_edit->limb() && g_edit->pool == "Head Front" && g_edit->print.face; if (head) g_edit->print.face = false; say(head ? "Texture imported. If the head has no face in this picture, turn on \"The character's face goes on it\"." : "Texture imported."); } }
    else say("Only .fbx models and .png textures can be imported.", true);
}

static Mat itemMatrix() { const Editor& e = *g_edit; return placeAt(e.fit().anchor, e.def.pos, e.def.rot, e.def.scale); }
struct Drawn { const GpuMesh* mesh; Mat world; float color[3]; ID3D11ShaderResourceView* tex; float shine; int material; bool print = false, glass = false, face = false; const char* bone = nullptr; Soft* soft = nullptr; const std::vector<int>* made = nullptr; float ghost = 0; bool front = false; };  // made: several pieces, each of a material of its own. ghost: how solid it is, 0 for all of it. front: nothing hides it
static std::vector<int> madeOf(const Drawn& d) { return d.made ? *d.made : std::vector<int>{d.material}; }
static void follow(Soft& s) {  // into the pose shown now
    if (s.pose == g_poseNumber) return;
    s.pose = g_poseNumber; Mesh m = s.rest;
    for (size_t i = 0; i < m.size() && i < s.weights.size(); i++) { Vec p, n; for (int k = 0; k < 4; k++) if (float w = s.weights[i].w[k]; w > 0 && s.weights[i].bone[k] < g_pose.size()) { const Mat& b = g_pose[s.weights[i].bone[k]]; p = p + apply(b, m[i].p) * w; n = n + turn(b, m[i].n) * w; } m[i].p = p; m[i].n = norm(n); }
    s.now.set(m);
}
static void render(Target& t, Vec eye, Vec at, float fov, const std::vector<Drawn>& things, const float clear[4]) {
    D3D11_VIEWPORT vp{0, 0, (float)t.size, (float)t.size, 0, 1};
    g_ctx->OMSetRenderTargets(1, &t.rtv, t.dsv); g_ctx->ClearRenderTargetView(t.rtv, clear); g_ctx->ClearDepthStencilView(t.dsv, D3D11_CLEAR_DEPTH, 1, 0);
    g_ctx->RSSetViewports(1, &vp); g_ctx->RSSetState(g_raster); g_ctx->OMSetDepthStencilState(g_depthOn, 0); g_ctx->OMSetBlendState(nullptr, nullptr, ~0u);
    g_ctx->IASetInputLayout(g_layout); g_ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    g_ctx->VSSetShader(g_vs, nullptr, 0); g_ctx->PSSetShader(g_ps, nullptr, 0); g_ctx->GSSetShader(nullptr, nullptr, 0);
    g_ctx->VSSetConstantBuffers(0, 1, &g_cb); g_ctx->PSSetConstantBuffers(0, 1, &g_cb); g_ctx->PSSetConstantBuffers(13, 1, &g_madeCb); g_ctx->PSSetSamplers(0, 1, &g_sampler);
    Mat vpMat = mul(lookAt(eye, at), perspective(fov, 1, .05f, 200));
    std::vector<std::pair<Drawn, Constants>> glowing, ghosts;
    for (const Drawn& it : things) {
        Drawn d = it; if (!g_pose.empty()) {
            if (d.soft && !d.soft->weights.empty()) { follow(*d.soft); d.mesh = &d.soft->now; d.world = moveBy({0, 0, 0}); }
            else if (int b = d.bone ? g_bones.find(d.bone) : -1; b >= 0) d.world = mul(d.world, g_pose[size_t(b)]);
        }
        if (!d.mesh->vb) continue;
        const bool gear = d.material >= 0 && d.tex; if (gear) { const look::Made k = look::madeFrom(madeOf(d), float(std::fmod(ImGui::GetTime(), 3600)), true); g_ctx->UpdateSubresource(g_madeCb, 0, nullptr, &k, 0, 0); }
        if (!d.ghost) g_ctx->OMSetBlendState(d.face ? g_over : nullptr, nullptr, ~0u);
        Constants c{mul(d.world, vpMat), d.world, {d.color[0], d.color[1], d.color[2], d.face ? 0.f : 1.f}, {0, 0, d.ghost}, {d.tex ? 1.f : 0.f, gear ? 1.f : 0.f, d.shine, d.print ? 1.f : 0.f}, {eye.x, eye.y, eye.z, d.glass ? 0.f : 1.f}}; if (d.ghost) { ghosts.push_back({d, c}); continue; }
        g_ctx->UpdateSubresource(g_cb, 0, nullptr, &c, 0, 0); g_ctx->PSSetShaderResources(0, 1, &d.tex);
        UINT stride = sizeof(Vertex), off = 0; g_ctx->IASetVertexBuffers(0, 1, &d.mesh->vb, &stride, &off); g_ctx->Draw(d.mesh->count, 0);
        bool glows = false; if (gear) for (int m : madeOf(d)) glows = glows || sm::glowOf(madeOf(m)) > 0;
        if (glows) glowing.push_back({d, c});
    }
    // Light around what glows: thin shells, each a little bigger than the one before.
    g_ctx->OMSetBlendState(g_over, nullptr, ~0u);
    for (auto& [d, c] : glowing) {
        const look::Made k = look::madeFrom(madeOf(d), float(std::fmod(ImGui::GetTime(), 3600)), true); g_ctx->UpdateSubresource(g_madeCb, 0, nullptr, &k, 0, 0); g_ctx->PSSetShaderResources(0, 1, &d.tex); UINT stride = sizeof(Vertex), off = 0; g_ctx->IASetVertexBuffers(0, 1, &d.mesh->vb, &stride, &off);
        for (int i = 1; i <= 12; i++) { c.halo[0] = .022f * float(i); c.halo[1] = .085f * (1 - float(i) / 13); g_ctx->UpdateSubresource(g_cb, 0, nullptr, &c, 0, 0); g_ctx->Draw(d.mesh->count, 0); }
    }
    // See-through models: first only how near they are, then their looks, so just the outside shows and not every layer behind it.
    if (!ghosts.empty() && ghosts[0].first.front) g_ctx->ClearDepthStencilView(t.dsv, D3D11_CLEAR_DEPTH, 1, 0);
    for (int look = 0; look < 2 && !ghosts.empty(); look++) {
        g_ctx->OMSetBlendState(look ? g_over : g_unseen, nullptr, ~0u); g_ctx->OMSetDepthStencilState(look ? g_depthSame : g_depthOn, 0);
        for (auto& [d, c] : ghosts) {
            if (d.material >= 0 && d.tex) { const look::Made k = look::madeFrom(madeOf(d), float(std::fmod(ImGui::GetTime(), 3600)), true); g_ctx->UpdateSubresource(g_madeCb, 0, nullptr, &k, 0, 0); }
            UINT stride = sizeof(Vertex), off = 0; g_ctx->UpdateSubresource(g_cb, 0, nullptr, &c, 0, 0); g_ctx->PSSetShaderResources(0, 1, &d.tex); g_ctx->IASetVertexBuffers(0, 1, &d.mesh->vb, &stride, &off); g_ctx->Draw(d.mesh->count, 0);
        }
    }
    g_ctx->OMSetDepthStencilState(g_depthOn, 0);
    ID3D11ShaderResourceView* none = nullptr; g_ctx->PSSetShaderResources(0, 1, &none); g_ctx->OMSetBlendState(nullptr, nullptr, ~0u);
}
static Drawn itemDrawn() {
    Editor& e = *g_edit; const float g = e.texture ? 1.f : .75f; if (!e.pool.empty()) return {&e.mesh, itemMatrix(), {g, g, g}, e.texture, .25f, -1};
    // The very picture the game gets, with the material painted in.
    const std::string key = std::to_string((uintptr_t)e.picture.px.data()) + "|" + std::to_string(e.picture.w) + "|" + madeOf(e.material).id + "|" + std::to_string(e.def.materialTint); if (key != e.madeKey || !e.made) { drop(e.made); e.made = makeTexture(models::skin(e.picture.w ? &e.picture : nullptr, madeOf(e.material), e.def.materialTint)); e.madeKey = key; }
    return {&e.mesh, itemMatrix(), {1, 1, 1}, e.made, .25f, e.material};
}
// One of the extras, in its own look. plain: only its picture, for what the game colors later.
static Drawn extraDrawn(size_t i) {
    Editor& e = *g_edit; Addition& a = *e.more[i]; const sm::Extra& x = e.def.extras[i]; const bool gear = e.pool.empty(); const int m = models::materialsOf({x}, e.material)[1];
    std::string key = std::to_string(x.look) + "|" + madeOf(m).id + "|" + std::to_string(e.def.materialTint); for (float c : x.color) key += "|" + std::to_string(c);
    if (key != a.madeKey || !a.made) { drop(a.made); a.made = makeTexture(models::skin(a.picture.w ? &a.picture : nullptr, x, sm::gMaterials, e.material, e.def.materialTint, gear)); a.madeKey = key; }
    Drawn d{&a.mesh, extraPlace(x, e.fit().anchor, itemMatrix()), {1, 1, 1}, a.made, .25f, gear ? m : -1}; if (gear && x.look != sm::Extra::MATERIAL && x.look != sm::Extra::SAME) d.material = -1; return d;
}

// Fitting a model to the bones takes a moment, so it happens beside the window, and only once somebody looks at a pose.
struct Bending { std::future<Soft> job; Soft soft; bool done = false; }; static std::map<std::string, Bending> g_bending;
static Soft softFrom(const Bent& b) { Soft s; for (uint32_t i : b.mesh.idx) { auto& v = b.mesh.verts[i]; s.rest.push_back({onMannequin({v.p.x, v.p.y, v.p.z}), {v.n.x, v.n.y, -v.n.z}, v.u, v.v}); s.weights.push_back(b.weights[i]); } return s; }
template <class F> static Soft* bendingBy(const std::string& key, const Mesh& shape, bool settled, F&& make) {
    auto it = g_bending.find(key);
    if (it == g_bending.end()) {
        static std::shared_ptr<World> world; world = worldNow(); if (!settled || !world || !world->rig.ok() || shape.empty()) return nullptr;
        if (g_bending.size() > 24) for (auto q = g_bending.begin(); q != g_bending.end();) { if (q->second.done) { drop(q->second.soft.now.vb); q = g_bending.erase(q); } else ++q; }
        it = g_bending.emplace(key, Bending()).first; it->second.job = std::async(std::launch::async, [shape, make, w = world] { return softFrom(make(shape, *w)); });
    }
    Bending& b = it->second; if (!b.done && b.job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) { b.soft = b.job.get(); b.done = true; } return b.done ? &b.soft : nullptr;
}
static Soft* bending(const Mesh& shape, uint64_t hash, const Mat& place, rig::Use use, bool settled = true) { std::string key((const char*)&place, sizeof place); return bendingBy(key + std::to_string(hash) + char('0' + use), shape, settled, [place, use](const Mesh& m, const World& w) { return bendable(m, place, use, w.rig); }); }
static Soft* bendingLimb(const Mesh& shape, uint64_t hash, int limb, bool settled = true) { return bendingBy("limb" + std::to_string(limb) + "|" + std::to_string(hash), shape, settled, [limb](const Mesh& m, const World& w) { return bentLimb(m, limb, w.limbs, w.rig.skeleton); }); }
static const char* boneOfSlot(int slot) { return slot == sm::HEAD ? "Head" : slot == sm::TORSO ? "Spine2" : slot == sm::LEGS ? "Pelvis" : "RightHand"; }
static void hang(Drawn& d, const sm::ItemDef& def, const Mesh& shape, uint64_t hash, bool settled = true) {
    d.bone = boneOfSlot(def.slot);
    if (!g_pose.empty() && def.slot < sm::WEAPON && def.bends) d.soft = bending(shape, hash, d.world, useFor(def.slot), settled);
}
// The item being made and everything on it.
static void addItem(std::vector<Drawn>& v, bool settled) {
    Editor& e = *g_edit; takeCapes(e); auto put = [&](Drawn d, const Mesh& shape, uint64_t hash) { if (e.pool.empty()) hang(d, e.def, shape, hash, settled); else { const content::Spot* s = content::spotFor(e.pool); d.bone = boneFor(e.pool, s ? s->locator : -1); } v.push_back(d); };
    put(itemDrawn(), e.shape, e.shapeHash); for (size_t i = 0; i < e.more.size(); i++) put(extraDrawn(i), e.more[i]->shape, e.more[i]->hash);
}
static std::string renderIcon() {  // 128x128 PNG for the in-game menu, which adds the material's color
    static Target t; t.ensure(128);
    Mat m = itemMatrix(); Vec lo{1e30f, 1e30f, 1e30f}, hi = lo * -1, a = g_edit->mesh.lo, b = g_edit->mesh.hi;
    for (int i = 0; i < 8; i++) { Vec p = apply(m, {i & 1 ? b.x : a.x, i & 2 ? b.y : a.y, i & 4 ? b.z : a.z}); lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)}; hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)}; }
    Vec c = (lo + hi) * .5f, half = hi - c; float r = std::max(.05f, std::sqrt(dot(half, half)));
    const float clear[4] = {0, 0, 0, 0};
    render(t, c + norm({.5f, .35f, 1}) * (r * 3.4f), c, 34, [] { Drawn d = itemDrawn(); if (d.material >= 0) { d.material = -1; d.tex = g_edit->texture; } d.shine = .15f; std::vector<Drawn> v{d}; for (size_t i = 0; i < g_edit->more.size(); i++) v.push_back(extraDrawn(i)); return v; }(), clear);
    D3D11_TEXTURE2D_DESC d; t.color->GetDesc(&d); d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ID3D11Texture2D* s = nullptr; std::string out;
    if (FAILED(g_dev->CreateTexture2D(&d, nullptr, &s))) return out;
    g_ctx->CopyResource(s, t.color); D3D11_MAPPED_SUBRESOURCE map;
    if (SUCCEEDED(g_ctx->Map(s, 0, D3D11_MAP_READ, 0, &map))) {
        int n; if (uint8_t* p = stbi_write_png_to_mem((uint8_t*)map.pData, map.RowPitch, 128, 128, 4, &n)) { out.assign((char*)p, n); free(p); }
        g_ctx->Unmap(s, 0);
    }
    s->Release();
    return out;
}

// ---------------------------------------------------------------- finding the game, installing

static const wchar_t kExe[] = L"LEGO_Worlds_DX11.exe";
static path g_game; static std::vector<sm::ItemDef> g_items; static std::vector<content::NewPart> g_parts; static std::vector<content::NewCharacter> g_people;
static std::string lower(std::string s) { for (char& c : s) c = char(tolower(uint8_t(c))); return s; }
static bool isThere(const path& p) { std::error_code e; return sm::fs::exists(p, e); }
static path itemsDir() { return g_game / L"SurvivalMode" / L"items"; }
static path partsDir() { return modDir(g_game) / L"parts"; }
static path peopleDir() { return modDir(g_game) / L"characters"; }
static void refreshBiomes(); static unsigned g_listed = 0;  // goes up whenever the player's own things are read again
static void refreshItems() { g_listed++; refreshBiomes(); g_items.clear(); g_parts.clear(); g_people.clear(); if (g_game.empty()) return; g_items = sm::loadItems(itemsDir()); g_parts = loadParts(g_game); g_people = loadCharacters(g_game); }

// Reading the game's files and building the new ones takes a while, so it happens beside the window.
struct Job { std::thread worker; std::atomic<bool> running{false}, finished{false}; std::mutex lock; std::string step, error, done; Report report; bool built = false; } g_job;
static std::shared_ptr<World> g_world; static std::string g_worldError; static std::vector<std::string> g_notes; static bool g_noFlying = true, g_lookChanged = true, g_again = false, g_againAll = false;
static bool busy() { return g_job.running; }
static std::shared_ptr<World> worldNow() { return busy() ? nullptr : g_world; }
static std::string checkEverything(const World& w, const Progress& say);
// Which version of this app it is. Another one may fit and draw things differently, so nothing from before is used then.
static const std::string& appPrint() { static const std::string t = [] { std::wstring p(32768, 0); p.resize(GetModuleFileNameW(nullptr, &p[0], DWORD(p.size()))); return finished::Print().add(finished::load(path(p))).text(); }(); return t; }
// everything: fit and draw all of it again, and not only what changed.
static void startJob(bool build, const std::string& done, const path& reportTo = {}, const std::string& report = "", bool everything = false) {
    if (busy()) { g_again = g_again || build; g_againAll = g_againAll || everything; return; }
    if (g_job.worker.joinable()) g_job.worker.join();
    g_job.running = true; g_job.finished = false; g_job.error.clear(); g_job.done = done; g_job.built = build; g_job.step = "Starting";
    g_job.worker = std::thread([build, reportTo, report, everything, game = g_game] {
        auto step = [](const std::string& s) { std::lock_guard<std::mutex> l(g_job.lock); g_job.step = s; };
        try { if (!g_world) g_world = openWorld(game, step); if (build) g_job.report = rebuild(game, *g_world, step, everything, appPrint()); if (!reportTo.empty() && !sm::writeFile(reportTo, report + checkEverything(*g_world, step))) g_job.error = "Couldn't save the report there."; } catch (std::exception& e) { g_job.error = e.what(); }
        g_job.finished = true;
    });
}

static path findGame() {
    std::vector<path> roots;
    for (HKEY root : {HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE}) for (const wchar_t* key : {L"Software\\Valve\\Steam", L"SOFTWARE\\WOW6432Node\\Valve\\Steam"}) for (const wchar_t* value : {L"SteamPath", L"InstallPath"}) {
        wchar_t b[1024]; DWORD n = sizeof b;
        if (RegGetValueW(root, key, value, RRF_RT_REG_SZ, nullptr, b, &n) == ERROR_SUCCESS) roots.push_back(b);
    }
    for (size_t i = 0, n = roots.size(); i < n; i++) {  // other drives with Steam libraries
        std::istringstream in(sm::readFile(roots[i] / L"steamapps" / L"libraryfolders.vdf"));
        for (std::string line; std::getline(in, line);) {
            size_t k = line.find("\"path\""), a = k == line.npos ? k : line.find('"', k + 6), z = line.rfind('"');
            if (a == line.npos || z <= a) continue;
            std::string raw = line.substr(a + 1, z - a - 1), p;
            for (size_t c = 0; c < raw.size(); c++) { if (raw[c] == '\\' && c + 1 < raw.size()) c++; p += raw[c]; }
            roots.push_back(wide(p));
        }
    }
    for (auto& r : roots) {
        std::error_code ec;
        for (sm::fs::directory_iterator it(r / L"steamapps" / L"common", ec), end; !ec && it != end; it.increment(ec)) if (isThere(it->path() / kExe)) return it->path();
    }
    return {};
}
static std::string embeddedMod() {
    HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(1), RT_RCDATA);
    return r ? std::string((const char*)LockResource(LoadResource(nullptr, r)), SizeofResource(nullptr, r)) : "";
}
enum ModState { NOT_INSTALLED, INSTALLED, OUTDATED, FOREIGN };
static ModState modState() {
    if (!isThere(g_game / L"d3d11.dll")) return NOT_INSTALLED;
    std::string have = sm::readFile(g_game / L"d3d11.dll");
    if (have == embeddedMod()) return content::Files::outdated(g_game) ? OUTDATED : INSTALLED;
    return have.find("LWSM_SURVIVAL_MOD") != have.npos ? OUTDATED : FOREIGN;
}
static ModState g_state; static void clearHero();
static bool installed() { return g_state == INSTALLED || g_state == OUTDATED; }

// The small file that makes sure the game loads the mod. It only fits 64-bit games, and another mod's file is left alone.
static std::string embeddedLoader() { HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(3), RT_RCDATA); return r ? std::string((const char*)LockResource(LoadResource(nullptr, r)), SizeofResource(nullptr, r)) : ""; }
static bool ourLoader() { return sm::readFile(g_game / L"dinput8.dll").find("LWSM_SURVIVAL_LOADER") != std::string::npos; }
static bool writeLoader() {
    if (isThere(g_game / L"dinput8.dll") && !ourLoader()) return true;
    std::error_code ec; for (sm::fs::directory_iterator it(g_game, ec), end; !ec && it != end; it.increment(ec)) {
        if (lstrcmpiW(it->path().extension().c_str(), L".exe")) continue;
        std::ifstream f(it->path(), std::ios::binary); char b[4096] = {}; f.read(b, sizeof b); int at = 0; memcpy(&at, b + 60, 4); uint16_t machine = 0; if (b[0] == 'M' && at > 0 && at < 4000) memcpy(&machine, b + at + 4, 2);
        if (machine == 0x14c) return true;  // a 32-bit program here would trip over it
    }
    return sm::writeFile(g_game / L"dinput8.dll", embeddedLoader());
}

// Whether the game runs, and how the mod is doing in it.
struct Seen { bool running = false, dx9 = false; double seconds = 0; bool loaded = false, ready = false, opened = false, crashed = false; int care = 0; int directX = 0; double at = -99; };
static Seen g_seen;
static void lookAtGame() {
    if (g_game.empty() || ImGui::GetTime() - g_seen.at < 1.5) return;
    Seen s; s.at = ImGui::GetTime(); s.directX = settings::directX(); FILETIME began{}, now, a, b, c; GetSystemTimeAsFileTime(&now); auto num = [](const FILETIME& f) { return double((uint64_t(f.dwHighDateTime) << 32 | f.dwLowDateTime)) / 1e7; };
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0); PROCESSENTRY32W e{}; e.dwSize = sizeof e;
    for (BOOL ok = Process32FirstW(snap, &e); ok; ok = Process32NextW(snap, &e)) {
        std::string n = lower(utf8(e.szExeFile)); if (n.compare(0, 11, "lego_worlds") || n.find(".exe") == n.npos) continue;
        bool nine = n.find("dx11") == n.npos; if (s.running && nine) continue;  // the DirectX 11 one counts if both are there
        if (HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, e.th32ProcessID)) { if (GetProcessTimes(p, &began, &a, &b, &c)) s.seconds = num(now) - num(began); CloseHandle(p); }
        s.running = true; s.dx9 = nine;
    }
    CloseHandle(snap);
    WIN32_FILE_ATTRIBUTE_DATA d; if (GetFileAttributesExW((g_game / L"SurvivalMode" / L"log.txt").c_str(), GetFileExInfoStandard, &d) && (!s.running || num(d.ftLastWriteTime) > num(began) - 2)) {
        std::string log = sm::readFile(g_game / L"SurvivalMode" / L"log.txt"); s.loaded = log.find("mod file opened") != log.npos; s.ready = log.find("overlay ready") != log.npos; s.opened = log.find("menu opened") != log.npos;
    }
    s.care = crash::careIn(modDir(g_game)); if (!s.running) s.crashed = isThere(modDir(g_game) / L"starting.txt");
    g_seen = s;
}
static void gameStatus() {
    lookAtGame(); if (!installed()) return;
    const Seen& s = g_seen; const ImVec4 good(.4f, .9f, .4f, 1), warn(1, .75f, .3f, 1); ImGui::PushTextWrapPos();
    if (s.running && s.dx9 && s.seconds > 8) ImGui::TextColored(warn, "LEGO Worlds is running in DirectX 9 mode, where Survival Mode can't show. Close it and start it again.%s", s.directX == 11 ? " It is set to DirectX 11 now." : "");
    else if (s.running && s.ready) ImGui::TextColored(good, "LEGO Worlds is running with Survival Mode. Press F8 or Insert in the game%s.", s.opened ? "" : " (Fn + F8 on many laptops)");
    else if (s.running && (s.loaded || s.seconds < 25)) ImGui::TextColored(good, "LEGO Worlds is starting.");
    else if (s.running) ImGui::TextColored(warn, "LEGO Worlds is running without Survival Mode. Close it, press \"Install again\", then start it from Steam. If it still says this, save a problem report.");
    else if (s.crashed) ImGui::TextColored(warn, "The game stopped while it was starting the last time. Next time the mod does less so it can start, until you press Install again. Please save a problem report first.");
    else if (s.ready) ImGui::TextDisabled("Survival Mode was running the last time you played.");
    else ImGui::TextDisabled("Not played with Survival Mode yet. This line tells you if it works while the game is running.");
    if (s.care && !s.crashed) ImGui::TextColored(warn, "The game crashed while starting before, so for now %s. \"Install again\" turns everything on.", crash::kCare[s.care]);
    ImGui::PopTextWrapPos();
    if (s.directX && s.directX != 11 && !(s.running && s.ready)) { ImGui::TextColored(warn, "The game is set to DirectX %d. Survival Mode needs DirectX 11.", s.directX); ImGui::SameLine(); if (ImGui::SmallButton("Set to DirectX 11")) { settings::setDirectX(11); g_seen.at = -99; } }
}
static void setGame(const path& p) {
    if (busy()) { say("One moment, still working.", true); return; }
    g_game = p; g_world.reset(); g_worldError.clear(); g_notes.clear(); refreshItems(); clearHero(); g_lookChanged = true; if (p.empty()) return;
    g_state = modState(); g_noFlying = sm::readFile(modDir(p) / L"forge.txt").find("flying=1") == std::string::npos; startJob(false, "");
}
static void saveSettings() { sm::writeFile(modDir(g_game) / L"forge.txt", g_noFlying ? "flying=0\n" : "flying=1\n"); }
static void renewIcons() {  // items saved by an older version have one icon per material
    if (g_gear.unsaved) return;
    bool any = false; std::error_code ec; const std::vector<sm::ItemDef> items = g_items;
    for (auto& d : items) {
        std::string id = d.id.substr(7); if (isThere(itemsDir() / sm::iconName(id))) continue;
        startItem(d, id, itemsDir()); sm::writeFile(itemsDir() / sm::iconName(id), renderIcon()); any = true;
        for (const char* m : {"wood", "stone", "iron", "gold", "crystal", "obsidian"}) sm::fs::remove(itemsDir() / (id + ".icon-" + m + ".png"), ec);
    }
    if (any) newItem();
}
static void install() {
    std::error_code ec; sm::fs::create_directories(itemsDir(), ec); renewIcons(); saveSettings(); for (auto* f : {L"careful.txt", L"starting.txt", L"content.off"}) { std::error_code e2; sm::fs::remove(modDir(g_game) / f, e2); }
    if (ec || !sm::writeFile(g_game / L"d3d11.dll", embeddedMod()) || !writeLoader()) say("Windows wouldn't let me write to the game folder. Close LEGO Worlds and try again.", true);
    else {
        int was = settings::directX(); if (was && was != 11) sm::writeFile(modDir(g_game) / L"directx.txt", std::to_string(was)); settings::setDirectX(11); g_seen.at = -99;
        startJob(true, "Installed. Start LEGO Worlds from Steam and press F8 or Insert in the game.", {}, "", true);
    }
    g_state = modState();
}
static void uninstall() {
    if (busy()) { say("One moment, still working.", true); return; }
    std::error_code ec; g_state = modState(); std::string err;
    try { removePatch(g_game); } catch (std::exception& e) { err = e.what(); }
    if (installed()) sm::fs::remove(g_game / L"d3d11.dll", ec);
    if (ourLoader()) { std::error_code e2; sm::fs::remove(g_game / L"dinput8.dll", e2); if (e2) err = "dinput8.dll"; }
    if (std::string was = sm::readFile(modDir(g_game) / L"directx.txt"); err.empty() && !was.empty()) { settings::setDirectX(atoi(was.c_str())); sm::fs::remove(modDir(g_game) / L"directx.txt", ec); }
    g_state = modState();
    if (g_state == NOT_INSTALLED && err.empty()) say("Removed. Everything you made is kept in the SurvivalMode folder in case you reinstall.");
    else say("Couldn't remove the mod. Close LEGO Worlds and try again.", true);
}
static void addToGame(const std::string& name) { if (installed()) startJob(true, name + " is in the game. Restart LEGO Worlds if it is running."); else say(name + " is saved. Press Install on the first tab to put it in the game."); }
static std::string freeId(const std::string& name, const path& dir, const char* fallback) { std::string base = sm::safeId(name), id; if (base.empty()) base = fallback; id = base; for (int n = 2; isThere(dir / (id + ".txt")); n++) id = base + "_" + std::to_string(n); return id; }
static bool ready() { if (g_game.empty()) say("Pick your LEGO Worlds folder on the Install tab first.", true); return !g_game.empty(); }
// The files of the models on an item: <item>.<number>.fbx and .png. keep: the ones it still has.
static void removeExtras(const path& dir, const std::string& id, const std::vector<sm::Extra>* keep = nullptr) {
    std::error_code ec; std::vector<path> gone; for (sm::fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string f = utf8(it->path().filename().wstring()); if (f.compare(0, id.size() + 1, id + ".")) continue;
        const std::string rest = f.substr(id.size() + 1), n = rest.substr(0, rest.find('.')); if (n.empty() || n.find_first_not_of("0123456789") != n.npos || (rest != n + ".fbx" && rest != n + ".png")) continue;
        bool stays = false; if (keep) for (auto& e : *keep) stays = stays || (e.model.empty() && std::to_string(e.number) == n); if (!stays) gone.push_back(it->path());
    }
    for (auto& p : gone) sm::fs::remove(p, ec);
}
static bool saveFiles(const path& dir, const std::string& id, const std::string& text) {
    std::error_code ec; sm::fs::create_directories(dir, ec); bool ok = true;
    static const std::string none; const bool back = g_edit->flat() && g_edit->pool == "Body Front" && g_edit->print.back == content::BACK_OWN;
    for (auto& f : {std::pair<const char*, const std::string*>{".fbx", &g_edit->fbx}, {".png", &g_edit->png}, {".back.png", back ? &g_edit->backPng : &none}}) if (!f.second->empty()) ok = ok && sm::writeFile(dir / (id + f.first), *f.second); else sm::fs::remove(dir / (id + f.first), ec);
    removeExtras(dir, id, &g_edit->def.extras); for (size_t i = 0; i < g_edit->more.size(); i++) if (const Addition& a = *g_edit->more[i]; g_edit->def.extras[i].model.empty()) for (auto& f : {std::pair<const char*, const std::string*>{".fbx", &a.fbx}, {".png", &a.png}}) { const path to = dir / (id + "." + std::to_string(g_edit->def.extras[i].number) + f.first); if (!f.second->empty()) ok = ok && sm::writeFile(to, *f.second); else sm::fs::remove(to, ec); }
    ok = ok && sm::writeFile(dir / (id + ".txt"), text);  // last: only finished things are used
    if (!ok) { say("Couldn't save into the game folder.", true); return false; }
    g_edit->id = id; g_edit->unsaved = false; refreshItems(); return true;
}
static void saveItem() {
    if (!ready()) return;
    Editor& e = g_gear; g_edit = &e;
    if (e.def.game) { std::error_code ec; sm::fs::create_directories(gearDir(g_game), ec); sm::sanitize(e.def); if (!sm::writeFile(gearDir(g_game) / (e.def.id + ".txt"), sm::itemToText(e.def))) say("Couldn't save into the game folder.", true); else { e.unsaved = false; addToGame(e.def.name); } return; }
    std::string id = e.id.empty() ? freeId(e.def.name, itemsDir(), "item") : e.id; sm::sanitize(e.def);
    std::error_code ec; sm::fs::create_directories(itemsDir(), ec); sm::writeFile(itemsDir() / sm::iconName(id), renderIcon());
    if (saveFiles(itemsDir(), id, sm::itemToText(e.def))) addToGame(e.def.name);
}
static void savePart() {
    if (!ready()) return;
    Editor& e = g_part; g_edit = &e; if (e.flat() ? e.png.empty() : e.fbx.empty()) { say(e.flat() ? "Import a .png picture first." : "Import an .fbx model first.", true); return; }
    content::NewPart p = e.print; if (e.flat() && e.pool == "Body Front" && p.back == content::BACK_OWN && e.backPng.empty()) { say("Import a picture for the back, or set the back to Plain.", true); return; }
    p.id = e.id.empty() ? freeId(e.def.name, partsDir(), "part") : e.id; sm::sanitize(e.def); p.name = e.def.name; p.pool = e.pool; p.model = e.limb(); p.both = p.model && p.both; p.extras = e.flat() ? std::vector<sm::Extra>() : e.def.extras; p.scale = e.def.scale; for (int i = 0; i < 3; i++) { p.pos[i] = e.def.pos[i]; p.rot[i] = e.def.rot[i]; }
    if (saveFiles(partsDir(), p.id, content::toText(p))) { g_lookChanged = true; addToGame(p.name); }
}
static bool pickFile(const wchar_t* title, const wchar_t* filter, bool save, const wchar_t* ext, path& out, const wchar_t* name = L"survival-mode-report.txt") {
    wchar_t b[2048] = L""; if (save) wcscpy(b, name);
    OPENFILENAMEW o{}; o.lStructSize = sizeof o; o.hwndOwner = g_window; o.lpstrFilter = filter; o.lpstrFile = b; o.nMaxFile = 2048; o.lpstrTitle = title; o.lpstrDefExt = ext;
    o.Flags = OFN_NOCHANGEDIR | OFN_EXPLORER | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    BOOL ok = save ? GetSaveFileNameW(&o) : GetOpenFileNameW(&o);
    // The dialog swallowed input meanwhile, so forget any key or button that looked held.
    ImGui::GetIO().ClearEventsQueue(); ImGui::GetIO().ClearInputKeys(); ImGui::GetIO().AddMouseButtonEvent(0, false);
    if (!ok) return false;
    out = b; return true;
}
static std::string checkEverything(const World& w, const Progress& say) {  // which of the game's parts and items can't be read
    std::ostringstream o; int bad = 0, good = 0; size_t n = 0; std::set<std::string> done; o << "\nParts and items that can't be shown:\n"; const auto& c = w.catalog;
    auto test = [&](const std::string& name, auto&& find) { if (++n % 100 == 0) say("Checking parts (" + std::to_string(n) + ")"); std::string where; try { content::ModelFile f = find(); where = f.file + " " + f.object; if (!done.insert(where).second) return; if (readModel(w.files, f).bits.empty()) throw content::Problem("nothing to show"); good++; } catch (std::exception& e) { if (bad++ < 400) o << "  " << name << ": " << e.what() << "  " << where << "\n"; } };
    for (auto& p : c.parts) { auto& pool = c.pools[size_t(p.pool)]; if (!pool.body && pool.name != "FaceTex" && !p.main.path.empty()) test(pool.name + " " + p.main.path + " " + p.special, [&] { return w.finder->part(p.main.path, p.special); }); }
    for (auto& i : c.items.all) if (c.items.lasting(i)) test("item " + i.id, [&] { return w.finder->item(i, c.items.folders); });
    o << good << " fine, " << bad << " not\n";
    // What the mod takes each of the game's items for.
    std::string is[7]; for (auto& i : c.items.all) { std::string& to = is[i.block.empty() ? 6 : c.items.lasting(i) ? 0 : c.items.makeable(i) ? 1 : c.items.food(i) ? 2 : sm::gamesTool(i.id) ? 4 : c.items.says(i, {"CONSUMABLE"}) || content::GameItems::hatches(i) ? 3 : i.kind == content::GameItem::WORN ? 5 : 6]; to += (to.empty() ? "" : ", ") + i.id; }
    const char* const what[] = {"Gear that turns up and can be made", "Gear that can only be made", "Food", "What there is a number of", "The game's own tools", "Worn", "Not things of their own"}; o << "\nThe game's items:\n"; for (int k = 0; k < 7; k++) o << "  " << what[k] << ": " << is[k] << "\n"; return o.str();
}
// What Windows itself wrote down about the game's crashes: the time, the file that failed, and where in it.
static std::string windowsRecord() {
    std::ostringstream o; HANDLE h = OpenEventLogW(nullptr, L"Application"); if (!h) return "  Windows' list can't be read\n";
    std::vector<DWORD> room(0x40000 / 4); DWORD got, need; int found = 0, looked = 0; FILETIME ft; GetSystemTimeAsFileTime(&ft); const uint64_t now = ((uint64_t(ft.dwHighDateTime) << 32 | ft.dwLowDateTime) / 10000000) - 11644473600ull;
    while (found < 6 && looked < 60000 && ReadEventLogW(h, EVENTLOG_SEQUENTIAL_READ | EVENTLOG_BACKWARDS_READ, 0, room.data(), DWORD(room.size() * 4), &got, &need) && got) {
        const uint8_t *p = (const uint8_t*)room.data(), *end = p + got; bool old = false;
        while (p + sizeof(EVENTLOGRECORD) <= end && found < 6) {
            const auto& r = *(const EVENTLOGRECORD*)p; if (r.Length < sizeof r || p + r.Length > end) break;
            looked++; if (r.TimeGenerated + 14 * 86400ull < now) { old = true; break; }
            const DWORD id = r.EventID & 0xffff; std::wstring source = (const wchar_t*)(p + sizeof r);
            if ((id == 1000 && source == L"Application Error") || (id == 1002 && source == L"Application Hang")) {
                std::vector<std::string> v; const wchar_t *s = (const wchar_t*)(p + r.StringOffset), *stop = (const wchar_t*)(p + r.Length); for (int i = 0; i < r.NumStrings && s < stop; i++) { v.push_back(utf8(s)); s += wcslen(s) + 1; }
                if (!v.empty() && lower(v[0]).find("lego_worlds") != std::string::npos) {
                    time_t t = r.TimeGenerated; char when[40] = ""; if (tm* l = localtime(&t)) strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S", l);
                    o << "  " << when << "  " << v[0]; if (id == 1002) o << " stopped responding\n"; else if (v.size() > 7) o << ": error " << v[6] << " in " << v[3] << " " << v[4] << " at " << v[7] << "\n"; else o << " crashed\n";
                    found++;
                }
            }
            p += r.Length;
        }
        if (old) break;
    }
    CloseEventLog(h); return found ? o.str() : "  none in the last two weeks\n";
}
static std::string ourFiles() {  // what the app has put into the game
    std::ostringstream o; for (auto& p : content::Files::patches(g_game)) if (content::Files::isOurs(p.second)) try { dat::Archive a(p.second.c_str(), true); o << utf8(p.second.filename().wstring()) << ":\n"; for (auto& f : a.names) o << "  " << f << "\n"; } catch (std::exception& e) { o << "  " << e.what() << "\n"; }
    for (auto& d : {partsDir(), peopleDir(), itemsDir()}) { std::error_code ec; for (sm::fs::directory_iterator it(d, ec), end; !ec && it != end; it.increment(ec)) if (it->path().extension() == L".txt") { std::string t = sm::readFile(it->path()); for (char& c : t) if (c == '\n') c = ';'; o << "  " << utf8(it->path().stem().wstring()) << ": " << t.substr(0, 1500) << "\n"; } }
    return o.str();
}
static void saveReport() {  // names, sizes, settings, the mod's own logs and Windows' list of the game's crashes; no game files and no personal folders
    path to; if (!pickFile(L"Save problem report", L"Text file\0*.txt\0", true, L"txt", to)) return;
    std::ostringstream o; std::error_code ec;
    o << "Survival Mode report\nmod state: " << modState() << "\n\nGame folder:\n";
    for (sm::fs::directory_iterator it(g_game, ec), end; !ec && it != end; it.increment(ec)) { std::error_code e2; o << "  " << utf8(it->path().filename().wstring()) << "  " << (it->is_directory(e2) ? 0 : it->file_size(e2)) << "\n"; }
    o << "\nLast problems:\n" << g_worldError << "\n"; for (auto& n : g_notes) o << n << "\n";
    o << "\nLog from the last time the game ran:\n" << sm::readFile(g_game / L"SurvivalMode" / L"log.txt");
    for (auto& f : {std::pair{L"crash.txt", "Errors seen that time"}, std::pair{L"log_before.txt", "Log from the time before"}, std::pair{L"crash_before.txt", "Errors seen the time before"}, std::pair{L"careful.txt", "Careful start"}}) if (std::string t = sm::readFile(g_game / L"SurvivalMode" / f.first); !t.empty()) o << "\n" << f.second << ":\n" << t << "\n";
    o << "\nCrashes Windows wrote down:\n" << windowsRecord() << "\nMade with the app:\n" << ourFiles();
    lookAtGame(); o << "\nDirectX setting: " << g_seen.directX << "\nLoader: " << (ourLoader() ? "there" : isThere(g_game / L"dinput8.dll") ? "another mod's file" : "missing") << "\nGame running: " << (g_seen.running ? g_seen.dx9 ? "yes, DirectX 9" : "yes, DirectX 11" : "no") << "\n";
    if (!busy() && g_worldError.empty()) startJob(false, "Report saved.", to, o.str()); else say(sm::writeFile(to, o.str()) ? "Report saved." : "Couldn't save the report there.", false);
}

// ---------------------------------------------------------------- windows

static void installTab() {
    ImGui::Spacing();
    if (g_game.empty()) ImGui::TextWrapped("LEGO Worlds wasn't found automatically. Press \"Choose game folder\" and pick LEGO_Worlds_DX11.exe.");
    else {
        ImGui::TextWrapped("Game: %s", utf8(g_game.wstring()).c_str());
        const char* text[] = {"Survival Mode is not installed.", "Survival Mode is installed.", "An older Survival Mode is installed.", "Another mod is already using d3d11.dll here (ReShade, for example). Remove it first; both can't run together."};
        ImGui::TextColored(g_state == INSTALLED ? ImVec4(.4f, .9f, .4f, 1) : ImVec4(1, .75f, .3f, 1), "%s", text[g_state]);
        gameStatus();
        if (g_world && !busy()) ImGui::TextDisabled("%zu characters, %zu weapons and tools, %d materials and %zu %s read. %s", g_world->catalog.chars.size(), size_t(std::count_if(g_world->gear.begin(), g_world->gear.end(), [](auto& d) { return !d.hidden; })), sm::materialCount(), sm::gBiomes.size(), sm::gBiomes.size() == 1 ? "biome" : "biomes", g_realBody ? "Previews use the game's own character model." : "Previews use a simple figure.");
        if (!g_worldError.empty()) { ImGui::PushTextWrapPos(); ImGui::TextColored({1, .5f, .4f, 1}, "%s", g_worldError.c_str()); ImGui::PopTextWrapPos(); }
        ImGui::Spacing(); ImGui::BeginDisabled(busy());
        ImGui::BeginDisabled(g_state == FOREIGN);
        if (ImGui::Button(g_state == OUTDATED ? "Update" : g_state == INSTALLED ? "Install again" : "Install", {200, 44})) install();
        ImGui::EndDisabled(); ImGui::SameLine();
        ImGui::BeginDisabled(!installed());
        if (ImGui::Button("Uninstall", {200, 44})) uninstall();
        ImGui::SetItemTooltip("Switch survival mode off in the game first (F8). That gives you the game's own\nweapons and tools back in place of the ones made of materials.");
        ImGui::EndDisabled();
        if (ImGui::Checkbox("Take flying out of the game", &g_noFlying)) { saveSettings(); say(g_noFlying ? "You no longer fly, from the next time the game starts." : "Flying is back, from the next time the game starts."); }
        ImGui::EndDisabled();
    }
    ImGui::Spacing(); ImGui::BeginDisabled(busy());
    if (ImGui::Button("Choose game folder", {200, 0})) { path p; if (pickFile(L"Pick LEGO_Worlds_DX11.exe", L"LEGO Worlds\0LEGO_Worlds_DX11.exe\0", false, L"exe", p)) { say("Game folder set."); setGame(p.parent_path()); } }
    if (!g_game.empty()) { ImGui::SameLine(); if (ImGui::Button("Save problem report", {200, 0})) saveReport(); }
    ImGui::EndDisabled();
    ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();
    ImGui::TextUnformatted("Playing");
    ImGui::BulletText("Close LEGO Worlds before you install or add something, then start it from Steam. If Steam asks, pick DirectX 11.");
    ImGui::BulletText("Press F8 or Insert in the game to open the Survival menu and switch the mode on.");
    ImGui::BulletText("Make gear from bricks in that menu, find it, buy it from the trader, or get it from characters who want an item for it. It is in your backpack like any other item.");
    ImGui::BulletText("Wounds don't heal by themselves. Eat something: hold food and attack, or use the Food page in that menu.");
    ImGui::BulletText("Each saved game has a survival mode of its own. The Settings page in that menu starts it over and says whether you keep your things when you are defeated.");
    ImGui::BulletText("Pick armor in the backpack to put it on or take it off. It shows on whoever you play as.");
    ImGui::BulletText("What a character you made has on is in the character editor once you unlock that character, and armor once you had it, in the material you had it in.");
    ImGui::BulletText("Armor starts to protect you after the first time you lose health.");
    if (!g_notes.empty() && !busy()) { ImGui::Spacing(); ImGui::SeparatorText("Notes"); ImGui::PushTextWrapPos(); for (auto& n : g_notes) ImGui::TextUnformatted(n.c_str()); ImGui::PopTextWrapPos(); }
}

static int g_posing = 0;
static void strikePose() {
    static const char* const kPoses[] = {"Standing", "Walking", "Arms up", "Arms forward", "Sitting", "Bowing"}; if (g_bones.bones.empty()) { g_posing = 0; g_pose.clear(); return; }
    ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Pose"); ImGui::SameLine(); ImGui::SetNextItemWidth(170 * ImGui::GetFontSize() / 18); bool ch = ImGui::Combo("##pose", &g_posing, kPoses, IM_ARRAYSIZE(kPoses)); if (!ch && g_posing != 1) return;
    std::map<std::string, std::array<double, 3>> t; const double s = std::sin(ImGui::GetTime() * 4); auto both = [&](const char* b, double x, double out = 0) { t[std::string("Left") + b] = {x, 0, out}; t[std::string("Right") + b] = {x, 0, -out}; };
    switch (g_posing) {
        case 1: t["LeftUpLeg"] = {32 * s, 0, 0}; t["RightUpLeg"] = {-32 * s, 0, 0}; t["LeftLeg"] = {-14 + 14 * s, 0, 0}; t["RightLeg"] = {-14 - 14 * s, 0, 0}; t["LeftArm"] = {-34 * s, 0, 0}; t["RightArm"] = {34 * s, 0, 0}; both("ForeArm", 14); t["Spine1"] = {0, 5 * s, 0}; break;
        case 2: both("Arm", 150, -10); both("ForeArm", 10); break;
        case 3: both("Arm", 60); both("ForeArm", 15); break;
        case 4: both("UpLeg", 85); both("Leg", -80); both("Arm", 25); both("ForeArm", 25); break;
        case 5: t["SpineBase"] = {-20, 0, 0}; t["Spine1"] = {-16, 0, 0}; t["Spine2"] = {-10, 0, 0}; both("Arm", 25); break;
    }
    g_pose.clear(); g_poseNumber++; if (g_posing) for (auto& m : rig::posed(g_bones, t)) g_pose.push_back(inView(m));
}
static void view(const std::vector<Drawn>& things, const std::vector<std::string>* missing = nullptr) {
    static float yaw = 25, pitch = 12, dist = 9; static Target t;
    ImVec2 avail = ImGui::GetContentRegionAvail(); float side = std::max(64.f, std::min(avail.x, avail.y - 40 - (g_bones.bones.empty() ? 0 : ImGui::GetFrameHeightWithSpacing()) - (missing && !missing->empty() ? 26 + 40 * float(std::min<size_t>(3, missing->size())) : 0)));
    t.ensure(std::clamp((int)side * 2, 128, 2048));
    float ry = yaw * .0174533f, rp = pitch * .0174533f; Vec at{0, 2.35f, 0}; const float bg[4] = {.16f, .18f, .23f, 1};
    render(t, at + Vec{std::sin(ry) * std::cos(rp), std::sin(rp), std::cos(ry) * std::cos(rp)} * dist, at, 38, things, bg);
    g_ctx->OMSetRenderTargets(1, &g_backView, nullptr);
    ImGui::Image((ImTextureID)t.srv, {side, side});
    ImGui::SetCursorScreenPos(ImGui::GetItemRectMin()); ImGui::InvisibleButton("orbit", {side, side});
    if (ImGui::IsItemActive()) { yaw -= ImGui::GetIO().MouseDelta.x * .5f; pitch = std::clamp(pitch + ImGui::GetIO().MouseDelta.y * .5f, -85.f, 85.f); }
    if (ImGui::IsItemHovered()) dist = std::clamp(dist * (1 - ImGui::GetIO().MouseWheel * .1f), 2.f, 30.f);
    ImGui::TextDisabled("Drag to turn, scroll to zoom."); strikePose();
    if (missing && !missing->empty()) { ImGui::PushTextWrapPos(); ImGui::TextColored({1, .75f, .3f, 1}, "Not shown here:"); for (size_t i = 0; i < std::min<size_t>(3, missing->size()); i++) ImGui::TextUnformatted((*missing)[i].c_str()); ImGui::PopTextWrapPos(); }
}
// The mannequin, with pictures and colors swapped in per body part.
struct Dress { ID3D11ShaderResourceView* tex = nullptr; bool colored = false; float color[3] = {1, 1, 1}; bool hidden = false; };
static std::vector<Drawn> bodyDrawn(const std::map<std::string, Dress>& dress, bool ownHead = false) {  // ownHead: the head is the player's, and the face is on that
    std::vector<Drawn> v; bool face = dress.count("FaceTex");
    for (auto& b : g_body) {
        if (ownHead && (b.pool == "FaceTex" || b.pool == "DefaultFace")) continue;
        if (b.pool == (face ? "DefaultFace" : "FaceTex")) continue;
        if (auto h = dress.find(b.pool); h != dress.end() && h->second.hidden) continue;
        Drawn d{&b.mesh, scaleBy(1), {b.color[0], b.color[1], b.color[2]}, nullptr, .25f, -1}; d.soft = &b.soft; d.bone = "Head"; d.print = b.pool != "FaceTex"; if (!d.print) { d.face = true; std::fill_n(d.color, 3, 1.f); } auto it = dress.find(b.pool);
        if (it == dress.end()) {  // the other half of a pair shares its colors
            bool left = !b.pool.compare(0, 5, "Left "); it = dress.find(left ? "Right " + b.pool.substr(5) : b.pool == "Head Back" ? "Head Front" : b.pool == "Body Back" ? "Body Front" : "");
            if (it != dress.end()) { if (left) d.tex = it->second.tex; if (it->second.colored) std::copy_n(it->second.color, 3, d.color); }
        } else { d.tex = it->second.tex; if (it->second.colored) std::copy_n(it->second.color, 3, d.color); }
        v.push_back(d);
    }
    return v;
}
// A number that is typed in, or changed by dragging its letter.
static bool number(const char* letter, float& v, float step, float lo, float hi, const char* fmt, float width) {
    ImGui::PushID(letter); bool ch = false; const float tag = ImGui::GetFrameHeight();
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {0, ImGui::GetStyle().FramePadding.y}); ImGui::Button(letter, {tag, 0}); ImGui::PopStyleVar();
    if (ImGui::IsItemHovered() || ImGui::IsItemActive()) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    if (ImGui::IsItemActive() && ImGui::GetIO().MouseDelta.x != 0) { v += ImGui::GetIO().MouseDelta.x * step; ch = true; }
    ImGui::SetItemTooltip("Type a number, or drag this sideways");
    ImGui::SameLine(0, 0); ImGui::SetNextItemWidth(width - tag); ch |= ImGui::InputFloat("##v", &v, 0, 0, fmt); ImGui::PopID();
    if (!std::isfinite(v)) v = lo > 0 ? 1.f : 0.f;
    if (ch && !ImGui::IsItemActive()) v = std::clamp(v, lo, hi); else if (v > hi) v = hi; else if (v < lo && lo < 0) v = lo;
    return ch;
}
static bool numbers(const char* label, float* v, int n, float step, float lo, float hi, const char* fmt, float labelWidth = 110) {
    static const char* const letters[] = {"X", "Y", "Z"}; bool ch = false; ImGui::PushID(label); const float gap = 4, w = (ImGui::GetContentRegionAvail().x - labelWidth - gap * 2) / 3;
    for (int i = 0; i < n; i++) { if (i) ImGui::SameLine(0, gap); ch |= number(letters[i], v[i], step, lo, hi, fmt, w); }
    ImGui::SameLine(0, gap + float(3 - n) * (w + gap)); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(label); ImGui::PopID(); return ch;
}
static bool sizeField(float& v, float lo, float hi, const char* fmt, float labelWidth = 110) {
    const float gap = 4, w = (ImGui::GetContentRegionAvail().x - labelWidth - gap * 2) / 3; ImGui::PushID("size"); bool ch = number("S", v, std::max(.0001f, v * .01f), lo, hi, fmt, w);
    ImGui::SameLine(0, gap); if (ImGui::Button("-", {(w - gap) / 2, 0})) { v = std::max(lo, v / 1.05f); ch = true; } ImGui::SameLine(0, gap); if (ImGui::Button("+", {(w - gap) / 2, 0})) { v = std::min(hi, v * 1.05f); ch = true; }
    ImGui::SameLine(0, gap * 2 + w); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Size"); ImGui::PopID(); if (ch && v <= 0) v = lo; return ch;
}
// A slider with a box to type the number in.
static bool amount(const char* label, int& v, int lo, int hi, const char* fmt, float labelWidth = 110) {
    ImGui::PushID(label); const float all = ImGui::GetContentRegionAvail().x - labelWidth - 4, box = std::max(120.f, all * .34f); ImGui::SetNextItemWidth(all - box); bool ch = ImGui::SliderInt("##s", &v, lo, hi, fmt, ImGuiSliderFlags_AlwaysClamp);
    ImGui::SameLine(0, 4); ImGui::SetNextItemWidth(box); ch |= ImGui::InputInt("##n", &v, 1, 10); ImGui::SameLine(0, 4); ImGui::TextUnformatted(label); ImGui::PopID(); if (ch) v = std::max(lo, v); return ch;
}

// Every color the game uses, by name, next to a free choice of any other.
static bool colorChoice(float c[3]) {
    static char find[40]; bool ch = false; const float unit = ImGui::GetFontSize() / 18, sw = 24 * unit; if (ImGui::IsWindowAppearing()) find[0] = 0;
    ImGui::BeginGroup(); ImGui::TextUnformatted("The game's colors"); ImGui::SetNextItemWidth(330 * unit); ImGui::InputTextWithHint("##find", "Search by name", find, sizeof find); ImGui::BeginChild("swatches", {330 * unit, 300 * unit}, ImGuiChildFlags_Border);
    std::string want = lower(find); int id = 0;
    auto group = [&](const char* title, size_t n, auto&& at) {
        int col = 0; bool any = false; const int across = std::max(1, int(ImGui::GetContentRegionAvail().x / (sw + 4)));
        for (size_t i = 0; i < n; i++) {
            std::string name; const float* rgb; at(i, name, rgb); char hex[12]; snprintf(hex, sizeof hex, "#%02X%02X%02X", int(rgb[0] * 255 + .5f), int(rgb[1] * 255 + .5f), int(rgb[2] * 255 + .5f)); if (name.empty()) name = hex; if (!want.empty() && lower(name + " " + hex).find(want) == std::string::npos) continue;
            if (!any) { ImGui::SeparatorText(title); any = true; }
            bool list = !want.empty(); if (!list && col++ % across) ImGui::SameLine(0, 4); ImGui::PushID(id++);
            bool on = std::fabs(rgb[0] - c[0]) + std::fabs(rgb[1] - c[1]) + std::fabs(rgb[2] - c[2]) < .006f; if (on) { ImGui::PushStyleColor(ImGuiCol_Border, {1, 1, 1, 1}); ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 2); }
            if (ImGui::ColorButton("##s", {rgb[0], rgb[1], rgb[2], 1}, ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoDragDrop, {sw, sw})) { std::copy_n(rgb, 3, c); ch = true; }
            if (on) { ImGui::PopStyleVar(); ImGui::PopStyleColor(); }
            ImGui::SetItemTooltip("%s  %s", name.c_str(), hex); if (list) { ImGui::SameLine(); if (ImGui::Selectable(name.c_str())) { std::copy_n(rgb, 3, c); ch = true; } } ImGui::PopID();
        }
        return any;
    };
    bool any = false;
    if (g_world && !busy()) { auto shades = [](const std::vector<content::Shade>& v) { return [&v](size_t i, std::string& n, const float*& rgb) { n = v[i].name; rgb = v[i].rgb; }; }; any |= group("On the game's characters", g_world->shades.size(), shades(g_world->shades)); any |= group("Named character colors", g_world->colors.size(), shades(g_world->colors)); }
    any |= group("Bricks and materials", sm::gMaterials.size(), [](size_t i, std::string& n, const float*& rgb) { n = sm::gMaterials[i].name; rgb = sm::gMaterials[i].rgb; });
    if (!any) ImGui::TextDisabled("No color with that name.");
    ImGui::EndChild(); ImGui::EndGroup(); ImGui::SameLine();
    ImGui::BeginGroup(); ImGui::TextUnformatted("Any color"); ImGui::SetNextItemWidth(260 * unit); ch |= ImGui::ColorPicker3("##any", c, ImGuiColorEditFlags_NoSidePreview | ImGuiColorEditFlags_NoSmallPreview | ImGuiColorEditFlags_DisplayRGB | ImGuiColorEditFlags_DisplayHex | ImGuiColorEditFlags_Uint8 | ImGuiColorEditFlags_NoLabel); ImGui::EndGroup(); return ch;
}
// The color of one part: its own until the player picks another.
static bool colorField(bool& on, float c[3], const float* own) {
    bool ch = false; const float w = 74 * ImGui::GetFontSize() / 18;
    if (on ? ImGui::ColorButton("Change color", {c[0], c[1], c[2], 1}, ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoDragDrop, {w, ImGui::GetFrameHeight()}) : ImGui::Button("Color", {w, 0})) { if (!on && own) std::copy_n(own, 3, c); ImGui::OpenPopup("color"); }
    if (ImGui::BeginPopup("color")) { if (colorChoice(c)) { on = true; ch = true; } ImGui::BeginDisabled(!on); if (ImGui::Button("Back to its own color")) { on = false; ch = true; ImGui::CloseCurrentPopup(); } ImGui::EndDisabled(); ImGui::EndPopup(); }
    return ch;
}

static bool alignment(bool& changed) {  // import buttons and placement, shared by gear and parts
    Editor& e = *g_edit; path p; bool flat = e.flat(), cleared = false; const std::string gameModel = e.def.model;
    if (!flat) { if (ImGui::Button("Import .fbx") && pickFile(L"Pick a model", L"FBX model\0*.fbx\0", false, L"fbx", p)) importFile(p); ImGui::SameLine(); }
    if (ImGui::Button("Import .png") && pickFile(L"Pick a texture", L"PNG texture\0*.png\0", false, L"png", p)) importFile(p);
    ImGui::SameLine(); ImGui::BeginDisabled(e.fbx.empty() && e.png.empty() && e.def.model.empty());
    if (ImGui::Button("Clear")) { e.fbx.clear(); e.png.clear(); e.def.model.clear(); e.waiting.clear(); e.picture = {}; drop(e.texture); setShape(e, e.pool.empty() ? simpleShape(e.def) : Mesh()); e.def.scale = 1; for (int i = 0; i < 3; i++) e.def.pos[i] = e.def.rot[i] = 0; changed = cleared = true; }
    ImGui::EndDisabled();
    if (flat) {  // every character and the game itself start from this placement
        bool ch2 = numbers("Position", e.def.pos, 2, .005f, -20, 20, "%.3g"); ch2 |= sizeField(e.def.scale, .01f, 100, "%.4g"); const bool moved = e.def.pos[0] != 0 || e.def.pos[1] != 0 || e.def.scale != 1; auto& p2 = e.print;
        ImGui::BeginDisabled(!moved); if (ImGui::Button("Put back")) { e.def.pos[0] = e.def.pos[1] = 0; e.def.scale = 1; ch2 = true; } ImGui::EndDisabled(); ImGui::SetItemTooltip("In the middle, at its usual size");
        if (e.pool != "FaceTex") { ImGui::SameLine(); ch2 |= ImGui::Checkbox("Color behind it", &p2.behind); if (p2.behind) { ImGui::SameLine(); bool on = true; ch2 |= colorField(on, p2.base, nullptr); if (!on) { p2.behind = false; ch2 = true; } } }
        if (e.pool == "Body Front") {
            static const char* const kinds[] = {"Plain", "Its own picture", "Same as the front"}; ImGui::SeparatorText("Back"); ImGui::SetNextItemWidth(-110); ch2 |= ImGui::Combo("Shows", &p2.back, kinds, 3);
            if (p2.back == content::BACK_OWN) {
                if (ImGui::Button("Import .png for the back") && pickFile(L"Pick a picture for the back", L"PNG texture\0*.png\0", false, L"png", p)) { std::string b = sm::readFile(p); if (b.empty()) say("Couldn't open that picture.", true); else if (useTexture(b, true)) { ch2 = true; say("Picture for the back imported."); } }
                if (e.backPicture.w) { ImGui::PushID("back"); ch2 |= numbers("Position", p2.backPos, 2, .005f, -20, 20, "%.3g"); ch2 |= sizeField(p2.backScale, .01f, 100, "%.4g"); ImGui::PopID(); }
            }
        }
        if (ch2 || cleared) { e.reprint = true; changed = true; } return cleared;
    }
    changed |= numbers("Position", e.def.pos, 3, .01f, -20, 20, "%.2f"); changed |= numbers("Rotation", e.def.rot, 3, 1, -360, 360, "%.0f"); changed |= sizeField(e.def.scale, .0001f, 1000, "%.4g");
    ImGui::BeginDisabled(e.fbx.empty() && (gameModel.empty() || !e.pool.empty())); if (ImGui::Button(e.limb() ? "Fit to its place" : gameModel.empty() || !e.pool.empty() ? "Fit to character" : "Where the game has it")) { fitModel(); changed = true; } ImGui::EndDisabled();
    if (e.limb() && limbs::paired(e.pool)) { if (ImGui::Checkbox("The model has both sides", &e.print.both)) { fitModel(); changed = true; } ImGui::SetItemTooltip("On: the model has the left and the right one, next to each other.\nOff: it is the character's right one, and the left is its mirror image."); }
    return cleared;
}
static bool nameField(std::string& name) { char b[64]; snprintf(b, sizeof b, "%s", name.c_str()); if (!ImGui::InputText("Name", b, sizeof b)) return false; name = b; return true; }
// True once the player confirms.
static bool deleteButton(const char* what, const std::string& name, const char* also) {
    bool yes = false; ImGui::SameLine(); if (ImGui::Button("Delete", {90, 36})) ImGui::OpenPopup(what);
    if (ImGui::BeginPopupModal(what, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Delete %s? %s", name.c_str(), also);
        if (ImGui::Button("Delete", {120, 0})) { yes = true; ImGui::CloseCurrentPopup(); }
        ImGui::SameLine(); if (ImGui::Button("Keep it", {120, 0})) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    return yes;
}
static void removeFiles(const path& dir, const std::string& id) { std::error_code ec; for (const char* e : {".txt", ".fbx", ".png", ".back.png"}) sm::fs::remove(dir / (id + e), ec); removeExtras(dir, id); }
static const char* saveLabel(const std::string& id, bool unsaved) { return id.empty() ? "Add to game" : unsaved ? "Save changes" : "Saved"; }

static const struct { const char *pool, *name; bool model = false; } kPartKinds[] = {{"Hat", "Hat"}, {"Hair", "Hair"}, {"Torso_Attachment", "Back item"}, {"Cape", "Cape"}, {"SkinnedBeard", "Beard or neck"}, {"FaceTex", "Face"}, {"Head Front", "Head", true}, {"Body Front", "Body", true}, {"Right Arm", "Arms", true}, {"Right Hand", "Hands", true}, {"Hips", "Hips", true}, {"Right Leg", "Legs", true}, {"Body Front", "Torso print"}, {"Right Arm", "Arm print"}, {"Hips", "Hip print"}, {"Right Leg", "Leg print"}};
static const char* kindName(const std::string& pool, bool model = false) { for (auto& k : kPartKinds) if (pool == k.pool && k.model == model) return k.name; return pool.c_str(); }
// A dropdown with a search box, for the game's very long lists.
static bool pick(const char* label, const std::string& shown, size_t n, const std::function<std::string(size_t)>& name, size_t& out) {
    static char find[64]; bool chosen = false; ImGui::SetNextWindowSizeConstraints({260, 0}, {600, 420});
    if (!ImGui::BeginCombo(label, shown.c_str(), ImGuiComboFlags_HeightLargest)) return false;
    if (ImGui::IsWindowAppearing()) { find[0] = 0; ImGui::SetKeyboardFocusHere(); }
    ImGui::SetNextItemWidth(-1); ImGui::InputTextWithHint("##find", "Search", find, sizeof find);
    std::vector<size_t> hits; std::string want = lower(find); want.erase(want.find_last_not_of(' ') + 1); for (size_t i = 0; i < n; i++) if (want.empty() || lower(name(i)).find(want) != std::string::npos) hits.push_back(i);
    ImGui::BeginChild("hits", {0, std::min(320.f, (float(hits.size()) + .5f) * ImGui::GetTextLineHeightWithSpacing())}); ImGuiListClipper clip; clip.Begin(int(hits.size()));
    while (clip.Step()) for (int i = clip.DisplayStart; i < clip.DisplayEnd; i++) { ImGui::PushID(i); if (ImGui::Selectable(name(hits[size_t(i)]).c_str())) { out = hits[size_t(i)]; chosen = true; } ImGui::PopID(); }
    ImGui::EndChild(); if (chosen) ImGui::CloseCurrentPopup();
    ImGui::EndCombo(); return chosen;
}
static const std::string kTexDir = "Chars\\Super_Character_Texture\\";
static content::Bytes dataFor(const std::string& f) { return g_world && !busy() ? g_world->files.read(f) : throw content::Problem("not loaded"); }
// Pictures and models stay in memory for a while, so moving a part or changing its color is quick.
static std::map<std::string, tex::Image> g_pictures; static std::map<std::string, std::shared_ptr<GameModel>> g_models;
static const tex::Image& pictureFor(const std::string& file) { if (auto it = g_pictures.find(file); it != g_pictures.end()) return it->second; if (g_pictures.size() > 60) g_pictures.clear(); if (!g_world || busy()) throw content::Problem("not loaded"); return g_pictures[file] = picture(g_world->files, file); }
static const GameModel& modelFor(const content::ModelFile& f) { std::string k = f.file + "|" + f.object + "|" + f.picture; if (auto it = g_models.find(k); it != g_models.end()) return *it->second; if (g_models.size() > 60) g_models.clear(); auto m = std::make_shared<GameModel>(readModel(g_world->files, f)); return *(g_models[k] = m); }
static std::string facePicture(const content::Part& p) {  // a face is a small character of its own; its picture is named inside
    cd::File x(dataFor("CHARS\\SUPER_CHARACTER\\FACETEX\\" + content::upper(content::stem(p.main.path)) + ".CD")); auto* l = x.list("Texture"); return l && !l->empty() ? cd::readTexture((*l)[0]).path : "";
}
static tex::Image partPicture(const content::Part& p, const std::string& shortPath, const content::Choice* c) {
    bool face = g_world->catalog.pools[size_t(p.pool)].name == "FaceTex"; tex::Image im = pictureFor((face ? facePicture(p) : kTexDir + shortPath) + "_DX11.TEX"); if (c) content::change(im, *c, face); return im;
}

// limb: bones in place of a part of the body. part: which of limbs::Limb it is, for the player's own
struct Look { std::vector<int> made; GpuMesh mesh; Drawn drawn; ID3D11ShaderResourceView* tex = nullptr; bool item = false, limb = false; int part = -1; sm::ItemDef def; Mesh shape; uint64_t hash = 0; Mesh shell; GpuMesh shellMesh; uint64_t shellHash = 0; };  // shell: what the face is on, for a head
struct Dressed {
    std::vector<std::unique_ptr<Look>> looks; std::map<std::string, Dress> dress; std::vector<std::string> missing;
    void clear() { missing.clear(); for (auto& l : looks) { drop(l->mesh.vb); drop(l->shellMesh.vb); drop(l->tex); } looks.clear(); std::set<void*> gone; for (auto& d : dress) if (d.second.tex && gone.insert(d.second.tex).second) d.second.tex->Release(); dress.clear(); }
    const Look* head() const { for (auto& l : looks) if (l->part == limbs::HEAD) return l.get(); return nullptr; }
    std::vector<Drawn> drawn() const { const Look* h = head(); auto v = bodyDrawn(dress, h); for (auto& l : looks) add(v, *l); if (h) addFace(v, *h, dress); return v; }
    static void addFace(std::vector<Drawn>& v, const Look& l, const std::map<std::string, Dress>& dress, bool settled = true) {
        auto f = dress.find("FaceTex"); if (l.shell.empty() || f == dress.end() || !f->second.tex) return;
        Drawn d{&l.shellMesh, scaleBy(1), {1, 1, 1}, f->second.tex, .25f, -1}; d.face = true; d.bone = "Head"; if (!g_pose.empty()) d.soft = bendingLimb(l.shell, l.shellHash, limbs::HEAD, settled); v.push_back(d);
    }
    static void add(std::vector<Drawn>& v, const Look& l) { v.push_back(l.drawn); if (l.item) hang(v.back(), l.def, l.shape, l.hash); if (l.limb && !g_pose.empty()) v.back().soft = bending(l.shape, l.hash, l.drawn.world, rig::Use(l.def.slot)); if (l.part >= 0 && !g_pose.empty()) v.back().soft = bendingLimb(l.shape, l.hash, l.part); }
} g_worn, g_hero;  // the character being made, and the Survivor who shows gear and parts
static Look* addLook(Dressed& to, const Mesh& m, const Mat& world, const tex::Image& im, const float* color, const char* bone, bool glass = false) {
    if (m.empty()) return nullptr;
    auto l = std::make_unique<Look>(); l->mesh.set(m); l->tex = im.w ? makeTexture(im) : nullptr; l->drawn = {&l->mesh, world, {color[0], color[1], color[2]}, l->tex, .25f, -1}; l->drawn.glass = glass; l->drawn.bone = bone; to.looks.push_back(std::move(l)); return to.looks.back().get();
}
static void addModel(Dressed& to, const GameModel& m, const Mat& world, const float* color, const char* bone) { for (auto& b : m.bits) if (!b.glass) addLook(to, b.mesh, world, b.picture, color, bone); for (auto& b : m.bits) if (b.glass) addLook(to, b.mesh, world, b.picture, color, bone, true); }
static const float kWhite[3] = {1, 1, 1};
static void wearItem(Dressed& to, int slot, const std::string& id, int material) {
    for (auto& d : allItems(g_game, g_world.get())) if (d.id == id) {
        Shaped all = itemShape(g_world.get(), itemsDir(), d); Mesh& m = all.mesh;
        Look* l = addLook(to, m, placeAt(fitFor(slot).anchor, d.pos, d.rot, d.scale), models::dressed(d, all.pictures, sm::gMaterials, material), kWhite, nullptr); if (!l) throw content::Problem(d.name + " has no model yet"); if (l) { l->item = true; l->drawn.material = material; l->made = models::materialsOf(d.extras, material); l->drawn.made = &l->made; l->def = d; l->def.slot = slot; l->hash = hashOf(m); l->shape = std::move(m); } return;
    }
}
static void holdItem(Dressed& to, const std::string& id) {  // as the game has it
    const content::GameItem* i = g_world->catalog.items.find(id); if (!i) throw content::Problem("the game has no item called " + id);
    addModel(to, modelFor(g_world->finder->item(*i, g_world->catalog.items.folders)), moveBy(handSpot()), kWhite, "RightHand");
}
static bool skeletal(const content::Catalog& cat, const content::Part& p) { auto is = [](const std::string& s) { return content::upper(s).find("SKELET") != std::string::npos; }; if (is(p.name) || is(p.icon) || is(p.special)) return true; for (int h : p.owners) if (auto it = cat.byHash.find(h); it != cat.byHash.end() && is(cat.chars[size_t(it->second)].id)) return true; return false; }
static void wearBack(Dress& d, const tex::Image& front, const tex::Image& back) {  // plain, in the color of the front, unless it has a picture
    d = {}; if (back.w) { d.tex = makeTexture(back); return; }
    cd::Color c = content::plainBack(front, g_world ? g_world->catalog.seam : content::Seam()); d.colored = true; d.color[0] = c.r; d.color[1] = c.g; d.color[2] = c.b;
}
// A 3D part of the player's own and its picture, in the color a character has it.
static Shaped ownPart(const content::NewPart& p, const content::Choice& c) {
    Shaped s = partShape(g_world.get(), partsDir(), p); s.pictures[0] = partPicture(s, p.extras, sm::gMaterials, c.recolor && !p.extras.empty() ? c.color : nullptr); if (s.pictures[0].w && c.recolor && p.extras.empty()) content::recolorImage(s.pictures[0], c.color); return s;
}
static void giveShell(Look& l, Mesh m) { drop(l.shellMesh.vb); l.shellHash = m.empty() ? 0 : hashOf(m); if (!m.empty()) l.shellMesh.set(m); l.shell = std::move(m); }
static void wearLimbs(Dressed& to, const content::NewPart& p, const content::Choice& c, bool left) {
    const Shaped own = ownPart(p, c); const Mesh& m = own.mesh; const tex::Image& im = own.pictures[0];
    const float grey[3] = {.78f, .78f, .78f}; for (auto& x : limbsFrom(p, m, &c, left)) { if (Look* l = addLook(to, x.second, scaleBy(1), im, im.w ? kWhite : c.recolor ? c.color : grey, limbs::kLimbs[x.first].bone)) { l->drawn.print = true; l->part = x.first; if (p.head() && g_world) giveShell(*l, faceOn(x.second, faceFor(p, &c, g_world->face))); l->hash = hashOf(x.second); l->shape = std::move(x.second); } for (auto& n : piecesOf(x.first)) to.dress[n].hidden = true; }
}
static void wearBones(Dressed& to, const std::string& k, const float* color) {
    auto b = g_world->bones.find(k); if (b == g_world->bones.end()) return;
    if (Look* l = addLook(to, b->second, scaleBy(1), {}, color, "Spine2")) { l->limb = true; l->def.slot = k.find("Leg") != k.npos || k == "Hips" ? rig::ON_LEGS : k.find("Head") != k.npos ? rig::ON_HEAD : rig::ON_TORSO; l->shape = b->second; l->hash = hashOf(l->shape); }
    to.dress[k].hidden = true; if (k == "Body Front") to.dress["Body Back"].hidden = true;
}
static void wearPart(Dressed& to, const content::Catalog& cat, const content::Choice& c, bool left = false) {
    if (!c.key.compare(0, 5, "lwsm:")) {  // made by the player
        for (auto& p : g_parts) if ("lwsm:" + p.id == c.key) {
            if (const content::Spot* s = content::spotFor(p.pool)) {
                const Shaped own = ownPart(p, c); const Mesh& m = own.mesh; const tex::Image& im = own.pictures[0];
                const float grey[3] = {.78f, .78f, .78f}; addLook(to, m, mul(placeAt(fitFor(p.pool).anchor, p.pos, p.rot, p.scale), adjusted(c, pivotOf(p.pool, s->locator))), im, im.w ? kWhite : c.recolor ? c.color : grey, boneFor(p.pool, s->locator)); return;
            }
            if (p.model) { wearLimbs(to, p, c, left); return; }
            tex::Image im = loadPng(sm::readFile(partsDir() / (p.id + ".png")));
            if (!im.w) throw content::Problem("its picture couldn't be read");
            tex::Image back; if (p.pool == "Body Front" && p.back != content::BACK_PLAIN) back = p.back == content::BACK_SAME ? im : loadPng(sm::readFile(partsDir() / (p.id + ".back.png")));
            im = content::printed(p, im); if (p.pool == "FaceTex") { content::change(im, c, true, content::isSheet(im)); to.dress[p.pool].tex = makeFace(im); return; }
            content::change(im, c, false); to.dress[p.pool].tex = makeTexture(im); if (p.pool != "Body Front") return;
            if (back.w) { back = content::printed(p, back, p.back == content::BACK_OWN); content::change(back, c, false); } wearBack(to.dress["Body Back"], im, back); return;
        }
        throw content::Problem("you deleted this part");
    }
    const content::Part* p = cat.part(c.key); if (!p) throw content::Problem("this part is no longer in the game");
    const content::Pool& pool = cat.pools[size_t(p->pool)];
    if (pool.body || pool.name == "FaceTex") {
        static const std::map<std::string, const char*> other = {{"Body Front", "Body Back"}, {"Head Front", "Head Back"}, {"Right Arm", "Left Arm"}, {"Right Hand", "Left Hand"}, {"Right Leg", "Left Leg"}}; auto o = other.find(pool.name);
        if (p->main.path.empty() && !p->main.tinted && skeletal(cat, *p)) {  // bones instead of a body
            for (const std::string& k : {pool.name, o == other.end() || pool.name == "Body Front" ? std::string() : std::string(o->second)}) wearBones(to, k, c.recolor ? c.color : kWhite);
            return;
        }
        auto put = [&](const char* spot, const content::Tinted& from, bool first) {
            if (from.path.empty() && !from.tinted && !first) return;
            Dress& d = to.dress[spot]; cd::Color q = cd::fromTint(from.tint); if (from.tinted) { d.colored = true; d.color[0] = q.r; d.color[1] = q.g; d.color[2] = q.b; } if (c.recolor) { d.colored = true; std::copy_n(c.color, 3, d.color); }
            if (from.path.empty()) return;
            tex::Image im = partPicture(*p, from.path, &c); if (pool.name == "FaceTex") { d.colored = false; d.tex = makeFace(im); return; }
            d.tex = makeTexture(im); if (first && pool.name == "Body Front") wearBack(to.dress["Body Back"], im, {});
        };
        try { put(pool.name.c_str(), p->main, true); if (o != other.end() && !p->linked.empty()) put(o->second, p->linked[0], false); } catch (std::exception&) { if (pool.name == "FaceTex") to.dress.erase("FaceTex"); throw; }
        if (pool.name == "FaceTex" && !to.dress["FaceTex"].tex) to.dress.erase("FaceTex");
        return;
    }
    if (p->main.path.empty()) return;  // a switch without a shape of its own
    const content::ModelFile file = g_world->finder->part(p->main.path, p->special); const GameModel& m = modelFor(file); cd::Color t = cd::fromTint(p->main.tint); const float own[3] = {t.r, t.g, t.b};
    addModel(to, m, mul(moveBy(hangingFrom(pool.name, p->locator, m)), adjusted(c, pivotOf(pool.name, p->locator))), c.recolor ? c.color : p->main.tinted ? own : m.tinted ? m.tint : kWhite, boneFor(pool.name, p->locator));
}
// Only the left one of a pair.
static void wearLeft(Dressed& to, const content::Catalog& cat, const std::string& pool, const content::Choice& c) {
    const content::Part* p = cat.part(c.key); if (p && p->both()) return;  // bones go on both sides
    Dressed t; try { wearPart(t, cat, c, true); } catch (...) { t.clear(); throw; }
    const int limb = pool == "Left Arm" ? limbs::LEFT_ARM : pool == "Left Hand" ? limbs::LEFT_HAND : limbs::LEFT_LEG; auto drop_ = [](std::vector<std::unique_ptr<Look>>& v, auto&& gone) { for (auto it = v.begin(); it != v.end();) if (gone(**it)) { drop((*it)->mesh.vb); drop((*it)->tex); it = v.erase(it); } else ++it; };
    drop_(to.looks, [&](const Look& l) { return l.part == limb; }); drop_(t.looks, [&](const Look& l) { return l.part != limb; }); for (auto& l : t.looks) to.looks.push_back(std::move(l)); t.looks.clear();
    Dress& was = to.dress[pool]; if (was.tex) { int n = 0; for (auto& d : to.dress) n += d.second.tex == was.tex; if (n < 2) was.tex->Release(); }
    auto from = t.dress.find(pool); if (from == t.dress.end()) from = t.dress.find(content::listOf(pool)); was = {}; if (from != t.dress.end()) { was = from->second; if (was.tex) was.tex->AddRef(); } t.clear();
}
// The thing of the game's that a character holds: the one that was picked, or what the character has whose things they carry.
static std::string heldBy(const content::Catalog& cat, const std::string& weapon) {
    if (!weapon.compare(0, 5, "game:")) return weapon.substr(5);
    if (const content::Character* w = cat.find(weapon)) for (auto& l : content::lines(w->items)) { auto v = content::words(l); if (v.size() > 1 && content::same(v[0], "default_item")) return v[1]; }
    return "";
}
static const sm::ItemDef* gearHeld(const std::string& weapon) {  // and as something that can be made of any material
    const std::string held = weapon.substr(0, weapon.find('|')), i = heldBy(g_world->catalog, held); for (auto& d : g_world->gear) if (held == "item:" + d.id || (!i.empty() && content::same(i, d.source))) return &d; return nullptr;
}
static void dressUp(Dressed& to, const content::NewCharacter& who) {
    to.clear(); if (!g_world) return;
    const content::Catalog& cat = g_world->catalog; auto tryTo = [&](const std::string& what, auto&& f) { try { f(); } catch (std::exception& e) { to.missing.push_back(what + ": " + e.what()); } };
    // Armor goes over the hair or hat, and over what is on the back.
    auto under = [&](const std::string& pool) { return (!who.armor[sm::HEAD].empty() && (pool == "Hat" || pool == "Hair")) || (!who.armor[sm::TORSO].empty() && (pool == "Cape" || pool == "Torso_Attachment")); };
    auto bones = [&](const std::string& pool) { auto it = who.parts.find(pool); auto* p = it == who.parts.end() ? nullptr : cat.part(it->second.key); return p && p->both(); };
    for (auto& ch : content::inOrder(who.parts)) { if (under(ch.first)) continue; const std::string list = content::listOf(ch.first); std::string title = kindName(ch.first, limbs::isPool(ch.first)); if (auto* p = cat.part(ch.second.key)) title += " \"" + p->name + "\""; tryTo(title, [&] { if (list == ch.first) wearPart(to, cat, ch.second); else if (!bones(list)) wearLeft(to, cat, ch.first, ch.second); }); }
    tryTo("Weapon", [&] {
        if (!who.weapon.compare(0, 5, "item:")) { std::string k = who.weapon.substr(5); size_t bar = k.find('|'); wearItem(to, sm::WEAPON, k.substr(0, bar), std::max(0, sm::findMaterial(bar == k.npos ? "Stone" : k.substr(bar + 1)))); }
        else if (!who.weapon.compare(0, 5, "game:")) holdItem(to, who.weapon.substr(5));
        else if (const std::string i = heldBy(cat, who.weapon); !i.empty()) holdItem(to, i);
    });
    for (int k = 0; k < sm::WEAPON; k++) if (const std::string& a = who.armor[k]; !a.empty()) tryTo(kArmorNames[k], [&] { size_t bar = a.find('|'); wearItem(to, k, a.substr(0, bar), std::max(0, sm::findMaterial(bar == a.npos ? "Stone" : a.substr(bar + 1)))); });
}
static void clearHero() { g_hero.clear(); }
static void dressHero() {
    if (!g_world || g_world->catalog.chars.empty()) return;
    content::NewCharacter n; bool saved = false; for (auto& c : g_people) if (c.id == "survivor") { n = c; saved = true; }
    if (!saved) n = survivor(g_world->catalog);
    for (auto& a : n.armor) a.clear();
    n.weapon.clear(); dressUp(g_hero, n);
}

static void startGear(const sm::ItemDef& d) {
    g_gear.def = d; start(g_gear, "", {}); g_gear.id = d.id;
    try { Mesh m; tex::Image im; gearShape(*g_world, d.id, m, im); setShape(g_gear, m); g_gear.texture = makeTexture(im); } catch (std::exception& e) { say(d.name + ": " + e.what(), true); }
}
// Everything the game has a model for can be the look of an item.
struct GameLook { std::string key, name, kind; int slot; bool cape = false, moves = false; };
static const std::vector<GameLook>& gameLooks() {
    static std::vector<GameLook> v; static const void* of; auto w = worldNow(); if (!w || of == w.get()) return v;
    of = w.get(); v.clear(); const auto& c = w->catalog;
    for (auto& p : c.parts) { auto& pool = c.pools[size_t(p.pool)]; if (pool.body || pool.name == "FaceTex" || p.main.path.empty()) continue; std::string b = boneFor(pool.name, p.locator); v.push_back({"part:" + p.key, p.name.empty() ? "Unnamed" : p.name, pool.title.empty() ? pool.name : pool.title, b == "Head" ? sm::HEAD : b == "Spine2" ? sm::TORSO : b == "RightHand" || b == "LeftHand" ? sm::WEAPON : sm::LEGS, pool.name == "Cape" || content::upper(p.main.path + " " + p.name).find("CAPE") != std::string::npos, isCloth(c, "part:" + p.key)}); }
    for (auto& i : c.items.all) if (i.gear() || c.items.lasting(i) || c.items.makeable(i)) v.push_back({"item:" + i.id, i.label, i.kind == content::GameItem::TOOL ? "Tools" : i.gear() ? "Weapons" : "Other things", sm::WEAPON});
    return v;
}
static void gameModels(bool& changed) {
    takeModel(g_gear); auto& all = gameLooks(); if (all.empty()) return;
    static std::string kind; sm::ItemDef& d = g_gear.def; const int slot = std::min(d.slot, int(sm::WEAPON)); std::vector<std::string> kinds; for (auto& l : all) if (std::find(kinds.begin(), kinds.end(), l.kind) == kinds.end()) kinds.push_back(l.kind);
    static const char* const fits[] = {"On the head", "Neck and back", "Hips and legs", "Held"}; if (!kind.empty() && kind != "*" && std::find(kinds.begin(), kinds.end(), kind) == kinds.end()) kind.clear();
    std::vector<const GameLook*> v; for (auto& l : all) if (kind == "*" || (kind.empty() ? l.slot == slot : l.kind == kind)) v.push_back(&l);
    std::string shown = "Pick a model"; for (auto& l : all) if (l.key == d.model) { shown = l.name + "  (" + l.kind + ")"; break; }
    const float w = ImGui::GetContentRegionAvail().x; ImGui::SetNextItemWidth(w * .38f); if (ImGui::BeginCombo("##kind", kind.empty() ? fits[slot] : kind == "*" ? "Everything" : kind.c_str(), ImGuiComboFlags_HeightLarge)) { if (ImGui::Selectable(fits[slot], kind.empty())) kind.clear(); for (auto& k : kinds) if (ImGui::Selectable(k.c_str(), kind == k)) kind = k; if (ImGui::Selectable("Everything", kind == "*")) kind = "*"; ImGui::EndCombo(); }
    ImGui::SetItemTooltip("Which of the game's models to look through"); ImGui::SameLine(0, 4); size_t i; ImGui::SetNextItemWidth(-1);
    if (pick("##model", shown, v.size(), [&](size_t k) { return kind.empty() || kind == "*" ? v[k]->name + "  (" + v[k]->kind + ")" : v[k]->name; }, i)) {
        g_gear.fbx.clear(); g_gear.png.clear(); d.model = v[i]->key; fitModel(); wantModel(g_gear); if (takeModel(g_gear)) say("Model from the game: " + v[i]->name + "."); else { d.model.clear(); drop(g_gear.texture); setShape(g_gear, simpleShape(d)); } changed = true;
    }
    ImGui::SetItemTooltip("Use one of the game's own models"); 
}
#include "sample.h"
// Puts an imported model where it was next to the main one in the program they were made in. If they were never made to go together, on its middle.
static void lineUp(size_t i) {
    Editor& e = *g_edit; sm::Extra& x = e.def.extras[i]; Addition& a = *e.more[i]; std::fill_n(x.pos, 3, 0.f); std::fill_n(x.rot, 3, 0.f); x.scale = 1; if (!x.along()) return;
    Whole one, two; Mesh m; std::string err; if (!e.fbx.empty() && loadFbx(e.fbx, m, err, &one) && loadFbx(a.fbx, m, err, &two)) {
        const float k = two.size / one.size; const Vec d = (two.middle - one.middle) * (1 / one.size); if (k > .002f && k < 50 && std::sqrt(dot(d, d)) < 1 + k) { x.scale = k; x.pos[0] = d.x; x.pos[1] = d.y; x.pos[2] = d.z; return; }
    }
    if (e.shape.empty()) { x.scale = e.fit().size; return; }
    Vec lo, hi; bounds(e.shape, lo, hi); const Vec c = (lo + hi) * .5f, size = hi - lo; x.pos[0] = c.x; x.pos[1] = c.y; x.pos[2] = c.z; x.scale = std::max({size.x, size.y, size.z, 1e-4f}) * .5f;
}
static bool importExtra(size_t i) {  // another model, or a new one in the place of an old one
    path p; if (!pickFile(L"Pick another model", L"FBX model\0*.fbx\0", false, L"fbx", p)) return false;
    Editor& e = *g_edit; std::string err; const std::string b = sm::readFile(p); if (b.empty()) { say("Couldn't open " + utf8(p.filename().wstring()), true); return false; }
    if (i < e.more.size()) { if (!setExtra(*e.more[i], b, err)) { say(err, true); return false; } return true; }
    auto a = std::make_unique<Addition>(); if (!setExtra(*a, b, err)) { say(err, true); return false; }
    sm::Extra x; x.number = 2; for (auto& o : e.def.extras) x.number = std::max(x.number, o.number + 1); x.look = e.pool.empty() ? sm::Extra::SAME : sm::Extra::OWN; e.def.extras.push_back(x); e.more.push_back(std::move(a)); lineUp(i); say("Model added. It is lined up with the first one, and you can move it."); return true;
}
// More models on an item or part, each with its own material or color. What sits on the neck or back can have one of the game's capes too.
static void extrasUi(bool& changed) {
    Editor& e = *g_edit; auto& all = e.def.extras; takeCapes(e); ImGui::SeparatorText("More on it"); const bool room = all.size() < sm::kExtras; ImGui::BeginDisabled(!room);
    if (ImGui::Button("Add another .fbx")) changed |= importExtra(all.size());
    ImGui::SetItemTooltip("Another model on this one, with a material or color of its own.\nTwo models made together in one scene line up by themselves.");
    const bool back = e.pool.empty() ? e.def.slot == sm::TORSO : e.pool == "Torso_Attachment" || e.pool == "SkinnedBeard";
    if (back) {
        std::vector<const GameLook*> capes; for (bool moves : {true, false}) for (auto& l : gameLooks()) if (l.cape && l.moves == moves) capes.push_back(&l);
        size_t has = all.size(); if (auto w = worldNow()) if (auto c = clothsOf(*w, all); !c.empty()) has = *c.begin();
        ImGui::EndDisabled(); ImGui::SameLine(); ImGui::BeginDisabled(capes.empty() || (!room && has == all.size())); size_t i; ImGui::SetNextItemWidth(-1);
        if (pick("##cape", has < all.size() ? "Pick another cape" : "Add a cape from the game", capes.size(), [&](size_t k) { return capes[k]->name + (capes[k]->moves ? "" : " (stiff)"); }, i)) {
            if (has < all.size() && capes[i]->moves) { all[has].model = capes[i]->key; e.more[has]->waiting = all[has].model; }  // a character has room for one cape
            else { sm::Extra x; x.model = capes[i]->key; x.look = sm::Extra::OWN; all.push_back(x); auto a = std::make_unique<Addition>(); a->waiting = x.model; e.more.push_back(std::move(a)); }
            takeCapes(e); changed = true;
        }
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("The game's own cape, with the cloth it always has: it swings and flutters\nwhen you walk, jump and ride. Here it is shown the way it hangs at rest.");
        ImGui::EndDisabled(); ImGui::BeginDisabled(!room);
    }
    ImGui::EndDisabled(); int gone = -1, n = 1;
    for (size_t i = 0; i < all.size() && i < e.more.size(); i++) {
        sm::Extra& x = all[i]; Addition& a = *e.more[i]; std::string title = "Model " + std::to_string(++n); if (!x.along()) { title = "Cape"; n--; for (auto& l : gameLooks()) if (l.key == x.model) title = l.name; }
        ImGui::PushID(int(i)); const float w = ImGui::GetContentRegionAvail().x; ImGui::SetNextItemOpen(true, ImGuiCond_Appearing); const bool open = ImGui::TreeNodeEx("extra", ImGuiTreeNodeFlags_AllowOverlap | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_Framed, "%s", title.c_str());
        ImGui::SameLine(w - ImGui::CalcTextSize("Remove").x - ImGui::GetStyle().FramePadding.x * 2 - 4); if (ImGui::SmallButton("Remove")) gone = int(i);
        if (open) {
            static const char* const kinds[] = {"The item's material", "Its own colors", "A material", "A color"}; const int first = e.pool.empty() ? 0 : 1; int k = std::max(x.look, first) - first; ImGui::SetNextItemWidth(-110); if (ImGui::Combo("Made of", &k, kinds + first, 4 - first)) { x.look = k + first; if (x.look == sm::Extra::MATERIAL && x.material.empty()) x.material = madeOf(metal()).id; changed = true; }
            if (x.look == sm::Extra::MATERIAL) { size_t m; const int have = sm::findMaterial(x.material); ImGui::SetNextItemWidth(-110); if (pick("Material", have >= 0 ? madeOf(have).name : "Pick a material", sm::gMaterials.size(), [](size_t q) { return madeOf(int(q)).name; }, m)) { x.material = madeOf(int(m)).id; changed = true; } }
            if (x.look == sm::Extra::COLOR) { bool on = true; changed |= colorField(on, x.color, nullptr); if (!on) x.look = sm::Extra::OWN; ImGui::SameLine(); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Color"); }
            if (x.along()) {
                if (ImGui::Button("Replace .fbx")) changed |= importExtra(i);
                ImGui::SameLine(); path p; if (ImGui::Button("Import .png") && pickFile(L"Pick a texture", L"PNG texture\0*.png\0", false, L"png", p)) { if (paintExtra(a, sm::readFile(p))) changed = true; else say("This PNG couldn't be read.", true); }
                if (!a.png.empty()) { ImGui::SameLine(); if (ImGui::Button("No picture")) { a.png.clear(); a.picture = {}; a.madeKey.clear(); changed = true; } }
            }
            changed |= numbers("Position", x.pos, 3, .01f, -20, 20, "%.2f"); changed |= numbers("Rotation", x.rot, 3, 1, -360, 360, "%.0f"); changed |= sizeField(x.scale, .0001f, 1000, "%.4g");
            if (ImGui::Button(x.along() ? "Line up with the main model" : "Where the game has it")) { lineUp(i); changed = true; }
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
    if (gone >= 0) { all.erase(all.begin() + gone); e.more.erase(e.more.begin() + gone); changed = true; }
}
// What a piece of armor can do for whoever wears it.
static void perksUi(sm::Perks& all, bool& ch) {
    ImGui::SeparatorText("Abilities"); std::vector<int> left; for (int p = 0; p < sm::PERK_COUNT; p++) if (!all.count(p)) left.push_back(p);
    size_t i; ImGui::SetNextItemWidth(-1); ImGui::BeginDisabled(left.empty()); if (pick("##ability", "Add an ability", left.size(), [&](size_t k) { return std::string(sm::kPerks[left[k]].name) + ": " + sm::perkText(left[k], 0); }, i)) { all[left[i]] = sm::perkStrength(left[i], 0); ch = true; } ImGui::EndDisabled();
    ImGui::SetItemTooltip("Works while this is worn, in any material");
    int gone = -1; for (auto& p : all) {
        const sm::PerkInfo& k = sm::kPerks[p.first]; ImGui::PushID(p.first); const float x = ImGui::CalcTextSize("Remove").x + ImGui::GetStyle().FramePadding.x * 2 + 4, name = 132 * ImGui::GetFontSize() / 18;
        ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(k.name); ImGui::SameLine(name); ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - x);
        if (k.most) { if (ImGui::SliderInt("##much", &p.second, k.least, k.most, k.what, ImGuiSliderFlags_AlwaysClamp | (k.most >= 600 ? ImGuiSliderFlags_Logarithmic : 0))) ch = true; ImGui::SetItemTooltip("Drag, or hold Ctrl and click to type a number"); } else { ImGui::TextDisabled("%s", k.what); }
        ImGui::SameLine(ImGui::GetContentRegionMax().x - x + 4); if (ImGui::Button("Remove")) gone = p.first; ImGui::PopID();
    }
    if (gone >= 0) { all.erase(gone); ch = true; }
}
static void itemsTab() {
    g_edit = &g_gear;
    ImGui::BeginChild("list", {190, 0}, ImGuiChildFlags_Border);
    if (ImGui::Button("New item", {-1, 0})) newItem();
    ImGui::Separator();
    for (auto& d : g_items) { std::string id = d.id.substr(7); if (ImGui::Selectable((d.name + "##" + id).c_str(), g_gear.id == id)) startItem(d, id, itemsDir()); }
    if (g_items.empty()) ImGui::TextDisabled("Saved items\nappear here.");
    if (g_world && !busy()) {
        static std::vector<sm::ItemDef> gear; static const void* of; static bool saved; if (of != g_world.get() || saved != g_gear.unsaved) { of = g_world.get(); saved = g_gear.unsaved; gear = loadGear(g_game, *g_world); }
        ImGui::SeparatorText("From the game"); static char want[40]; ImGui::SetNextItemWidth(-1); ImGui::InputTextWithHint("##gear", "Search weapons and tools", want, sizeof want);
        for (int tools = 0; tools < 2; tools++) {
            std::vector<const sm::ItemDef*> v; for (auto& d : gear) { auto* i = g_world->catalog.items.find(d.source); if (!d.hidden && (i && i->kind == content::GameItem::TOOL) == bool(tools) && lower(d.name).find(lower(want)) != std::string::npos) v.push_back(&d); }
            if (v.empty() || !ImGui::TreeNodeEx(tools ? "tools" : "weapons", ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth, "%s (%zu)", tools ? "Tools" : "Weapons and other things", v.size())) continue;
            const sm::ItemDef* open = nullptr; ImGuiListClipper clip; clip.Begin(int(v.size())); while (clip.Step()) for (int i = clip.DisplayStart; i < clip.DisplayEnd; i++) if (ImGui::Selectable((v[size_t(i)]->name + "##" + v[size_t(i)]->id).c_str(), g_gear.id == v[size_t(i)]->id)) open = v[size_t(i)];
            if (open) startGear(*open);
            ImGui::TreePop();
        }
    }
    ImGui::EndChild(); ImGui::SameLine();

    ImGui::BeginChild("form", {ImGui::GetContentRegionAvail().x * .5f, 0});
    sm::ItemDef& d = g_gear.def; bool ch = false;
    ImGui::PushItemWidth(-110);
    if (d.game) { ImGui::SeparatorText(d.name.c_str()); ImGui::PushTextWrapPos(); ImGui::TextDisabled("One of the game's own. Change how it works in Survival Mode; it can be made of every material."); ImGui::PopTextWrapPos(); }
    else {
        ch |= nameField(d.name);
        if (ImGui::Combo("Used as", &d.slot, sm::kSlotNames, sm::SLOT_COUNT, sm::SLOT_COUNT)) { ch = true; for (auto* n : kNewNames) if (d.name == n) { d.name = kNewNames[d.slot]; break; } d.bends = sm::bendsUsually(d.slot); for (size_t i = 0; i < g_gear.more.size(); i++) g_gear.more[i]->waiting = d.extras[i].model; if (!d.model.empty()) { fitModel(); wantModel(g_gear); } else if (g_gear.fbx.empty()) setShape(g_gear, simpleShape(d)); else fitModel(); }
    }
    ch |= amount(d.slot == sm::WEAPON ? "Extra damage" : "Protection", d.power, 0, d.slot == sm::WEAPON ? 200 : 40, "%d%%");
    if (d.slot == sm::WEAPON) ch |= amount("Digging", d.dig, 0, 200, "%d%% more bricks");
    if (d.slot == sm::WEAPON && !d.game && g_world && !busy()) {  // what it does when it is used, like shooting or digging
        std::vector<const sm::ItemDef*> v; std::string shown = "An ordinary sword"; for (auto& g : g_world->gear) { v.push_back(&g); if (g.source == d.like) shown = g.name; } if (d.like.empty() && !d.model.compare(0, 5, "item:")) shown = "What its model is from";
        size_t i; if (pick("Works like", shown, v.size() + 1, [&](size_t k) { return k ? v[k - 1]->name : std::string("Automatic"); }, i)) { d.like = i ? v[i - 1]->source : ""; ch = true; } ImGui::SetItemTooltip("The way you use it in the game: swinging, shooting, digging and so on");
    }
    ch |= amount("Durability", d.durability, 1, 500, "%d");
    ch |= ImGui::InputInt("Price", &d.price, d.game ? 10000 : 50, d.game ? 100000 : 500);
    ImGui::PopItemWidth();
    if (d.slot < sm::WEAPON && !d.game) perksUi(d.perks, ch);
    ImGui::SeparatorText("Look");
    if (!d.game) {
        if (d.slot < sm::WEAPON && g_gear.shape.empty()) { ImGui::PushTextWrapPos(); ImGui::TextUnformatted("Import a model or pick one of the game's. Armor is in the game once it has one."); ImGui::PopTextWrapPos(); }
        gameModels(ch); if (alignment(ch)) d.bends = sm::bendsUsually(d.slot);
        sampleUi();
        if (d.slot < sm::WEAPON) { ch |= ImGui::Checkbox("Bends with the body", &d.bends); ImGui::SetItemTooltip(d.slot == sm::LEGS ? "Follows the hips, knees and feet.\nWithout it, each half turns with its leg in one piece." : "Follows the character's bones, with extra edges at every joint.\nWithout it, it stays in one piece."); }
        extrasUi(ch); ImGui::SeparatorText("Material");
    }
    { int tint = int(std::lround(d.materialTint * 100)); if (amount("Material color", tint, 0, 100, "%d%%")) { d.materialTint = float(std::min(tint, 100)) / 100; ch = true; } }
    if (ch) { sm::sanitize(d); g_gear.unsaved = true; }
    ImGui::SeparatorText("In each material");
    static char find[40]; ImGui::SetNextItemWidth(-1); ImGui::InputTextWithHint("##find", "Search the game's materials", find, sizeof find);
    if (ImGui::BeginTable("mats", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_ScrollY, {0, std::max(120.f, ImGui::GetContentRegionAvail().y - 60)})) {
        ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableSetupColumn("Material", 0, 2.6f); ImGui::TableSetupColumn(d.slot == sm::WEAPON ? "Damage" : "Protects"); ImGui::TableSetupColumn("Lasts"); ImGui::TableSetupColumn("Price"); ImGui::TableHeadersRow();
        std::vector<int> hits; for (int m = 0; m < sm::materialCount(); m++) if (lower(madeOf(m).name).find(lower(find)) != std::string::npos) hits.push_back(m);
        ImGuiListClipper clip; clip.Begin(int(hits.size()));
        while (clip.Step()) for (int i = clip.DisplayStart; i < clip.DisplayEnd; i++) {
            int m = hits[size_t(i)]; const sm::Material& mat = madeOf(m); sm::Stats s = sm::statsFor(d, m); ImGui::PushID(m); ImGui::TableNextRow(); ImGui::TableNextColumn();
            ImGui::ColorButton("##c", {mat.rgb[0], mat.rgb[1], mat.rgb[2], 1}, ImGuiColorEditFlags_NoTooltip, {ImGui::GetTextLineHeight(), ImGui::GetTextLineHeight()}); ImGui::SameLine();
            if (ImGui::Selectable(mat.name.c_str(), g_gear.material == m, ImGuiSelectableFlags_SpanAllColumns)) g_gear.material = m;
            ImGui::SetItemTooltip("%s", sm::effectText(mat).c_str());
            ImGui::TableNextColumn(); ImGui::Text("%d%%", s.power); ImGui::TableNextColumn(); ImGui::Text("%d", s.durability); ImGui::TableNextColumn(); ImGui::TextUnformatted(sm::grouped(s.price).c_str()); ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::Spacing(); ImGui::BeginDisabled(busy());
    if (ImGui::Button(saveLabel(g_gear.id, g_gear.unsaved), {160, 36})) { saveItem(); }
    if (d.game) {
        ImGui::SameLine(); ImGui::BeginDisabled(!isThere(gearDir(g_game) / (d.id + ".txt")) && !g_gear.unsaved);
        if (ImGui::Button("Undo my changes", {160, 36})) { std::error_code ec; sm::fs::remove(gearDir(g_game) / (d.id + ".txt"), ec); std::string id = d.id; for (auto& q : g_world->gear) if (q.id == id) { startGear(q); break; } say("Back to how it was."); if (installed()) startJob(true, "Back to how it was."); }
        ImGui::EndDisabled();
    } else if (!g_gear.id.empty() && deleteButton("Delete item?", d.name, "Copies you own in the game disappear too.")) {
        std::error_code ec; removeFiles(itemsDir(), g_gear.id); sm::fs::remove(itemsDir() / sm::iconName(g_gear.id), ec);
        refreshItems(); newItem(); say("Item deleted."); if (installed()) startJob(true, "Item deleted.");
    }
    ImGui::EndDisabled(); ImGui::EndChild(); ImGui::SameLine();
    ImGui::BeginChild("view"); auto things = g_hero.drawn(); { static std::string was; static double since = 0; std::string now = sm::itemToText(d) + std::to_string(g_gear.shapeHash); if (now != was) { was = now; since = ImGui::GetTime(); } addItem(things, ImGui::GetTime() - since > .25); } addSample(things); view(things); ImGui::EndChild();
}

// ---------------------------------------------------------------- character parts

static void partsTab() {
    g_edit = &g_part; Editor& e = g_part;
    ImGui::BeginChild("list", {190, 0}, ImGuiChildFlags_Border);
    if (ImGui::Button("New part", {-1, 0})) startPart({}, "", {});
    ImGui::Separator();
    for (auto& p : g_parts) if (ImGui::Selectable((p.name + "##" + p.id).c_str(), e.id == p.id)) startPart(p, p.id, partsDir());
    if (g_parts.empty()) ImGui::TextDisabled("Saved parts\nappear here.");
    ImGui::EndChild(); ImGui::SameLine();
    ImGui::BeginChild("form", {ImGui::GetContentRegionAvail().x * .5f, 0}); bool ch = false;
    ImGui::PushItemWidth(-110); ch |= nameField(e.def.name);
    if (ImGui::BeginCombo("Kind", kindName(e.pool, e.limb()), ImGuiComboFlags_HeightLargest)) { for (auto& k : kPartKinds) if (ImGui::Selectable(k.name, e.pool == k.pool && e.limb() == k.model)) { const bool was = e.flat(); e.pool = k.pool; e.print.model = k.model; e.print.both = k.model && limbs::paired(e.pool) && looksPaired(e.shape); e.reprint = ch = true; if (e.flat()) { e.fbx.clear(); setShape(e, {}); if (!was) { e.def.scale = 1; for (int i = 0; i < 3; i++) e.def.pos[i] = e.def.rot[i] = 0; } } else if (e.mesh.count) fitModel(); } ImGui::EndCombo(); }
    ImGui::PopItemWidth(); ImGui::SeparatorText("Look"); alignment(ch); if (!e.flat()) { sampleUi(); extrasUi(ch); }
    if (e.flat()) {
        ImGui::PushTextWrapPos(); ImGui::TextUnformatted(e.pool == "FaceTex" ? "Use one square face with a transparent background, or a 1024 x 1024 sheet of 4 x 4 expressions." : "Start from one of the game's own pictures so yours lines up exactly: pick one, save it, paint over it, and import it again."); ImGui::PopTextWrapPos();
        if (g_world && !busy()) {
            std::vector<const content::Part*> from; for (auto& p : g_world->catalog.parts) if (g_world->catalog.pools[size_t(p.pool)].name == e.pool && !p.main.path.empty()) from.push_back(&p);
            size_t i; ImGui::SetNextItemWidth(-110); if (pick("Start from", "Pick a picture", from.size(), [&](size_t k) { return from[k]->name; }, i)) try {
                tex::Image im = partPicture(*from[i], from[i]->main.path, nullptr); int n; uint8_t* p = stbi_write_png_to_mem(im.px.data(), im.w * 4, im.w, im.h, 4, &n); if (p) { if (useTexture(std::string((char*)p, size_t(n)))) ch = true; free(p); }
            } catch (std::exception&) { say("That picture couldn't be read.", true); }
        }
        ImGui::BeginDisabled(e.png.empty()); path p; if (ImGui::Button("Save picture as .png") && pickFile(L"Save the picture", L"PNG texture\0*.png\0", true, L"png", p, L"picture.png")) say(sm::writeFile(p, e.png) ? "Picture saved." : "Couldn't save the picture there."); ImGui::EndDisabled();
    }
    if (e.limb()) { ImGui::PushTextWrapPos(); ImGui::TextUnformatted(limbs::paired(e.pool) ? "Takes the place of the game's own and moves with the same bones. Model it hanging down like on the character standing here; try the poses under the picture." : e.pool == "Head Front" ? "Takes the place of the game's own head, front and back, and moves with it. Hats and hair stay where they are on a character." : "Takes the place of the game's own and moves with the same bones. Try the poses under the picture."); ImGui::PopTextWrapPos(); }
    if (e.limb() && e.pool == "Head Front") {
        ch |= ImGui::Checkbox("The character's face goes on it", &e.print.face); ImGui::SetItemTooltip("On: whatever face a character has is printed onto the front of this head, following its shape, and it still moves.\nOff: this head shows only its own picture.");
        if (e.print.face) { ImGui::PushID("face"); ch |= numbers("Face position", e.print.facePos, 2, .01f, -20, 20, "%.2f"); ch |= number("S", e.print.faceScale, .01f, .05f, 20, "%.3g", 120); ImGui::SameLine(); ImGui::TextUnformatted("Face size"); ImGui::PopID(); }
    }
    if (ch) { sm::sanitize(e.def); e.unsaved = true; }
    ImGui::Spacing(); ImGui::PushTextWrapPos(); ImGui::TextDisabled("A new part is in the game once one of your characters has it on. It is in the character editor after you found and unlocked that character, looking the way it does on them."); ImGui::PopTextWrapPos();
    ImGui::Spacing(); ImGui::BeginDisabled(busy());
    if (ImGui::Button(saveLabel(e.id, e.unsaved), {160, 36})) savePart();
    if (!e.id.empty() && deleteButton("Delete part?", e.def.name, "Characters that use it go without.")) { removeFiles(partsDir(), e.id); refreshItems(); startPart({}, "", {}); g_lookChanged = true; say("Part deleted."); if (installed()) startJob(true, "Part deleted."); }
    ImGui::EndDisabled(); ImGui::EndChild(); ImGui::SameLine();
    ImGui::BeginChild("view"); auto dress = g_hero.dress;
    if (e.flat() && e.picture.w) {  // the same picture the game gets
        static Dress back; if (e.reprint || !e.shown) {
            e.reprint = false; content::NewPart p = e.print; p.pool = e.pool; std::copy_n(e.def.pos, 3, p.pos); p.scale = e.def.scale; tex::Image im = content::printed(p, e.picture); drop(e.shown); drop(e.shownBack); e.shown = e.pool == "FaceTex" ? makeFace(im) : makeTexture(im);
            const tex::Image& from = p.back == content::BACK_SAME ? e.picture : e.backPicture; wearBack(back, im, e.pool == "Body Front" && p.back != content::BACK_PLAIN && from.w ? content::printed(p, from, p.back == content::BACK_OWN) : tex::Image()); e.shownBack = back.tex;
        }
        dress[e.pool] = {}; dress[e.pool].tex = e.shown; if (e.pool == "Body Front") dress["Body Back"] = back; for (auto& x : {std::pair<const char*, const char*>{"Right Arm", "Left Arm"}, {"Right Leg", "Left Leg"}}) if (e.pool == x.first) dress[x.second] = dress[e.pool];
    }
    static std::vector<Look> own; bool settled = true;  // the player's model, cut into the limbs it takes the place of
    if (e.limb() && !e.shape.empty()) {
        content::NewPart p = e.print; p.pool = e.pool; p.extras = e.def.extras; p.scale = e.def.scale; std::copy_n(e.def.pos, 3, p.pos); std::copy_n(e.def.rot, 3, p.rot); static std::string was; static double since = 0; static uint64_t of = 0; static std::vector<size_t> pieces;
        std::string now = content::toText(p) + std::to_string(e.shapeHash); for (auto& a : e.more) now += "|" + std::to_string(a->hash) + "|" + std::to_string(uintptr_t(a->picture.px.data())); if (!e.more.empty()) now += "|" + std::to_string(uintptr_t(e.picture.px.data()));
        const auto world = worldNow(); if (p.head() && world) now += "|w";
        if (now != was) {
            const Shaped all = pile(Mesh(e.shape), tex::Image(e.picture), p.extras, e.fit().anchor, itemMatrix(), [&](size_t i, Mesh& m, tex::Image& im) { m = e.more[i]->shape; im = e.more[i]->picture; }); drop(e.made); if (!p.extras.empty()) e.made = makeTexture(partPicture(all, p.extras, sm::gMaterials));
            was = now; since = ImGui::GetTime(); if (const uint64_t h = hashOf(all.mesh); of != h) { of = h; pieces = connected(all.mesh); }
            for (auto& l : own) { drop(l.mesh.vb); drop(l.shellMesh.vb); }
            own.clear(); for (auto& x : limbsFrom(p, all.mesh, nullptr, false, &pieces)) if (!x.second.empty()) { own.emplace_back(); Look& l = own.back(); l.part = x.first; l.mesh.set(x.second); l.hash = hashOf(x.second); if (p.head()) giveShell(l, faceOn(x.second, faceFor(p, nullptr, world ? world->face : FaceMap()))); l.shape = std::move(x.second); }
        }
        settled = ImGui::GetTime() - since > .25; for (int k = 0; k < limbs::LIMBS; k++) if (e.pool == limbs::kLimbs[k].pool) for (auto& n : piecesOf(k)) dress[n].hidden = true;
    }
    const bool head = e.limb() && e.pool == "Head Front"; const Look* theirs = head ? nullptr : g_hero.head(); std::vector<Drawn> things = bodyDrawn(dress, (head && !e.shape.empty()) || theirs); for (auto& l : g_hero.looks) if (!e.limb() || l->part < 0 || e.pool != limbs::kLimbs[l->part].pool) Dressed::add(things, *l); if (theirs) Dressed::addFace(things, *theirs, dress);
    if (e.limb()) { if (!e.shape.empty()) for (auto& l : own) { ID3D11ShaderResourceView* t = e.more.empty() ? e.texture : e.made; const float g = t ? 1.f : .78f; Drawn d{&l.mesh, scaleBy(1), {g, g, g}, t, .25f, -1}; d.print = true; d.bone = limbs::kLimbs[l.part].bone; if (!g_pose.empty()) d.soft = bendingLimb(l.shape, l.hash, l.part, settled); things.push_back(d); if (l.part == limbs::HEAD) Dressed::addFace(things, l, dress, settled); } }
    else if (!e.flat()) addItem(things, true);
    addSample(things);
    view(things); ImGui::EndChild();
}

// ---------------------------------------------------------------- characters

static std::string themeTitle(const std::string&); static std::vector<std::string> mine();
static content::NewCharacter g_who; static bool g_whoUnsaved = false;
static void openCharacter(const content::NewCharacter& c) { g_who = c; g_whoUnsaved = false; g_lookChanged = true; }
static void newCharacter() {
    content::NewCharacter c; auto& chars = g_world->catalog.chars; for (int i = 0; i < 50; i++) { copyOutfit(g_world->catalog, chars[size_t(rand()) * 7 % chars.size()].id, c); if (c.parts.size() > 3) break; }
    openCharacter(c);
}
struct Option { std::string key, name; };
// Helmets are also in the list of hats and chestplates in the list of back items. Whatever it is picked from, it is worn as armor.
static int armorIn(const std::string& pool) { return pool == "Hat" ? int(sm::HEAD) : pool == "Torso_Attachment" ? int(sm::TORSO) : -1; }
static void choose(const std::string& pool, const std::string& key) {
    const int slot = armorIn(pool); if (!key.compare(0, 5, "item:")) { g_who.armor[slot] = key.substr(5) + "|" + madeOf(metal()).id; g_who.parts.erase(pool); return; }
    if (slot >= 0) g_who.armor[slot].clear();
    if (key.empty()) g_who.parts.erase(pool); else g_who.parts[pool].key = key;
}
// What something of the player's is made of: the part of "<item>|<material>" behind the line.
static bool madeField(const char* label, std::string& of) {
    const size_t bar = of.find('|'); const int m = bar == of.npos ? -1 : sm::findMaterial(of.substr(bar + 1)); size_t i;
    if (!pick(label, m < 0 ? "Stone" : madeOf(m).name, sm::gMaterials.size(), [](size_t k) { return madeOf(int(k)).name; }, i)) return false;
    of = of.substr(0, bar) + "|" + madeOf(int(i)).id; return true;
}
static const std::vector<Option>& optionsFor(const std::string& pool) {  // everything that fits there, the player's own parts first
    static std::map<std::string, std::vector<Option>> all; static const void* of; static size_t mine = 0; if (of != g_world.get() || g_lookChanged || mine != g_parts.size() + g_items.size() * 4096) { all.clear(); of = g_world.get(); mine = g_parts.size() + g_items.size() * 4096; }
    auto it = all.find(pool); if (it != all.end()) return it->second;
    if (const std::string list = content::listOf(pool); list != pool) { std::vector<Option> some = optionsFor(list); some.erase(std::remove_if(some.begin(), some.end(), [](const Option& o) { auto* p = g_world->catalog.part(o.key); return p && p->both(); }), some.end()); return all[pool] = some; }
    auto& v = all[pool]; for (auto& p : g_parts) if (p.pool == pool) v.push_back({"lwsm:" + p.id, p.name + " (yours)"});
    if (int slot = armorIn(pool); slot >= 0) for (auto& d : g_items) if (d.slot == slot) v.push_back({"item:" + d.id, d.name + " (your armor)"});
    for (auto& p : g_world->catalog.parts) if (g_world->catalog.pools[size_t(p.pool)].name == pool) v.push_back({p.key, p.name.empty() ? "Unnamed" : p.name});
    return v;
}
static std::vector<std::string> partPools() {
    std::vector<std::string> v = {"Head Front", "FaceTex", "Hair", "Hat", "Body Front", "Right Arm", "Right Hand", "Hips", "Right Leg", "Torso_Attachment", "Cape", "SkinnedBeard"}; for (auto& p : g_world->catalog.pools) if (std::find(v.begin(), v.end(), p.name) == v.end()) v.push_back(p.name);
    v.erase(std::remove_if(v.begin(), v.end(), [](const std::string& p) { return optionsFor(p).empty(); }), v.end()); return v;
}
static std::vector<Option> weapons() {  // everything the game lets characters carry, then the player's own
    std::vector<Option> v = {{"", "Nothing"}}; auto& items = g_world->catalog.items.all;
    for (auto& i : items) if (i.kind != content::GameItem::WORN) v.push_back({"game:" + i.id, i.label + (i.kind == content::GameItem::TOOL ? "  (tool)" : i.kind == content::GameItem::OTHER ? "  (item)" : "")});
    auto mine = v.begin() + 1; for (auto& d : allItems(g_game, g_world.get())) if (d.slot >= sm::WEAPON && d.custom) mine = v.insert(mine, {"item:" + d.id, d.name + (d.custom ? "  (yours)" : "")}) + 1;
    for (auto& c : g_world->catalog.chars) if (!c.items.empty()) v.push_back({c.id, "What " + c.label + " carries"});
    return v;
}
static void randomize() {
    auto any = [](size_t n) { return size_t(rand()) * 32768u % std::max<size_t>(1, n) == 0 ? size_t(rand()) % std::max<size_t>(1, n) : (size_t(rand()) * 32768u + size_t(rand())) % std::max<size_t>(1, n); };
    g_who.parts.clear(); for (auto& a : g_who.armor) a.clear();
    for (auto& pool : partPools()) {
        auto& o = optionsFor(pool); bool must = pool == "Head Front" || pool == "FaceTex" || pool == "Body Front" || pool == "Right Arm" || pool == "Right Hand" || pool == "Hips" || pool == "Right Leg", hat = pool == "Hat" || pool == "Hair";
        if (!must && (hat ? g_who.parts.count("Hair") || rand() % 100 < 35 : rand() % 100 < 88)) continue;
        content::Choice c; c.key = o[any(o.size())].key; if (!c.key.compare(0, 5, "item:")) { choose(pool, c.key); continue; } if (c.key.compare(0, 5, "lwsm:") && pool != "FaceTex" && pool != "Head Front" && rand() % 4 == 0) { c.recolor = true; ImGui::ColorConvertHSVtoRGB(float(rand() % 100) / 100, .3f + float(rand() % 70) / 100, .35f + float(rand() % 65) / 100, c.color[0], c.color[1], c.color[2]); } g_who.parts[pool] = c;
        if (limbs::paired(pool) && rand() % 100 < 12) if (const std::string other = content::leftOf(pool); !optionsFor(other).empty()) { auto& l = optionsFor(other); c = {}; c.key = l[any(l.size())].key; g_who.parts[other] = c; }
    }
    g_who.moves = g_world->catalog.chars[any(g_world->catalog.chars.size())].id; auto w = weapons(); w.erase(std::remove_if(w.begin(), w.end(), [](const Option& o) { return content::ends(o.name, "(item)"); }), w.end()); g_who.weapon = w[any(w.size())].key; if (const sm::ItemDef* g = gearHeld(g_who.weapon)) g_who.weapon = "item:" + g->id; if (!g_who.weapon.compare(0, 5, "item:")) g_who.weapon += "|" + madeOf(rand() % sm::materialCount()).id;
}
// What the player has to do before the character is theirs.
static bool unlockField() {
    sm::Unlock& u = g_who.unlock; bool ch = false; const char* names[sm::Unlock::KINDS]; for (int k = 0; k < sm::Unlock::KINDS; k++) names[k] = sm::kUnlocks[k].name;
    if (ImGui::Combo("To unlock", &u.kind, names, sm::Unlock::KINDS, sm::Unlock::KINDS)) { const bool find = u.find; const int kind = u.kind; u = {}; u.kind = kind; u.find = find; u.count = sm::kUnlocks[kind].usual; if (kind == sm::Unlock::STUDS && g_who.price < 1) g_who.price = u.count; ch = true; }
    const float half = (ImGui::GetContentRegionAvail().x - 130) / 2 - 4; auto count = [&](const char* label, int step) { ch |= ImGui::InputInt(label, &u.count, step, step * 10); u.count = std::clamp(u.count, 1, sm::kUnlocks[u.kind].most); };
    auto material = [&](const char* label) { const int m = sm::findMaterial(u.material); size_t i; if (pick(label, m < 0 ? "Any material" : madeOf(m).name, sm::gMaterials.size() + 1, [](size_t k) { return k ? madeOf(int(k - 1)).name : std::string("Any material"); }, i)) { u.material = i ? madeOf(int(i - 1)).id : ""; ch = true; } };
    switch (u.kind) {
        case sm::Unlock::STUDS: ch |= ImGui::InputInt("Price", &g_who.price, 500, 5000); g_who.price = std::clamp(g_who.price, 1, sm::kUnlocks[u.kind].most); u.count = g_who.price; break;
        case sm::Unlock::DEFEAT: case sm::Unlock::FOOD: count("Times", 1); break;
        case sm::Unlock::ENEMIES: count("Enemies", 5); break;
        case sm::Unlock::SURVIVE: count("Minutes", 5); break;
        case sm::Unlock::BRICKS: ImGui::SetNextItemWidth(half); material("##of"); ImGui::SameLine(0, 8); ImGui::SetNextItemWidth(half); count("Bricks", 100); break;
        case sm::Unlock::GEAR: {
            static std::vector<sm::ItemDef> all; static double at = -9; if (ImGui::GetTime() - at > 1) { at = ImGui::GetTime(); all = allItems(g_game, g_world.get()); all.erase(std::remove_if(all.begin(), all.end(), [](auto& d) { return d.hidden; }), all.end()); std::stable_partition(all.begin(), all.end(), [](auto& d) { return d.custom; }); }
            std::string shown = u.what.empty() ? "Pick an item" : "Missing"; for (auto& d : all) if (d.id == u.what) shown = d.name; size_t i; ImGui::SetNextItemWidth(half);
            if (pick("##item", shown, all.size(), [&](size_t k) { return all[k].name + (all[k].custom ? "  (yours)" : ""); }, i)) { u.what = all[i].id; ch = true; } ImGui::SameLine(0, 8); ImGui::SetNextItemWidth(half); material("Item"); break;
        }
        case sm::Unlock::FRIEND: {
            std::vector<const content::NewCharacter*> v; for (auto& c : g_people) if (c.id != g_who.id && c.id != "survivor") v.push_back(&c); std::string shown = v.empty() ? "You have no other character" : u.what.empty() ? "Pick a character" : "Missing"; for (auto* c : v) if (c->id == u.what) shown = c->name;
            size_t i; if (pick("Character", shown, v.size(), [&](size_t k) { return v[k]->name; }, i)) { u.what = v[i]->id; ch = true; } break;
        }
    }
    if (u.own()) { ch |= ImGui::Checkbox("They have to be found with the Discovery Tool as well", &u.find); ImGui::SetItemTooltip("With this, trying to unlock them says what is left to do.\nWithout it, they are unlocked as soon as it is done."); }
    if (!g_who.spawns && (!u.own() || u.find)) ImGui::TextDisabled("They don't live in worlds, so nobody can find them.");
    else if (!g_who.spawns && u.kind == sm::Unlock::DEFEAT) ImGui::TextDisabled("They don't live in worlds, so nobody can defeat them.");
    static std::vector<sm::ItemDef> known; static double looked = -9; if (ImGui::GetTime() - looked > 1) { looked = ImGui::GetTime(); known = allItems(g_game, g_world.get()); }
    if (const std::string why = studio::unlockProblem(g_who, g_people, known); !why.empty()) { ImGui::PushTextWrapPos(); ImGui::TextColored({1, .75f, .3f, 1}, "%s", why.c_str()); ImGui::PopTextWrapPos(); }
    return ch;
}
// Lists of gear that a character comes with now and then.
static bool maybeUi() {
    bool ch = false; size_t all = 0; for (auto& m : g_who.maybe) all += m.size(); if (ImGui::Button((all ? "Random gear (" + std::to_string(all) + ")###maybe" : std::string("Random gear###maybe")).c_str(), {-130, 0})) ImGui::OpenPopup("Random gear");
    ImGui::SetItemTooltip("Weapons, helmets, chestplates and leggings they may come with"); const float u = ImGui::GetFontSize() / 18; ImGui::SetNextWindowSize({940 * u, 520 * u}, ImGuiCond_Appearing); bool open = true; if (!ImGui::BeginPopupModal("Random gear", &open)) return false;
    ImGui::PushTextWrapPos(); ImGui::Text("Each time they appear in a world, each kind has a %d%% chance to be something from its list, picked at random. Otherwise they have what they always have. What it is made of is picked at random as well: a material of the ground around them, or the one of what they usually have there.", sm::kChance); ImGui::PopTextWrapPos(); ImGui::Spacing();
    static std::vector<sm::ItemDef> items; static double at = -9; if (ImGui::GetTime() - at > 1) { at = ImGui::GetTime(); items = allItems(g_game, g_world.get()); std::stable_partition(items.begin(), items.end(), [](auto& d) { return d.custom; }); }
    static const int order[] = {sm::WEAPON, sm::HEAD, sm::TORSO, sm::LEGS}; static const char* const titles[] = {"Helmets", "Chestplates", "Leggings", "Weapons"};
    const float tall = ImGui::GetContentRegionAvail().y - 4 * ImGui::GetFrameHeightWithSpacing(); if (ImGui::BeginTable("kinds", 4, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchSame)) {
        for (int k : order) ImGui::TableSetupColumn(titles[k]);
        ImGui::TableHeadersRow(); ImGui::TableNextRow();
        for (int k : order) {
            auto& list = g_who.maybe[k]; ImGui::TableNextColumn(); ImGui::PushID(k); std::vector<const sm::ItemDef*> can; for (auto& d : items) if (d.slot == k && std::find(list.begin(), list.end(), d.id) == list.end()) can.push_back(&d);
            size_t i; ImGui::SetNextItemWidth(-1); ImGui::BeginDisabled(can.empty()); if (pick("##add", can.empty() ? list.empty() ? "None made yet" : "All of them are in" : "Add", can.size(), [&](size_t q) { return can[q]->name + (can[q]->custom && k == sm::WEAPON ? "  (yours)" : ""); }, i)) { list.push_back(can[i]->id); ch = true; } ImGui::EndDisabled();
            ImGui::BeginChild("list", {0, tall}); int gone = -1; for (size_t q = 0; q < list.size(); q++) { std::string name = "Missing"; for (auto& d : items) if (d.id == list[q]) name = d.name; ImGui::PushID(int(q)); if (ImGui::SmallButton("x")) gone = int(q); ImGui::SetItemTooltip("Remove"); ImGui::SameLine(); ImGui::TextUnformatted(name.c_str()); ImGui::SetItemTooltip("%s", name.c_str()); ImGui::PopID(); }
            if (list.empty()) ImGui::TextDisabled("Always the usual"); if (gone >= 0) { list.erase(list.begin() + gone); ch = true; } ImGui::EndChild(); ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (ImGui::Button("Done", {160 * u, 0})) ImGui::CloseCurrentPopup(); ImGui::EndPopup(); return ch;
}
// Special hearts: how they look, and what hurts whoever has them.
static bool heartsUi() {
    bool ch = false; const float u = ImGui::GetFontSize() / 18; const auto& cat = g_world->catalog;
    if (ImGui::Combo("Hearts", &g_who.hearts, hearts::kTitles, hearts::KINDS)) { g_who.hurts = hearts::usual(g_who.hearts, cat.hearts, cat.items); if (g_who.hearts == hearts::RED) g_who.hurts = {"hands"}; ch = true; }
    ImGui::SetItemTooltip("Like some of the game's characters. The usual red hearts can be hurt by everything.\nSpecial ones start with what the game uses for them, and you can change that."); if (!g_who.hearts) return ch;
    if (ImGui::Button((g_who.hurts.empty() ? std::string("Everything hurts them") : "What hurts them (" + std::to_string(g_who.hurts.size()) + ")").append("###hurts").c_str(), {-130, 0})) ImGui::OpenPopup("What hurts them");
    ImGui::SetNextWindowSize({760 * u, 520 * u}, ImGuiCond_Appearing); bool open = true; if (!ImGui::BeginPopupModal("What hurts them", &open)) return ch;
    ImGui::PushTextWrapPos(); ImGui::TextUnformatted("Everything that isn't in this list bounces off them. With an empty list, everything hurts them. A material counts for all gear made of it, and gear made of gold, silver or crystal also counts as the game's own weapons of that kind."); ImGui::PopTextWrapPos(); ImGui::Spacing();
    auto& list = g_who.hurts; static std::vector<Option> all; static double at = -9;
    if (ImGui::GetTime() - at > 1) {
        at = ImGui::GetTime(); all = {{"hands", "Bare hands"}, {"explosions", "Explosions"}}; for (auto& d : allItems(g_game, g_world.get())) if (d.slot >= sm::WEAPON && d.custom) all.push_back({"item:" + d.id, d.name + "  (yours)"});
        for (auto& m : sm::gMaterials) all.push_back({"made:" + m.id, "Made of " + m.name}); for (auto& i : cat.items.all) if (i.gear() && !sm::gamesTool(i.id) && i.id.compare(0, 12, "FirstPerson_")) all.push_back({"game:" + i.id, i.label + (i.kind == content::GameItem::TOOL ? "  (tool)" : "")});
    }
    const std::set<std::string> in(list.begin(), list.end()); std::vector<const Option*> can; for (auto& o : all) if (!in.count(o.key)) can.push_back(&o); size_t i; ImGui::SetNextItemWidth(330 * u);
    if (pick("##add", "Add", can.size(), [&](size_t q) { return can[q]->name; }, i)) { list.insert(list.begin(), can[i]->key); ch = true; }
    ImGui::SameLine(); ImGui::BeginDisabled(g_who.hearts < hearts::SILVER); if (ImGui::Button("As in the game")) { list = hearts::usual(g_who.hearts, cat.hearts, cat.items); ch = true; } ImGui::EndDisabled(); ImGui::SameLine(); ImGui::BeginDisabled(list.empty()); if (ImGui::Button("Empty")) { list.clear(); ch = true; } ImGui::EndDisabled();
    ImGui::BeginChild("list", {0, ImGui::GetContentRegionAvail().y - 2 * ImGui::GetFrameHeightWithSpacing()}, ImGuiChildFlags_Border); int gone = -1; std::map<std::string, const std::string*> names; for (auto& o : all) names[o.key] = &o.name;
    for (size_t q = 0; q < list.size(); q++) { auto n = names.find(list[q]); ImGui::PushID(int(q)); if (ImGui::SmallButton("x")) gone = int(q); ImGui::SetItemTooltip("Remove"); ImGui::SameLine(); ImGui::TextUnformatted(n == names.end() ? "Missing" : n->second->c_str()); ImGui::PopID(); }
    if (list.empty()) ImGui::TextDisabled("Everything hurts them"); if (gone >= 0) { list.erase(list.begin() + gone); ch = true; } ImGui::EndChild();
    ImGui::SetNextItemWidth(160 * u); if (ImGui::InputInt("Damage of each hit", &g_who.hit)) ch = true; g_who.hit = std::clamp(g_who.hit, 1, hearts::kMostDamage); ImGui::SetItemTooltip("Taken from their health, before what your gear adds"); ImGui::SameLine(ImGui::GetWindowWidth() - 176 * u);
    if (ImGui::Button("Done", {160 * u, 0})) ImGui::CloseCurrentPopup(); ImGui::EndPopup(); return ch;
}
static void saveCharacter() {
    if (!ready()) return;
    std::string id = g_who.id.empty() ? freeId(g_who.name, peopleDir(), "character") : g_who.id; std::error_code ec; sm::fs::create_directories(peopleDir(), ec); for (char& c : g_who.name) if (uint8_t(c) < 32) c = ' ';
    if (!sm::writeFile(peopleDir() / (id + ".txt"), content::toText(g_who))) { say("Couldn't save into the game folder.", true); return; }
    g_who.id = id; g_whoUnsaved = false; refreshItems(); addToGame(g_who.name);
}
static void peopleTab() {
    g_edit = &g_part;
    if (!g_world || (busy() && g_lookChanged)) { ImGui::Spacing(); ImGui::PushTextWrapPos(); ImGui::TextUnformatted(g_game.empty() ? "Pick your LEGO Worlds folder on the Install tab first." : busy() ? "One moment, the game's characters are being read." : g_worldError.c_str()); ImGui::PopTextWrapPos(); return; }
    const content::Catalog& cat = g_world->catalog; if (g_who.parts.empty() && g_who.id.empty()) newCharacter();
    auto label = [&](const std::string& id) { auto* c = cat.find(id); return c ? c->label : std::string("Standard"); };
    ImGui::BeginChild("list", {190, 0}, ImGuiChildFlags_Border);
    if (ImGui::Button("New character", {-1, 0})) newCharacter();
    ImGui::Separator();
    for (auto& c : g_people) if (ImGui::Selectable((c.name + "##" + c.id).c_str(), g_who.id == c.id)) openCharacter(c);
    ImGui::EndChild(); ImGui::SameLine();

    ImGui::BeginChild("form", {ImGui::GetContentRegionAvail().x * .56f, 0}); bool ch = false, look = false; size_t i; bool hero = g_who.id == "survivor"; ImGui::BeginChild("fields", {0, -56 * ImGui::GetFontSize() / 18});
    ImGui::PushItemWidth(-110); ch |= nameField(g_who.name);
    { std::vector<const content::NewCharacter*> mine; for (auto& c : g_people) if (c.id != g_who.id) mine.push_back(&c);  // the player's own first
      if (pick("Start from", "Copy a character", mine.size() + cat.chars.size(), [&](size_t k) { return k < mine.size() ? mine[k]->name + " (yours)" : cat.chars[k - mine.size()].label; }, i)) { if (i < mine.size()) copyOutfit(*mine[i], g_who); else copyOutfit(cat, cat.chars[i - mine.size()].id, g_who); look = true; }
      ImGui::SetItemTooltip("From the game: the outfit, and how they move and sound.\nFrom you: also their armor, weapon, random gear, behaviour, health and damage.\nThe name, biomes and how to unlock them stay as they are here."); }
    ImGui::PopItemWidth(); if (ImGui::Button("Surprise me")) { randomize(); look = true; }
    ImGui::SeparatorText("Outfit"); ImGui::BeginChild("parts", {0, std::max(200.f, ImGui::GetContentRegionAvail().y - (530 + (g_who.id == "survivor" ? 0 : 56 + (g_who.hearts ? 28 : 0) + (g_who.unlock.kind != sm::Unlock::FIND ? 28 : 0) + (g_who.unlock.own() ? 28 : 0))) * ImGui::GetFontSize() / 18)});
    if (ImGui::BeginTable("outfit", 3, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("a", ImGuiTableColumnFlags_WidthFixed, 120 * ImGui::GetFontSize() / 18); ImGui::TableSetupColumn("b"); ImGui::TableSetupColumn("c", ImGuiTableColumnFlags_WidthFixed, 150 * ImGui::GetFontSize() / 18);
        std::vector<std::string> rows; for (auto& p : partPools()) { rows.push_back(p); if (const std::string l = content::leftOf(p); !l.empty()) rows.push_back(l); }  // pairs have a line for the left one
        for (auto& pool : rows) {
            const std::string list = content::listOf(pool), left = content::leftOf(pool); const bool isLeft = list != pool; const char* none = isLeft ? "Same as the right one" : "None";
            ImGui::PushID(pool.c_str()); ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); std::string title = kindName(pool, limbs::isPool(pool)); for (auto& p : cat.pools) if (p.name == pool) title = p.title;
            if (isLeft || (!left.empty() && g_who.parts.count(left))) { title = pool; for (size_t k = 1; k < title.size(); k++) title[k] = char(tolower(uint8_t(title[k]))); }
            ImGui::TextUnformatted(title.c_str()); ImGui::TableNextColumn(); auto& o = optionsFor(pool); auto it = g_who.parts.find(pool); std::string shown = none; const content::Part* pair = nullptr; if (isLeft) if (auto r = g_who.parts.find(list); r != g_who.parts.end()) pair = cat.part(r->second.key); const bool bones = pair && pair->both(); if (bones && it != g_who.parts.end()) { g_who.parts.erase(it); it = g_who.parts.end(); look = true; } const int slot = armorIn(pool); const bool armor = slot >= 0 && !g_who.armor[slot].empty(); if (armor) { shown = "Missing"; for (auto& x : o) if (x.key == "item:" + g_who.armor[slot].substr(0, g_who.armor[slot].find('|'))) { shown = x.name; break; } } else if (it != g_who.parts.end()) { shown = "Missing"; for (auto& x : o) if (x.key == it->second.key) { shown = x.name; break; } }
            ImGui::BeginDisabled(bones); ImGui::SetNextItemWidth(-1); if (pick("##part", shown, o.size() + 1, [&](size_t k) { return k ? o[k - 1].name : std::string(none); }, i)) { look = true; choose(pool, i ? o[i - 1].key : ""); it = g_who.parts.find(pool); } ImGui::EndDisabled();
            ImGui::TableNextColumn(); static std::string placing;
            if (armor && !g_who.armor[slot].empty()) { ImGui::SetNextItemWidth(-1); look |= madeField("##made", g_who.armor[slot]); ImGui::SetItemTooltip("What it is made of"); }
            else if (it != g_who.parts.end()) {
                content::Choice& c = it->second; const content::Part* p = cat.part(c.key); float own[3]; bool tinted = p && p->main.tinted; if (tinted) { cd::Color t = cd::fromTint(p->main.tint); own[0] = t.r; own[1] = t.g; own[2] = t.b; }
                look |= colorField(c.recolor, c.color, tinted ? own : nullptr); bool body = false, picture = pool == "FaceTex"; for (auto& q : cat.pools) if (q.name == list) body = q.body; for (auto& q : g_parts) if ("lwsm:" + q.id == c.key && q.model) body = false; picture = picture || body;
                if (!body || !p || !p->main.path.empty()) {
                    ImGui::SameLine(0, 4); bool moved = c.moved(), open = placing == pool; if (moved) ImGui::PushStyleColor(ImGuiCol_Text, {.5f, .9f, 1, 1}); if (ImGui::Button(open ? "Done" : "Place", {-1, 0})) placing = open ? "" : pool; if (moved) ImGui::PopStyleColor(); ImGui::SetItemTooltip("Position, rotation and size");
                    if (open) {
                        ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::BeginDisabled(!moved); if (ImGui::Button("Put back", {-1, 0})) { std::fill_n(c.pos, 3, 0.f); std::fill_n(c.rot, 3, 0.f); c.scale = 1; look = true; } ImGui::EndDisabled(); ImGui::TableNextColumn();
                        const float lw = 86 * ImGui::GetFontSize() / 18; look |= numbers("Position", c.pos, picture ? 2 : 3, picture ? .005f : .01f, -20, 20, "%.3g", lw); if (!picture) look |= numbers("Rotation", c.rot, 3, 1, -360, 360, "%.4g", lw); look |= sizeField(c.scale, .01f, 100, "%.4g", lw);
                    }
                }
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::EndChild(); ImGui::SeparatorText("In the game"); ImGui::PushItemWidth(-130);
    if (pick("Moves like", label(g_who.moves), cat.chars.size(), [&](size_t k) { return cat.chars[k].label; }, i)) { g_who.moves = cat.chars[i].id; ch = true; }
    if (pick("Sounds like", label(g_who.voice), cat.chars.size(), [&](size_t k) { return cat.chars[k].label; }, i)) { g_who.voice = cat.chars[i].id; ch = true; }
    {
        static std::vector<Option> w; static double at = -9; if (ImGui::GetTime() - at > 1) { w = weapons(); at = ImGui::GetTime(); }
        size_t bar = g_who.weapon.find('|'); std::string held = g_who.weapon.substr(0, bar), shown = "Nothing"; bool mine = !held.compare(0, 5, "item:"); const sm::ItemDef* gear = gearHeld(g_who.weapon);  // one of the game's own that is, or can be, made of a material
        for (auto& x : w) if (x.key == held || (mine && gear && x.key == "game:" + gear->source)) shown = x.name;
        if (pick("Weapon", shown, w.size(), [&](size_t k) { return w[k].name; }, i)) { g_who.weapon = w[i].key + (w[i].key.compare(0, 5, "item:") ? "" : "|Stone"); look = true; }
        else if (mine || gear) {
            int m = mine && bar != std::string::npos ? sm::findMaterial(g_who.weapon.substr(bar + 1)) : -1; size_t first = gear ? 1 : 0;
            ImGui::PushID("held"); if (pick("Made of", m >= 0 ? madeOf(m).name : gear && !mine ? "As it is in the game" : "Stone", sm::gMaterials.size() + first, [&](size_t k) { return k < first ? std::string("As it is in the game") : madeOf(int(k - first)).name; }, i)) { g_who.weapon = i < first ? "game:" + gear->source : (gear ? "item:" + gear->id : held) + "|" + madeOf(int(i - first)).id; look = true; } ImGui::PopID();
        } else if (!held.empty() && ImGui::BeginCombo("Made of", "As it is in the game")) { ImGui::TextDisabled("The game's files have no model for this, so it can't be remade."); ImGui::EndCombo(); }
    }
    for (int k = 0; k < sm::WEAPON; k++) {
        std::string& a = g_who.armor[k]; std::vector<const sm::ItemDef*> v; for (auto& d : g_items) if (d.slot == k) v.push_back(&d);
        std::string shown = v.empty() ? std::string("Nothing (make one on the first tab)") : "Nothing"; if (!a.empty()) { shown = "Missing"; for (auto* d : v) if (d->id == a.substr(0, a.find('|'))) shown = d->name; }
        ImGui::PushID(k); const float all = ImGui::GetContentRegionAvail().x - 130; ImGui::SetNextItemWidth(a.empty() ? all : all * .58f - 4);
        if (pick(a.empty() ? kArmorNames[k] : "##armor", shown, v.size() + 1, [&](size_t q) { return q ? v[q - 1]->name : std::string("Nothing"); }, i)) { size_t bar = a.find('|'); a = i ? v[i - 1]->id + "|" + (bar == a.npos ? madeOf(metal()).id : a.substr(bar + 1)) : ""; look = true; }
        else if (!a.empty()) { ImGui::SameLine(0, 4); ImGui::SetNextItemWidth(all * .42f); look |= madeField(kArmorNames[k], a); }
        ImGui::PopID();
    }
    if (!hero) {
        ch |= maybeUi(); ch |= heartsUi(); ch |= ImGui::Combo("Behaviour", &g_who.mood, content::kMoods, 3);
        float half = (ImGui::GetContentRegionAvail().x - 130) / 2 - 4; ImGui::SetNextItemWidth(half); ch |= ImGui::InputInt("##h", &g_who.health); ImGui::SetItemTooltip("Health"); ImGui::SameLine(0, 8); ImGui::SetNextItemWidth(half); ch |= ImGui::InputInt("Health, damage", &g_who.damage); g_who.health = std::clamp(g_who.health, 1, 100); g_who.damage = std::clamp(g_who.damage, 0, 100);
        ch |= ImGui::Checkbox("Lives in worlds", &g_who.spawns);
        if (g_who.spawns) {
            ImGui::SameLine(); ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 130); std::string shown = g_who.themes.empty() ? "Every biome" : g_who.themes.size() == 1 ? themeTitle(g_who.themes[0]) : std::to_string(g_who.themes.size()) + " biomes";
            if (ImGui::BeginCombo("Biomes", shown.c_str())) { auto themes = cat.themes; for (auto& b : mine()) themes.push_back(b); for (auto& t : themes) { auto it = std::find(g_who.themes.begin(), g_who.themes.end(), t); bool on = it != g_who.themes.end(); if (ImGui::Checkbox(themeTitle(t).c_str(), &on)) { if (on) g_who.themes.push_back(t); else g_who.themes.erase(it); ch = true; } if (content::firstWorld(t)) ImGui::SetItemTooltip("One of the first worlds of a new game. Its quests need creatures that\nare rarer with someone else around, so \"Every biome\" leaves it out."); } ImGui::EndCombo(); }
            int common = content::howCommon(g_who.weight); if (ImGui::Combo("How common", &common, content::kCommon, 4)) { g_who.weight = content::kCommonWeight[common]; ch = true; }
            ImGui::SetItemTooltip("Of the characters that appear in a biome, this one is about\nRare: 1 in 500\nSometimes: 1 in 150\nOften: 1 in 40\nVery often: 1 in 10\nThere is never more than one at a time of a rare or occasional character.");
        }
        ch |= unlockField();
    }
    ImGui::PopItemWidth(); if (look) { g_lookChanged = true; } if (look || ch) g_whoUnsaved = true;
    ImGui::EndChild(); ImGui::BeginDisabled(busy());
    if (ImGui::Button(saveLabel(g_who.id, g_whoUnsaved), {160, 36})) saveCharacter();
    if (!g_who.id.empty() && !hero && deleteButton("Delete character?", g_who.name, "Switch to another character in the game first if you're playing as them.")) { std::error_code ec; sm::fs::remove(peopleDir() / (g_who.id + ".txt"), ec); refreshItems(); newCharacter(); say("Character deleted."); if (installed()) startJob(true, "Character deleted."); }
    ImGui::EndDisabled(); ImGui::EndChild(); ImGui::SameLine();
    if (g_lookChanged && !busy()) { dressUp(g_worn, g_who); optionsFor(""); g_lookChanged = false; }
    ImGui::BeginChild("view"); view(g_worn.drawn(), &g_worn.missing); ImGui::EndChild();
}

#include "biometab.h"

static void makeBackView() { ID3D11Texture2D* b = nullptr; if (SUCCEEDED(g_chain->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&b))) { g_dev->CreateRenderTargetView(b, nullptr, &g_backView); b->Release(); } }
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (ImGui_ImplWin32_WndProcHandler(w, m, wp, lp)) return 1;
    if (m == WM_SIZE && g_chain && wp != SIZE_MINIMIZED) { drop(g_backView); g_chain->ResizeBuffers(0, LOWORD(lp), HIWORD(lp), DXGI_FORMAT_UNKNOWN, 0); makeBackView(); return 0; }
    if (m == WM_DROPFILES) { wchar_t b[2048]; if (DragQueryFileW((HDROP)wp, 0, b, 2048)) importFile(b); DragFinish((HDROP)wp); return 0; }
    if (m == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcW(w, m, wp, lp);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
    ImGui_ImplWin32_EnableDpiAwareness();
    WNDCLASSEXW wc{}; wc.cbSize = sizeof wc; wc.lpfnWndProc = proc; wc.hInstance = inst; wc.lpszClassName = L"SurvivalForge"; wc.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW); wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(2));
    RegisterClassExW(&wc);
    float dpi = ImGui_ImplWin32_GetDpiScaleForMonitor(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY));
    g_window = CreateWindowExW(WS_EX_ACCEPTFILES, wc.lpszClassName, L"Survival Forge for LEGO Worlds", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, (int)(1240 * dpi), (int)(760 * dpi), nullptr, nullptr, inst, nullptr);
    DXGI_SWAP_CHAIN_DESC sd{}; sd.BufferCount = 2; sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.OutputWindow = g_window; sd.SampleDesc.Count = 1; sd.Windowed = TRUE;
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    HRESULT hr = E_FAIL;
    for (auto type : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP}) if (FAILED(hr)) hr = D3D11CreateDeviceAndSwapChain(nullptr, type, nullptr, 0, levels, 2, D3D11_SDK_VERSION, &sd, &g_chain, &g_dev, nullptr, &g_ctx);
    if (FAILED(hr) || !initRenderer()) { MessageBoxW(nullptr, L"Survival Forge needs Direct3D 11. Update your graphics driver and try again.", L"Survival Forge", MB_ICONERROR); return 1; }
    makeBackView();
    ImGui::CreateContext(); ImGuiIO& io = ImGui::GetIO(); io.IniFilename = nullptr;
    ImGui::StyleColorsDark(); ImGui::GetStyle().FrameRounding = 5; ImGui::GetStyle().FramePadding = {8, 5}; ImGui::GetStyle().ScaleAllSizes(dpi);
    wchar_t win[MAX_PATH]; GetWindowsDirectoryW(win, MAX_PATH); std::string font = sm::readFile(path(win) / L"Fonts" / L"segoeui.ttf");
    if (!font.empty()) { void* c = IM_ALLOC(font.size()); memcpy(c, font.data(), font.size()); io.Fonts->AddFontFromMemoryTTF(c, (int)font.size(), 18 * dpi); }
    else { ImFontConfig fc; fc.SizePixels = std::floor(13 * dpi); io.Fonts->AddFontDefault(&fc); }
    ImGui_ImplWin32_Init(g_window); ImGui_ImplDX11_Init(g_dev, g_ctx);
    buildBody({}); g_gear.material = std::max(0, sm::findMaterial("Stone")); startPart({}, "", {}); newItem();
    // Files dropped onto the .exe are imported; --game picks the game folder and --tab the first tab.
    int argc; wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc); path game; int open = -1;
    for (int i = 1; i < argc; i++) { if (!wcscmp(argv[i], L"--game") && i + 1 < argc) game = argv[++i]; else if (!wcscmp(argv[i], L"--tab") && i + 1 < argc) open = _wtoi(argv[++i]); }
    setGame(game.empty() ? findGame() : game);
    for (int i = 1; i < argc; i++) { if (!wcscmp(argv[i], L"--game") || !wcscmp(argv[i], L"--tab")) i++; else { importFile(argv[i]); if (open < 0) open = 1; } }
    LocalFree(argv);
    ShowWindow(g_window, show); UpdateWindow(g_window);
    for (bool go = true; go;) {
        for (MSG m; PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE);) { TranslateMessage(&m); DispatchMessageW(&m); if (m.message == WM_QUIT) go = false; }
        if (!go) break;
        if (IsIconic(g_window)) { Sleep(50); continue; }
        ImGui_ImplDX11_NewFrame(); ImGui_ImplWin32_NewFrame(); ImGui::NewFrame();
        ImGui::SetNextWindowPos({0, 0}); ImGui::SetNextWindowSize(io.DisplaySize);
        ImGui::Begin("main", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus);
        if (g_job.running && g_job.finished) {
            g_job.worker.join(); g_job.running = false; g_lookChanged = true; if (g_job.built) { refreshItems(); g_state = modState(); }
            static const void* shown; if (g_world && shown != g_world.get()) { shown = g_world.get(); sm::gMaterials = g_world->materials; sm::gBiomes = g_world->biomes; g_bones = g_world->rig.ok() ? g_world->rig.skeleton : rig::Skeleton(); g_pose.clear(); g_posing = 0; buildBody(g_world->body); }
            if (g_world) { dressHero(); if (!g_job.built) g_notes = g_world->notes; }
            if (!g_job.error.empty()) { say(g_job.error, true); if (!g_world) g_worldError = g_job.error; }
            else { g_worldError.clear(); if (g_job.built) g_notes = g_job.report.notes; if (!g_job.done.empty()) say(g_notes.empty() || !g_job.built ? g_job.done : g_job.done + " See the notes on the Install tab."); }
            if (g_again) { const bool all = g_againAll; g_again = g_againAll = false; startJob(true, "Everything is in the game. Restart LEGO Worlds if it is running.", {}, "", all); }
        }
        ImGui::BeginChild("content", {0, -ImGui::GetFrameHeightWithSpacing()});
        if (ImGui::BeginTabBar("tabs")) {
            auto tab = [&](const char* name, int i, auto&& f) { if (ImGui::BeginTabItem(name, nullptr, open == i ? ImGuiTabItemFlags_SetSelected : 0)) { f(); ImGui::EndTabItem(); } };
            tab("Install", 0, installTab); tab("Armor, weapons and tools", 1, itemsTab); tab("Character parts", 2, partsTab); tab("Characters", 3, peopleTab); tab("Biomes", 4, biomesTab);
            open = -1; ImGui::EndTabBar();
        }
        ImGui::EndChild();
        if (busy()) { std::string step; { std::lock_guard<std::mutex> l(g_job.lock); step = g_job.step; } ImGui::ProgressBar(-float(ImGui::GetTime()), {160, 0}, ""); ImGui::SameLine(); ImGui::TextUnformatted(step.c_str()); }
        else ImGui::TextColored(g_messageBad ? ImVec4(1, .5f, .4f, 1) : ImVec4(.6f, .9f, .6f, 1), "%s", g_message.c_str());
        ImGui::End();
        ImGui::Render();
        const float black[4] = {0, 0, 0, 1};
        g_ctx->OMSetRenderTargets(1, &g_backView, nullptr); g_ctx->ClearRenderTargetView(g_backView, black);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_chain->Present(1, 0);
    }
    if (g_job.worker.joinable()) g_job.worker.join();  // never leave half a file behind
    return 0;
}
