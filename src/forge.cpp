// Survival Forge: installs the mod into LEGO Worlds and creates custom armor and weapons for it.
#include <windows.h>
#include <commdlg.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <shellapi.h>
#include <shlobj.h>
#include <cstdio>
#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_MAX_DIMENSIONS 8192
#include "stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#include "rules.h"
#include "ufbx.h"

using sm::fs::path;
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

struct Vec { float x = 0, y = 0, z = 0; };
static Vec operator+(Vec a, Vec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static Vec operator-(Vec a, Vec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static Vec operator*(Vec a, float s) { return {a.x * s, a.y * s, a.z * s}; }
static float dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static Vec cross(Vec a, Vec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static Vec norm(Vec a) { float l = std::sqrt(dot(a, a)); return l > 1e-12f ? a * (1 / l) : Vec{0, 1, 0}; }
struct Mat { float m[4][4]; };  // row vectors: p * M
static Mat mul(const Mat& a, const Mat& b) { Mat r{}; for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) for (int k = 0; k < 4; k++) r.m[i][j] += a.m[i][k] * b.m[k][j]; return r; }
static Mat moveBy(Vec t) { return {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {t.x, t.y, t.z, 1}}}; }
static Mat scaleBy(float s) { return {{{s, 0, 0, 0}, {0, s, 0, 0}, {0, 0, s, 0}, {0, 0, 0, 1}}}; }
static Mat rotate(int axis, float deg) {
    float a = deg * 3.14159265f / 180, c = std::cos(a), s = std::sin(a); int i = (axis + 1) % 3, j = (axis + 2) % 3;
    Mat r = scaleBy(1); r.m[i][i] = c; r.m[i][j] = s; r.m[j][i] = -s; r.m[j][j] = c; return r;
}
static Vec apply(const Mat& m, Vec p) { return {p.x * m.m[0][0] + p.y * m.m[1][0] + p.z * m.m[2][0] + m.m[3][0], p.x * m.m[0][1] + p.y * m.m[1][1] + p.z * m.m[2][1] + m.m[3][1], p.x * m.m[0][2] + p.y * m.m[1][2] + p.z * m.m[2][2] + m.m[3][2]}; }
static Mat lookAt(Vec eye, Vec at) {
    Vec z = norm(eye - at), x = norm(cross({0, 1, 0}, z)), y = cross(z, x);
    return {{{x.x, y.x, z.x, 0}, {x.y, y.y, z.y, 0}, {x.z, y.z, z.z, 0}, {-dot(x, eye), -dot(y, eye), -dot(z, eye), 1}}};
}
static Mat perspective(float fovDeg, float aspect, float n, float f) {
    float h = 1 / std::tan(fovDeg * 3.14159265f / 360);
    return {{{h / aspect, 0, 0, 0}, {0, h, 0, 0}, {0, 0, f / (n - f), -1}, {0, 0, n * f / (n - f), 0}}};
}

struct Vertex { Vec p, n; float u = 0, v = 0; };
typedef std::vector<Vertex> Mesh;
static void tri(Mesh& m, Vec a, Vec b, Vec c) { Vec n = norm(cross(b - a, c - a)); m.push_back({a, n}); m.push_back({b, n}); m.push_back({c, n}); }
static void prism(Mesh& m, Vec c, Vec half, float topX = 1) {  // box whose top can be narrower
    Vec p[8]; for (int i = 0; i < 8; i++) p[i] = {c.x + (i & 1 ? half.x : -half.x) * (i & 2 ? topX : 1), c.y + (i & 2 ? half.y : -half.y), c.z + (i & 4 ? half.z : -half.z)};
    const int f[6][4] = {{4, 5, 7, 6}, {1, 0, 2, 3}, {5, 1, 3, 7}, {0, 4, 6, 2}, {6, 7, 3, 2}, {0, 1, 5, 4}};
    for (auto& q : f) { tri(m, p[q[0]], p[q[1]], p[q[2]]); tri(m, p[q[0]], p[q[2]], p[q[3]]); }
}
static void cylinder(Mesh& m, Vec bottom, float r, float h, float topR = -1) {
    if (topR < 0) topR = r;
    const int N = 32;
    for (int i = 0; i < N; i++) {
        float a = i * 6.2831853f / N, b = (i + 1) * 6.2831853f / N;
        Vec da{std::sin(a), 0, std::cos(a)}, db{std::sin(b), 0, std::cos(b)}, top = bottom + Vec{0, h, 0};
        Vec p0 = bottom + da * r, p1 = bottom + db * r, p2 = top + db * topR, p3 = top + da * topR;
        for (auto& v : {Vertex{p0, da}, Vertex{p1, db}, Vertex{p2, db}, Vertex{p0, da}, Vertex{p2, db}, Vertex{p3, da}}) m.push_back(v);
        tri(m, top, p3, p2); tri(m, bottom, p1, p0);
    }
}

struct SlotFit { Vec anchor; float size; };
static const SlotFit kFit[sm::SLOT_COUNT] = {{{0, 3.95f, 0}, 1.35f}, {{0, 2.6f, 0}, 1.95f}, {{0, 0.95f, 0}, 1.95f}, {{-1.02f, 2.0f, 0.42f}, 2.6f}};

static Mesh simpleShape(const sm::ItemDef& d) {  // used until a model is imported
    Mesh m;
    if (d.slot == sm::HEAD) { cylinder(m, {0, .05f, 0}, .62f, .5f); cylinder(m, {0, .55f, 0}, .62f, .2f, .35f); prism(m, {-.52f, -.15f, 0}, {.1f, .25f, .4f}); prism(m, {.52f, -.15f, 0}, {.1f, .25f, .4f}); }
    if (d.slot == sm::TORSO) { prism(m, {0, 0, 0}, {.86f, .6f, .5f}, .8f); prism(m, {-.95f, .5f, 0}, {.28f, .16f, .45f}); prism(m, {.95f, .5f, 0}, {.28f, .16f, .45f}); }
    if (d.slot == sm::LEGS) for (float x : {-.41f, .41f}) { prism(m, {x, -.1f, .05f}, {.42f, .6f, .46f}); prism(m, {x, -.15f, .52f}, {.25f, .18f, .08f}); }
    if (d.slot == sm::WEAPON) {
        prism(m, {0, 0, 0}, {.1f, .35f, .1f});
        if (d.id == "hammer") { prism(m, {0, 1.0f, 0}, {.08f, .75f, .08f}); prism(m, {0, 1.6f, 0}, {.6f, .3f, .3f}); }
        else { prism(m, {0, .38f, 0}, {.38f, .07f, .12f}); prism(m, {0, 1.25f, 0}, {.16f, .85f, .05f}, .45f); }
    }
    return m;
}

static bool loadFbx(const std::string& bytes, Mesh& out, std::string& error) {
    ufbx_load_opts o{};
    o.target_axes = ufbx_axes_right_handed_y_up; o.target_unit_meters = 1; o.generate_missing_normals = true; o.ignore_animation = true;
    ufbx_error e;
    ufbx_scene* s = ufbx_load_memory(bytes.data(), bytes.size(), &o, &e);
    if (!s) { error = std::string("This FBX file couldn't be read: ") + e.description.data; return false; }
    Mesh m; std::vector<uint32_t> idx;
    for (ufbx_node* n : s->nodes) {
        if (!n->mesh || !n->visible) continue;
        ufbx_matrix nm = ufbx_matrix_for_normals(&n->geometry_to_world);
        idx.resize(n->mesh->max_face_triangles * 3);
        for (ufbx_face f : n->mesh->faces) {
            uint32_t t = ufbx_triangulate_face(idx.data(), idx.size(), n->mesh, f);
            for (uint32_t i = 0; i < t * 3; i++) {
                ufbx_vec3 p = ufbx_transform_position(&n->geometry_to_world, ufbx_get_vertex_vec3(&n->mesh->vertex_position, idx[i]));
                ufbx_vec3 q = ufbx_transform_direction(&nm, ufbx_get_vertex_vec3(&n->mesh->vertex_normal, idx[i]));
                ufbx_vec2 uv{}; if (n->mesh->vertex_uv.exists) uv = ufbx_get_vertex_vec2(&n->mesh->vertex_uv, idx[i]);
                m.push_back({{(float)p.x, (float)p.y, (float)p.z}, norm({(float)q.x, (float)q.y, (float)q.z}), (float)uv.x, 1 - (float)uv.y});
            }
            if (m.size() > 3000000) { ufbx_free_scene(s); error = "This model is too detailed (more than 1 million triangles)."; return false; }
        }
    }
    ufbx_free_scene(s);
    if (m.empty()) { error = "This FBX file has no visible mesh in it."; return false; }
    out = std::move(m);
    return true;
}
static void bounds(const Mesh& m, Vec& lo, Vec& hi) {
    lo = {1e30f, 1e30f, 1e30f}; hi = lo * -1;
    for (auto& v : m) { lo = {std::min(lo.x, v.p.x), std::min(lo.y, v.p.y), std::min(lo.z, v.p.z)}; hi = {std::max(hi.x, v.p.x), std::max(hi.y, v.p.y), std::max(hi.z, v.p.z)}; }
}

struct Constants { Mat mvp, world; float color[4], material[4], opts[4], eye[4]; };
static const char kShader[] = R"(
cbuffer C : register(b0) { row_major float4x4 mvp, world; float4 color, material, opts, eye; };
Texture2D tex : register(t0); SamplerState smp : register(s0);
struct V { float4 pos : SV_Position; float3 w : W; float3 n : N; float2 uv : T; };
V vs(float3 p : P, float3 n : N, float2 uv : T) { V o; o.pos = mul(float4(p, 1), mvp); o.w = mul(float4(p, 1), world).xyz; o.n = mul(float4(n, 0), world).xyz; o.uv = uv; return o; }
float4 ps(V i) : SV_Target {
    float3 base = color.rgb;
    if (opts.x > 0.5) { float4 t = tex.Sample(smp, i.uv); clip(t.a - 0.1); base = t.rgb; }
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

// ---------------------------------------------------------------- the item being edited

struct Editor {
    sm::ItemDef def; std::string id;     // id is empty until first saved
    std::string fbx, png;                // file contents, copied into the game folder on save
    GpuMesh mesh; ID3D11ShaderResourceView* texture = nullptr;
    int material = 2; bool unsaved = false;
} g_edit;
struct BodyPart { GpuMesh mesh; float color[3]; };
static std::vector<BodyPart> g_body;
static const float kShine[sm::kMaterialCount] = {.05f, .06f, .55f, .75f, .9f, .65f};

static void buildBody() {
    auto add = [](float r, float g, float b, auto&& f) { Mesh m; f(m); g_body.emplace_back(); g_body.back().mesh.set(m); g_body.back().color[0] = r; g_body.back().color[1] = g; g_body.back().color[2] = b; };
    add(.95f, .78f, .2f, [](Mesh& m) { cylinder(m, {0, 3.25f, 0}, .3f, .2f); cylinder(m, {0, 3.42f, 0}, .46f, .08f, .54f); cylinder(m, {0, 3.5f, 0}, .54f, .85f); cylinder(m, {0, 4.35f, 0}, .54f, .08f, .46f); cylinder(m, {0, 4.43f, 0}, .27f, .18f);
        for (float x : {-1.02f, 1.02f}) prism(m, {x, 2.0f, .42f}, {.14f, .16f, .2f}); });
    add(.75f, .15f, .13f, [](Mesh& m) { prism(m, {0, 2.6f, 0}, {.8f, .66f, .4f}, .78f); for (float x : {-.92f, .92f}) { prism(m, {x, 2.75f, .02f}, {.18f, .42f, .24f}); prism(m, {x * 1.08f, 2.3f, .22f}, {.17f, .2f, .3f}); } });
    add(.12f, .25f, .6f, [](Mesh& m) { prism(m, {0, 1.72f, 0}, {.8f, .2f, .4f}); for (float x : {-.41f, .41f}) { prism(m, {x, .8f, 0}, {.38f, .74f, .4f}); prism(m, {x, .16f, .25f}, {.38f, .16f, .55f}); } });
    add(.08f, .08f, .08f, [](Mesh& m) { for (float x : {-.18f, .18f}) prism(m, {x, 4.05f, .52f}, {.05f, .07f, .03f}); prism(m, {0, 3.75f, .54f}, {.17f, .025f, .02f}); });
}

static ID3D11ShaderResourceView* makeTexture(const std::string& png, std::string& error) {
    int w, h, n; uint8_t* px = stbi_load_from_memory((const uint8_t*)png.data(), (int)png.size(), &w, &h, &n, 4);
    if (!px) { error = std::string("This PNG couldn't be read: ") + stbi_failure_reason(); return nullptr; }
    D3D11_TEXTURE2D_DESC d{(UINT)w, (UINT)h, 0, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET, 0, D3D11_RESOURCE_MISC_GENERATE_MIPS};
    ID3D11Texture2D* t = nullptr; ID3D11ShaderResourceView* v = nullptr;
    if (SUCCEEDED(g_dev->CreateTexture2D(&d, nullptr, &t))) {
        g_ctx->UpdateSubresource(t, 0, nullptr, px, w * 4, 0); g_dev->CreateShaderResourceView(t, nullptr, &v); t->Release();
        if (v) g_ctx->GenerateMips(v);
    }
    stbi_image_free(px);
    if (!v) error = "This image is too big for your graphics card.";
    return v;
}
static void fitModel() {
    Vec size = g_edit.mesh.hi - g_edit.mesh.lo;
    // Helmets are matched by depth, so horns, plumes and crests don't shrink the part that covers the head.
    float across = g_edit.def.slot == sm::HEAD && size.z > .2f ? size.z : std::max({size.x, size.y, size.z, 1e-6f});
    g_edit.def.scale = std::clamp(kFit[g_edit.def.slot].size / across, 0.0001f, 1000.f);
    for (int i = 0; i < 3; i++) g_edit.def.pos[i] = g_edit.def.rot[i] = 0;
    if (g_edit.def.slot == sm::HEAD) g_edit.def.pos[1] = .35f;  // on the head, clear of the face
}
static bool useModel(const std::string& bytes, bool fit) {
    Mesh m; std::string err;
    if (!loadFbx(bytes, m, err)) { say(err, true); return false; }
    // Models come in any unit and any distance from the origin: center them and make the longest side 1.
    Vec lo, hi; bounds(m, lo, hi); Vec c = (lo + hi) * .5f, size = hi - lo;
    float k = 1 / std::max({size.x, size.y, size.z, 1e-9f});
    for (auto& v : m) v.p = (v.p - c) * k;
    g_edit.mesh.set(m); g_edit.fbx = bytes;
    if (fit) fitModel();
    return true;
}
static bool useTexture(const std::string& bytes) {
    std::string err; auto* t = makeTexture(bytes, err);
    if (!t) { say(err, true); return false; }
    drop(g_edit.texture); g_edit.texture = t; g_edit.png = bytes;
    return true;
}
static void startItem(const sm::ItemDef& d, const std::string& id, const path& folder) {
    drop(g_edit.texture); g_edit.fbx.clear(); g_edit.png.clear();
    g_edit.def = d; g_edit.id = id; g_edit.unsaved = false;
    g_edit.mesh.set(simpleShape(d));
    if (id.empty()) return;
    std::string f = sm::readFile(folder / (id + ".fbx")), p = sm::readFile(folder / (id + ".png"));
    if (!f.empty()) useModel(f, false);
    if (!p.empty()) useTexture(p);
}
static void newItem() { sm::ItemDef d; d.name = "Custom Helmet"; d.custom = true; startItem(d, "", {}); }
static void importFile(const path& p) {
    std::string ext = utf8(p.extension().wstring()); for (char& c : ext) c = (char)tolower(c);
    std::string bytes = sm::readFile(p);
    if (bytes.empty()) say("Couldn't open " + utf8(p.filename().wstring()), true);
    else if (ext == ".fbx") { if (useModel(bytes, true)) { g_edit.unsaved = true; say("Model imported. Use Position, Rotation and Size to line it up."); } }
    else if (ext == ".png") { if (useTexture(bytes)) { g_edit.unsaved = true; say("Texture imported."); } }
    else say("Only .fbx models and .png textures can be imported.", true);
}

static Mat itemMatrix() {
    const sm::ItemDef& d = g_edit.def;
    Mat m = mul(mul(mul(scaleBy(d.scale), rotate(0, d.rot[0])), rotate(1, d.rot[1])), rotate(2, d.rot[2]));
    return mul(m, moveBy(kFit[d.slot].anchor + Vec{d.pos[0], d.pos[1], d.pos[2]}));
}
static void render(Target& t, Vec eye, Vec at, float fov, bool body, const float clear[4]) {
    D3D11_VIEWPORT vp{0, 0, (float)t.size, (float)t.size, 0, 1};
    g_ctx->OMSetRenderTargets(1, &t.rtv, t.dsv); g_ctx->ClearRenderTargetView(t.rtv, clear); g_ctx->ClearDepthStencilView(t.dsv, D3D11_CLEAR_DEPTH, 1, 0);
    g_ctx->RSSetViewports(1, &vp); g_ctx->RSSetState(g_raster); g_ctx->OMSetDepthStencilState(g_depthOn, 0); g_ctx->OMSetBlendState(nullptr, nullptr, ~0u);
    g_ctx->IASetInputLayout(g_layout); g_ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    g_ctx->VSSetShader(g_vs, nullptr, 0); g_ctx->PSSetShader(g_ps, nullptr, 0); g_ctx->GSSetShader(nullptr, nullptr, 0);
    g_ctx->VSSetConstantBuffers(0, 1, &g_cb); g_ctx->PSSetConstantBuffers(0, 1, &g_cb); g_ctx->PSSetSamplers(0, 1, &g_sampler);
    Mat vpMat = mul(lookAt(eye, at), perspective(fov, 1, .05f, 200));
    auto draw = [&](const GpuMesh& g, const Mat& world, const float* color, float tint, float shine, ID3D11ShaderResourceView* tex) {
        if (!g.vb) return;
        const float* mt = sm::kMaterials[g_edit.material].rgb;
        Constants c{mul(world, vpMat), world, {color[0], color[1], color[2], 1}, {mt[0], mt[1], mt[2], 1}, {tex ? 1.f : 0.f, tint, shine, 0}, {eye.x, eye.y, eye.z, 1}};
        g_ctx->UpdateSubresource(g_cb, 0, nullptr, &c, 0, 0); g_ctx->PSSetShaderResources(0, 1, &tex);
        UINT stride = sizeof(Vertex), off = 0; g_ctx->IASetVertexBuffers(0, 1, &g.vb, &stride, &off); g_ctx->Draw(g.count, 0);
    };
    if (body) for (auto& b : g_body) draw(b.mesh, scaleBy(1), b.color, 0, .25f, nullptr);
    const float grey[3] = {.75f, .75f, .75f};
    draw(g_edit.mesh, itemMatrix(), grey, g_edit.def.materialTint, kShine[g_edit.material], g_edit.texture);
    ID3D11ShaderResourceView* none = nullptr; g_ctx->PSSetShaderResources(0, 1, &none);
}
static std::string renderIcon() {  // 128x128 PNG shown in the in-game menu
    static Target t; t.ensure(128);
    Mat m = itemMatrix(); Vec lo{1e30f, 1e30f, 1e30f}, hi = lo * -1, a = g_edit.mesh.lo, b = g_edit.mesh.hi;
    for (int i = 0; i < 8; i++) { Vec p = apply(m, {i & 1 ? b.x : a.x, i & 2 ? b.y : a.y, i & 4 ? b.z : a.z}); lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)}; hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)}; }
    Vec c = (lo + hi) * .5f, half = hi - c; float r = std::max(.05f, std::sqrt(dot(half, half)));
    const float clear[4] = {0, 0, 0, 0};
    render(t, c + norm({.5f, .35f, 1}) * (r * 3.4f), c, 34, false, clear);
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
static path g_game; static std::vector<sm::ItemDef> g_items;
static bool isThere(const path& p) { std::error_code e; return sm::fs::exists(p, e); }
static path itemsDir() { return g_game / L"SurvivalMode" / L"items"; }
static void refreshItems() { g_items = g_game.empty() ? std::vector<sm::ItemDef>{} : sm::loadItems(itemsDir()); }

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
static ModState g_state;
static void setGame(const path& p) { g_game = p; if (!p.empty()) g_state = modState(); refreshItems(); }
static void install() {
    std::error_code ec; sm::fs::create_directories(itemsDir(), ec);
    if (!ec && sm::writeFile(g_game / L"d3d11.dll", embeddedMod())) say("Installed. Start LEGO Worlds from Steam and press F8 in the game.");
    else say("Windows wouldn't let me write to the game folder. Close LEGO Worlds and try again.", true);
    g_state = modState();
}
static void uninstall() {
    std::error_code ec; g_state = modState();
    if (g_state == INSTALLED || g_state == OUTDATED) sm::fs::remove(g_game / L"d3d11.dll", ec);
    g_state = modState();
    if (g_state == NOT_INSTALLED) say("Removed. Your items and gear are kept in the SurvivalMode folder in case you reinstall.");
    else say("Couldn't remove the mod. Close LEGO Worlds and try again.", true);
}
static void saveItem() {
    if (g_game.empty()) { say("Pick your LEGO Worlds folder on the Install tab first.", true); return; }
    std::string id = g_edit.id;
    if (id.empty()) {
        std::string base = sm::safeId(g_edit.def.name); if (base.empty()) base = "item";
        id = base; for (int n = 2; isThere(itemsDir() / (id + ".txt")); n++) id = base + "_" + std::to_string(n);
    }
    sm::sanitize(g_edit.def);
    std::error_code ec; sm::fs::create_directories(itemsDir(), ec);
    bool ok = true; int shown = g_edit.material;
    for (g_edit.material = 0; g_edit.material < sm::kMaterialCount; g_edit.material++) ok = ok && sm::writeFile(itemsDir() / sm::iconName(id, g_edit.material), renderIcon());
    g_edit.material = shown;
    if (ok && !g_edit.fbx.empty()) ok = sm::writeFile(itemsDir() / (id + ".fbx"), g_edit.fbx);
    if (ok && !g_edit.png.empty()) ok = sm::writeFile(itemsDir() / (id + ".png"), g_edit.png);
    if (ok && g_edit.fbx.empty()) sm::fs::remove(itemsDir() / (id + ".fbx"), ec);
    if (ok && g_edit.png.empty()) sm::fs::remove(itemsDir() / (id + ".png"), ec);
    if (ok) ok = sm::writeFile(itemsDir() / (id + ".txt"), sm::itemToText(g_edit.def));  // last: the game only sees finished items
    if (!ok) { say("Couldn't save into the game folder.", true); return; }
    g_edit.id = id; g_edit.unsaved = false; refreshItems();
    say(g_edit.def.name + " is saved. Restart the game to see it in the F8 Workshop.");
}
static bool pickFile(const wchar_t* title, const wchar_t* filter, bool save, const wchar_t* ext, path& out) {
    wchar_t b[2048] = L""; if (save) wcscpy(b, L"survival-mode-report.txt");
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
        ImGui::Spacing();
        ImGui::BeginDisabled(g_state == FOREIGN || g_state == INSTALLED);
        if (ImGui::Button(g_state == OUTDATED ? "Update" : "Install", {200, 44})) install();
        ImGui::EndDisabled(); ImGui::SameLine();
        ImGui::BeginDisabled(g_state == FOREIGN || g_state == NOT_INSTALLED);
        if (ImGui::Button("Uninstall", {200, 44})) uninstall();
        ImGui::EndDisabled();
    }
    ImGui::Spacing();
    if (ImGui::Button("Choose game folder", {200, 0})) {
        path p; if (pickFile(L"Pick LEGO_Worlds_DX11.exe", L"LEGO Worlds\0LEGO_Worlds_DX11.exe\0", false, L"exe", p)) { setGame(p.parent_path()); say("Game folder set."); }
    }
    if (!g_game.empty()) { ImGui::SameLine(); if (ImGui::Button("Save problem report", {200, 0})) saveReport(); }
    ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();
    ImGui::TextUnformatted("Playing");
    ImGui::BulletText("Start the DirectX 11 version of LEGO Worlds from Steam.");
    ImGui::BulletText("Press F8 in the game to open the Survival menu and switch the mode on.");
    ImGui::BulletText("Take damage once and pick up a few studs so the mod recognises your character.");
    ImGui::Spacing();
    ImGui::TextUnformatted("Not in this version");
    ImGui::BulletText("Building isn't limited by collected bricks, and tools can still fly.");
    ImGui::BulletText("Props and creatures can still be placed freely.");
    ImGui::BulletText("Armor changes damage, not how your character looks.");
    ImGui::BulletText("New characters and enemies can't be added yet.");
}

static void itemsTab() {
    static bool confirmDelete = false;
    ImGui::BeginChild("list", {190, 0}, ImGuiChildFlags_Border);
    if (ImGui::Button("New item", {-1, 0})) newItem();
    ImGui::Separator();
    for (auto& d : g_items) {
        std::string id = d.id.substr(7);
        if (ImGui::Selectable((d.name + "##" + id).c_str(), g_edit.id == id)) startItem(d, id, itemsDir());
    }
    if (g_items.empty()) ImGui::TextDisabled("Saved items\nappear here.");
    ImGui::EndChild(); ImGui::SameLine();

    ImGui::BeginChild("form", {ImGui::GetContentRegionAvail().x * .5f, 0});
    sm::ItemDef& d = g_edit.def; bool ch = false;
    ImGui::PushItemWidth(-110);
    char name[64]; snprintf(name, sizeof name, "%s", d.name.c_str());
    if (ImGui::InputText("Name", name, sizeof name)) { d.name = name; ch = true; }
    if (ImGui::Combo("Worn on", &d.slot, sm::kSlotNames, sm::SLOT_COUNT)) { ch = true; if (g_edit.fbx.empty()) g_edit.mesh.set(simpleShape(d)); else fitModel(); }
    ch |= ImGui::SliderInt(d.slot == sm::WEAPON ? "Extra damage" : "Protection", &d.power, 0, d.slot == sm::WEAPON ? 200 : 40, "%d%%", ImGuiSliderFlags_AlwaysClamp);
    ch |= ImGui::SliderInt("Durability", &d.durability, 1, 500, "%d", ImGuiSliderFlags_AlwaysClamp);
    ch |= ImGui::InputInt("Price", &d.price, 50, 500);
    ImGui::PopItemWidth();
    ImGui::SeparatorText("Look");
    path p;
    if (ImGui::Button("Import .fbx") && pickFile(L"Pick a model", L"FBX model\0*.fbx\0", false, L"fbx", p)) importFile(p);
    ImGui::SameLine(); if (ImGui::Button("Import .png") && pickFile(L"Pick a texture", L"PNG texture\0*.png\0", false, L"png", p)) importFile(p);
    ImGui::SameLine(); ImGui::BeginDisabled(g_edit.fbx.empty() && g_edit.png.empty());
    if (ImGui::Button("Clear")) { g_edit.fbx.clear(); g_edit.png.clear(); drop(g_edit.texture); g_edit.mesh.set(simpleShape(d)); d.scale = 1; for (int i = 0; i < 3; i++) d.pos[i] = d.rot[i] = 0; ch = true; }
    ImGui::EndDisabled();
    ImGui::PushItemWidth(-110);
    ch |= ImGui::DragFloat3("Position", d.pos, .01f, -20, 20, "%.2f");
    ch |= ImGui::DragFloat3("Rotation", d.rot, 1, -360, 360, "%.0f");
    ch |= ImGui::DragFloat("Size", &d.scale, .005f, .0001f, 1000, "%.4f", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
    ch |= ImGui::SliderFloat("Material color", &d.materialTint, 0, 1, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    ImGui::PopItemWidth();
    ImGui::BeginDisabled(g_edit.fbx.empty());
    if (ImGui::Button("Fit to character")) { fitModel(); ch = true; }
    ImGui::EndDisabled();
    if (ch) { int slot = d.slot; sm::sanitize(d); d.slot = slot; g_edit.unsaved = true; }
    ImGui::SeparatorText("Materials");
    if (ImGui::BeginTable("mats", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Preview"); ImGui::TableSetupColumn(d.slot == sm::WEAPON ? "Damage" : "Protects"); ImGui::TableSetupColumn("Durability"); ImGui::TableSetupColumn("Price"); ImGui::TableHeadersRow();
        for (int m = 0; m < sm::kMaterialCount; m++) {
            sm::Stats s = sm::statsFor(d, m); ImGui::TableNextRow(); ImGui::TableNextColumn();
            if (ImGui::RadioButton(sm::kMaterials[m].name, g_edit.material == m)) g_edit.material = m;
            ImGui::SetItemTooltip("%s", sm::kMaterials[m].effect);
            ImGui::TableNextColumn(); ImGui::Text("%d%%", s.power); ImGui::TableNextColumn(); ImGui::Text("%d", s.durability); ImGui::TableNextColumn(); ImGui::Text("%d", s.price);
        }
        ImGui::EndTable();
    }
    ImGui::Spacing();
    if (ImGui::Button(g_edit.id.empty() ? "Add to game" : g_edit.unsaved ? "Save changes" : "Saved", {160, 36})) saveItem();
    if (!g_edit.id.empty()) { ImGui::SameLine(); if (ImGui::Button("Delete", {90, 36})) confirmDelete = true; }
    if (confirmDelete) { ImGui::OpenPopup("Delete item?"); confirmDelete = false; }
    if (ImGui::BeginPopupModal("Delete item?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Delete %s? Copies you own in the game disappear too.", d.name.c_str());
        if (ImGui::Button("Delete", {120, 0})) {
            std::error_code ec; for (const char* e : {".txt", ".fbx", ".png"}) sm::fs::remove(itemsDir() / (g_edit.id + e), ec);
            for (int m = 0; m < sm::kMaterialCount; m++) sm::fs::remove(itemsDir() / sm::iconName(g_edit.id, m), ec);
            refreshItems(); newItem(); say("Item deleted."); ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine(); if (ImGui::Button("Keep it", {120, 0})) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::EndChild(); ImGui::SameLine();

    ImGui::BeginChild("view");
    static float yaw = 25, pitch = 12, dist = 9; static Target t;
    ImVec2 avail = ImGui::GetContentRegionAvail(); float side = std::max(64.f, std::min(avail.x, avail.y - 60));
    t.ensure(std::clamp((int)side * 2, 128, 2048));
    float ry = yaw * .0174533f, rp = pitch * .0174533f; Vec at{0, 2.35f, 0};
    const float bg[4] = {.16f, .18f, .23f, 1};
    render(t, at + Vec{std::sin(ry) * std::cos(rp), std::sin(rp), std::cos(ry) * std::cos(rp)} * dist, at, 38, true, bg);
    g_ctx->OMSetRenderTargets(1, &g_backView, nullptr);
    ImGui::Image((ImTextureID)t.srv, {side, side});
    ImVec2 corner = ImGui::GetItemRectMin(); ImGui::SetCursorScreenPos(corner);
    ImGui::InvisibleButton("orbit", {side, side});
    if (ImGui::IsItemActive()) { yaw -= ImGui::GetIO().MouseDelta.x * .5f; pitch = std::clamp(pitch + ImGui::GetIO().MouseDelta.y * .5f, -85.f, 85.f); }
    if (ImGui::IsItemHovered()) dist = std::clamp(dist * (1 - ImGui::GetIO().MouseWheel * .1f), 2.f, 30.f);
    ImGui::TextDisabled("Drag to turn, scroll to zoom.");
    ImGui::PushTextWrapPos(); ImGui::TextDisabled("In the game this look is used for the item's menu icon."); ImGui::PopTextWrapPos();
    ImGui::EndChild();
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
    g_window = CreateWindowExW(WS_EX_ACCEPTFILES, wc.lpszClassName, L"Survival Forge for LEGO Worlds", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, (int)(1180 * dpi), (int)(700 * dpi), nullptr, nullptr, inst, nullptr);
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
    buildBody(); newItem();
    // Files dropped onto the .exe are imported; --game picks the game folder.
    int argc; wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc); path game; bool items = false;
    for (int i = 1; i < argc; i++) if (!wcscmp(argv[i], L"--game") && i + 1 < argc) game = argv[++i];
    setGame(game.empty() ? findGame() : game);
    for (int i = 1; i < argc; i++) { if (!wcscmp(argv[i], L"--game")) i++; else { importFile(argv[i]); items = true; } }
    LocalFree(argv);
    ShowWindow(g_window, show); UpdateWindow(g_window);
    for (bool run = true; run;) {
        for (MSG m; PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE);) { TranslateMessage(&m); DispatchMessageW(&m); if (m.message == WM_QUIT) run = false; }
        if (!run) break;
        if (IsIconic(g_window)) { Sleep(50); continue; }
        ImGui_ImplDX11_NewFrame(); ImGui_ImplWin32_NewFrame(); ImGui::NewFrame();
        ImGui::SetNextWindowPos({0, 0}); ImGui::SetNextWindowSize(io.DisplaySize);
        ImGui::Begin("main", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus);
        ImGui::BeginChild("content", {0, -ImGui::GetFrameHeightWithSpacing()});
        if (ImGui::BeginTabBar("tabs")) {
            if (ImGui::BeginTabItem("Install")) { installTab(); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem("Armor and weapons", nullptr, items ? ImGuiTabItemFlags_SetSelected : 0)) { itemsTab(); ImGui::EndTabItem(); }
            items = false; ImGui::EndTabBar();
        }
        ImGui::EndChild();
        ImGui::TextColored(g_messageBad ? ImVec4(1, .5f, .4f, 1) : ImVec4(.6f, .9f, .6f, 1), "%s", g_message.c_str());
        ImGui::End();
        ImGui::Render();
        const float black[4] = {0, 0, 0, 1};
        g_ctx->OMSetRenderTargets(1, &g_backView, nullptr); g_ctx->ClearRenderTargetView(g_backView, black);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_chain->Present(1, 0);
    }
    return 0;
}
