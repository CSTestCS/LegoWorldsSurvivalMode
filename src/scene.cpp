// Drawing hooks: draws gear in its own shape and material, and puts armor on the player.
//
// Forge adds items to the game whose textures start with a marker and a number. When the game draws one of them, the mod draws
// what that number stands for right now, with the look its material has in the game (look.h). Worn armor has no item in the
// scene: it is drawn on the player's body right after the body itself.
#include "ingame.h"
#include "capes.h"
#include "crash.h"
#include "limbs.h"
#include "look.h"
#include "rig.h"
#include "shader.h"
#include <d3dcompiler.h>
#include <array>
#include <map>
#include <memory>
#include <set>
#include <unordered_map>
#include "stb_image.h"

namespace scene {
// --- A small lock-free table from Direct3D objects to what they are ----------------------------------------------------
static std::map<int, sm::FixedLook> g_looks;  // what the player's own characters carry and wear, by number
static std::map<int, std::string> g_bodies; static limbs::Finder g_finder; static limbs::Places g_places; static std::atomic<uint32_t> g_bodyFrame;  // bodies, arms and legs with a shape of their own (limbs.h), and when one was last drawn
static std::mutex g_newLock; static std::vector<std::pair<int, sm::FixedLook>> g_new;  // what the game has started to use since the last frame
void addLook(int number, const sm::FixedLook& look) { std::lock_guard<std::mutex> l(g_newLock); g_new.push_back({number, look}); }
// 1..65535: a texture of ours with that number.
static constexpr size_t kTable = 1 << 15;
struct Tag { std::atomic<void*> object; std::atomic<uint32_t> tag; };
static Tag g_tags[kTable]; static std::atomic<size_t> g_tagCount;
static uint32_t tagOf(void* p) { if (!p) return 0; for (size_t i = (uintptr_t(p) >> 4) * 0x9E3779B1u & (kTable - 1);; i = (i + 1) & (kTable - 1)) { void* o = g_tags[i].object.load(std::memory_order_acquire); if (o == p) return g_tags[i].tag.load(std::memory_order_relaxed); if (!o) return 0; } }
static void setTag(void* p, uint32_t t) {
    static std::mutex m; std::lock_guard<std::mutex> l(m);
    for (size_t i = (uintptr_t(p) >> 4) * 0x9E3779B1u & (kTable - 1);; i = (i + 1) & (kTable - 1)) {
        void* o = g_tags[i].object.load(); if (o == p) { g_tags[i].tag = t; return; }
        if (!o) { if (!t || g_tagCount > kTable * 3 / 4) return; g_tags[i].tag = t; g_tags[i].object.store(p, std::memory_order_release); g_tagCount++; return; }
    }
}

static capes::Tags g_clothTags; static std::atomic<bool> g_tagged;  // the capes that are made of a material, and whether there may be any
static std::atomic<uint32_t> g_frame{1000}; static std::atomic<bool> g_armorSeen, g_srgb;
static void loadKnown() {  // before the game creates its first texture
    sm::applyMaterials(sm::readFile(g_dir / L"materials.txt")); { auto all = sm::standinsFromText(sm::readFile(g_dir / L"standins.txt")); g_looks = all.looks; g_bodies = all.bodies; }
    g_finder.use(limbs::fromText(sm::readFile(g_dir / L"models" / L"body.limbs"))); if (!g_bodies.empty()) logLine("%zu bodies and limbs of the player's own, %zu draws to look for", g_bodies.size(), g_finder.size());
    g_clothTags = capes::Tags(sm::gMaterials); g_tagged = capes::fromText(sm::readFile(g_dir / L"capes.txt")).tagged;
    logLine("%d materials, %zu biomes", sm::materialCount(), sm::gBiomes.size());
}
bool armorSeen() { return g_armorSeen; }

// --- The gear being shown -------------------------------------------------------------------------------------------------
// Armor follows the bones: the model at rest, and how it looks for the few characters it was drawn on last.
struct Bent {
    struct Look { rig::M34 hung; uint32_t frame = 0; int now = -1; bool found = false; uint64_t id = 0; std::vector<uint8_t> data[2]; };
    rig::Rigged rig; std::vector<int> need; std::vector<uint8_t> rest[2]; Look looks[4]; int next = 0;
};
struct Shape { ID3D11Buffer *vb[2] = {}, *ib = nullptr; ID3D11InputLayout *whole = nullptr, *spots = nullptr; UINT stride[2] = {}, count = 0; bool tried = false; std::unique_ptr<Bent> bent; };
// Once made these stay as they are, so the game's threads can use them at any time.
struct Shown { std::string def; int material = 0, piece = 0; std::vector<int> made; ID3D11ShaderResourceView* skin = nullptr; const Shape* shape = nullptr; };
static std::atomic<const Shown*> g_show[1 << 16]; static std::atomic<uint8_t> g_want[1 << 16];  // by number. want: the game has drawn it lately
static std::atomic<const Shown*> g_worn[models::PIECES];                                       // armor on the player
static std::map<std::string, Shape> g_shapes; static std::map<std::string, ID3D11ShaderResourceView*> g_skins; static std::map<std::string, std::unique_ptr<Shown>> g_made;
static std::mutex g_followLock; static rig::Follow g_follow; static std::atomic<bool> g_meKnown; static std::atomic<float> g_time, g_step;  // the player among the bodies that are drawn. Where the player is comes from native.cpp
struct Hung { std::atomic<uint32_t> frame{0}; std::atomic<float> at[3]; }; static Hung g_hung[models::PIECES];  // where the armor was drawn last
static std::atomic<const void*> g_drawn[models::PIECES];  // the armor that has been drawn on the player
bool covered(int piece) { const void* w = g_worn[piece]; return w && g_drawn[piece] == w; }
static bool wearing(int piece) { return g_worn[piece] && g_hung[piece].frame && g_frame - g_hung[piece].frame < 90; }
void playerAt(const float* p) { std::lock_guard<std::mutex> l(g_followLock); if (p) g_follow.player({p[0], p[1], p[2]}); else g_follow.lost(); g_step = float(g_follow.step()); g_meKnown = p != nullptr; }

// The bones of the game's body, and which draw calls belong to it. Read when something that bends is worn for the first time.
static rig::Skeleton g_bones; static std::vector<bool> g_counts; static std::mutex g_poseLock; static rig::Poses g_poses; static std::atomic<uint32_t> g_watching; static uint32_t g_watches;  // watching: 0, or a number that is new each time
static bool loadBones() {
    static bool tried = false; if (tried) return !g_bones.bones.empty();
    tried = true; rig::Skeleton s; if (!rig::fromText(sm::readFile(g_dir / L"models" / L"body.rig"), s)) return false;
    uint32_t most = 0; for (auto& d : s.draws) if (d.count < 200000) most = std::max(most, d.count);
    g_counts.assign(most + 1, false); for (auto& d : s.draws) if (d.count <= most) g_counts[d.count] = true;
    g_bones = std::move(s); std::lock_guard<std::mutex> l(g_poseLock); g_poses.use(&g_bones); return true;
}

static struct { ID3DBlob *vs = nullptr, *depth = nullptr; ID3D11VertexShader *whole = nullptr, *spots = nullptr; ID3D11PixelShader *solid = nullptr, *dark = nullptr, *plain = nullptr, *cloth = nullptr, *clothDark = nullptr; ID3D11SamplerState* clean = nullptr; bool ok = false; } g_mine;
static const Shape* shapeFor(ID3D11Device* dev, const std::string& id, int piece) {
    Shape& s = g_shapes[id + "." + models::kPieceIds[piece]]; if (s.tried) return s.ib ? &s : nullptr;
    s.tried = true; models::Mesh m; std::string file = id + "." + models::kPieceIds[piece] + ".mesh"; for (char& c : file) if (c == ':') c = '_'; if (!models::fromFile(sm::readFile(g_dir / L"models" / file), m)) return nullptr;
    for (int i = 0; i < 2; i++) if (!m.data[i].empty()) { D3D11_BUFFER_DESC d{UINT(m.data[i].size()), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0}; D3D11_SUBRESOURCE_DATA r{m.data[i].data(), 0, 0}; dev->CreateBuffer(&d, &r, &s.vb[i]); s.stride[i] = m.stride[i]; }
    D3D11_BUFFER_DESC d{UINT(m.idx.size() * 2), D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER, 0, 0, 0}; D3D11_SUBRESOURCE_DATA r{m.idx.data(), 0, 0}; dev->CreateBuffer(&d, &r, &s.ib); s.count = UINT(m.idx.size());
    if (g_mine.ok) {
        const DXGI_FORMAT pos = m.pos.type == 6 ? DXGI_FORMAT_R16G16B16A16_FLOAT : m.pos.type == 4 ? DXGI_FORMAT_R32G32B32A32_FLOAT : DXGI_FORMAT_R32G32B32_FLOAT, uv = m.uv.type == 5 ? DXGI_FORMAT_R16G16_FLOAT : m.uv.type == 6 ? DXGI_FORMAT_R16G16B16A16_FLOAT : m.uv.type == 4 ? DXGI_FORMAT_R32G32B32A32_FLOAT : DXGI_FORMAT_R32G32_FLOAT;
        const D3D11_INPUT_ELEMENT_DESC e[] = {{"POSITION", 0, pos, m.pos.stream, m.pos.offset, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"NORMAL", 0, DXGI_FORMAT_R8G8B8A8_UNORM, m.normal.stream, m.normal.offset, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"TEXCOORD", 0, uv, m.uv.stream, m.uv.offset, D3D11_INPUT_PER_VERTEX_DATA, 0}};
        dev->CreateInputLayout(e, 3, g_mine.vs->GetBufferPointer(), g_mine.vs->GetBufferSize(), &s.whole); dev->CreateInputLayout(e, 1, g_mine.depth->GetBufferPointer(), g_mine.depth->GetBufferSize(), &s.spots);
    }
    auto b = std::make_unique<Bent>(); file.replace(file.size() - 5, 5, ".bend");
    if (loadBones() && rig::fromFile(sm::readFile(g_dir / L"models" / file), b->rig) && b->rig.rest.size() == m.verts && size_t(b->rig.anchor) < g_bones.bones.size()) {
        std::set<int> need{b->rig.anchor}; for (auto& w : b->rig.weights) for (int k = 0; k < 4; k++) if (w.w[k] > 0) need.insert(w.bone[k]);
        auto fits = [&](auto& a, bool pos) { int size = pos ? a.type == 6 ? 8 : a.type == 3 ? 12 : a.type == 4 ? 16 : 0 : a.type == 5 || (a.type >= 7 && a.type <= 9) ? 4 : 0; return size && UINT(a.offset + size) <= m.stride[a.stream] && m.data[a.stream].size() >= size_t(m.stride[a.stream]) * m.verts; };
        if (size_t(*need.rbegin()) < g_bones.bones.size() && fits(b->rig.pos, true) && fits(b->rig.normal, false)) { b->need.assign(need.begin(), need.end()); for (int i = 0; i < 2; i++) b->rest[i] = m.data[i]; s.bent = std::move(b); }
    }
    return s.ib && s.vb[0] ? &s : nullptr;
}
static ID3D11ShaderResourceView* viewOf(ID3D11Device* dev, const tex::Image& im) {
    std::vector<tex::Image> mips{im}; while (mips.back().w > 1) mips.push_back(tex::half(mips.back()));
    std::vector<D3D11_SUBRESOURCE_DATA> r; for (auto& m : mips) r.push_back({m.px.data(), UINT(m.w * 4), 0});
    D3D11_TEXTURE2D_DESC t{UINT(im.w), UINT(im.h), UINT(mips.size()), 1, g_srgb ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0}, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0};
    ID3D11Texture2D* x = nullptr; ID3D11ShaderResourceView* v = nullptr; if (SUCCEEDED(dev->CreateTexture2D(&t, r.data(), &x))) { dev->CreateShaderResourceView(x, nullptr, &v); x->Release(); } return v;
}
static tex::Image modelPicture(const std::string& file) { tex::Image im; std::string dds = sm::readFile(g_dir / L"models" / file); if (!dds.empty()) tex::decode(tex::Bytes(dds.begin(), dds.end()), im); return im; }
static tex::Image skinOf(const sm::ItemDef& d, int material) {  // any thread
    static std::mutex m; std::lock_guard<std::mutex> l(m); static std::map<std::string, std::vector<tex::Image>> bases; auto b = bases.find(d.id);
    if (b == bases.end()) {
        std::vector<tex::Image> v{d.game || !d.model.empty() || !d.extras.empty() ? modelPicture(d.id + ".dds") : tex::Image()};
        std::string png = d.custom && d.extras.empty() ? sm::readFile(g_dir / L"items" / (d.id.substr(7) + ".png")) : ""; int w, h, n;
        if (uint8_t* p = png.empty() ? nullptr : stbi_load_from_memory((const uint8_t*)png.data(), int(png.size()), &w, &h, &n, 4)) { v[0].w = w; v[0].h = h; v[0].px.assign(p, p + size_t(w) * h * 4); stbi_image_free(p); }
        for (size_t i = 0; i < d.extras.size(); i++) v.push_back(modelPicture(d.id + "." + std::to_string(i + 1) + ".dds"));
        b = bases.emplace(d.id, std::move(v)).first;
    }
    return models::dressed(d, b->second, sm::gMaterials, material);
}
static ID3D11ShaderResourceView* skinFor(ID3D11Device* dev, const sm::ItemDef& d, int material) {
    const std::string key = d.id + "|" + std::to_string(material); auto it = g_skins.find(key); return it != g_skins.end() ? it->second : g_skins[key] = viewOf(dev, skinOf(d, material));
}
tex::Bytes skinFile(const sm::ItemDef& d, int material, int number) { uint8_t id[16]; models::mark(number, id); return tex::encodeDds(tex::resize(skinOf(d, material), models::kSkin, models::kSkin), false, id); }
// The item's picture in the backpack, in its material.
static tex::Image pictureOf(const sm::ItemDef& d, int material) {
    const tex::Image grey = modelPicture(d.id + ".icon.dds"); if (!grey.w) return grey;
    return models::dressedIcon(d, grey, d.extras.empty() ? "" : sm::readFile(g_dir / L"models" / (d.id + ".icon.map")), sm::gMaterials, material);
}
tex::Bytes pictureFile(const sm::ItemDef& d, int material) { tex::Image im = pictureOf(d, material); return im.w ? tex::encodeDds(tex::resize(im, models::kPicture, models::kPicture), true) : tex::Bytes(); }
tex::Bytes iconFile(const sm::ItemDef& d, int material) { tex::Image im = pictureOf(d, material); return im.w ? tex::encodeCutout(tex::resize(im, 256, 256)) : tex::Bytes(); }
static ID3D11ShaderResourceView* iconFor(ID3D11Device* dev, const sm::ItemDef& d, int material) {
    const std::string key = d.id + "|" + std::to_string(material) + "|icon"; auto it = g_skins.find(key); if (it != g_skins.end()) return it->second;
    tex::Image im = pictureOf(d, material); return g_skins[key] = im.w ? viewOf(dev, im) : nullptr;
}
ID3D11ShaderResourceView* iconOf(ID3D11Device* dev, const sm::ItemDef& d, int material) { return iconFor(dev, d, material); }
static void makeShaders(ID3D11Device* dev) {
    const std::string code = std::string(look::kMaterial) + look::kGame; ID3DBlob *solid = nullptr, *dark = nullptr, *plain = nullptr;
    auto compile = [&](const char* entry, const char* kind) { ID3DBlob *b = nullptr, *why = nullptr; if (FAILED(D3DCompile(code.data(), code.size(), nullptr, nullptr, nullptr, entry, kind, 0, 0, &b, &why))) logLine("shader %s: %s", entry, why ? (const char*)why->GetBufferPointer() : "?"); if (why) why->Release(); return b; };
    g_mine.vs = compile("vs", "vs_4_0"); g_mine.depth = compile("depth", "vs_4_0"); solid = compile("solid", "ps_4_0"); dark = compile("solidDark", "ps_4_0"); plain = compile("plain", "ps_4_0"); if (!g_mine.vs || !g_mine.depth || !solid || !dark || !plain) return;
    dev->CreateVertexShader(g_mine.vs->GetBufferPointer(), g_mine.vs->GetBufferSize(), nullptr, &g_mine.whole); dev->CreateVertexShader(g_mine.depth->GetBufferPointer(), g_mine.depth->GetBufferSize(), nullptr, &g_mine.spots);
    dev->CreatePixelShader(solid->GetBufferPointer(), solid->GetBufferSize(), nullptr, &g_mine.solid); dev->CreatePixelShader(dark->GetBufferPointer(), dark->GetBufferSize(), nullptr, &g_mine.dark); dev->CreatePixelShader(plain->GetBufferPointer(), plain->GetBufferSize(), nullptr, &g_mine.plain);
    for (auto* b : {solid, dark, plain}) b->Release();
    for (auto [entry, to] : {std::pair{"clothSolid", &g_mine.cloth}, std::pair{"clothDark", &g_mine.clothDark}}) if (ID3DBlob* b = compile(entry, "ps_4_0")) { dev->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, to); b->Release(); }
    D3D11_SAMPLER_DESC d{}; d.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; d.AddressU = d.AddressV = d.AddressW = D3D11_TEXTURE_ADDRESS_WRAP; d.MaxLOD = D3D11_FLOAT32_MAX; dev->CreateSamplerState(&d, &g_mine.clean);
    g_mine.ok = g_mine.whole && g_mine.spots && g_mine.solid && g_mine.dark && g_mine.plain && g_mine.clean; logLine(g_mine.ok ? "the material shaders are ready" : "the material shaders couldn't be made");
}

// --- The hooks --------------------------------------------------------------------------------------------------------------
typedef ID3D11DeviceContext Ctx;
typedef HRESULT(STDMETHODCALLTYPE* CreateTexture2DFn)(ID3D11Device*, const D3D11_TEXTURE2D_DESC*, const D3D11_SUBRESOURCE_DATA*, ID3D11Texture2D**);
typedef HRESULT(STDMETHODCALLTYPE* CreateSrvFn)(ID3D11Device*, ID3D11Resource*, const D3D11_SHADER_RESOURCE_VIEW_DESC*, ID3D11ShaderResourceView**);
typedef HRESULT(STDMETHODCALLTYPE* CreateDeferredFn)(ID3D11Device*, UINT, Ctx**);
struct Originals {
    void(STDMETHODCALLTYPE* PSSetShaderResources)(Ctx*, UINT, UINT, ID3D11ShaderResourceView* const*); void(STDMETHODCALLTYPE* DrawIndexed)(Ctx*, UINT, UINT, INT);
    HRESULT(STDMETHODCALLTYPE* Map)(Ctx*, ID3D11Resource*, UINT, D3D11_MAP, UINT, D3D11_MAPPED_SUBRESOURCE*); void(STDMETHODCALLTYPE* Unmap)(Ctx*, ID3D11Resource*, UINT);
    void(STDMETHODCALLTYPE* DrawIndexedInstanced)(Ctx*, UINT, UINT, UINT, INT, UINT); void(STDMETHODCALLTYPE* CopySubresourceRegion)(Ctx*, ID3D11Resource*, UINT, UINT, UINT, UINT, ID3D11Resource*, UINT, const D3D11_BOX*);
    void(STDMETHODCALLTYPE* CopyResource)(Ctx*, ID3D11Resource*, ID3D11Resource*); void(STDMETHODCALLTYPE* UpdateSubresource)(Ctx*, ID3D11Resource*, UINT, const D3D11_BOX*, const void*, UINT, UINT);
    void(STDMETHODCALLTYPE* ClearState)(Ctx*); HRESULT(STDMETHODCALLTYPE* FinishCommandList)(Ctx*, BOOL, ID3D11CommandList**);
};
static Originals g_orig;
typedef HRESULT(STDMETHODCALLTYPE* CreateVertexShaderFn)(ID3D11Device*, const void*, SIZE_T, ID3D11ClassLinkage*, ID3D11VertexShader**);
typedef HRESULT(STDMETHODCALLTYPE* CreatePixelShaderFn)(ID3D11Device*, const void*, SIZE_T, ID3D11ClassLinkage*, ID3D11PixelShader**);
static CreatePixelShaderFn g_createPixelShader; static CreateVertexShaderFn g_createVertexShader; static CreateTexture2DFn g_createTexture; static CreateSrvFn g_createSrv; static CreateDeferredFn g_createDeferred;

// Which of our textures each context has bound, per shader slot.
// While something that bends is worn, also the numbers the game last wrote into its small constant buffers: where things are, and their bones.
struct Numbers { UINT size = 0; uint32_t watch = 0; void* real = nullptr; std::unique_ptr<float[]> room; float* data = nullptr; };
struct Moving { ID3D11Buffer* vb[2] = {}; uint64_t id = 0; };  // this context's copy of a bent model
struct State { std::atomic<Ctx*> ctx; uint16_t mark[16]; std::unordered_map<void*, Numbers>* numbers; std::map<const Bent*, Moving>* moving; ID3D11Buffer *place, *made; };  // place, made: what our own shaders read
static State g_states[64];
static State& stateOf(Ctx* c) { for (State& s : g_states) { Ctx* x = s.ctx.load(std::memory_order_acquire); if (x == c) return s; if (!x) { Ctx* none = nullptr; if (s.ctx.compare_exchange_strong(none, c) || none == c) return s; } } static State spare; return spare; }
static const GUID kSlots = {0x6b1f7c52, 0x3d0e, 0x4a7b, {0x9c, 0x21, 0x5e, 0x88, 0x0d, 0x4f, 0xa3, 0x16}};
// Which of ours is about to be drawn. Textures stay where they were put for something else, so only the slots the shader looks at count.
static int markOf(Ctx* c, const State& s, UINT& slot) {
    bool any = false; for (uint16_t m : s.mark) any = any || m; if (!any) return 0;
    ID3D11PixelShader* ps = nullptr; c->PSGetShader(&ps, nullptr, nullptr); if (!ps) return 0;
    shader::Pixel p; UINT n = sizeof p; if (FAILED(ps->GetPrivateData(kSlots, &n, &p)) || n != sizeof p) p.textures = 0xffff;
    ps->Release(); for (size_t i = 0; i < 16; i++) if (s.mark[i] && p.textures >> i & 1) { slot = UINT(i); return s.mark[i]; } return 0;
}
static thread_local bool t_ours;  // set while the mod itself draws

// Views made before their texture was filled get their tag once the picture arrives.
static std::mutex g_viewLock; static std::unordered_map<void*, std::vector<void*>> g_viewsOf; static std::unordered_map<void*, void*> g_textureOf;
static void tagTexture(void* r, uint32_t t) { setTag(r, t); std::lock_guard<std::mutex> l(g_viewLock); auto it = g_viewsOf.find(r); if (it != g_viewsOf.end()) for (void* v : it->second) if (g_textureOf[v] == r) setTag(v, t); }

static void look(ID3D11Resource* r, const uint8_t* p) {
    if (const uint32_t t = uint32_t(models::findMark(p))) { tagTexture(r, t); if (!g_armorSeen.exchange(true)) logLine("the game has loaded the first of the new items"); }
}
static bool interesting(const D3D11_TEXTURE2D_DESC& d) { return d.Format >= DXGI_FORMAT_BC1_TYPELESS && d.Format <= DXGI_FORMAT_BC3_UNORM_SRGB; }
static size_t firstRow(const D3D11_TEXTURE2D_DESC& d, UINT mip) { return size_t(std::max(1u, (std::max(1u, d.Width >> mip) + 3) / 4)) * (d.Format <= DXGI_FORMAT_BC1_UNORM_SRGB ? 8 : 16); }

static HRESULT STDMETHODCALLTYPE hkCreateTexture2D(ID3D11Device* dev, const D3D11_TEXTURE2D_DESC* d, const D3D11_SUBRESOURCE_DATA* data, ID3D11Texture2D** out) {
    HRESULT hr = g_createTexture(dev, d, data, out); if (FAILED(hr) || !out || !*out || !d) return hr;
    setTag(*out, 0); if (interesting(*d)) { std::lock_guard<std::mutex> l(g_viewLock); g_viewsOf.erase(*out); }
    if (data && data->pSysMem && interesting(*d)) look(*out, (const uint8_t*)data->pSysMem);
    return hr;
}
static HRESULT STDMETHODCALLTYPE hkCreateSrv(ID3D11Device* dev, ID3D11Resource* r, const D3D11_SHADER_RESOURCE_VIEW_DESC* d, ID3D11ShaderResourceView** out) {
    HRESULT hr = g_createSrv(dev, r, d, out); if (FAILED(hr) || !out || !*out) return hr;
    uint32_t t = tagOf(r); setTag(*out, t); D3D11_SHADER_RESOURCE_VIEW_DESC v; (*out)->GetDesc(&v);
    if (v.ViewDimension != D3D11_SRV_DIMENSION_TEXTURE2D || v.Format < DXGI_FORMAT_BC1_TYPELESS || v.Format > DXGI_FORMAT_BC3_UNORM_SRGB) return hr;
    if (t) g_srgb = v.Format == DXGI_FORMAT_BC1_UNORM_SRGB || v.Format == DXGI_FORMAT_BC3_UNORM_SRGB;
    std::lock_guard<std::mutex> l(g_viewLock); g_textureOf[*out] = r; if (!t) g_viewsOf[r].push_back(*out);
    return hr;
}

// --- Following the bones ---------------------------------------------------------------------------------------------------------
static HRESULT STDMETHODCALLTYPE hkCreateVertexShader(ID3D11Device* dev, const void* code, SIZE_T n, ID3D11ClassLinkage* l, ID3D11VertexShader** out) {
    HRESULT hr = g_createVertexShader(dev, code, n, l, out); if (FAILED(hr) || !out || !*out) return hr;
    // Kept inside the shader itself, so it is gone when the shader is. An address can belong to something else later.
    if (shader::Vertex v = shader::vertex(code, n); v.place) (*out)->SetPrivateData(kSlots, sizeof v, &v);
    return hr;
}
static HRESULT STDMETHODCALLTYPE hkCreatePixelShader(ID3D11Device* dev, const void* code, SIZE_T n, ID3D11ClassLinkage* l, ID3D11PixelShader** out) {
    HRESULT hr = g_createPixelShader(dev, code, n, l, out); if (FAILED(hr) || !out || !*out) return hr;
    { const shader::Pixel p = shader::pixel(code, n); (*out)->SetPrivateData(kSlots, sizeof p, &p); }
    return hr;
}
static UINT numbersIn(ID3D11Resource* r) {  // the size of a constant buffer that can hold one of the two, or 0
    D3D11_RESOURCE_DIMENSION k; r->GetType(&k); if (k != D3D11_RESOURCE_DIMENSION_BUFFER) return 0;
    D3D11_BUFFER_DESC d; ((ID3D11Buffer*)r)->GetDesc(&d); return (d.BindFlags & D3D11_BIND_CONSTANT_BUFFER) && ((d.ByteWidth >= 64 && d.ByteWidth <= 256) || (d.ByteWidth >= 2496 && d.ByteWidth <= 4096)) ? d.ByteWidth : 0;
}
static Numbers* numbersFor(State& s, ID3D11Resource* r, UINT size) {
    if (!s.numbers) s.numbers = new std::unordered_map<void*, Numbers>();
    if (s.numbers->size() > 4096) for (auto it = s.numbers->begin(); it != s.numbers->end();) it = it->second.real ? std::next(it) : s.numbers->erase(it);
    Numbers& n = (*s.numbers)[r]; if (n.real) return nullptr;
    if (n.size != size) { n.room = std::make_unique<float[]>(size / 4 + 4); n.data = (float*)((uintptr_t(n.room.get()) + 15) & ~uintptr_t(15)); n.size = size; } return &n;
}
static const float* numbersAt(Ctx* c, State& s, UINT slot, UINT least) {  // what the vertex shader finds in a slot
    ID3D11Buffer* b = nullptr; c->VSGetConstantBuffers(slot, 1, &b); if (!b) return nullptr;
    b->Release(); if (!s.numbers) return nullptr;
    auto it = s.numbers->find(b); return it != s.numbers->end() && !it->second.real && it->second.watch == g_watching && it->second.size >= least ? it->second.data : nullptr;
}
static shader::Vertex shaderOf(Ctx* c) { ID3D11VertexShader* v = nullptr; c->VSGetShader(&v, nullptr, nullptr); shader::Vertex t; if (!v) return t;
    UINT n = sizeof t; if (FAILED(v->GetPrivateData(kSlots, &n, &t)) || n != sizeof t) t = {};
    v->Release(); return t; }
// Takes note of a piece of someone's body that is about to be drawn. Returns how far it is from the player, and which piece it is.
struct Body { const rig::Draw* draw = nullptr; rig::Drawn at; };
static Body watchBody(Ctx* c, UINT n, UINT start, INT base) {
    Body mine; if (!g_watching || t_ours || n >= g_counts.size() || !g_counts[n]) return mine;
    const shader::Vertex t = shaderOf(c); if (!t.place) return mine;
    State& s = stateOf(c); const float* place = numbersAt(c, s, t.place - 1u, 64); if (!place) return mine;
    const float* bones = t.bones ? numbersAt(c, s, t.bones - 1u, 2496) : nullptr; bool exact = false; for (auto& d : g_bones.draws) exact = exact || (d.count == n && d.first == start && d.base == base);
    for (auto& d : g_bones.draws) {
        if (d.count != n || (d.hung < 0) != (bones != nullptr) || (exact && (d.first != start || d.base != base))) continue;
        rig::Drawn x; x.frame = g_frame; x.draw = &d; x.place = rig::fromPlace(place); if (bones) for (size_t i = 0; i < d.bones.size(); i++) x.bones.push_back(rig::fromBone(bones + i * 12));
        if (!mine.draw) { mine.draw = &d; mine.at = x; }
        std::lock_guard<std::mutex> l(g_poseLock); g_poses.add(x);
    }
    return mine;
}
static void write(const Bent& b, const rig::Solved& pose, Bent::Look& to) {
    for (int i = 0; i < 2; i++) to.data[i] = b.rest[i];
    const auto &pa = b.rig.pos, &na = b.rig.normal; const size_t ps = b.rest[pa.stream].size() / b.rig.rest.size(), ns = b.rest[na.stream].size() / b.rig.rest.size();
    for (size_t i = 0; i < b.rig.rest.size(); i++) {
        auto& r = b.rig.rest[i]; rig::P3 p, n; rig::bend({r[0], r[1], r[2]}, {r[3], r[4], r[5]}, b.rig.weights[i], pose.pose, p, n); p = p - b.rig.spot; const float v[4] = {float(p.x), float(p.y), float(p.z), 1};
        uint8_t* q = &to.data[pa.stream][i * ps + pa.offset]; if (pa.type == 6) for (int k = 0; k < 4; k++) { uint16_t h = gsc::toHalf(v[k]); memcpy(q + k * 2, &h, 2); } else memcpy(q, v, pa.type == 4 ? 16 : 12);
        q = &to.data[na.stream][i * ns + na.offset]; const double d[3] = {n.x, n.y, n.z}; for (int k = 0; k < 3; k++) q[k] = uint8_t(std::clamp(std::lround((d[k] + 1) * 127.5), 0L, 255L));
    }
}
// This context's buffers with the model bent for the character it is about to be drawn on, or null to leave it as it is.
// hung: where the character's bone has the model.
static ID3D11Buffer** bentAt(Ctx* c, const Shape& m, const rig::M34& hung) {
    if (!m.bent || !g_watching) return nullptr;
    State& s = stateOf(c); static std::mutex lock; static uint64_t ids = 0; std::lock_guard<std::mutex> l(lock); Bent& b = *m.bent; const uint32_t frame = g_frame; Bent::Look* look = nullptr;
    for (auto& k : b.looks) if (k.frame == frame && !memcmp(&k.hung, &hung, sizeof hung)) look = &k;
    if (!look || look->now < int(b.need.size())) {  // more of the body may have been drawn since
        rig::Solved r; { std::lock_guard<std::mutex> g(g_poseLock); r = g_poses.solve(frame, b.rig.anchor, b.rig.spot, hung, b.need); }
        if (!look) { look = &b.looks[b.next++ & 3]; look->now = -1; look->found = false; look->hung = hung; look->frame = frame; }
        if (r.found && r.now > look->now) { write(b, r, *look); look->now = r.now; look->found = true; look->id = ++ids; static bool told; if (!told) { told = true; logLine("armor follows the bones: %d of %d there, %.4f off", r.now, r.needed, r.off); } }
    }
    if (!look->found) return nullptr;
    if (!s.moving) s.moving = new std::map<const Bent*, Moving>();
    Moving& v = (*s.moving)[&b]; if (v.id == look->id) return v.vb;
    ID3D11Device* dev; c->GetDevice(&dev); bool ok = true;
    for (int i = 0; i < 2; i++) if (!look->data[i].empty()) {
        if (!v.vb[i]) { D3D11_BUFFER_DESC d{UINT(look->data[i].size()), D3D11_USAGE_DYNAMIC, D3D11_BIND_VERTEX_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0}; if (FAILED(dev->CreateBuffer(&d, nullptr, &v.vb[i]))) v.vb[i] = nullptr; }
        D3D11_MAPPED_SUBRESOURCE to; if (v.vb[i] && SUCCEEDED(g_orig.Map(c, v.vb[i], 0, D3D11_MAP_WRITE_DISCARD, 0, &to))) { memcpy(to.pData, look->data[i].data(), look->data[i].size()); g_orig.Unmap(c, v.vb[i], 0); } else ok = false;
    }
    dev->Release(); v.id = ok ? look->id : 0; return ok ? v.vb : nullptr;
}

static void STDMETHODCALLTYPE hkPSSetShaderResources(Ctx* c, UINT start, UINT n, ID3D11ShaderResourceView* const* views) {
    if (t_ours || !views || start >= 16) return g_orig.PSSetShaderResources(c, start, n, views);
    State& s = stateOf(c);
    for (UINT i = 0; i < n && start + i < 16; i++) {
        uint32_t t = tagOf(views[i]); s.mark[start + i] = uint16_t(t);
        if (t) g_want[t] = 1;
    }
    g_orig.PSSetShaderResources(c, start, n, views);
}

// The shadow and depth passes draw the same buffers without a texture, so remember which buffers are ours.
struct Seen { std::atomic<ID3D11Buffer*> vb; std::atomic<uint64_t> where; std::atomic<uint32_t> frame; std::atomic<int> number; }; static Seen g_seenBuffers[256]; static std::atomic<int> g_seenCount;
static bool fresh(const Seen& s) { return g_frame - s.frame < 300; }
static void remember(ID3D11Buffer* vb, uint64_t where, int number) {
    Seen* spot = nullptr; for (Seen& s : g_seenBuffers) { if (s.vb == vb && s.where == where) { s.number = number; s.frame = g_frame.load(); return; } if (!spot && !fresh(s)) spot = &s; }
    if (spot) { spot->number = number; spot->where = where; spot->frame = g_frame.load(); spot->vb = vb; g_seenCount = 1; }
}
template <class T> static void drop(T*& p) { if (p) p->Release(); p = nullptr; }
// Draws a model with our own shaders, in the pass the game is busy with. place: where it goes, or null for where the game was about
// to draw. False: this isn't a pass our shaders can take part in.
static bool drawMine(Ctx* c, const Shape& m, ID3D11Buffer** vb, const Shown& w, const rig::M34* place) {
    if (!g_mine.ok || !m.whole || !m.spots || !w.skin) return false;
    const shader::Vertex v = shaderOf(c); if (!v.camera || !v.place) return false;
    ID3D11PixelShader* ps = nullptr; c->PSGetShader(&ps, nullptr, nullptr); shader::Pixel p; if (ps) { UINT n = sizeof p; if (FAILED(ps->GetPrivateData(kSlots, &n, &p)) || n != sizeof p) p = {}; if (p.kind == shader::OTHER) { ps->Release(); return false; } }
    State& s = stateOf(c); ID3D11Device* dev = nullptr; c->GetDevice(&dev); if (dev) { const D3D11_BUFFER_DESC a{64, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0}, b{sizeof(look::Made), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0}; if (!s.place) dev->CreateBuffer(&a, nullptr, &s.place); if (!s.made) dev->CreateBuffer(&b, nullptr, &s.made); dev->Release(); }
    if (!s.place || !s.made) { drop(ps); return false; }
    const int pass = ps ? p.kind : 0;
    // What the game has set up, to be put back afterwards.
    ID3D11VertexShader* vs = nullptr; c->VSGetShader(&vs, nullptr, nullptr); ID3D11InputLayout* il = nullptr; c->IAGetInputLayout(&il); D3D11_PRIMITIVE_TOPOLOGY top; c->IAGetPrimitiveTopology(&top);
    ID3D11Buffer *ovb[2] = {}, *oib = nullptr, *vcb[14] = {}, *pcb[14] = {}; UINT ost[2], oof[2], oio; DXGI_FORMAT oif; c->IAGetVertexBuffers(0, 2, ovb, ost, oof); c->IAGetIndexBuffer(&oib, &oif, &oio); c->VSGetConstantBuffers(0, 14, vcb); c->PSGetConstantBuffers(0, 14, pcb);
    ID3D11ShaderResourceView* srv[14] = {}; c->PSGetShaderResources(0, 14, srv); ID3D11SamplerState* smp = nullptr; c->PSGetSamplers(0, 1, &smp);

    if (place) { float f[16] = {}; for (int i = 0; i < 4; i++) for (int j = 0; j < 3; j++) f[i * 4 + j] = float(place->m[i][j]); f[15] = 1; g_orig.UpdateSubresource(c, s.place, 0, nullptr, f, 0, 0); }
    auto slot = [](ID3D11Buffer** all, uint8_t n) { return n ? all[n - 1] : nullptr; };
    ID3D11Buffer* mine[4] = {slot(vcb, v.camera), place ? s.place : slot(vcb, v.place), slot(vcb, v.lights), slot(vcb, v.misc)}; c->VSSetConstantBuffers(0, 4, mine);
    const UINT zero[2] = {0, 0}; c->IASetVertexBuffers(0, m.vb[1] ? 2 : 1, vb, m.stride, zero); c->IASetIndexBuffer(m.ib, DXGI_FORMAT_R16_UINT, 0); c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    if (ps) {
        const look::Made k = look::madeFrom(w.made, g_time, !p.material || place); g_orig.UpdateSubresource(c, s.made, 0, nullptr, &k, 0, 0);
        ID3D11Buffer* light[3] = {slot(pcb, p.material), slot(pcb, p.lights), slot(pcb, p.misc)}; c->PSSetConstantBuffers(4, 3, light); c->PSSetConstantBuffers(13, 1, &s.made);
        ID3D11ShaderResourceView* see[2] = {p.sky ? srv[p.sky - 1] : nullptr, w.skin}; g_orig.PSSetShaderResources(c, 0, 2, see); c->PSSetSamplers(0, 1, &g_mine.clean);
        c->IASetInputLayout(m.whole); c->VSSetShader(g_mine.whole, nullptr, 0); c->PSSetShader(p.kind == shader::PLAIN ? g_mine.plain : p.sky ? g_mine.solid : g_mine.dark, nullptr, 0);
    } else { c->IASetInputLayout(m.spots); c->VSSetShader(g_mine.spots, nullptr, 0); }
    g_orig.DrawIndexed(c, m.count, 0, 0);

    c->VSSetShader(vs, nullptr, 0); c->IASetInputLayout(il); c->IASetPrimitiveTopology(top); c->IASetVertexBuffers(0, 2, ovb, ost, oof); c->IASetIndexBuffer(oib, oif, oio); c->VSSetConstantBuffers(0, 14, vcb);
    if (ps) { c->PSSetShader(ps, nullptr, 0); c->PSSetConstantBuffers(0, 14, pcb); g_orig.PSSetShaderResources(c, 0, 14, srv); c->PSSetSamplers(0, 1, &smp); }
    drop(vs); drop(ps); drop(il); drop(oib); drop(smp); for (auto& b : ovb) drop(b); for (auto& b : vcb) drop(b); for (auto& b : pcb) drop(b); for (auto& b : srv) drop(b);
    static bool told[3]; if (!told[pass]) { told[pass] = true; logLine("drawn with the game's light: %s", pass == shader::SOLID ? "solid" : pass == shader::PLAIN ? "plain" : "shadow"); }
    return true;
}

// --- Heads, bodies, arms, hands, hips and legs of the player's own ---------------------------------------------------------------------
// The game draws the limb as always, with its own shaders and bones: only the buffers are different.
struct Limbs { std::vector<int32_t> use; struct One { ID3D11Buffer *vb = nullptr, *ib = nullptr; UINT stride = 0, count = 0; }; std::vector<One> meshes; };
static std::atomic<const Limbs*> g_limbs[1 << 16];
static void loadLimbs(ID3D11Device* dev) {  // one at a time, as soon as the game has a picture of it
    static std::set<int> tried; for (auto& b : g_bodies) {
        if (!g_want[b.first] || !tried.insert(b.first).second) continue;
        limbs::Model m; if (!limbs::fromFile(sm::readFile(g_dir / L"models" / (b.second + ".limb")), m) || m.use.size() != g_finder.size()) { logLine("the shape of %s can't be used", b.second.c_str()); continue; }
        auto l = std::make_unique<Limbs>(); l->use = m.use; bool ok = true;
        for (auto& p : m.meshes) {
            Limbs::One o; o.stride = p.stride; o.count = UINT(p.idx.size()); D3D11_BUFFER_DESC d{UINT(p.data.size()), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0}; D3D11_SUBRESOURCE_DATA r{p.data.data(), 0, 0}; ok = ok && SUCCEEDED(dev->CreateBuffer(&d, &r, &o.vb));
            d.ByteWidth = UINT(p.idx.size() * 2); d.BindFlags = D3D11_BIND_INDEX_BUFFER; r.pSysMem = p.idx.data(); ok = ok && SUCCEEDED(dev->CreateBuffer(&d, &r, &o.ib)); l->meshes.push_back(o);
        }
        if (ok) { logLine("%s: %zu shapes for the body", b.second.c_str(), l->meshes.size()); g_limbs[b.first] = l.release(); } return;
    }
}
// Where the limb that is about to be drawn is in the world.
static bool limbAt(Ctx* c, const limbs::Draw& d, rig::P3& at) {
    if (!g_watching) return false;
    const shader::Vertex t = shaderOf(c); State& s = stateOf(c); const float* place = t.place ? numbersAt(c, s, t.place - 1u, 64) : nullptr; if (!place) return false;
    at = d.spot; if (d.slot >= 0) { const float* bones = t.bones ? numbersAt(c, s, t.bones - 1u, 2496) : nullptr; if (!bones) return false; at = rig::at(at, rig::fromBone(bones + d.slot * 12)); }
    at = rig::at(at, rig::fromPlace(place)); return true;
}
// The game's body has pictures of how its surface is tilted and how glossy it is, made for the game's own shapes. On another shape they would
// tilt it any which way, and it would catch the green light from the ground where it shouldn't. So another shape is drawn with an even
// surface, and as glossy as the game's is on average.
struct Even {
    Ctx* c; ID3D11ShaderResourceView* had[16] = {}; uint16_t slots = 0; void set(UINT s, ID3D11ShaderResourceView* v) { if (!v || (slots >> s & 1)) return; c->PSGetShaderResources(s, 1, &had[s]); slots |= uint16_t(1 << s); g_orig.PSSetShaderResources(c, s, 1, &v); }
    static ID3D11ShaderResourceView* flat(ID3D11Device* dev) {
        static ID3D11ShaderResourceView* v = nullptr; static bool tried = false; if (tried) return v;
        tried = true; const float px[4] = {.5f, .5f, 1, .5f}; const D3D11_TEXTURE2D_DESC d{1, 1, 1, 1, DXGI_FORMAT_R32G32B32A32_FLOAT, {1, 0}, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0}; const D3D11_SUBRESOURCE_DATA r{px, 16, 0};
        ID3D11Texture2D* t = nullptr; if (SUCCEEDED(g_createTexture(dev, &d, &r, &t)) && t) { g_createSrv(dev, t, nullptr, &v); t->Release(); } return v;
    }
    static ID3D11ShaderResourceView* average(ID3D11Device* dev, ID3D11ShaderResourceView* of) {  // the smallest size of the same picture, kept with it
        static const GUID kAverage = {0x2d94c1ab, 0x77e3, 0x4f06, {0x8a, 0x51, 0x0b, 0x9c, 0xe4, 0x36, 0x7d, 0x12}}; ID3D11ShaderResourceView* v = nullptr; UINT n = sizeof v; if (SUCCEEDED(of->GetPrivateData(kAverage, &n, &v)) && v) return v;
        D3D11_SHADER_RESOURCE_VIEW_DESC d; of->GetDesc(&d); if (d.ViewDimension != D3D11_SRV_DIMENSION_TEXTURE2D) return nullptr;
        ID3D11Resource* r = nullptr; of->GetResource(&r); if (!r) return nullptr; ID3D11Texture2D* t = nullptr; r->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&t); r->Release(); if (!t) return nullptr;
        D3D11_TEXTURE2D_DESC x; t->GetDesc(&x); if (x.MipLevels > 1) { d.Texture2D.MostDetailedMip = x.MipLevels - 1; d.Texture2D.MipLevels = 1; g_createSrv(dev, t, &d, &v); } t->Release();
        if (v) { of->SetPrivateDataInterface(kAverage, v); v->AddRef(); } return v;
    }
    explicit Even(Ctx* ctx) : c(ctx) {
        ID3D11PixelShader* ps = nullptr; c->PSGetShader(&ps, nullptr, nullptr); if (!ps) return; shader::Pixel p; UINT n = sizeof p; const bool known = SUCCEEDED(ps->GetPrivateData(kSlots, &n, &p)) && n == sizeof p; ps->Release(); if (!known || (!p.bumps && !p.shine)) return;
        ID3D11Device* dev = nullptr; c->GetDevice(&dev); if (!dev) return;
        for (UINT s = 0; s < 16; s++) if (p.bumps >> s & 1) set(s, flat(dev));
        if (p.shine) { ID3D11ShaderResourceView* v = nullptr; c->PSGetShaderResources(p.shine - 1u, 1, &v); if (v) { ID3D11ShaderResourceView* a = average(dev, v); set(p.shine - 1u, a); drop(a); v->Release(); } }
        dev->Release(); static bool told; if (!told && slots) { told = true; logLine("the player's own limbs have an even surface (pictures %x)", unsigned(slots)); }
    }
    ~Even() { for (UINT s = 0; s < 16; s++) if (slots >> s & 1) { g_orig.PSSetShaderResources(c, s, 1, &had[s]); drop(had[s]); } }
};
static bool swapLimb(Ctx* c, int i, int number, UINT instances, UINT firstInstance) {
    const Limbs* l = g_limbs[number]; if (!l || size_t(i) >= l->use.size() || l->use[size_t(i)] == limbs::AS_IT_IS) return false;
    if (l->use[size_t(i)] == limbs::NOTHING) return true;
    const Limbs::One& m = l->meshes[size_t(l->use[size_t(i)])]; ID3D11Buffer *vb = nullptr, *ib = nullptr; UINT stride = 0, offset = 0, io = 0; DXGI_FORMAT f; c->IAGetVertexBuffers(0, 1, &vb, &stride, &offset); bool ok = vb && stride == m.stride;
    if (ok) {
        const UINT zero = 0; c->IAGetIndexBuffer(&ib, &f, &io); c->IASetVertexBuffers(0, 1, &m.vb, &m.stride, &zero); c->IASetIndexBuffer(m.ib, DXGI_FORMAT_R16_UINT, 0);
        { const Even even(c); if (instances) g_orig.DrawIndexedInstanced(c, m.count, instances, 0, 0, firstInstance); else g_orig.DrawIndexed(c, m.count, 0, 0); }
        c->IASetVertexBuffers(0, 1, &vb, &stride, &offset); c->IASetIndexBuffer(ib, f, io); drop(ib);
        static bool told; if (!told) { told = true; logLine("a limb of the player's own is drawn in place of the game's"); }
    } else { static bool told; if (!told) { told = true; logLine("the game's body has %u bytes a corner, not %u", stride, m.stride); } }
    drop(vb); return ok;
}
static bool drawLimb(Ctx* c, int number, UINT count, UINT start, INT base, UINT instances, UINT firstInstance) {
    int i = g_finder.find(count, start, base, number != 0);
    if (i < 0 && !number && (i = g_finder.face(count, start, base)) >= 0) {  // the shell a face is on: a model of that size, right where someone has a head of the player's
        const limbs::Draw& d = g_finder[i]; rig::P3 at; if (!limbAt(c, d, at) || !(number = g_places.at(g_frame, limbs::HEAD, at, .2))) return false;
        ID3D11Buffer* b = nullptr; UINT stride = 0, offset = 0; c->IAGetVertexBuffers(0, 1, &b, &stride, &offset); drop(b); if (int(stride) != d.stride) return false;
        static bool told; if (!told) { told = true; logLine("a face is on a head of the player's own"); }
        return swapLimb(c, i, number, instances, firstInstance);
    }
    if (i < 0) { static bool told; if (number && !told) { told = true; logLine("a limb of the player's own is on something unknown: %u from %u at %d", count, start, base); } return false; }
    const limbs::Draw& d = g_finder[i]; rig::P3 at; const bool known = limbAt(c, d, at);
    if (number) { g_bodyFrame = g_frame.load(); if (known && d.role != limbs::BROKEN) g_places.saw(g_frame, d.limb, number, at); }
    else {
        if (!known || d.role == limbs::BROKEN) return false;
        if (d.role == limbs::MAIN) {  // with a picture that isn't ours it is someone else
            ID3D11PixelShader* ps = nullptr; c->PSGetShader(&ps, nullptr, nullptr); shader::Pixel p; if (ps) { UINT n = sizeof p; if (FAILED(ps->GetPrivateData(kSlots, &n, &p)) || n != sizeof p) p = {}; ps->Release(); }
            if (p.kind != shader::OTHER) { g_places.saw(g_frame, d.limb, 0, at); return false; }
        }
        number = g_places.at(g_frame, d.limb, at, .2); if (!number) return false;
    }
    return swapLimb(c, i, number, instances, firstInstance);
}
// Returns true if the draw was handled here.
static bool drawPiece(Ctx* c, UINT count, UINT start, INT base, UINT instances, UINT firstInstance, bool& limb) {  // limb: it was a part of someone's body
    if (t_ours) return false;
    UINT slot = 16; int number = markOf(c, stateOf(c), slot); if (!g_bodies.empty() && (number ? g_bodies.count(number) > 0 : g_bodyFrame && g_frame - g_bodyFrame < 120)) { if (drawLimb(c, number, count, start, base, instances, firstInstance)) return limb = true; if (number) return false; }
    if (!number && !g_seenCount) return false;
    ID3D11Buffer* vb[2] = {}; UINT stride[2], offset[2]; c->IAGetVertexBuffers(0, 2, vb, stride, offset); auto done = [&](bool r) { for (auto* b : vb) if (b) b->Release(); return r; };
    if (!vb[0]) return done(false);
    uint64_t where = 0xcbf29ce484222325ull; for (uint64_t x : {uint64_t(count), uint64_t(start), uint64_t(uint32_t(base)), uint64_t(offset[0])}) where = (where ^ x) * 0x100000001b3ull;  // several models can share a buffer
    if (number) remember(vb[0], where, number);
    else { for (Seen& s : g_seenBuffers) if (s.vb == vb[0] && s.where == where && fresh(s)) { number = s.number; break; } if (!number) return done(false); }
    const Shown* w = g_show[number]; const Shape* m = w ? w->shape : nullptr; if (!m) return done(false);
    ID3D11Buffer** bent = nullptr; if (m->bent && g_watching) { const shader::Vertex t = shaderOf(c); if (const float* place = t.place ? numbersAt(c, stateOf(c), t.place - 1u, 64) : nullptr) {
        // A character that comes with armor doesn't show it under what the player put on.
        if (const int p = w->piece; p < models::PIECES && p != models::HAND && wearing(p)) { const rig::M34 at = rig::fromPlace(place); double off = 0; for (int i = 0; i < 3; i++) { double d = at.m[3][i] - g_hung[p].at[i]; off += d * d; } const double close = .2 + 1.5 * g_step; if (off < close * close) return done(true); }
        bent = bentAt(c, *m, rig::fromPlace(place)); } }
    if (instances < 2 && drawMine(c, *m, bent ? bent : const_cast<ID3D11Buffer**>(m->vb), *w, nullptr)) return done(true);
    if (stride[0] != m->stride[0] || (vb[1] && m->vb[1] && stride[1] != m->stride[1] && stride[1] != 0)) return done(false);
    // With the game's own shaders, which show the picture without the light and movement.
    ID3D11Buffer* ib; DXGI_FORMAT f; UINT io; c->IAGetIndexBuffer(&ib, &f, &io);
    ID3D11Buffer* mine[2] = {bent ? bent[0] : m->vb[0], !m->vb[1] ? vb[1] : bent ? bent[1] : m->vb[1]}; UINT zero[2] = {0, m->vb[1] ? 0 : offset[1]}, st[2] = {m->stride[0], m->vb[1] ? m->stride[1] : stride[1]}; UINT n = vb[1] ? 2 : 1;
    ID3D11ShaderResourceView* had = nullptr; if (slot < 16 && w->skin) { c->PSGetShaderResources(slot, 1, &had); g_orig.PSSetShaderResources(c, slot, 1, &w->skin); }
    c->IASetVertexBuffers(0, n, mine, st, zero); c->IASetIndexBuffer(m->ib, DXGI_FORMAT_R16_UINT, 0);
    if (instances) g_orig.DrawIndexedInstanced(c, m->count, instances, 0, 0, firstInstance); else g_orig.DrawIndexed(c, m->count, 0, 0);
    c->IASetVertexBuffers(0, n, vb, stride, offset); c->IASetIndexBuffer(ib, f, io); if (ib) ib->Release();
    if (had) { g_orig.PSSetShaderResources(c, slot, 1, &had); had->Release(); }
    return done(true);
}
// A cape made of a material. It is the game's own cape in every way, moved by the game's own cloth, and its tint says what it is made of
// (capes.h). Only the last step, what color each spot gets, is done with our shader. Without that it has the material's plain color.
static bool drawCape(Ctx* c, UINT count, UINT start, INT base, UINT instances, UINT first) {
    if (t_ours || !g_tagged || !g_watching || !g_mine.cloth || !g_mine.clothDark) return false;
    const shader::Vertex v = shaderOf(c); if (!v.bones || !v.misc || !v.solid || !v.camera || !v.place) return false;
    State& s = stateOf(c); const float* misc = numbersAt(c, s, v.misc - 1u, 64); const int made = misc ? g_clothTags.find(misc + 4) : -1; if (made < 0) return false;
    ID3D11PixelShader* ps = nullptr; c->PSGetShader(&ps, nullptr, nullptr); if (!ps) return false; shader::Pixel p; UINT n = sizeof p; if (FAILED(ps->GetPrivateData(kSlots, &n, &p)) || n != sizeof p || p.kind != shader::SOLID) { ps->Release(); return false; }
    if (!s.made) { ID3D11Device* dev = nullptr; c->GetDevice(&dev); const D3D11_BUFFER_DESC b{sizeof(look::Made), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0}; if (dev) { dev->CreateBuffer(&b, nullptr, &s.made); dev->Release(); } if (!s.made) { ps->Release(); return false; } }
    ID3D11Buffer *vcb[14] = {}, *pcb[14] = {}; c->VSGetConstantBuffers(0, 14, vcb); c->PSGetConstantBuffers(0, 14, pcb); ID3D11ShaderResourceView* srv[14] = {}; c->PSGetShaderResources(0, 14, srv); ID3D11SamplerState* smp = nullptr; c->PSGetSamplers(0, 1, &smp);
    auto slot = [](ID3D11Buffer** all, uint8_t k) { return k ? all[k - 1] : nullptr; }; const look::Made k = look::madeFrom({made}, g_time, !p.material); g_orig.UpdateSubresource(c, s.made, 0, nullptr, &k, 0, 0);
    ID3D11Buffer *where[2] = {slot(vcb, v.camera), slot(vcb, v.place)}, *light[3] = {slot(pcb, p.material), slot(pcb, p.lights), slot(pcb, p.misc)}; c->PSSetConstantBuffers(0, 2, where); c->PSSetConstantBuffers(4, 3, light); c->PSSetConstantBuffers(13, 1, &s.made);
    ID3D11ShaderResourceView* see = p.sky ? srv[p.sky - 1] : nullptr; g_orig.PSSetShaderResources(c, 0, 1, &see); c->PSSetSamplers(0, 1, &g_mine.clean); c->PSSetShader(p.sky ? g_mine.cloth : g_mine.clothDark, nullptr, 0);
    if (instances) g_orig.DrawIndexedInstanced(c, count, instances, start, base, first); else g_orig.DrawIndexed(c, count, start, base);
    c->PSSetShader(ps, nullptr, 0); c->PSSetConstantBuffers(0, 14, pcb); g_orig.PSSetShaderResources(c, 0, 14, srv); c->PSSetSamplers(0, 1, &smp); drop(ps); drop(smp); for (auto& b : vcb) drop(b); for (auto& b : pcb) drop(b); for (auto& b : srv) drop(b);
    static bool told; if (!told) { told = true; logLine("a cape made of %s is drawn, %u corners", sm::gMaterials[size_t(made)].id.c_str(), count); } return true;
}
void capesTagged() { g_tagged = true; }
// Armor on the player, whoever they play as: right after the part of the body it hangs on, in the same pass.
static void drawWorn(Ctx* c, const Body& body) {
    if (!body.draw || !g_meKnown) return;
    { std::lock_guard<std::mutex> l(g_followLock); const double (&at)[3] = body.at.place.m[3]; if (!g_follow.is(g_frame, {at[0], at[1], at[2]})) return; static bool told; if (!told) { told = true; logLine("the player's body is found, %.3f from the player", g_follow.off()); } }
    for (int p = 0; p < models::PIECES; p++) {
        const Shown* w = g_worn[p]; if (!w || !w->shape || !w->shape->bent) continue;
        rig::M34 m; if (!rig::Poses::bone(body.at, w->shape->bent->rig.anchor, m)) continue;
        const rig::M34 hung = rig::mul(rig::mul(rig::moved(w->shape->bent->rig.spot), m), body.at.place); if (ID3D11Buffer** vb = bentAt(c, *w->shape, hung)) if (drawMine(c, *w->shape, vb, *w, &hung)) { for (int i = 0; i < 3; i++) g_hung[p].at[i] = float(hung.m[3][i]); g_hung[p].frame = g_frame.load(); g_drawn[p] = w; }
    }
}
static void STDMETHODCALLTYPE hkDrawIndexed(Ctx* c, UINT n, UINT start, INT base) { bool limb = false; const bool done = drawPiece(c, n, start, base, 0, 0, limb); if (done && !limb) return; const Body b = watchBody(c, n, start, base); if (!done && !drawCape(c, n, start, base, 0, 0)) g_orig.DrawIndexed(c, n, start, base); drawWorn(c, b); }
static void STDMETHODCALLTYPE hkDrawIndexedInstanced(Ctx* c, UINT n, UINT inst, UINT start, INT base, UINT first) { bool limb = false; const bool done = inst && drawPiece(c, n, start, base, inst, first, limb); if (done && !limb) return; Body b; if (inst == 1) b = watchBody(c, n, start, base); if (!done && !drawCape(c, n, start, base, inst, first)) g_orig.DrawIndexedInstanced(c, n, inst, start, base, first); drawWorn(c, b); }

// Textures can also be filled after they are created.
static bool textureDesc(ID3D11Resource* r, D3D11_TEXTURE2D_DESC& d) { D3D11_RESOURCE_DIMENSION k; r->GetType(&k); if (k != D3D11_RESOURCE_DIMENSION_TEXTURE2D) return false; ((ID3D11Texture2D*)r)->GetDesc(&d); return interesting(d); }
struct Mapped { ID3D11Resource* r; const uint8_t* p; D3D11_TEXTURE2D_DESC d; UINT mip; }; static thread_local Mapped t_mapped[4];
static HRESULT STDMETHODCALLTYPE hkMap(Ctx* c, ID3D11Resource* r, UINT sub, D3D11_MAP type, UINT flags, D3D11_MAPPED_SUBRESOURCE* m) {
    HRESULT hr = g_orig.Map(c, r, sub, type, flags, m); D3D11_TEXTURE2D_DESC d;
    if (SUCCEEDED(hr) && r && m && m->pData && type != D3D11_MAP_READ && !t_ours && textureDesc(r, d) && sub < std::max(1u, d.MipLevels)) for (auto& x : t_mapped) if (!x.r) { x = {r, (const uint8_t*)m->pData, d, sub}; break; }
    // The game gets ordinary memory to write to, because reading back what is meant for the graphics card is slow.
    if (g_watching && SUCCEEDED(hr) && r && m && m->pData && type == D3D11_MAP_WRITE_DISCARD && !t_ours) if (UINT size = numbersIn(r)) if (Numbers* n = numbersFor(stateOf(c), r, size)) { n->real = m->pData; n->watch = g_watching; m->pData = n->data; }
    return hr;
}
static void STDMETHODCALLTYPE hkUnmap(Ctx* c, ID3D11Resource* r, UINT sub) { for (auto& x : t_mapped) if (x.r && x.r == r && x.mip == sub) { if (firstRow(x.d, sub) >= 16) look(r, x.p); x.r = nullptr; }
    if (State& s = stateOf(c); s.numbers) if (auto it = s.numbers->find(r); it != s.numbers->end() && it->second.real) { memcpy(it->second.real, it->second.data, it->second.size); it->second.real = nullptr; }
    g_orig.Unmap(c, r, sub);
}
static void STDMETHODCALLTYPE hkUpdateSubresource(Ctx* c, ID3D11Resource* r, UINT sub, const D3D11_BOX* box, const void* p, UINT row, UINT depth) {
    D3D11_TEXTURE2D_DESC d; if (r && p && !t_ours && (!box || (!box->left && !box->top)) && textureDesc(r, d) && sub < std::max(1u, d.MipLevels) && firstRow(d, sub) >= 16 && (!box || (box->right - box->left) >= std::min(32u, d.Width >> sub))) look(r, (const uint8_t*)p);
    if (g_watching && r && p && !box && !t_ours) if (UINT size = numbersIn(r)) if (Numbers* n = numbersFor(stateOf(c), r, size)) { memcpy(n->data, p, size); n->watch = g_watching; }
    g_orig.UpdateSubresource(c, r, sub, box, p, row, depth);
}
static void STDMETHODCALLTYPE hkCopyResource(Ctx* c, ID3D11Resource* to, ID3D11Resource* from) { if (uint32_t t = tagOf(from)) tagTexture(to, t); g_orig.CopyResource(c, to, from); }
static void STDMETHODCALLTYPE hkCopySubresourceRegion(Ctx* c, ID3D11Resource* to, UINT ds, UINT x, UINT y, UINT z, ID3D11Resource* from, UINT ss, const D3D11_BOX* b) { D3D11_TEXTURE2D_DESC p, q; if (!x && !y && !b && !ds && !ss) if (uint32_t t = tagOf(from)) if (textureDesc(to, p) && textureDesc(from, q) && p.Width == q.Width && p.Height == q.Height) tagTexture(to, t); g_orig.CopySubresourceRegion(c, to, ds, x, y, z, from, ss, b); }
static void STDMETHODCALLTYPE hkClearState(Ctx* c) { memset(stateOf(c).mark, 0, sizeof State{}.mark); g_orig.ClearState(c); }
static HRESULT STDMETHODCALLTYPE hkFinishCommandList(Ctx* c, BOOL keep, ID3D11CommandList** l) { State& s = stateOf(c); if (!keep) memset(s.mark, 0, sizeof s.mark); if (s.moving) for (auto& m : *s.moving) m.second.id = 0; return g_orig.FinishCommandList(c, keep, l); }

template <class F> static void swap(void** table, int i, F& original, void* mine) {
    if (table[i] == mine) return;
    DWORD old; if (!VirtualProtect(&table[i], sizeof(void*), PAGE_READWRITE, &old)) return;
    original = (F)table[i]; InterlockedExchangePointer(&table[i], mine); VirtualProtect(&table[i], sizeof(void*), old, &old);
}
// Windows changes a context's list of functions whenever it likes, and would take the mod's out again. So the game gets something that
// stands in front of the real context: it has a list of its own, which passes everything on to whatever the real one has at that moment,
// and what the mod wants to see goes through the mod first.
struct Front { void** list; Ctx* real; };
static constexpr int kFunctions = 200;  // more than the newest kind of context has
static std::mutex g_frontLock; static std::map<Ctx*, Front*> g_fronts;
static HRESULT STDMETHODCALLTYPE hkQuery(Ctx* c, REFIID id, void** out) { HRESULT hr = c->QueryInterface(id, out); if (SUCCEEDED(hr) && out && *out == c) { std::lock_guard<std::mutex> l(g_frontLock); if (auto it = g_fronts.find(c); it != g_fronts.end()) *out = it->second; } return hr; }
static void** frontList() {
    static void** list = [] {
        Originals& o = g_orig;
        o.PSSetShaderResources = [](Ctx* c, UINT a, UINT b, ID3D11ShaderResourceView* const* v) { c->PSSetShaderResources(a, b, v); }; o.DrawIndexed = [](Ctx* c, UINT a, UINT b, INT d) { c->DrawIndexed(a, b, d); };
        o.Map = [](Ctx* c, ID3D11Resource* r, UINT a, D3D11_MAP b, UINT d, D3D11_MAPPED_SUBRESOURCE* m) { return c->Map(r, a, b, d, m); }; o.Unmap = [](Ctx* c, ID3D11Resource* r, UINT a) { c->Unmap(r, a); };
        o.DrawIndexedInstanced = [](Ctx* c, UINT a, UINT b, UINT d, INT e, UINT f) { c->DrawIndexedInstanced(a, b, d, e, f); }; o.CopyResource = [](Ctx* c, ID3D11Resource* a, ID3D11Resource* b) { c->CopyResource(a, b); };
        o.CopySubresourceRegion = [](Ctx* c, ID3D11Resource* t, UINT a, UINT x, UINT y, UINT z, ID3D11Resource* f, UINT b, const D3D11_BOX* k) { c->CopySubresourceRegion(t, a, x, y, z, f, b, k); };
        o.UpdateSubresource = [](Ctx* c, ID3D11Resource* r, UINT a, const D3D11_BOX* k, const void* p, UINT b, UINT d) { c->UpdateSubresource(r, a, k, p, b, d); }; o.ClearState = [](Ctx* c) { c->ClearState(); }; o.FinishCommandList = [](Ctx* c, BOOL a, ID3D11CommandList** l) { return c->FinishCommandList(a, l); };
        const std::map<int, void*> mine = {{0, (void*)hkQuery}, {8, (void*)hkPSSetShaderResources}, {12, (void*)hkDrawIndexed}, {14, (void*)hkMap}, {15, (void*)hkUnmap}, {20, (void*)hkDrawIndexedInstanced}, {46, (void*)hkCopySubresourceRegion}, {47, (void*)hkCopyResource}, {48, (void*)hkUpdateSubresource}, {110, (void*)hkClearState}, {114, (void*)hkFinishCommandList}};
        const size_t bytes = kFunctions * 24; uint8_t* code = (uint8_t*)VirtualAlloc(nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); if (!code) return (void**)nullptr;
        void** l = new void*[kFunctions];
        for (int i = 0; i < kFunctions; i++, code += 24) {
            uint8_t* q = code; l[i] = q; auto put = [&](std::initializer_list<uint8_t> b) { for (uint8_t x : b) *q++ = x; }; put({0x48, 0x8B, 0x49, 0x08});  // mov rcx, [rcx+8]: the real one
            if (auto m = mine.find(i); m != mine.end()) { put({0x48, 0xB8}); memcpy(q, &m->second, 8); q += 8; put({0xFF, 0xE0}); }  // mov rax, mine; jmp rax
            else { const uint32_t at = uint32_t(i) * 8; put({0x48, 0x8B, 0x01, 0xFF, 0xA0}); memcpy(q, &at, 4); }                  // mov rax, [rcx]; jmp [rax+at]
        }
        DWORD old; if (!VirtualProtect(l[0], bytes, PAGE_EXECUTE_READ, &old)) return (void**)nullptr;
        FlushInstructionCache(GetCurrentProcess(), l[0], bytes); return l;
    }();
    return list;
}
static bool standInFront(Ctx*& c) {
    void** list = c ? frontList() : nullptr; if (!list) return false;
    std::lock_guard<std::mutex> l(g_frontLock); Front*& f = g_fronts[c]; if (!f) f = new Front{list, c}; c = (Ctx*)f; return true;
}
static HRESULT STDMETHODCALLTYPE hkCreateDeferred(ID3D11Device* d, UINT f, Ctx** c) { HRESULT hr = g_createDeferred(d, f, c); if (SUCCEEDED(hr) && c && *c) standInFront(*c); return hr; }

void hookDevice(ID3D11Device* dev, ID3D11DeviceContext** context) {
    static std::mutex m; std::lock_guard<std::mutex> l(m); static bool done = false; if (!dev || !context || !*context) return;  // only another program that looks around asks for no context
    if (done) { standInFront(*context); return; }
    done = true; loadKnown(); void** t = *(void***)dev;
    swap(t, 5, g_createTexture, (void*)hkCreateTexture2D); swap(t, 7, g_createSrv, (void*)hkCreateSrv); if (g_care < crash::NO_BENDING) { makeShaders(dev); swap(t, 12, g_createVertexShader, (void*)hkCreateVertexShader); swap(t, 15, g_createPixelShader, (void*)hkCreatePixelShader); } swap(t, 27, g_createDeferred, (void*)hkCreateDeferred);
    logLine(standInFront(*context) ? "drawing hooks are in place" : "the game's drawing can't be followed");
}

// --- Once per frame ----------------------------------------------------------------------------------------------------------
void beforeOverlay(ID3D11Device* dev, ID3D11DeviceContext*) {
    t_ours = true; g_frame++;
    g_time = float(std::fmod(seconds(), 3600));
    int left = 3; bool bends = false;  // new looks are made a few at a time, so the game doesn't stutter
    auto make = [&](const std::string& id, int material, int piece) -> const Shown* {
        const std::string key = id + "|" + std::to_string(material) + "|" + std::to_string(piece); auto it = g_made.find(key); if (it != g_made.end()) return it->second.get();
        const sm::ItemDef* d = g_game.def(id); if (!d || left-- <= 0) return nullptr;
        auto w = std::make_unique<Shown>(); w->def = id; w->material = material; w->piece = piece; w->made = models::materialsOf(d->extras, material); w->skin = skinFor(dev, *d, material); w->shape = shapeFor(dev, id, piece); return (g_made[key] = std::move(w)).get();
    };
    if (g_armorSeen) {
        auto show = [&](int number, const std::string& id, int material, int piece) {
            if (!g_want[number]) return;
            const Shown* have = g_show[number]; if (have && have->def == id && have->material == material) { bends = bends || (have->shape && have->shape->bent); return; }
            if (const Shown* w = make(id, material, piece)) g_show[number] = w;
        };
        for (auto& s : g_game.shown()) if (const sm::ItemDef* d = g_game.def(s.second->def)) show(s.first, d->id, s.second->material, d->slot < sm::WEAPON ? models::LOOSE : models::HAND);
        for (auto& c : g_game.looks) if (g_want[c.second]) if (const sm::ItemDef* d = g_game.def(c.first.first)) show(c.second, d->id, c.first.second, d->slot < sm::WEAPON ? models::LOOSE : models::HAND);
        { std::lock_guard<std::mutex> l(g_newLock); for (auto& n : g_new) g_looks[n.first] = n.second; g_new.clear(); }
        for (auto& l : g_looks) show(l.first, l.second.def, l.second.material, l.second.piece);
    }
    for (int p = 0; p < models::PIECES; p++) {
        const Shown* w = nullptr; const int slot = models::kPieceSlot[p], i = g_game.enabled && slot < sm::WEAPON ? g_game.equipped[slot] : -1;
        if (i >= 0) { const auto& o = g_game.bag[size_t(i)]; w = make(o.def, o.material, p); bends = bends || (w && w->shape && w->shape->bent); }
        g_worn[p] = w;
    }
    if (!g_bodies.empty()) { loadLimbs(dev); bends = bends || (g_bodyFrame && g_frame - g_bodyFrame < 120); }
    bends = bends || g_tagged;
    if (!bends || g_care >= crash::NO_BENDING) g_watching = 0; else { if (!g_watching) g_watching = ++g_watches; std::lock_guard<std::mutex> l(g_poseLock); g_poses.forget(g_frame - 2); }
    t_ours = false;
}
}  // namespace scene
