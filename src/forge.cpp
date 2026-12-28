// Survival Forge: installs the mod into LEGO Worlds and creates gear, character parts and characters for it.
#include <windows.h>
#include <commdlg.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <shellapi.h>
#include <shlobj.h>
#include <cstdio>
#include <thread>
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
#include "studio.h"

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

struct Constants { Mat mvp, world; float color[4], material[4], opts[4], eye[4]; };
static const char kShader[] = R"(
cbuffer C : register(b0) { row_major float4x4 mvp, world; float4 color, material, opts, eye; };
Texture2D tex : register(t0); SamplerState smp : register(s0);
struct V { float4 pos : SV_Position; float3 w : W; float3 n : N; float2 uv : T; };
V vs(float3 p : P, float3 n : N, float2 uv : T) { V o; o.pos = mul(float4(p, 1), mvp); o.w = mul(float4(p, 1), world).xyz; o.n = mul(float4(n, 0), world).xyz; o.uv = uv; return o; }
float4 ps(V i) : SV_Target {
    float3 base = color.rgb;
    if (opts.x > 0.5) { float4 t = tex.Sample(smp, i.uv); if (opts.w > 0.5) base = lerp(base, t.rgb, t.a); else { clip(t.a - 0.1); base = t.rgb; } }
    float lum = dot(base, float3(0.3, 0.59, 0.11));
    base = lerp(base, material.rgb * (0.3 + 0.95 * lum), opts.y);
    float3 n = normalize(i.n), e = normalize(eye.xyz - i.w);
    if (dot(n, e) < 0) n = -n;
    float3 l = normalize(float3(0.45, 0.8, 0.6));
    float light = 0.42 + 0.62 * saturate(dot(n, l)) + 0.12 * saturate(dot(n, float3(-0.7, 0.1, 0.3)));
    float spec = pow(saturate(dot(n, normalize(l + e))), 40) * opts.z;
    return float4(saturate(base * light + spec), 1);
})";
static ID3D11VertexShader* g_vs; static ID3D11PixelShader* g_ps; static ID3D11InputLayout* g_layout; static ID3D11Buffer* g_cb;
static ID3D11SamplerState* g_sampler; static ID3D11RasterizerState* g_raster; static ID3D11DepthStencilState* g_depthOn;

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
    if (FAILED(D3DCompile(kShader, sizeof kShader - 1, nullptr, nullptr, nullptr, "vs", "vs_4_0", 0, 0, &v, &e)) || FAILED(D3DCompile(kShader, sizeof kShader - 1, nullptr, nullptr, nullptr, "ps", "ps_4_0", 0, 0, &p, &e))) return false;
    g_dev->CreateVertexShader(v->GetBufferPointer(), v->GetBufferSize(), nullptr, &g_vs);
    g_dev->CreatePixelShader(p->GetBufferPointer(), p->GetBufferSize(), nullptr, &g_ps);
    const D3D11_INPUT_ELEMENT_DESC l[] = {{"P", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"N", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"T", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0}};
    g_dev->CreateInputLayout(l, 3, v->GetBufferPointer(), v->GetBufferSize(), &g_layout);
    v->Release(); p->Release();
    D3D11_BUFFER_DESC cb{sizeof(Constants), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0}; g_dev->CreateBuffer(&cb, nullptr, &g_cb);
    D3D11_SAMPLER_DESC s{}; s.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_WRAP; s.MaxLOD = D3D11_FLOAT32_MAX; g_dev->CreateSamplerState(&s, &g_sampler);
    D3D11_RASTERIZER_DESC r{}; r.FillMode = D3D11_FILL_SOLID; r.CullMode = D3D11_CULL_NONE; r.DepthClipEnable = TRUE; g_dev->CreateRasterizerState(&r, &g_raster);
    D3D11_DEPTH_STENCIL_DESC d{}; d.DepthEnable = TRUE; d.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL; d.DepthFunc = D3D11_COMPARISON_LESS; g_dev->CreateDepthStencilState(&d, &g_depthOn);
    return g_vs && g_ps && g_layout && g_cb && g_sampler && g_raster && g_depthOn;
}

// ---------------------------------------------------------------- what is being edited

// One of these for gear and one for character parts.
struct Editor {
    sm::ItemDef def; std::string id;     // id is empty until first saved. Parts only use the name and the alignment.
    std::string pool;                    // set for parts: the kind of part
    std::string fbx, png;                // file contents, copied into the game folder on save
    GpuMesh mesh; ID3D11ShaderResourceView* texture = nullptr;
    int material = 0; bool unsaved = false;
    bool flat() const { return !pool.empty() && !content::spotFor(pool); }  // a picture printed on the body
    Fit fit() const { return pool.empty() ? fitFor(def.slot) : fitFor(pool); }
} g_gear, g_part;
static Editor* g_edit = &g_gear;
struct BodyPart { GpuMesh mesh; std::string pool; float color[3]; };
static std::vector<BodyPart> g_body;
static float shineOf(const sm::Material& m) { static const float k[sm::LOOKS] = {.35f, .06f, .03f, .03f, .06f, .08f, .7f, .7f, .9f, .4f, .3f, .3f, .6f, .75f, .8f}; return k[m.look]; }
static const sm::Material& madeOf(int m) { return sm::gMaterials[size_t(std::clamp(m, 0, sm::materialCount() - 1))]; }
static int metal() { return std::max(0, sm::findMaterial("LegoBrick_Metal_SilverMetallic")); }

// Prints the picture straight onto a side of the body, the way the game's own torso and leg pictures are laid out.
static void project(Mesh& m, float x0, float x1, float top, float bottom, float v0, bool mirror) { for (auto& v : m) { v.u = std::clamp((v.p.x - x0) / (x1 - x0), 0.f, 1.f); if (mirror) v.u = 1 - v.u; v.v = std::clamp(v0 + (top - v.p.y) / (top - bottom) * (1 - v0), 0.f, 1.f); } }
static bool g_realBody = false;
static void buildBody(const std::vector<body::Piece>& real) {
    for (auto& b : g_body) drop(b.mesh.vb);
    g_body.clear(); g_realBody = !real.empty();
    auto add = [](const char* pool, float r, float g, float b, auto&& f) { Mesh m; f(m); g_body.emplace_back(); auto& x = g_body.back(); x.mesh.set(m); x.pool = pool; x.color[0] = r; x.color[1] = g; x.color[2] = b; };
    auto eyes = [](Mesh& m) { for (float x : {-.2f, .2f}) prism(m, {x, 4.05f, .55f}, {.05f, .07f, .03f}); prism(m, {0, 3.75f, .575f}, {.17f, .025f, .02f}); };
    if (g_realBody) {  // the game's own minifigure, exactly as the game has it
        for (auto& p : real) {
            std::string n = p.pool; bool skin = n.find("Head") != n.npos || n.find("Hand") != n.npos, legs = n == "Hips" || n.find("Leg") != n.npos;
            add(p.pool, skin ? .95f : legs ? .12f : .75f, skin ? .78f : legs ? .25f : .15f, skin ? .2f : legs ? .6f : .13f, [&](Mesh& m) { for (uint32_t i : p.mesh.idx) { auto& v = p.mesh.verts[i]; m.push_back({onMannequin({v.p.x, v.p.y, v.p.z}), {v.n.x, v.n.y, -v.n.z}, v.u, v.v}); } });
        }
        // Faces are printed on a thin shell in front of the head. One face is a quarter of the picture wide.
        add("FaceTex", .95f, .78f, .2f, [](Mesh& m) { cylinder(m, onMannequin({0, .3049f, 0}), .0512f / kUnit, .0725f / kUnit, -1, -1.33f, 1.33f, false); for (auto& v : m) { float a = std::atan2(v.p.x, v.p.z) / 1.33f, k = 1 - .035f * a * a * a * a; v.p.x *= k; v.p.z *= k; v.u = std::clamp(.125f + v.p.x * kUnit * 2.557f, .001f, .249f); v.v = std::clamp(.065f + (.3769f - v.p.y * kUnit) * 2.557f, .001f, .249f); } });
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
static void fitModel() {
    Editor& e = *g_edit; Vec size = e.mesh.hi - e.mesh.lo;
    // Helmets are matched by depth, so horns, plumes and crests don't shrink the part that covers the head.
    bool head = e.pool.empty() ? e.def.slot == sm::HEAD : e.pool == "Hat" || e.pool == "Hair"; float across = head && size.z > .2f ? size.z : std::max({size.x, size.y, size.z, 1e-6f});
    e.def.scale = std::clamp(e.fit().size / across, 0.0001f, 1000.f);
    for (int i = 0; i < 3; i++) e.def.pos[i] = e.def.rot[i] = 0;
    if (e.pool.empty() && head) e.def.pos[1] = .35f;  // on the head, clear of the face
}
static bool useModel(const std::string& bytes, bool fit) {
    Mesh m; std::string err; if (!loadFbx(bytes, m, err)) { say(err, true); return false; }
    g_edit->mesh.set(m); g_edit->fbx = bytes; if (fit) fitModel();
    return true;
}
static bool useTexture(const std::string& bytes) {
    tex::Image im = loadPng(bytes); auto* t = makeTexture(im);
    if (!t) { say(im.w ? "This image is too big for your graphics card." : std::string("This PNG couldn't be read: ") + stbi_failure_reason(), true); return false; }
    drop(g_edit->texture); g_edit->texture = t; g_edit->png = bytes; return true;
}
static void start(Editor& e, const std::string& id, const path& folder) {
    g_edit = &e; drop(e.texture); e.fbx.clear(); e.png.clear(); e.id = id; e.unsaved = false; drop(e.mesh.vb); e.mesh.count = 0;
    if (e.pool.empty()) e.mesh.set(simpleShape(e.def));
    if (id.empty()) return;
    std::string f = sm::readFile(folder / (id + ".fbx")), p = sm::readFile(folder / (id + ".png"));
    if (!f.empty()) useModel(f, false);
    if (!p.empty()) useTexture(p);
}
static void startItem(const sm::ItemDef& d, const std::string& id, const path& folder) { g_gear.def = d; start(g_gear, id, folder); }
static void newItem() { sm::ItemDef d; d.name = "Custom Helmet"; d.custom = true; startItem(d, "", {}); }
static void startPart(const content::NewPart& p, const std::string& id, const path& folder) {
    sm::ItemDef d; d.name = p.name; d.scale = p.scale; for (int i = 0; i < 3; i++) { d.pos[i] = p.pos[i]; d.rot[i] = p.rot[i]; }
    d.materialTint = 0; g_part.def = d; g_part.pool = p.pool; start(g_part, id, folder);
}
static void importFile(const path& p) {
    std::string ext = utf8(p.extension().wstring()); for (char& c : ext) c = (char)tolower(c);
    std::string bytes = sm::readFile(p);
    if (bytes.empty()) say("Couldn't open " + utf8(p.filename().wstring()), true);
    else if (ext == ".fbx" && g_edit->flat()) say("This kind of part is a picture. Import a .png, or pick a 3D kind of part first.", true);
    else if (ext == ".fbx") { if (useModel(bytes, true)) { g_edit->unsaved = true; say("Model imported. Use Position, Rotation and Size to line it up."); } }
    else if (ext == ".png") { if (useTexture(bytes)) { g_edit->unsaved = true; say("Texture imported."); } }
    else say("Only .fbx models and .png textures can be imported.", true);
}

static Mat itemMatrix() { const Editor& e = *g_edit; return placeAt(e.fit().anchor, e.def.pos, e.def.rot, e.def.scale); }
struct Drawn { const GpuMesh* mesh; Mat world; float color[3]; ID3D11ShaderResourceView* tex; float tint, shine; int material; bool ownColor = false, print = false; };
static void render(Target& t, Vec eye, Vec at, float fov, const std::vector<Drawn>& things, const float clear[4]) {
    D3D11_VIEWPORT vp{0, 0, (float)t.size, (float)t.size, 0, 1};
    g_ctx->OMSetRenderTargets(1, &t.rtv, t.dsv); g_ctx->ClearRenderTargetView(t.rtv, clear); g_ctx->ClearDepthStencilView(t.dsv, D3D11_CLEAR_DEPTH, 1, 0);
    g_ctx->RSSetViewports(1, &vp); g_ctx->RSSetState(g_raster); g_ctx->OMSetDepthStencilState(g_depthOn, 0); g_ctx->OMSetBlendState(nullptr, nullptr, ~0u);
    g_ctx->IASetInputLayout(g_layout); g_ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    g_ctx->VSSetShader(g_vs, nullptr, 0); g_ctx->PSSetShader(g_ps, nullptr, 0); g_ctx->GSSetShader(nullptr, nullptr, 0);
    g_ctx->VSSetConstantBuffers(0, 1, &g_cb); g_ctx->PSSetConstantBuffers(0, 1, &g_cb); g_ctx->PSSetSamplers(0, 1, &g_sampler);
    Mat vpMat = mul(lookAt(eye, at), perspective(fov, 1, .05f, 200));
    for (auto& d : things) {
        if (!d.mesh->vb) continue;
        const float* mt = d.ownColor ? d.color : madeOf(d.material).rgb;
        Constants c{mul(d.world, vpMat), d.world, {d.color[0], d.color[1], d.color[2], 1}, {mt[0], mt[1], mt[2], 1}, {d.tex ? 1.f : 0.f, d.tint, d.shine, d.print ? 1.f : 0.f}, {eye.x, eye.y, eye.z, 1}};
        g_ctx->UpdateSubresource(g_cb, 0, nullptr, &c, 0, 0); g_ctx->PSSetShaderResources(0, 1, &d.tex);
        UINT stride = sizeof(Vertex), off = 0; g_ctx->IASetVertexBuffers(0, 1, &d.mesh->vb, &stride, &off); g_ctx->Draw(d.mesh->count, 0);
    }
    ID3D11ShaderResourceView* none = nullptr; g_ctx->PSSetShaderResources(0, 1, &none);
}
static Drawn itemDrawn() { const Editor& e = *g_edit; bool gear = e.pool.empty(); return {&e.mesh, itemMatrix(), {.75f, .75f, .75f}, e.texture, gear ? e.def.materialTint : 0, gear ? shineOf(madeOf(e.material)) : .25f, e.material}; }
static std::string renderIcon() {  // 128x128 PNG for the in-game menu, which adds the material's color
    static Target t; t.ensure(128);
    Mat m = itemMatrix(); Vec lo{1e30f, 1e30f, 1e30f}, hi = lo * -1, a = g_edit->mesh.lo, b = g_edit->mesh.hi;
    for (int i = 0; i < 8; i++) { Vec p = apply(m, {i & 1 ? b.x : a.x, i & 2 ? b.y : a.y, i & 4 ? b.z : a.z}); lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)}; hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)}; }
    Vec c = (lo + hi) * .5f, half = hi - c; float r = std::max(.05f, std::sqrt(dot(half, half)));
    const float clear[4] = {0, 0, 0, 0};
    render(t, c + norm({.5f, .35f, 1}) * (r * 3.4f), c, 34, {[] { Drawn d = itemDrawn(); d.tint = 0; d.shine = .15f; return d; }()}, clear);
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
static bool isThere(const path& p) { std::error_code e; return sm::fs::exists(p, e); }
static path itemsDir() { return g_game / L"SurvivalMode" / L"items"; }
static path partsDir() { return modDir(g_game) / L"parts"; }
static path peopleDir() { return modDir(g_game) / L"characters"; }
static void refreshItems() { g_items.clear(); g_parts.clear(); g_people.clear(); if (g_game.empty()) return; g_items = sm::loadItems(itemsDir()); g_parts = loadParts(g_game); g_people = loadCharacters(g_game); }

// Reading the game's files and building the new ones takes a while, so it happens beside the window.
struct Job { std::thread worker; std::atomic<bool> running{false}, finished{false}; std::mutex lock; std::string step, error, done; Report report; bool built = false; } g_job;
static std::shared_ptr<World> g_world; static std::string g_worldError; static std::vector<std::string> g_notes; static bool g_noFlying = true, g_lookChanged = true, g_again = false;
static bool busy() { return g_job.running; }
static void startJob(bool build, const std::string& done) {
    if (busy()) { g_again = g_again || build; return; }
    if (g_job.worker.joinable()) g_job.worker.join();
    g_job.running = true; g_job.finished = false; g_job.error.clear(); g_job.done = done; g_job.built = build; g_job.step = "Starting";
    g_job.worker = std::thread([build, game = g_game, fly = g_noFlying] {
        auto step = [](const std::string& s) { std::lock_guard<std::mutex> l(g_job.lock); g_job.step = s; };
        try { if (!g_world) g_world = openWorld(game, step); if (build) g_job.report = rebuild(game, *g_world, fly, step); } catch (std::exception& e) { g_job.error = e.what(); }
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
    if (have == embeddedMod()) return INSTALLED;
    return have.find("LWSM_SURVIVAL_MOD") != have.npos ? OUTDATED : FOREIGN;
}
static ModState g_state; static void clearHero();
static bool installed() { return g_state == INSTALLED || g_state == OUTDATED; }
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
    std::error_code ec; sm::fs::create_directories(itemsDir(), ec); renewIcons(); saveSettings();
    if (ec || !sm::writeFile(g_game / L"d3d11.dll", embeddedMod())) say("Windows wouldn't let me write to the game folder. Close LEGO Worlds and try again.", true);
    else startJob(true, "Installed. Start LEGO Worlds from Steam and press F8 in the game.");
    g_state = modState();
}
static void uninstall() {
    if (busy()) { say("One moment, still working.", true); return; }
    std::error_code ec; g_state = modState(); std::string err;
    try { removePatch(g_game); } catch (std::exception& e) { err = e.what(); }
    if (installed()) sm::fs::remove(g_game / L"d3d11.dll", ec);
    g_state = modState();
    if (g_state == NOT_INSTALLED && err.empty()) say("Removed. Everything you made is kept in the SurvivalMode folder in case you reinstall.");
    else say("Couldn't remove the mod. Close LEGO Worlds and try again.", true);
}
static void addToGame(const std::string& name) { if (installed()) startJob(true, name + " is in the game. Restart LEGO Worlds if it is running."); else say(name + " is saved. Press Install on the first tab to put it in the game."); }
static std::string freeId(const std::string& name, const path& dir, const char* fallback) { std::string base = sm::safeId(name), id; if (base.empty()) base = fallback; id = base; for (int n = 2; isThere(dir / (id + ".txt")); n++) id = base + "_" + std::to_string(n); return id; }
static bool ready() { if (g_game.empty()) say("Pick your LEGO Worlds folder on the Install tab first.", true); return !g_game.empty(); }
static bool saveFiles(const path& dir, const std::string& id, const std::string& text) {
    std::error_code ec; sm::fs::create_directories(dir, ec); bool ok = true;
    for (auto& f : {std::pair<const char*, const std::string*>{".fbx", &g_edit->fbx}, {".png", &g_edit->png}}) if (!f.second->empty()) ok = ok && sm::writeFile(dir / (id + f.first), *f.second); else sm::fs::remove(dir / (id + f.first), ec);
    ok = ok && sm::writeFile(dir / (id + ".txt"), text);  // last: only finished things are used
    if (!ok) { say("Couldn't save into the game folder.", true); return false; }
    g_edit->id = id; g_edit->unsaved = false; refreshItems(); return true;
}
static void saveItem() {
    if (!ready()) return;
    Editor& e = g_gear; g_edit = &e; std::string id = e.id.empty() ? freeId(e.def.name, itemsDir(), "item") : e.id; sm::sanitize(e.def);
    std::error_code ec; sm::fs::create_directories(itemsDir(), ec); sm::writeFile(itemsDir() / sm::iconName(id), renderIcon());
    if (saveFiles(itemsDir(), id, sm::itemToText(e.def))) addToGame(e.def.name);
}
static void savePart() {
    if (!ready()) return;
    Editor& e = g_part; g_edit = &e; if (e.flat() ? e.png.empty() : e.fbx.empty()) { say(e.flat() ? "Import a .png picture first." : "Import an .fbx model first.", true); return; }
    content::NewPart p; p.id = e.id.empty() ? freeId(e.def.name, partsDir(), "part") : e.id; sm::sanitize(e.def); p.name = e.def.name; p.pool = e.pool; p.scale = e.def.scale; for (int i = 0; i < 3; i++) { p.pos[i] = e.def.pos[i]; p.rot[i] = e.def.rot[i]; }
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
static void saveReport() {  // names, sizes and the mod's own log; no game files and no personal folders
    path to; if (!pickFile(L"Save problem report", L"Text file\0*.txt\0", true, L"txt", to)) return;
    std::ostringstream o; std::error_code ec;
    o << "Survival Mode report\nmod state: " << modState() << "\n\nGame folder:\n";
    for (sm::fs::directory_iterator it(g_game, ec), end; !ec && it != end; it.increment(ec)) { std::error_code e2; o << "  " << utf8(it->path().filename().wstring()) << "  " << (it->is_directory(e2) ? 0 : it->file_size(e2)) << "\n"; }
    o << "\nLast problems:\n" << g_worldError << "\n"; for (auto& n : g_notes) o << n << "\n";
    o << "\nLog from the last time the game ran:\n" << sm::readFile(g_game / L"SurvivalMode" / L"log.txt");
    say(sm::writeFile(to, o.str()) ? "Report saved." : "Couldn't save the report there.", false);
}

// ---------------------------------------------------------------- windows

static void installTab() {
    ImGui::Spacing();
    if (g_game.empty()) ImGui::TextWrapped("LEGO Worlds wasn't found automatically. Press \"Choose game folder\" and pick LEGO_Worlds_DX11.exe.");
    else {
        ImGui::TextWrapped("Game: %s", utf8(g_game.wstring()).c_str());
        const char* text[] = {"Survival Mode is not installed.", "Survival Mode is installed.", "An older Survival Mode is installed.", "Another mod is already using d3d11.dll here (ReShade, for example). Remove it first; both can't run together."};
        ImGui::TextColored(g_state == INSTALLED ? ImVec4(.4f, .9f, .4f, 1) : ImVec4(1, .75f, .3f, 1), "%s", text[g_state]);
        if (g_world && !busy()) ImGui::TextDisabled("%zu characters, %d materials and %zu %s read. %s", g_world->catalog.chars.size(), sm::materialCount(), sm::gBiomes.size(), sm::gBiomes.size() == 1 ? "biome" : "biomes", g_realBody ? "Previews use the game's own character model." : "Previews use a simple figure.");
        if (!g_worldError.empty()) { ImGui::PushTextWrapPos(); ImGui::TextColored({1, .5f, .4f, 1}, "%s", g_worldError.c_str()); ImGui::PopTextWrapPos(); }
        ImGui::Spacing(); ImGui::BeginDisabled(busy());
        ImGui::BeginDisabled(g_state == FOREIGN);
        if (ImGui::Button(g_state == OUTDATED ? "Update" : g_state == INSTALLED ? "Install again" : "Install", {200, 44})) install();
        ImGui::EndDisabled(); ImGui::SameLine();
        ImGui::BeginDisabled(!installed());
        if (ImGui::Button("Uninstall", {200, 44})) uninstall();
        ImGui::EndDisabled();
        if (ImGui::Checkbox("Take flying out of the game", &g_noFlying)) { saveSettings(); if (installed()) startJob(true, g_noFlying ? "Characters no longer fly." : "Flying is back."); }
        ImGui::EndDisabled();
    }
    ImGui::Spacing(); ImGui::BeginDisabled(busy());
    if (ImGui::Button("Choose game folder", {200, 0})) { path p; if (pickFile(L"Pick LEGO_Worlds_DX11.exe", L"LEGO Worlds\0LEGO_Worlds_DX11.exe\0", false, L"exe", p)) { say("Game folder set."); setGame(p.parent_path()); } }
    if (!g_game.empty()) { ImGui::SameLine(); if (ImGui::Button("Save problem report", {200, 0})) saveReport(); }
    ImGui::EndDisabled();
    ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();
    ImGui::TextUnformatted("Playing");
    ImGui::BulletText("Close LEGO Worlds before you install or add something, then start its DirectX 11 version from Steam.");
    ImGui::BulletText("Press F8 in the game to open the Survival menu and switch the mode on.");
    ImGui::BulletText("Pick the Survivor in the character menu: your armor and weapons show on them.");
    ImGui::BulletText("For your own character, put on the Survival helmet and chestplate in the character editor.");
    ImGui::BulletText("Take damage once and pick up a few studs so the mod recognises your character.");
    if (!g_notes.empty() && !busy()) { ImGui::Spacing(); ImGui::SeparatorText("Notes"); ImGui::PushTextWrapPos(); for (auto& n : g_notes) ImGui::TextUnformatted(n.c_str()); ImGui::PopTextWrapPos(); }
}

static void view(const std::vector<Drawn>& things) {
    static float yaw = 25, pitch = 12, dist = 9; static Target t;
    ImVec2 avail = ImGui::GetContentRegionAvail(); float side = std::max(64.f, std::min(avail.x, avail.y - 40));
    t.ensure(std::clamp((int)side * 2, 128, 2048));
    float ry = yaw * .0174533f, rp = pitch * .0174533f; Vec at{0, 2.35f, 0}; const float bg[4] = {.16f, .18f, .23f, 1};
    render(t, at + Vec{std::sin(ry) * std::cos(rp), std::sin(rp), std::cos(ry) * std::cos(rp)} * dist, at, 38, things, bg);
    g_ctx->OMSetRenderTargets(1, &g_backView, nullptr);
    ImGui::Image((ImTextureID)t.srv, {side, side});
    ImGui::SetCursorScreenPos(ImGui::GetItemRectMin()); ImGui::InvisibleButton("orbit", {side, side});
    if (ImGui::IsItemActive()) { yaw -= ImGui::GetIO().MouseDelta.x * .5f; pitch = std::clamp(pitch + ImGui::GetIO().MouseDelta.y * .5f, -85.f, 85.f); }
    if (ImGui::IsItemHovered()) dist = std::clamp(dist * (1 - ImGui::GetIO().MouseWheel * .1f), 2.f, 30.f);
    ImGui::TextDisabled("Drag to turn, scroll to zoom.");
}
// The mannequin, with pictures and colors swapped in per body part.
struct Dress { ID3D11ShaderResourceView* tex = nullptr; bool colored = false; float color[3] = {1, 1, 1}; };
static std::vector<Drawn> bodyDrawn(const std::map<std::string, Dress>& dress) {
    std::vector<Drawn> v; bool face = dress.count("FaceTex");
    for (auto& b : g_body) {
        if (b.pool == (face ? "DefaultFace" : "FaceTex")) continue;
        Drawn d{&b.mesh, scaleBy(1), {b.color[0], b.color[1], b.color[2]}, nullptr, 0, .25f, 0}; d.print = b.pool != "FaceTex"; auto it = dress.find(b.pool);
        if (it == dress.end()) {  // the other half of a pair shares its colors
            bool left = !b.pool.compare(0, 5, "Left "); it = dress.find(left ? "Right " + b.pool.substr(5) : b.pool == "Head Back" ? "Head Front" : b.pool == "Body Back" ? "Body Front" : "");
            if (it != dress.end()) { if (left) d.tex = it->second.tex; if (it->second.colored) std::copy_n(it->second.color, 3, d.color); }
        } else { d.tex = it->second.tex; if (it->second.colored) std::copy_n(it->second.color, 3, d.color); }
        v.push_back(d);
    }
    return v;
}
static bool alignment(bool& changed) {  // import buttons and placement, shared by gear and parts
    Editor& e = *g_edit; path p; bool flat = e.flat(), cleared = false;
    if (!flat) { if (ImGui::Button("Import .fbx") && pickFile(L"Pick a model", L"FBX model\0*.fbx\0", false, L"fbx", p)) importFile(p); ImGui::SameLine(); }
    if (ImGui::Button("Import .png") && pickFile(L"Pick a texture", L"PNG texture\0*.png\0", false, L"png", p)) importFile(p);
    ImGui::SameLine(); ImGui::BeginDisabled(e.fbx.empty() && e.png.empty());
    if (ImGui::Button("Clear")) { e.fbx.clear(); e.png.clear(); drop(e.texture); if (e.pool.empty()) e.mesh.set(simpleShape(e.def)); else { drop(e.mesh.vb); e.mesh.count = 0; } e.def.scale = 1; for (int i = 0; i < 3; i++) e.def.pos[i] = e.def.rot[i] = 0; changed = cleared = true; }
    ImGui::EndDisabled(); if (flat) return cleared;
    ImGui::PushItemWidth(-110);
    changed |= ImGui::DragFloat3("Position", e.def.pos, .01f, -20, 20, "%.2f");
    changed |= ImGui::DragFloat3("Rotation", e.def.rot, 1, -360, 360, "%.0f");
    changed |= ImGui::DragFloat("Size", &e.def.scale, .005f, .0001f, 1000, "%.4f", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
    ImGui::PopItemWidth();
    ImGui::BeginDisabled(e.fbx.empty()); if (ImGui::Button("Fit to character")) { fitModel(); changed = true; } ImGui::EndDisabled();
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
static void removeFiles(const path& dir, const std::string& id) { std::error_code ec; for (const char* e : {".txt", ".fbx", ".png"}) sm::fs::remove(dir / (id + e), ec); }
static const char* saveLabel(const std::string& id, bool unsaved) { return id.empty() ? "Add to game" : unsaved ? "Save changes" : "Saved"; }

static const struct { const char *pool, *name; } kPartKinds[] = {{"Hat", "Hat"}, {"Hair", "Hair"}, {"Torso_Attachment", "Back item"}, {"Cape", "Cape"}, {"SkinnedBeard", "Beard or neck"}, {"FaceTex", "Face"}, {"Body Front", "Torso print"}, {"Right Arm", "Arm print"}, {"Hips", "Hip print"}, {"Right Leg", "Leg print"}};
static const char* kindName(const std::string& pool) { for (auto& k : kPartKinds) if (pool == k.pool) return k.name; return pool.c_str(); }
static std::string lower(std::string s) { for (char& c : s) c = char(tolower(uint8_t(c))); return s; }
// A dropdown with a search box, for the game's very long lists.
static bool pick(const char* label, const std::string& shown, size_t n, const std::function<std::string(size_t)>& name, size_t& out) {
    static char find[64]; bool chosen = false; ImGui::SetNextWindowSizeConstraints({260, 0}, {600, 420});
    if (!ImGui::BeginCombo(label, shown.c_str(), ImGuiComboFlags_HeightLargest)) return false;
    if (ImGui::IsWindowAppearing()) { find[0] = 0; ImGui::SetKeyboardFocusHere(); }
    ImGui::SetNextItemWidth(-1); ImGui::InputTextWithHint("##find", "Search", find, sizeof find);
    std::vector<size_t> hits; std::string want = lower(find); for (size_t i = 0; i < n; i++) if (want.empty() || lower(name(i)).find(want) != std::string::npos) hits.push_back(i);
    ImGui::BeginChild("hits", {0, std::min(320.f, (float(hits.size()) + .5f) * ImGui::GetTextLineHeightWithSpacing())}); ImGuiListClipper clip; clip.Begin(int(hits.size()));
    while (clip.Step()) for (int i = clip.DisplayStart; i < clip.DisplayEnd; i++) { ImGui::PushID(i); if (ImGui::Selectable(name(hits[size_t(i)]).c_str())) { out = hits[size_t(i)]; chosen = true; } ImGui::PopID(); }
    ImGui::EndChild(); if (chosen) ImGui::CloseCurrentPopup();
    ImGui::EndCombo(); return chosen;
}
static const std::string kTexDir = "Chars\\Super_Character_Texture\\";
static content::Bytes dataFor(const std::string& f) { return g_world && !busy() ? g_world->files.read(f) : throw content::Problem("not loaded"); }
static std::string facePicture(const content::Part& p) {  // a face is a small character of its own; its picture is named inside
    cd::File x(dataFor("CHARS\\SUPER_CHARACTER\\FACETEX\\" + p.main.path + ".CD")); auto* l = x.list("Texture"); return l && !l->empty() ? cd::readTexture((*l)[0]).path : "";
}
static tex::Image partPicture(const content::Part& p, const std::string& shortPath, const content::Choice* c) {
    bool face = g_world->catalog.pools[size_t(p.pool)].name == "FaceTex"; content::Bytes b = dataFor((face ? facePicture(p) : kTexDir + shortPath) + "_DX11.TEX"); if (c && c->recolor) content::recolorTexture(b, c->color);
    tex::Image im; if (!tex::decode(b, im)) throw content::Problem("unexpected picture"); return im;
}


struct Look { GpuMesh mesh; Drawn drawn; ID3D11ShaderResourceView* tex = nullptr; };
struct Dressed {
    std::vector<std::unique_ptr<Look>> looks; std::map<std::string, Dress> dress;
    void clear() { for (auto& l : looks) { drop(l->mesh.vb); drop(l->tex); } looks.clear(); std::set<void*> gone; for (auto& d : dress) if (d.second.tex && gone.insert(d.second.tex).second) d.second.tex->Release(); dress.clear(); }
    std::vector<Drawn> drawn() const { auto v = bodyDrawn(dress); for (auto& l : looks) v.push_back(l->drawn); return v; }
} g_worn, g_hero;  // the character being made, and the Survivor who shows gear and parts
static void addLook(Dressed& to, const Mesh& m, const Mat& world, const tex::Image& im, const float* color, bool tinted) {
    if (m.empty()) return;
    auto l = std::make_unique<Look>(); l->mesh.set(m); l->tex = im.w ? makeTexture(im) : nullptr; l->drawn = {&l->mesh, world, {color[0], color[1], color[2]}, l->tex, tinted ? 1.f : 0.f, .25f, 0, tinted}; to.looks.push_back(std::move(l));
}
static void wearItem(Dressed& to, int slot, const std::string& id, int material) {
    for (auto& d : allItems(g_game)) if (d.id == id) {
        Mesh m; std::string err; tex::Image im; if (d.custom) { std::string f = sm::readFile(itemsDir() / (id.substr(7) + ".fbx")); if (!f.empty()) loadFbx(f, m, err); im = loadPng(sm::readFile(itemsDir() / (id.substr(7) + ".png"))); }
        if (m.empty()) m = simpleShape(d);
        const float white[3] = {1, 1, 1}; addLook(to, m, placeAt(fitFor(slot).anchor, d.pos, d.rot, d.scale), models::skin(im.w ? &im : nullptr, madeOf(material), d.custom ? d.materialTint : 1, 0), white, false); return;
    }
}
static void dressUp(Dressed& to, const content::NewCharacter& who) {
    to.clear(); if (!g_world) return;
    const content::Catalog& cat = g_world->catalog;
    for (auto& ch : who.parts) {
        const content::Choice& c = ch.second;
        try {
            if (!c.key.compare(0, 5, "lwsm:")) {
                for (auto& p : g_parts) if ("lwsm:" + p.id == c.key) {
                    tex::Image im = loadPng(sm::readFile(partsDir() / (p.id + ".png"))); const float grey[3] = {.78f, .78f, .78f};
                    if (content::spotFor(p.pool)) { Mesh m; std::string err; loadFbx(sm::readFile(partsDir() / (p.id + ".fbx")), m, err); addLook(to, m, placeAt(fitFor(p.pool).anchor, p.pos, p.rot, p.scale), im, grey, false); }
                    else {
                        if (p.pool == "FaceTex" && !(im.w >= 1024 && im.w == im.h)) { tex::Image one = tex::resize(im, 256, 256); im.w = im.h = 1024; im.px.assign(1024 * 1024 * 4, 0); for (int y = 0; y < 256; y++) memcpy(&im.px[size_t(y) * 4096], &one.px[size_t(y) * 1024], 1024); }
                        to.dress[p.pool].tex = makeTexture(im); if (p.pool == "Body Front") to.dress["Body Back"].tex = to.dress[p.pool].tex;
                    }
                }
                continue;
            }
            const content::Part* p = cat.part(c.key); if (!p) continue;
            const content::Pool& pool = cat.pools[size_t(p->pool)]; cd::Color t = cd::fromTint(p->main.tint); float color[3] = {t.r, t.g, t.b}; bool tinted = p->main.tinted; if (c.recolor) { std::copy_n(c.color, 3, color); tinted = true; }
            if (pool.body || pool.name == "FaceTex") {
                auto put = [&](const char* where, const content::Tinted& from, bool first) { if (from.path.empty() && !from.tinted && !first) return; Dress& d = to.dress[where]; cd::Color q = cd::fromTint(from.tint); if (from.tinted) { d.colored = true; d.color[0] = q.r; d.color[1] = q.g; d.color[2] = q.b; } if (c.recolor) { d.colored = true; std::copy_n(c.color, 3, d.color); } if (!from.path.empty()) try {
                    tex::Image im = partPicture(*p, from.path, &c); d.tex = makeTexture(im);
                    if (first && pool.name == "Body Front") { Dress& back = to.dress["Body Back"]; const uint8_t* q = &im.px[(size_t(im.h * 9 / 10) * im.w + im.w / 50) * 4]; back.colored = true; for (int k = 0; k < 3; k++) back.color[k] = q[k] / 255.f; }  // a plain back in the color of the front, unless it has its own
                } catch (std::exception&) {} };
                put(pool.name.c_str(), p->main, true); static const std::map<std::string, const char*> other = {{"Body Front", "Body Back"}, {"Head Front", "Head Back"}, {"Right Arm", "Left Arm"}, {"Right Hand", "Left Hand"}, {"Right Leg", "Left Leg"}};
                auto o = other.find(pool.name); if (o != other.end() && !p->linked.empty()) put(o->second, p->linked[0], false);
                if (pool.name == "FaceTex" && !to.dress["FaceTex"].tex) to.dress.erase("FaceTex");
                continue;
            }
            if (p->main.path.empty()) continue;
            std::string file; if (p->main.path.find('\\') != std::string::npos) file = "CHARS\\SUPER_CHARACTER\\" + content::upper(p->main.path) + "_DX11"; else { std::string want = "\\" + content::upper(p->main.path) + "_DX11.GSC"; for (auto& n : g_world->files.names) if (content::ends(n, want)) { file = n.substr(0, n.size() - 4); break; } }
            if (file.empty() || !g_world->files.has(file + ".GSC")) continue;
            gsc::Mesh g = gsc::Model(dataFor(file + ".GSC")).firstMesh(); Mesh m; Vec at = p->locator >= 0 ? locator(p->locator) : Vec{}; for (uint32_t i : g.idx) { auto& v = g.verts[i]; m.push_back({onMannequin(Vec{v.p.x, v.p.y, v.p.z} + at), {v.n.x, v.n.y, -v.n.z}, v.u, v.v}); }
            tex::Image im; try { gsc::Textures x(dataFor(file + ".NXG_TEXTURES")); auto& q = x.list[size_t(x.main())]; tex::decode(content::Bytes(x.d.begin() + long(q.dds), x.d.begin() + long(q.dds + q.info.size)), im); } catch (std::exception&) {}
            addLook(to, m, scaleBy(1), im, color, tinted);
        } catch (std::exception&) {}  // the preview goes without this one
    }
    if (!who.weapon.compare(0, 5, "item:")) { std::string k = who.weapon.substr(5); size_t bar = k.find('|'); wearItem(to, sm::WEAPON, k.substr(0, bar), std::max(0, sm::findMaterial(bar == k.npos ? "Stone" : k.substr(bar + 1)))); }
    if (who.armor) { wearItem(to, sm::HEAD, "helmet", metal()); wearItem(to, sm::TORSO, "chestplate", metal()); wearItem(to, sm::LEGS, "leggings", metal()); if (who.weapon.empty()) wearItem(to, sm::WEAPON, "sword", metal()); }
}
static void clearHero() { g_hero.clear(); }
static void dressHero() {
    if (!g_world || g_world->catalog.chars.empty()) return;
    content::NewCharacter n; bool saved = false; for (auto& c : g_people) if (c.id == "survivor") { n = c; saved = true; }
    if (!saved) n = survivor(g_world->catalog);
    n.armor = false; n.weapon.clear(); dressUp(g_hero, n);
}

static void itemsTab() {
    g_edit = &g_gear;
    ImGui::BeginChild("list", {190, 0}, ImGuiChildFlags_Border);
    if (ImGui::Button("New item", {-1, 0})) newItem();
    ImGui::Separator();
    for (auto& d : g_items) { std::string id = d.id.substr(7); if (ImGui::Selectable((d.name + "##" + id).c_str(), g_gear.id == id)) startItem(d, id, itemsDir()); }
    if (g_items.empty()) ImGui::TextDisabled("Saved items\nappear here.");
    ImGui::EndChild(); ImGui::SameLine();

    ImGui::BeginChild("form", {ImGui::GetContentRegionAvail().x * .5f, 0});
    sm::ItemDef& d = g_gear.def; bool ch = false, tool = d.slot > sm::WEAPON;
    ImGui::PushItemWidth(-110);
    ch |= nameField(d.name);
    if (ImGui::Combo("Used as", &d.slot, sm::kSlotNames, sm::SLOT_COUNT, sm::SLOT_COUNT)) { ch = true; tool = d.slot > sm::WEAPON; if (tool) d.power = std::max(d.power, 100); if (g_gear.fbx.empty()) g_gear.mesh.set(simpleShape(d)); else fitModel(); }
    ch |= ImGui::SliderInt(tool ? "Speed" : d.slot == sm::WEAPON ? "Extra damage" : "Protection", &d.power, tool ? 10 : 0, tool ? 400 : d.slot == sm::WEAPON ? 200 : 40, "%d%%", ImGuiSliderFlags_AlwaysClamp);
    ch |= ImGui::SliderInt("Durability", &d.durability, 1, 500, "%d", ImGuiSliderFlags_AlwaysClamp);
    ch |= ImGui::InputInt("Price", &d.price, 50, 500);
    ImGui::PopItemWidth();
    ImGui::SeparatorText("Look");
    alignment(ch);
    ImGui::PushItemWidth(-110); ch |= ImGui::SliderFloat("Material color", &d.materialTint, 0, 1, "%.2f", ImGuiSliderFlags_AlwaysClamp); ImGui::PopItemWidth();
    if (ch) { sm::sanitize(d); g_gear.unsaved = true; }
    ImGui::SeparatorText("In each material");
    static char find[40]; ImGui::SetNextItemWidth(-1); ImGui::InputTextWithHint("##find", "Search the game's materials", find, sizeof find);
    if (ImGui::BeginTable("mats", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_ScrollY, {0, std::max(120.f, ImGui::GetContentRegionAvail().y - 60)})) {
        ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableSetupColumn("Material", 0, 2.6f); ImGui::TableSetupColumn(tool ? "Speed" : d.slot == sm::WEAPON ? "Damage" : "Protects"); ImGui::TableSetupColumn("Lasts"); ImGui::TableSetupColumn("Price"); ImGui::TableHeadersRow();
        std::vector<int> hits; for (int m = 0; m < sm::materialCount(); m++) if (lower(madeOf(m).name).find(lower(find)) != std::string::npos) hits.push_back(m);
        ImGuiListClipper clip; clip.Begin(int(hits.size()));
        while (clip.Step()) for (int i = clip.DisplayStart; i < clip.DisplayEnd; i++) {
            int m = hits[size_t(i)]; const sm::Material& mat = madeOf(m); sm::Stats s = sm::statsFor(d, m); ImGui::PushID(m); ImGui::TableNextRow(); ImGui::TableNextColumn();
            ImGui::ColorButton("##c", {mat.rgb[0], mat.rgb[1], mat.rgb[2], 1}, ImGuiColorEditFlags_NoTooltip, {ImGui::GetTextLineHeight(), ImGui::GetTextLineHeight()}); ImGui::SameLine();
            if (ImGui::Selectable(mat.name.c_str(), g_gear.material == m, ImGuiSelectableFlags_SpanAllColumns)) g_gear.material = m;
            ImGui::SetItemTooltip("%s", sm::effectText(mat).c_str());
            ImGui::TableNextColumn(); ImGui::Text("%d%%", s.power); ImGui::TableNextColumn(); ImGui::Text("%d", s.durability); ImGui::TableNextColumn(); ImGui::Text("%d", s.price); ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::Spacing(); ImGui::BeginDisabled(busy());
    if (ImGui::Button(saveLabel(g_gear.id, g_gear.unsaved), {160, 36})) saveItem();
    if (!g_gear.id.empty() && deleteButton("Delete item?", d.name, "Copies you own in the game disappear too.")) {
        std::error_code ec; removeFiles(itemsDir(), g_gear.id); sm::fs::remove(itemsDir() / sm::iconName(g_gear.id), ec);
        refreshItems(); newItem(); say("Item deleted."); if (installed()) startJob(true, "Item deleted.");
    }
    ImGui::EndDisabled(); ImGui::EndChild(); ImGui::SameLine();
    ImGui::BeginChild("view"); auto things = g_hero.drawn(); things.push_back(itemDrawn()); view(things); ImGui::EndChild();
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
    if (ImGui::BeginCombo("Kind", kindName(e.pool), ImGuiComboFlags_HeightLargest)) { for (auto& k : kPartKinds) if (ImGui::Selectable(k.name, e.pool == k.pool)) { e.pool = k.pool; ch = true; if (e.flat()) { e.fbx.clear(); drop(e.mesh.vb); e.mesh.count = 0; } else if (e.mesh.count) fitModel(); } ImGui::EndCombo(); }
    ImGui::PopItemWidth(); ImGui::SeparatorText("Look"); alignment(ch);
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
    if (ch) { sm::sanitize(e.def); e.unsaved = true; }
    ImGui::Spacing(); ImGui::PushTextWrapPos(); ImGui::TextDisabled("New parts are unlocked in the game's character editor, and you can give them to your own characters."); ImGui::PopTextWrapPos();
    ImGui::Spacing(); ImGui::BeginDisabled(busy());
    if (ImGui::Button(saveLabel(e.id, e.unsaved), {160, 36})) savePart();
    if (!e.id.empty() && deleteButton("Delete part?", e.def.name, "Characters that use it go without.")) { removeFiles(partsDir(), e.id); refreshItems(); startPart({}, "", {}); g_lookChanged = true; say("Part deleted."); if (installed()) startJob(true, "Part deleted."); }
    ImGui::EndDisabled(); ImGui::EndChild(); ImGui::SameLine();
    ImGui::BeginChild("view"); auto dress = g_hero.dress;
    if (e.flat() && e.texture) { dress[e.pool].tex = e.texture; for (auto& x : {std::pair<const char*, const char*>{"Body Front", "Body Back"}, {"Right Arm", "Left Arm"}, {"Right Leg", "Left Leg"}}) if (e.pool == x.first) dress[x.second].tex = e.texture; }
    std::vector<Drawn> things = bodyDrawn(dress); for (auto& l : g_hero.looks) things.push_back(l->drawn); if (!e.flat()) things.push_back(itemDrawn());
    view(things); ImGui::EndChild();
}

// ---------------------------------------------------------------- characters

static content::NewCharacter g_who; static bool g_whoUnsaved = false;
static void openCharacter(const content::NewCharacter& c) { g_who = c; g_whoUnsaved = false; g_lookChanged = true; }
static void newCharacter() {
    content::NewCharacter c; auto& chars = g_world->catalog.chars; for (int i = 0; i < 50; i++) { copyOutfit(g_world->catalog, chars[size_t(rand()) * 7 % chars.size()].id, c); if (c.parts.size() > 3) break; }
    openCharacter(c);
}
struct Option { std::string key, name; };
static const std::vector<Option>& optionsFor(const std::string& pool) {  // everything that fits there, the player's own parts first
    static std::map<std::string, std::vector<Option>> all; static const void* of; static size_t mine = 0; if (of != g_world.get() || g_lookChanged || mine != g_parts.size()) { all.clear(); of = g_world.get(); mine = g_parts.size(); }
    auto it = all.find(pool); if (it != all.end()) return it->second;
    auto& v = all[pool]; for (auto& p : g_parts) if (p.pool == pool) v.push_back({"lwsm:" + p.id, p.name + " (yours)"});
    for (auto& p : g_world->catalog.parts) if (g_world->catalog.pools[size_t(p.pool)].name == pool) v.push_back({p.key, p.name.empty() ? "Unnamed" : p.name});
    return v;
}
static std::vector<std::string> partPools() {
    std::vector<std::string> v = {"Head Front", "FaceTex", "Hair", "Hat", "Body Front", "Right Arm", "Right Hand", "Hips", "Right Leg", "Torso_Attachment", "Cape", "SkinnedBeard"}; for (auto& p : g_world->catalog.pools) if (std::find(v.begin(), v.end(), p.name) == v.end()) v.push_back(p.name);
    v.erase(std::remove_if(v.begin(), v.end(), [](const std::string& p) { return optionsFor(p).empty(); }), v.end()); return v;
}
static std::vector<Option> weapons() {
    std::vector<Option> v = {{"", "Nothing"}}; for (auto& d : allItems(g_game)) if (d.slot == sm::WEAPON) v.push_back({"item:" + d.id, d.name});
    for (auto& c : g_world->catalog.chars) if (!c.items.empty()) v.push_back({c.id, "What " + c.label + " carries"});
    return v;
}
static void randomize() {
    auto any = [](size_t n) { return size_t(rand()) * 32768u % std::max<size_t>(1, n) == 0 ? size_t(rand()) % std::max<size_t>(1, n) : (size_t(rand()) * 32768u + size_t(rand())) % std::max<size_t>(1, n); };
    g_who.parts.clear();
    for (auto& pool : partPools()) {
        auto& o = optionsFor(pool); bool must = pool == "Head Front" || pool == "FaceTex" || pool == "Body Front" || pool == "Right Arm" || pool == "Right Hand" || pool == "Hips" || pool == "Right Leg", hat = pool == "Hat" || pool == "Hair";
        if (!must && (hat ? g_who.parts.count("Hair") || rand() % 100 < 35 : rand() % 100 < 88)) continue;
        content::Choice c; c.key = o[any(o.size())].key; if (c.key.compare(0, 5, "lwsm:") && pool != "FaceTex" && rand() % 4 == 0) { c.recolor = true; ImGui::ColorConvertHSVtoRGB(float(rand() % 100) / 100, .3f + float(rand() % 70) / 100, .35f + float(rand() % 65) / 100, c.color[0], c.color[1], c.color[2]); } g_who.parts[pool] = c;
    }
    g_who.moves = g_world->catalog.chars[any(g_world->catalog.chars.size())].id; auto w = weapons(); g_who.weapon = w[any(w.size())].key; if (!g_who.weapon.compare(0, 5, "item:")) g_who.weapon += "|" + madeOf(rand() % sm::materialCount()).id;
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

    ImGui::BeginChild("form", {ImGui::GetContentRegionAvail().x * .56f, 0}); bool ch = false, look = false; size_t i; bool hero = g_who.id == "survivor";
    ImGui::PushItemWidth(-110); ch |= nameField(g_who.name);
    if (pick("Start from", "Copy a character's outfit", cat.chars.size(), [&](size_t k) { return cat.chars[k].label; }, i)) { copyOutfit(cat, cat.chars[i].id, g_who); look = true; }
    ImGui::PopItemWidth(); if (ImGui::Button("Surprise me")) { randomize(); look = true; }
    ImGui::SeparatorText("Outfit"); ImGui::BeginChild("parts", {0, std::max(130.f, ImGui::GetContentRegionAvail().y - 502 * ImGui::GetFontSize() / 18)});
    if (ImGui::BeginTable("outfit", 3, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("a", ImGuiTableColumnFlags_WidthFixed, 120 * ImGui::GetFontSize() / 18); ImGui::TableSetupColumn("b"); ImGui::TableSetupColumn("c", ImGuiTableColumnFlags_WidthFixed, 150 * ImGui::GetFontSize() / 18);
        for (auto& pool : partPools()) {
            ImGui::PushID(pool.c_str()); ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); std::string title = kindName(pool); for (auto& p : cat.pools) if (p.name == pool) title = p.title;
            ImGui::TextUnformatted(title.c_str()); ImGui::TableNextColumn(); auto& o = optionsFor(pool); auto it = g_who.parts.find(pool); std::string shown = "None"; if (it != g_who.parts.end()) { shown = "Missing"; for (auto& x : o) if (x.key == it->second.key) { shown = x.name; break; } }
            ImGui::SetNextItemWidth(-1); if (pick("##part", shown, o.size() + 1, [&](size_t k) { return k ? o[k - 1].name : std::string("None"); }, i)) { look = true; if (!i) { g_who.parts.erase(pool); it = g_who.parts.end(); } else { g_who.parts[pool].key = o[i - 1].key; it = g_who.parts.find(pool); } }
            ImGui::TableNextColumn(); if (it != g_who.parts.end() && it->second.key.compare(0, 5, "lwsm:") && pool != "FaceTex") { content::Choice& c = it->second; look |= ImGui::Checkbox("Color", &c.recolor); if (c.recolor) { ImGui::SameLine(); look |= ImGui::ColorEdit3("##c", c.color, ImGuiColorEditFlags_NoInputs); } }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::EndChild(); ImGui::SeparatorText("In the game"); ImGui::PushItemWidth(-130);
    if (pick("Moves like", label(g_who.moves), cat.chars.size(), [&](size_t k) { return cat.chars[k].label; }, i)) { g_who.moves = cat.chars[i].id; ch = true; }
    if (pick("Sounds like", label(g_who.voice), cat.chars.size(), [&](size_t k) { return cat.chars[k].label; }, i)) { g_who.voice = cat.chars[i].id; ch = true; }
    { static std::vector<Option> w; static double at = -9; if (ImGui::GetTime() - at > 1) { w = weapons(); at = ImGui::GetTime(); } size_t bar = g_who.weapon.find('|'); std::string shown = "Nothing"; for (auto& x : w) if (x.key == g_who.weapon.substr(0, bar)) shown = x.name; if (pick("Weapon", shown, w.size(), [&](size_t k) { return w[k].name; }, i)) { g_who.weapon = w[i].key + (w[i].key.compare(0, 5, "item:") ? "" : bar == std::string::npos ? "|Stone" : g_who.weapon.substr(bar)); look = true; }
        if (!g_who.weapon.compare(0, 5, "item:")) { bar = g_who.weapon.find('|'); int m = bar == std::string::npos ? -1 : sm::findMaterial(g_who.weapon.substr(bar + 1)); if (pick("Made of", m < 0 ? "Stone" : madeOf(m).name, sm::gMaterials.size(), [](size_t k) { return madeOf(int(k)).name; }, i)) { g_who.weapon = g_who.weapon.substr(0, bar) + "|" + madeOf(int(i)).id; look = true; } } }
    look |= ImGui::Checkbox("Shows the armor and weapon I'm wearing", &g_who.armor);
    if (!hero) {
        ch |= ImGui::Combo("Behaviour", &g_who.mood, content::kMoods, 3);
        float half = (ImGui::GetContentRegionAvail().x - 130) / 2 - 4; ImGui::SetNextItemWidth(half); ch |= ImGui::SliderInt("##h", &g_who.health, 1, 40, "Health %d", ImGuiSliderFlags_AlwaysClamp); ImGui::SameLine(0, 8); ImGui::SetNextItemWidth(half); ch |= ImGui::SliderInt("Health, damage", &g_who.damage, 0, 20, "Damage %d", ImGuiSliderFlags_AlwaysClamp);
        ch |= ImGui::Checkbox("Lives in worlds", &g_who.spawns);
        if (g_who.spawns) {
            ImGui::SameLine(); ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 130); std::string shown = g_who.themes.empty() ? "Every biome" : g_who.themes.size() == 1 ? content::pretty(g_who.themes[0]) : std::to_string(g_who.themes.size()) + " biomes";
            if (ImGui::BeginCombo("Biomes", shown.c_str())) { for (auto& t : cat.themes) { auto it = std::find(g_who.themes.begin(), g_who.themes.end(), t); bool on = it != g_who.themes.end(); if (ImGui::Checkbox(content::pretty(t).c_str(), &on)) { if (on) g_who.themes.push_back(t); else g_who.themes.erase(it); ch = true; } } ImGui::EndCombo(); }
            ch |= ImGui::SliderFloat("How common", &g_who.weight, .05f, 3, g_who.weight < .3f ? "Rare" : g_who.weight < 1 ? "Sometimes" : "Often", ImGuiSliderFlags_AlwaysClamp);
        }
        ch |= ImGui::InputInt("Price", &g_who.price, 500, 5000); g_who.price = std::clamp(g_who.price, 0, 1000000);
    }
    ImGui::PopItemWidth(); if (look) { g_lookChanged = true; } if (look || ch) g_whoUnsaved = true;
    ImGui::Spacing(); ImGui::BeginDisabled(busy());
    if (ImGui::Button(saveLabel(g_who.id, g_whoUnsaved), {160, 36})) saveCharacter();
    if (!g_who.id.empty() && !hero && deleteButton("Delete character?", g_who.name, "Switch to another character in the game first if you're playing as them.")) { std::error_code ec; sm::fs::remove(peopleDir() / (g_who.id + ".txt"), ec); refreshItems(); newCharacter(); say("Character deleted."); if (installed()) startJob(true, "Character deleted."); }
    ImGui::EndDisabled(); ImGui::EndChild(); ImGui::SameLine();
    if (g_lookChanged && !busy()) { dressUp(g_worn, g_who); optionsFor(""); g_lookChanged = false; }
    ImGui::BeginChild("view"); view(g_worn.drawn()); ImGui::EndChild();
}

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
            g_job.worker.join(); g_job.running = false; g_lookChanged = true; if (g_job.built) refreshItems();
            static const void* shown; if (g_world && shown != g_world.get()) { shown = g_world.get(); sm::gMaterials = g_world->materials; sm::gBiomes = g_world->biomes; buildBody(g_world->body); }
            if (g_world) { dressHero(); if (!g_job.built) g_notes = g_world->notes; }
            if (!g_job.error.empty()) { say(g_job.error, true); if (!g_world) g_worldError = g_job.error; }
            else { g_worldError.clear(); if (g_job.built) g_notes = g_job.report.notes; if (!g_job.done.empty()) say(g_notes.empty() || !g_job.built ? g_job.done : g_job.done + " See the notes on the Install tab."); }
            if (g_again) { g_again = false; startJob(true, "Everything is in the game. Restart LEGO Worlds if it is running."); }
        }
        ImGui::BeginChild("content", {0, -ImGui::GetFrameHeightWithSpacing()});
        if (ImGui::BeginTabBar("tabs")) {
            auto tab = [&](const char* name, int i, auto&& f) { if (ImGui::BeginTabItem(name, nullptr, open == i ? ImGuiTabItemFlags_SetSelected : 0)) { f(); ImGui::EndTabItem(); } };
            tab("Install", 0, installTab); tab("Armor, weapons and tools", 1, itemsTab); tab("Character parts", 2, partsTab); tab("Characters", 3, peopleTab);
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
