// Drawing hooks: shows the equipped gear on the character, hides what isn't equipped, and works out which tool is in use.
//
// Forge adds armor models to the game whose textures start with a marker. When the game draws one of them, the mod puts
// the equipped item's texture and shape in its place, or skips the draw. Tools are recognised by the menu pictures on screen.
#include "ingame.h"
#include <array>
#include <map>
#include <set>
#include <unordered_map>
#include "stb_image.h"

namespace scene {
// --- A small lock-free table from Direct3D objects to what they are ----------------------------------------------------
// 1..PIECES: an armor texture. kPicture + n: known menu picture n.
static constexpr uint32_t kPicture = 256; static constexpr size_t kTable = 1 << 15;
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

// --- Menu pictures -------------------------------------------------------------------------------------------------------
static std::map<uint64_t, uint32_t> g_known; static std::vector<std::string> g_pictures;  // filled before any hook runs
static std::vector<std::atomic<uint32_t>> g_pictureFrame; static std::atomic<uint32_t> g_frame{1000};
static std::array<std::set<std::string>, sm::SLOT_COUNT + 1> g_taught;  // [SLOT_COUNT]: no tool
static std::vector<int> g_pictureMaterial;  // per picture: the material it stands for, or -1
static std::atomic<int> g_tool{-1}, g_aimed{-1}, g_ground{-1}, g_chosen{-1}; static std::atomic<bool> g_armorSeen, g_srgb; static int g_seen;

static void readTaught() {
    std::istringstream in(sm::readFile(g_dir / L"tools.txt")); std::string line;
    while (std::getline(in, line)) { std::istringstream s(line); int k; std::string n; if (s >> k && k >= 0 && k <= sm::SLOT_COUNT && std::getline(s >> std::ws, n)) g_taught[size_t(k)].insert(n); }
}
sm::Eye eye;
void loadKnown() {
    sm::applyMaterials(sm::readFile(g_dir / L"materials.txt")); eye.fromText(sm::readFile(g_dir / L"eye.txt"));
    std::istringstream in(sm::readFile(g_dir / L"pictures.txt")); std::string line; std::map<std::string, uint32_t> ids;
    while (std::getline(in, line)) { std::istringstream s(line); uint64_t f; std::string n; if (!(s >> std::hex >> f >> n)) continue; auto it = ids.find(n); if (it == ids.end()) { it = ids.emplace(n, uint32_t(g_pictures.size())).first; g_pictures.push_back(n); } g_known[f] = kPicture + it->second; }
    for (auto& n : g_pictures) g_pictureMaterial.push_back(n.compare(0, 9, "material:") ? -1 : sm::findMaterial(n.substr(9)));
    g_pictureFrame = std::vector<std::atomic<uint32_t>>(g_pictures.size()); readTaught();
    logLine("%zu menu pictures known, %d of them materials. %d materials, %zu biomes", g_pictures.size(), int(g_pictures.size()) - int(std::count(g_pictureMaterial.begin(), g_pictureMaterial.end(), -1)), sm::materialCount(), sm::gBiomes.size());
}
int knownPictures() { return int(g_pictures.size()); }
int seenPictures() { return g_seen; }
bool armorSeen() { return g_armorSeen; }
int activeTool() { return g_tool; }
int aimedAt() { return g_aimed; }
int ground() { return g_ground; }
int chosen() { return g_chosen; }
int teachProgress(int slot) { return int(g_taught[size_t(slot < 0 ? sm::SLOT_COUNT : slot)].size()); }

static std::set<std::string> onScreen() { std::set<std::string> s; uint32_t f = g_frame; for (size_t i = 0; i < g_pictures.size(); i++) if (g_pictureMaterial[i] < 0 && f - g_pictureFrame[i] < 6) s.insert(g_pictures[i]); return s; }
void teach(int slot) {
    g_taught[size_t(slot < 0 ? sm::SLOT_COUNT : slot)] = onScreen(); std::ostringstream o;
    for (size_t k = 0; k < g_taught.size(); k++) for (auto& n : g_taught[k]) o << k << ' ' << n << "\n";
    sm::writeFile(g_dir / L"tools.txt", o.str());
}
static int toolByName(const std::string& n) {
    static const struct { const char* part; int slot; } names[] = {{"brickbybrick", sm::BUILD}, {"buildtool", sm::BUILD}, {"copytool", sm::COPY}, {"icon_copy", sm::COPY}, {"spawner", sm::DISCOVER}, {"discovery", sm::DISCOVER}, {"landscape", sm::LANDSCAPE}, {"flatten", sm::LANDSCAPE}, {"brush", sm::PAINT}, {"painttool", sm::PAINT}, {"icon_paint", sm::PAINT}};
    for (auto& k : names) if (n.find(k.part) != n.npos) return k.slot;
    return -1;
}
// One material picture on screen is the material in use. More than one is the menu it is picked from.
static void detectChosen() { int one = -1, n = 0; uint32_t f = g_frame; for (size_t i = 0; i < g_pictures.size(); i++) if (g_pictureMaterial[i] >= 0 && f - g_pictureFrame[i] < 6 && g_pictureMaterial[i] != one) { one = g_pictureMaterial[i]; n++; } if (n < 2) g_chosen = one; }
static int detectTool() {
    std::set<std::string> now = onScreen(); g_seen = int(now.size());
    bool any = false; for (int s = sm::BUILD; s < sm::SLOT_COUNT; s++) any = any || !g_taught[size_t(s)].empty();
    if (any) {  // the taught screen that looks most like this one
        double best = 0; int who = -1;
        for (int s = sm::BUILD; s <= sm::SLOT_COUNT; s++) {
            auto& t = g_taught[size_t(s)]; if (t.empty() && s != sm::SLOT_COUNT) continue;
            size_t both = 0; for (auto& n : t) both += now.count(n); size_t all = t.size() + now.size() - both; double like = all ? double(both) / double(all) : 1;
            if (like > best) { best = like; who = s; }
        }
        return best >= .6 && who < sm::SLOT_COUNT ? who : -1;
    }
    std::set<int> tools; for (auto& n : now) { int t = toolByName(n); if (t >= 0) tools.insert(t); }
    return tools.size() == 1 ? *tools.begin() : -1;  // several at once is the tool wheel
}

// --- The gear being shown -------------------------------------------------------------------------------------------------
struct Shape { ID3D11Buffer *vb[2] = {}, *ib = nullptr; UINT stride[2] = {}, count = 0; bool tried = false; };
struct Shown { ID3D11ShaderResourceView* skin = nullptr; const Shape* shape = nullptr; bool visible = false; };
static std::array<std::atomic<const Shown*>, models::PIECES> g_shown;
static std::map<std::string, Shape> g_shapes; static std::map<std::string, std::array<ID3D11ShaderResourceView*, models::kFrames>> g_skins;

static const Shape* shapeFor(ID3D11Device* dev, const std::string& id, int piece) {
    Shape& s = g_shapes[id + "." + models::kPieceIds[piece]]; if (s.tried) return s.ib ? &s : nullptr;
    s.tried = true; models::Mesh m; std::string file = id + "." + models::kPieceIds[piece] + ".mesh"; for (char& c : file) if (c == ':') c = '_'; if (!models::fromFile(sm::readFile(g_dir / L"models" / file), m)) return nullptr;
    for (int i = 0; i < 2; i++) if (!m.data[i].empty()) { D3D11_BUFFER_DESC d{UINT(m.data[i].size()), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0}; D3D11_SUBRESOURCE_DATA r{m.data[i].data(), 0, 0}; dev->CreateBuffer(&d, &r, &s.vb[i]); s.stride[i] = m.stride[i]; }
    D3D11_BUFFER_DESC d{UINT(m.idx.size() * 2), D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER, 0, 0, 0}; D3D11_SUBRESOURCE_DATA r{m.idx.data(), 0, 0}; dev->CreateBuffer(&d, &r, &s.ib); s.count = UINT(m.idx.size());
    return s.ib && s.vb[0] ? &s : nullptr;
}
static ID3D11ShaderResourceView* skinFor(ID3D11Device* dev, const sm::ItemDef& d, int material, int frame) {
    const sm::Material& made = sm::gMaterials[size_t(material)]; if (!models::animated(made)) frame = 0;
    auto& v = g_skins[d.id + "|" + std::to_string(material)][size_t(frame)]; if (v) return v;
    static std::map<std::string, tex::Image> bases; auto it = bases.find(d.id);
    if (it == bases.end()) {
        it = bases.emplace(d.id, tex::Image()).first; std::string png = d.custom ? sm::readFile(g_dir / L"items" / (d.id.substr(7) + ".png")) : ""; int w, h, n;
        if (uint8_t* p = png.empty() ? nullptr : stbi_load_from_memory((const uint8_t*)png.data(), int(png.size()), &w, &h, &n, 4)) { it->second.w = w; it->second.h = h; it->second.px.assign(p, p + size_t(w) * h * 4); stbi_image_free(p); }
    }
    tex::Image im = models::skin(it->second.w ? &it->second : nullptr, made, d.custom ? d.materialTint : 1, frame); std::vector<tex::Image> mips{im}; while (mips.back().w > 1) mips.push_back(tex::half(mips.back()));
    std::vector<D3D11_SUBRESOURCE_DATA> r; for (auto& m : mips) r.push_back({m.px.data(), UINT(m.w * 4), 0});
    D3D11_TEXTURE2D_DESC t{UINT(im.w), UINT(im.h), UINT(mips.size()), 1, g_srgb ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0}, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0};
    ID3D11Texture2D* x = nullptr; if (SUCCEEDED(dev->CreateTexture2D(&t, r.data(), &x))) { dev->CreateShaderResourceView(x, nullptr, &v); x->Release(); }
    return v;
}

// --- The hooks --------------------------------------------------------------------------------------------------------------
typedef ID3D11DeviceContext Ctx;
typedef HRESULT(STDMETHODCALLTYPE* CreateTexture2DFn)(ID3D11Device*, const D3D11_TEXTURE2D_DESC*, const D3D11_SUBRESOURCE_DATA*, ID3D11Texture2D**);
typedef HRESULT(STDMETHODCALLTYPE* CreateSrvFn)(ID3D11Device*, ID3D11Resource*, const D3D11_SHADER_RESOURCE_VIEW_DESC*, ID3D11ShaderResourceView**);
typedef HRESULT(STDMETHODCALLTYPE* CreateDeferredFn)(ID3D11Device*, UINT, Ctx**);
struct Originals {  // one set per kind of context: the immediate and the deferred one can use different functions
    void(STDMETHODCALLTYPE* PSSetShaderResources)(Ctx*, UINT, UINT, ID3D11ShaderResourceView* const*); void(STDMETHODCALLTYPE* DrawIndexed)(Ctx*, UINT, UINT, INT);
    HRESULT(STDMETHODCALLTYPE* Map)(Ctx*, ID3D11Resource*, UINT, D3D11_MAP, UINT, D3D11_MAPPED_SUBRESOURCE*); void(STDMETHODCALLTYPE* Unmap)(Ctx*, ID3D11Resource*, UINT);
    void(STDMETHODCALLTYPE* DrawIndexedInstanced)(Ctx*, UINT, UINT, UINT, INT, UINT); void(STDMETHODCALLTYPE* CopySubresourceRegion)(Ctx*, ID3D11Resource*, UINT, UINT, UINT, UINT, ID3D11Resource*, UINT, const D3D11_BOX*);
    void(STDMETHODCALLTYPE* CopyResource)(Ctx*, ID3D11Resource*, ID3D11Resource*); void(STDMETHODCALLTYPE* UpdateSubresource)(Ctx*, ID3D11Resource*, UINT, const D3D11_BOX*, const void*, UINT, UINT);
    void(STDMETHODCALLTYPE* ClearState)(Ctx*); HRESULT(STDMETHODCALLTYPE* FinishCommandList)(Ctx*, BOOL, ID3D11CommandList**);
};
static Originals g_orig[2]; static void** g_table[2];
static CreateTexture2DFn g_createTexture; static CreateSrvFn g_createSrv; static CreateDeferredFn g_createDeferred;

// Which armor texture each context has bound, one bit per shader slot.
struct State { std::atomic<Ctx*> ctx; uint8_t piece[8]; };
static State g_states[64];
static State& stateOf(Ctx* c) { for (State& s : g_states) { Ctx* x = s.ctx.load(std::memory_order_acquire); if (x == c) return s; if (!x) { Ctx* none = nullptr; if (s.ctx.compare_exchange_strong(none, c) || none == c) return s; } } static State spare; return spare; }
static int pieceOf(const State& s) { uint64_t v; memcpy(&v, s.piece, 8); if (!v) return -1; for (uint8_t p : s.piece) if (p) return p - 1; return -1; }
static thread_local bool t_ours;  // set while the mod itself draws

// Views made before their texture was filled get their tag once the picture arrives.
static std::mutex g_viewLock; static std::unordered_map<void*, std::vector<void*>> g_viewsOf; static std::unordered_map<void*, void*> g_textureOf;
static void tagTexture(void* r, uint32_t t) { setTag(r, t); std::lock_guard<std::mutex> l(g_viewLock); auto it = g_viewsOf.find(r); if (it != g_viewsOf.end()) for (void* v : it->second) if (g_textureOf[v] == r) setTag(v, t); }

static void look(ID3D11Resource* r, const D3D11_TEXTURE2D_DESC& d, UINT mip, const uint8_t* p, bool readable64) {
    int piece = models::findMark(p); uint32_t t = 0; UINT w = std::max(1u, d.Width >> mip), h = std::max(1u, d.Height >> mip);
    if (piece >= 0) t = uint32_t(piece + 1);
    else if (readable64 && !g_known.empty()) { auto it = g_known.find(models::fingerprint(w, h, p)); if (it != g_known.end()) t = it->second; }
    if (t) { tagTexture(r, t); if (piece >= 0 && !g_armorSeen.exchange(true)) logLine("armor models are loaded by the game"); }
}
static bool interesting(const D3D11_TEXTURE2D_DESC& d) { return d.Format >= DXGI_FORMAT_BC1_TYPELESS && d.Format <= DXGI_FORMAT_BC3_UNORM_SRGB; }
static size_t firstRow(const D3D11_TEXTURE2D_DESC& d, UINT mip) { return size_t(std::max(1u, (std::max(1u, d.Width >> mip) + 3) / 4)) * (d.Format <= DXGI_FORMAT_BC1_UNORM_SRGB ? 8 : 16); }

static HRESULT STDMETHODCALLTYPE hkCreateTexture2D(ID3D11Device* dev, const D3D11_TEXTURE2D_DESC* d, const D3D11_SUBRESOURCE_DATA* data, ID3D11Texture2D** out) {
    HRESULT hr = g_createTexture(dev, d, data, out); if (FAILED(hr) || !out || !*out || !d) return hr;
    setTag(*out, 0); if (interesting(*d)) { std::lock_guard<std::mutex> l(g_viewLock); g_viewsOf.erase(*out); }
    if (data && data->pSysMem && interesting(*d)) look(*out, *d, 0, (const uint8_t*)data->pSysMem, firstRow(*d, 0) >= 64);
    return hr;
}
static HRESULT STDMETHODCALLTYPE hkCreateSrv(ID3D11Device* dev, ID3D11Resource* r, const D3D11_SHADER_RESOURCE_VIEW_DESC* d, ID3D11ShaderResourceView** out) {
    HRESULT hr = g_createSrv(dev, r, d, out); if (FAILED(hr) || !out || !*out) return hr;
    uint32_t t = tagOf(r); setTag(*out, t); D3D11_SHADER_RESOURCE_VIEW_DESC v; (*out)->GetDesc(&v);
    if (v.ViewDimension != D3D11_SRV_DIMENSION_TEXTURE2D || v.Format < DXGI_FORMAT_BC1_TYPELESS || v.Format > DXGI_FORMAT_BC3_UNORM_SRGB) return hr;
    if (t && t < kPicture) g_srgb = v.Format == DXGI_FORMAT_BC1_UNORM_SRGB || v.Format == DXGI_FORMAT_BC3_UNORM_SRGB;
    std::lock_guard<std::mutex> l(g_viewLock); g_textureOf[*out] = r; if (!t) g_viewsOf[r].push_back(*out);
    return hr;
}

template <int K> static void STDMETHODCALLTYPE hkPSSetShaderResources(Ctx* c, UINT start, UINT n, ID3D11ShaderResourceView* const* views) {
    if (t_ours || !views || start >= 8) return g_orig[K].PSSetShaderResources(c, start, n, views);
    ID3D11ShaderResourceView* copy[8]; bool changed = false; State& s = stateOf(c);
    for (UINT i = 0; i < n && start + i < 8; i++) {
        uint32_t t = tagOf(views[i]); s.piece[start + i] = t && t < kPicture ? uint8_t(t) : 0;
        if (t >= kPicture) g_pictureFrame[t - kPicture].store(g_frame, std::memory_order_relaxed);
        else if (t) { const Shown* w = g_shown[t - 1]; if (w && w->visible && w->skin && n <= 8) { if (!changed) memcpy(copy, views, n * sizeof *views); changed = true; copy[i] = w->skin; } }
    }
    g_orig[K].PSSetShaderResources(c, start, n, changed ? copy : views);
}

// The shadow and depth passes draw the same buffers without a texture, so remember which buffers belong to armor.
struct Seen { std::atomic<ID3D11Buffer*> vb; std::atomic<uint32_t> start, frame; std::atomic<int> piece; }; static Seen g_seenBuffers[32]; static std::atomic<int> g_seenCount;
static bool fresh(const Seen& s) { return g_frame - s.frame < 300; }
static void remember(ID3D11Buffer* vb, UINT start, int piece) {
    Seen* spot = nullptr; for (Seen& s : g_seenBuffers) { if (s.vb == vb && s.start == start) { s.piece = piece; s.frame = g_frame.load(); return; } if (!spot && !fresh(s)) spot = &s; }
    if (spot) { spot->piece = piece; spot->start = start; spot->frame = g_frame.load(); spot->vb = vb; g_seenCount = 1; }
}
// Returns true if the draw was handled here.
template <int K> static bool drawPiece(Ctx* c, UINT start, UINT instances, UINT firstInstance) {
    if (t_ours) return false;
    int piece = pieceOf(stateOf(c)); if (piece < 0 && !g_seenCount) return false;
    ID3D11Buffer* vb[2] = {}; UINT stride[2], offset[2]; c->IAGetVertexBuffers(0, 2, vb, stride, offset); auto done = [&](bool r) { for (auto* b : vb) if (b) b->Release(); return r; };
    if (!vb[0]) return done(false);
    if (piece >= 0) remember(vb[0], start, piece);
    else { for (Seen& s : g_seenBuffers) if (s.vb == vb[0] && s.start == start && fresh(s)) { piece = s.piece; break; } if (piece < 0) return done(false); }
    const Shown* w = g_shown[piece]; if (!w || !w->visible) return done(true);
    const Shape* m = w->shape; if (!m || stride[0] != m->stride[0] || (vb[1] && m->vb[1] && stride[1] != m->stride[1] && stride[1] != 0)) return done(false);
    ID3D11Buffer* ib; DXGI_FORMAT f; UINT io; c->IAGetIndexBuffer(&ib, &f, &io);
    ID3D11Buffer* mine[2] = {m->vb[0], m->vb[1] ? m->vb[1] : vb[1]}; UINT zero[2] = {0, m->vb[1] ? 0 : offset[1]}, st[2] = {m->stride[0], m->vb[1] ? m->stride[1] : stride[1]}; UINT n = vb[1] ? 2 : 1;
    c->IASetVertexBuffers(0, n, mine, st, zero); c->IASetIndexBuffer(m->ib, DXGI_FORMAT_R16_UINT, 0);
    if (instances) g_orig[K].DrawIndexedInstanced(c, m->count, instances, 0, 0, firstInstance); else g_orig[K].DrawIndexed(c, m->count, 0, 0);
    c->IASetVertexBuffers(0, n, vb, stride, offset); c->IASetIndexBuffer(ib, f, io); if (ib) ib->Release();
    return done(true);
}
template <int K> static void STDMETHODCALLTYPE hkDrawIndexed(Ctx* c, UINT n, UINT start, INT base) { if (!drawPiece<K>(c, start, 0, 0)) g_orig[K].DrawIndexed(c, n, start, base); }
template <int K> static void STDMETHODCALLTYPE hkDrawIndexedInstanced(Ctx* c, UINT n, UINT inst, UINT start, INT base, UINT first) { if (!inst || !drawPiece<K>(c, start, inst, first)) g_orig[K].DrawIndexedInstanced(c, n, inst, start, base, first); }

// Textures can also be filled after they are created.
static bool textureDesc(ID3D11Resource* r, D3D11_TEXTURE2D_DESC& d) { D3D11_RESOURCE_DIMENSION k; r->GetType(&k); if (k != D3D11_RESOURCE_DIMENSION_TEXTURE2D) return false; ((ID3D11Texture2D*)r)->GetDesc(&d); return interesting(d); }
struct Mapped { ID3D11Resource* r; const uint8_t* p; D3D11_TEXTURE2D_DESC d; UINT mip; }; static thread_local Mapped t_mapped[4];
template <int K> static HRESULT STDMETHODCALLTYPE hkMap(Ctx* c, ID3D11Resource* r, UINT sub, D3D11_MAP type, UINT flags, D3D11_MAPPED_SUBRESOURCE* m) {
    HRESULT hr = g_orig[K].Map(c, r, sub, type, flags, m); D3D11_TEXTURE2D_DESC d;
    if (SUCCEEDED(hr) && r && m && m->pData && type != D3D11_MAP_READ && !t_ours && textureDesc(r, d) && sub < std::max(1u, d.MipLevels)) for (auto& x : t_mapped) if (!x.r) { x = {r, (const uint8_t*)m->pData, d, sub}; break; }
    return hr;
}
template <int K> static void STDMETHODCALLTYPE hkUnmap(Ctx* c, ID3D11Resource* r, UINT sub) { for (auto& x : t_mapped) if (x.r && x.r == r && x.mip == sub) { if (firstRow(x.d, sub) >= 16) look(r, x.d, sub, x.p, firstRow(x.d, sub) >= 64); x.r = nullptr; } g_orig[K].Unmap(c, r, sub); }
template <int K> static void STDMETHODCALLTYPE hkUpdateSubresource(Ctx* c, ID3D11Resource* r, UINT sub, const D3D11_BOX* box, const void* p, UINT row, UINT depth) {
    D3D11_TEXTURE2D_DESC d; if (r && p && !t_ours && (!box || (!box->left && !box->top)) && textureDesc(r, d) && sub < std::max(1u, d.MipLevels) && firstRow(d, sub) >= 16 && (!box || (box->right - box->left) >= std::min(32u, d.Width >> sub))) look(r, d, sub, (const uint8_t*)p, firstRow(d, sub) >= 64);
    g_orig[K].UpdateSubresource(c, r, sub, box, p, row, depth);
}
template <int K> static void STDMETHODCALLTYPE hkCopyResource(Ctx* c, ID3D11Resource* to, ID3D11Resource* from) { if (uint32_t t = tagOf(from)) tagTexture(to, t); g_orig[K].CopyResource(c, to, from); }
template <int K> static void STDMETHODCALLTYPE hkCopySubresourceRegion(Ctx* c, ID3D11Resource* to, UINT ds, UINT x, UINT y, UINT z, ID3D11Resource* from, UINT ss, const D3D11_BOX* b) { if (!x && !y && !b) if (uint32_t t = tagOf(from)) tagTexture(to, t); g_orig[K].CopySubresourceRegion(c, to, ds, x, y, z, from, ss, b); }
template <int K> static void STDMETHODCALLTYPE hkClearState(Ctx* c) { memset(stateOf(c).piece, 0, 8); g_orig[K].ClearState(c); }
template <int K> static HRESULT STDMETHODCALLTYPE hkFinishCommandList(Ctx* c, BOOL keep, ID3D11CommandList** l) { if (!keep) memset(stateOf(c).piece, 0, 8); return g_orig[K].FinishCommandList(c, keep, l); }

template <class F> static void swap(void** table, int i, F& original, void* mine) {
    if (table[i] == mine) return;
    DWORD old; if (!VirtualProtect(&table[i], sizeof(void*), PAGE_READWRITE, &old)) return;
    original = (F)table[i]; InterlockedExchangePointer(&table[i], mine); VirtualProtect(&table[i], sizeof(void*), old, &old);
}
template <int K> static void hookContext(Ctx* c) {
    void** t = *(void***)c; if (t == g_table[0] || t == g_table[1]) return;
    Originals& o = g_orig[K]; g_table[K] = t;
    swap(t, 8, o.PSSetShaderResources, (void*)hkPSSetShaderResources<K>); swap(t, 12, o.DrawIndexed, (void*)hkDrawIndexed<K>); swap(t, 14, o.Map, (void*)hkMap<K>); swap(t, 15, o.Unmap, (void*)hkUnmap<K>);
    swap(t, 20, o.DrawIndexedInstanced, (void*)hkDrawIndexedInstanced<K>); swap(t, 46, o.CopySubresourceRegion, (void*)hkCopySubresourceRegion<K>); swap(t, 47, o.CopyResource, (void*)hkCopyResource<K>);
    swap(t, 48, o.UpdateSubresource, (void*)hkUpdateSubresource<K>); swap(t, 110, o.ClearState, (void*)hkClearState<K>); swap(t, 114, o.FinishCommandList, (void*)hkFinishCommandList<K>);
}
static HRESULT STDMETHODCALLTYPE hkCreateDeferred(ID3D11Device* d, UINT f, Ctx** c) { HRESULT hr = g_createDeferred(d, f, c); if (SUCCEEDED(hr) && c && *c && !g_table[1]) hookContext<1>(*c); return hr; }

void hookDevice(ID3D11Device* dev, ID3D11DeviceContext* context) {
    static std::mutex m; std::lock_guard<std::mutex> l(m); static bool done = false; if (done || !dev) return;
    done = true; loadKnown(); void** t = *(void***)dev;
    swap(t, 5, g_createTexture, (void*)hkCreateTexture2D); swap(t, 7, g_createSrv, (void*)hkCreateSrv); swap(t, 27, g_createDeferred, (void*)hkCreateDeferred);
    Ctx* c = context; if (c) c->AddRef(); else dev->GetImmediateContext(&c);
    hookContext<0>(c); c->Release();
    logLine("drawing hooks are in place");
}

// --- Once per frame ----------------------------------------------------------------------------------------------------------
// What color most of a square of the picture has. Studs, edges and shadows are outvoted.
static constexpr UINT N = 40; static float g_aimedColor[3]; static std::atomic<bool> g_hasColor;
const float* aimedColor() { return g_hasColor ? g_aimedColor : nullptr; }
static bool mainColor(const D3D11_MAPPED_SUBRESOURCE& m, int order, UINT from, float* out) {
    float px[400][3]; int n = 0, bins[512] = {}; auto bin = [](const float* c) { return int(c[0] * 7.99f) * 64 + int(c[1] * 7.99f) * 8 + int(c[2] * 7.99f); };
    for (UINT y = 0; y < N; y += 2) for (UINT x = 0; x < N; x += 2) {
        const uint8_t* p = (const uint8_t*)m.pData + y * m.RowPitch + (from + x) * 4; float* c = px[n++];
        if (order == 1) { uint32_t v; memcpy(&v, p, 4); c[0] = float(v & 1023) / 1023; c[1] = float(v >> 10 & 1023) / 1023; c[2] = float(v >> 20 & 1023) / 1023; } else { c[0] = p[order] / 255.f; c[1] = p[1] / 255.f; c[2] = p[2 - order] / 255.f; }
        int dx = int(x) - int(N / 2), dy = int(y) - int(N / 2); bins[bin(c)] += dx * dx + dy * dy < 144 ? 3 : 1;
    }
    int best = int(std::max_element(bins, bins + 512) - bins); float sum[4] = {}, mid[3] = {}; int k = 0;
    for (int i = 0; i < n; i++) if (bin(px[i]) == best) { for (int a = 0; a < 3; a++) mid[a] += px[i][a]; k++; }
    for (float& a : mid) a /= float(k);
    for (int i = 0; i < n; i++) if (std::fabs(px[i][0] - mid[0]) + std::fabs(px[i][1] - mid[1]) + std::fabs(px[i][2] - mid[2]) < .15f) { for (int a = 0; a < 3; a++) sum[a] += px[i][a]; sum[3]++; }
    for (int a = 0; a < 3; a++) out[a] = sum[a] / sum[3];
    return true;
}

// Without a picture of the chosen material on screen, the mod looks at what the tool left behind.
struct Use { double at = -1; int tool = -1, charged = -1, before = -1, bricks = 0; }; static Use g_use; static int g_usual[sm::SLOT_COUNT]; static double g_forget[sm::SLOT_COUNT]; static bool g_usualReady;
std::atomic<double> lastEnemyHit{-9}; static double g_struck = -1;
static void readyUsual() { if (!g_usualReady) { g_usualReady = true; for (int& u : g_usual) u = -1; } }
int usual(int tool) { readyUsual(); if (g_forget[tool] > 0 && seconds() > g_forget[tool]) { g_forget[tool] = 0; g_usual[tool] = -1; } return g_usual[tool]; }
void used(int tool, int charged, int bricks) { readyUsual(); if (bricks < 0) { if (!g_forget[tool]) g_forget[tool] = seconds() + 3; return; } g_forget[tool] = 0; if (g_use.at < 0) g_use = {seconds(), tool, charged, g_aimed, bricks}; }
void struck() { if (g_struck < 0) g_struck = seconds(); }
static void settle() {
    double now = seconds();
    if (g_use.at >= 0 && now > g_use.at + .3) {
        Use u = g_use; g_use.at = -1; int is = g_aimed;
        if (g_tool == u.tool && is >= 0) { if (is != u.charged && is != u.before) { g_game.correct(u.charged, is, u.bricks); g_usual[u.tool] = is; } else if (is == u.charged && is != u.before) g_usual[u.tool] = is; }
    }
    if (g_struck >= 0 && now > g_struck + .45) { if (lastEnemyHit < g_struck && g_tool < 0) g_game.chip(g_ground, rand() % 100, rand()); g_struck = -1; }
}

static void sampleAim(ID3D11Device* dev, ID3D11DeviceContext* ctx, ID3D11Texture2D* back, HWND window) {
    static ID3D11Texture2D* read; static DXGI_FORMAT format; static bool pending; static int last[2] = {-1, -1};
    D3D11_TEXTURE2D_DESC d; back->GetDesc(&d); if (d.SampleDesc.Count != 1 || d.Width < N || d.Height < N) return;
    int order = d.Format == DXGI_FORMAT_B8G8R8A8_UNORM || d.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB || d.Format == DXGI_FORMAT_B8G8R8A8_TYPELESS ? 2 : d.Format == DXGI_FORMAT_R8G8B8A8_UNORM || d.Format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || d.Format == DXGI_FORMAT_R8G8B8A8_TYPELESS ? 0 : d.Format == DXGI_FORMAT_R10G10B10A2_UNORM ? 1 : -1;
    if (order < 0) return;
    if (!read || format != d.Format) { if (read) read->Release(); read = nullptr; D3D11_TEXTURE2D_DESC s = d; s.Width = N * 3; s.Height = N; s.MipLevels = s.ArraySize = 1; s.Usage = D3D11_USAGE_STAGING; s.BindFlags = 0; s.CPUAccessFlags = D3D11_CPU_ACCESS_READ; s.MiscFlags = 0; if (FAILED(dev->CreateTexture2D(&s, nullptr, &read))) return; format = d.Format; pending = false; }
    D3D11_MAPPED_SUBRESOURCE m;
    if (pending) {
        if (FAILED(ctx->Map(read, 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &m))) return;
        float at[3], left[3], right[3]; mainColor(m, order, 0, at); mainColor(m, order, N, left); mainColor(m, order, N * 2, right); ctx->Unmap(read, 0); pending = false;
        // The picture is taken again and again: a material counts once it has been seen twice in a row.
        auto see = [&](const float* c, int k, std::atomic<int>& out) { int v = eye.see(c); if (v == last[k]) out = v; last[k] = v; };
        if (g_tool >= 0) { std::copy_n(at, 3, g_aimedColor); g_hasColor = true; see(at, 0, g_aimed); } else g_aimed = -1;
        // On the ground, take the side that looks more like something known.
        bool useRight = false; { auto a = eye.scores(left), b = eye.scores(right); useRight = *std::max_element(b.begin(), b.end()) > *std::max_element(a.begin(), a.end()) * 1.5f; }
        const float* g = useRight ? right : left; if (g_tool < 0) { std::copy_n(g, 3, g_aimedColor); g_hasColor = true; } see(g, 1, g_ground);
    }
    POINT p{LONG(d.Width / 2), LONG(d.Height / 2)}; CURSORINFO ci{}; ci.cbSize = sizeof ci; RECT r;
    if (GetCursorInfo(&ci) && (ci.flags & CURSOR_SHOWING) && GetClientRect(window, &r) && r.right > 0 && r.bottom > 0) { POINT q = ci.ptScreenPos; ScreenToClient(window, &q); if (PtInRect(&r, q)) p = {LONG(q.x * LONG(d.Width) / r.right), LONG(q.y * LONG(d.Height) / r.bottom)}; }
    const POINT spots[3] = {p, {LONG(d.Width * 36 / 100), LONG(d.Height * 74 / 100)}, {LONG(d.Width * 64 / 100), LONG(d.Height * 74 / 100)}};  // the pointer, and both sides of the character's feet
    for (UINT i = 0; i < 3; i++) { UINT x = UINT(std::clamp<LONG>(spots[i].x - LONG(N / 2), 0, LONG(d.Width - N))), y = UINT(std::clamp<LONG>(spots[i].y - LONG(N / 2), 0, LONG(d.Height - N))); D3D11_BOX b{x, y, 0, x + N, y + N, 1}; ctx->CopySubresourceRegion(read, 0, i * N, 0, 0, back, 0, &b); }
    pending = true;
}
void beforeOverlay(ID3D11Device* dev, ID3D11DeviceContext* ctx, ID3D11Texture2D* back, HWND window) {
    t_ours = true; g_frame++;
    static uint32_t next; static int candidate = -1, steady; if (g_frame >= next) { next = g_frame + 3; detectChosen(); int t = detectTool(); if (t == candidate) steady++; else { candidate = t; steady = 0; } if (steady >= 1 && g_tool != t) { g_tool = t; logLine("tool: %s", t < 0 ? "none" : sm::kSlotIds[t]); } }
    if (!g_game.enabled) g_aimed = g_ground = -1; else { if (!g_menuOpen && g_frame % 2 == 0) sampleAim(dev, ctx, back, window); settle(); }
    // Two sets of descriptions, so the game's threads never read one that is being written.
    static Shown sets[4][models::PIECES]; static int turn; turn = (turn + 1) & 3; int frame = int(seconds() * 8) % models::kFrames;
    for (int p = 0; p < models::PIECES; p++) {
        Shown& w = sets[turn][p]; w = {}; int slot = models::kPieceSlot[p]; if (p == models::HAND && g_tool >= 0 && g_game.equipped[g_tool] >= 0) slot = g_tool;
        int i = g_game.enabled ? g_game.equipped[slot] : -1;
        if (i >= 0 && g_armorSeen) { const auto& o = g_game.bag[size_t(i)]; const sm::ItemDef& d = *g_game.def(o.def); w.visible = true; w.skin = skinFor(dev, d, o.material, frame); w.shape = shapeFor(dev, d.id, p); }
        g_shown[size_t(p)] = &w;
    }
    t_ours = false;
}
}  // namespace scene
