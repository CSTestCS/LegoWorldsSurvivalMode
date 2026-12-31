// A stand-in for the game: a Direct3D 11 window whose health and stud setters are the exact machine code listed in the
// published tables. It proves the hooks, rules, overlay and saving work together. It can't prove the real game matches.
#include <array>
#include <windows.h>
#include <d3d11.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <initializer_list>
#include <d3dcompiler.h>
#include "../src/capes.h"
#include "../src/models.h"
#include "../src/rig.h"
#include "../src/limbs.h"
#include "../src/rules.h"
#include "fake_tools.h"
#include "fake_life.h"
#include "fake_pickups.h"
#include "fake_trades.h"
#include "fake_overlay.h"

static char bigData[0x2C00000];  // makes the published pointer offsets land inside this program
extern "C" { void game_setHealth(void* self, int value); void game_setStuds(void* self, int64_t value); int notified; }
extern "C" int __attribute__((used)) game_ok() { return 1; }
extern "C" void __attribute__((used)) game_note() { notified++; }
asm(".text\n.globl game_setHealth\ngame_setHealth:\n"
    "push %rbx\n push %rsi\n push %rdi\n push %r14\n sub $0x28, %rsp\n"
    "mov -0x30(%rcx), %rsi\n mov %rcx, %r14\n mov 0x48(%rsi), %edi\n mov %edx, %ebx\n call game_ok\n"
    "test %eax, %eax\n je 1f\n"
    ".byte 0x0F,0xBE,0xC3, 0x89,0x46,0x48, 0x3B,0xDF, 0x74,0x05\n call game_note\n"
    "1: add $0x28, %rsp\n pop %r14\n pop %rdi\n pop %rsi\n pop %rbx\n ret\n"
    ".globl game_setStuds\ngame_setStuds:\n"
    "mov %rbx, 8(%rsp)\n push %rdi\n sub $0x20, %rsp\n mov %rdx, %rdi\n mov %rcx, %rbx\n"
    ".byte 0x83,0x7B,0x20,0x00, 0x48,0x89,0x7B,0x30, 0x48,0x89,0x7B,0x28, 0x75,0x07, 0xC7,0x43,0x20,0x02,0,0,0\n"
    "mov 0x30(%rsp), %rbx\n add $0x20, %rsp\n pop %rdi\n ret\n");

struct Health { char data[0xC00]; void* handle[16]; int& hp() { return *(int*)(data + 0x48); }
    void set(int v) { handle[0] = data; game_setHealth(&handle[6], v); } };  // the setter reads [rcx-30]
static int failed;
#define CHECK(x) do { if (!(x)) { failed++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

// On its own, so the import table is read again for each picture, as the game does.
[[gnu::noinline]] static void messages() { MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m); }
// Runs out of stack. It touches what is well below first, because wine leaves only one page to report it in. Real Windows keeps what
// the mod asks for. Through a pointer, so that the compiler doesn't make it a loop.
static int deeper(int n); static int (*volatile again)(int) = deeper;
[[gnu::noinline]] static int deeper(int n) { volatile char here[8]; volatile char* below = (volatile char*)(uintptr_t(here) - 0x3000); *below = char(n); const int r = again(n + 1); return r + here[1]; }
int main(int argc, char** argv) {
    bool unknownVersion = argc > 1 && !strcmp(argv[1], "unknown-version"), interactive = argc > 1 && !strcmp(argv[1], "show"), stress = argc > 1 && !strcmp(argv[1], "loading"), crashes = argc > 1 && !strcmp(argv[1], "crash"), overlaid = argc > 1 && !strncmp(argv[1], "overlay", 7), tools = argc > 1 && !strcmp(argv[1], "tools"), endless = argc > 1 && !strcmp(argv[1], "endless"), drops = argc > 1 && !strcmp(argv[1], "drops"), quests = argc > 1 && !strcmp(argv[1], "quests"), life = quests || (argc > 1 && !strcmp(argv[1], "life")), folk = life || interactive;
    const bool ownWay = !unknownVersion && !(argc > 1 && !strcmp(argv[1], "overlay-unknown"));  // the place where the game shows pictures is known
    char* base = (char*)GetModuleHandleW(nullptr);
    if (!(bigData < base + 0x2AB3750 && base + 0x2B04978 < bigData + sizeof bigData)) { printf("layout\n"); return 2; }
    if (unknownVersion) for (char* p : {(char*)game_setHealth, (char*)game_setStuds}) {  // same behaviour, different bytes
        DWORD o; VirtualProtect(p, 96, PAGE_EXECUTE_READWRITE, &o);
        for (int i = 0; i < 80; i++) if (!memcmp(p + i, "\x3B\xDF", 2)) memcpy(p + i, "\x39\xFB", 2);
        for (int i = 0; i < 80; i++) if (!memcmp(p + i, "\x48\x89\x7B\x30\x48\x89\x7B\x28", 8)) memcpy(p + i, "\x48\x89\x7B\x28\x48\x89\x7B\x30", 8);
    }
    fake::build(); fake::moreItems = quests; fake::buildItems(); fake::buildPickups(); fake::buildTrades(); fake::buildTools(); fake::buildLife([] { return *(int*)(fake::who + 0xAD0 + 0x48); }, [](int v) { ((Health*)(fake::who + 0xAD0))->set(v); }); if (unknownVersion) { fake::image[0x1161D10 + 5] ^= 1; fake::image[0x1390840 + 12] ^= 1; }
    if (!ownWay) fake::image[0xA9670 + 10] ^= 1;
    uint8_t* before = (uint8_t*)malloc(0x1200000); memcpy(before, fake::image, 0x1200000);
    // What Forge leaves in the SurvivalMode folder: a new shape for the helmet.
    std::vector<gsc::Stream> streams{{{{0, 6, 0}}, 8}, {{{1, 8, 0}, {2, 9, 4}, {5, 5, 8}}, 12}};
    auto quad = [](float x0, float x1) { gsc::Mesh m; for (int i = 0; i < 4; i++) m.verts.push_back({{i & 1 ? x1 : x0, i & 2 ? .9f : .5f, 0}, {0, 0, 1}, float(i & 1), float(i >> 1)}); m.idx = {0, 1, 2, 2, 1, 3}; return m; };
    models::Mesh native = models::pack(quad(-.9f, -.5f), streams), swapped = models::pack(quad(.5f, .9f), streams);
    tex::Image grey; grey.w = grey.h = 64; grey.px.assign(64 * 64 * 4, 200);
    tex::Bytes armorDds = tex::encodeDds(grey, false, 7);
    CreateDirectoryW(L"SurvivalMode\\models", nullptr); CreateDirectoryW(L"SurvivalMode\\items", nullptr);
    for (const char* f : {"custom_helmet.helmet", "custom_helmet.item", "custom_sword.weapon"}) sm::writeFile(std::string("SurvivalMode/models/") + f + ".mesh", models::toFile(swapped));
    { struct { const char *id, *name; int slot, power, lasts; } made[] = {{"helmet", "Helmet", sm::HEAD, 12, 120}, {"chest", "Chestplate", sm::TORSO, 20, 320}, {"legs", "Leggings", sm::LEGS, 14, 280}, {"sword", "Sword", sm::WEAPON, 50, 80}, {"secret", "Secret", sm::WEAPON, 60, 80}};
      for (auto& m : made) { sm::ItemDef d; d.name = m.name; d.slot = m.slot; d.power = m.power; d.durability = m.lasts; if (folk && m.slot == sm::HEAD) d.perks = {{sm::SWIFT, 50}, {sm::LEAP, 50}, {sm::DOUBLE_JUMP, 1}, {sm::LAVA, 1}}; if (m.slot == sm::HEAD) { sm::Extra e; e.number = 2; d.extras = {e, e, e}; d.extras[1].look = sm::Extra::MATERIAL; d.extras[1].material = "Lava"; }  // a quarter of the helmet is always lava
        sm::writeFile(std::string("SurvivalMode/items/") + m.id + ".txt", sm::itemToText(d)); } }
    { std::string t = "look 7 VariedColWood custom_helmet 0\nbody 9 claw\nicon 1 LWSM_part.cap\nicon 0 LWSM_kai\npattern LWSM_like_001\n"; int m = 100; for (int i = 1; i <= 60; i++) { char n[40]; snprintf(n, sizeof n, "slot %d LWSM_place_%03d\n", i, i); t += n; } for (const char* d : {"custom_helmet", "custom_chest", "custom_legs", "custom_sword", "custom_secret"}) { t += std::string("like ") + d + (strstr(d, "helmet") ? " Hat\n" : " Sword\n"); m++; const std::string n = std::to_string(m); t += "model " + n + " LWSM\\M" + n + " " + d + "\nbytes " + n + " id 333\nbytes " + n + " texture 21\nbytes " + n + " mark 400 33168 41360\n"; } if (drops || life) t += "model 120 LWSM\\M120 material_brick\nbytes 120 id 333\nbytes 120 texture 21\nbytes 120 mark 400 33168 41360\n"; if (life) t += "object LWSM_worn\nrow 200\nbase 130 Survival\\LWSM\\M130 custom_helmet 0\nbytes 130 id 333\nbytes 130 texture 21\nbytes 130 mark 400 33168 41360\nbase 131 Survival\\LWSM\\M131 custom_chest 1\n"; t += "folder CHARS\\MISC\\\n"; sm::writeFile("SurvivalMode/standins.txt", t); }
    if (quests) {  // things of the game's own that become gear
        std::vector<sm::ItemDef> v; std::string more = sm::readFile("SurvivalMode/standins.txt"); int m = 110; for (const char* n : {"Torch", "Lamp", "Grenade"}) { sm::ItemDef d; d.id = "game_" + sm::safeId(n); d.name = d.source = n; d.slot = sm::WEAPON; d.game = true; d.power = 5; d.durability = 60; d.uses = true; d.hidden = !strcmp(n, "Grenade"); v.push_back(d); m++; const std::string k = std::to_string(m); more += "like " + d.id + " " + n + "\nmodel " + k + " LWSM\\M" + k + " " + d.id + "\nbytes " + k + " id 333\nbytes " + k + " texture 21\nbytes " + k + " mark 400 33168 41360\n"; }
        sm::writeFile("SurvivalMode/standins.txt", more); sm::writeFile("SurvivalMode/gear.txt", sm::gearToText(v));
    }
    if (folk) { sm::writeFile("SurvivalMode/hearts.txt", "LWSM_zed 4\nLWSM_kai 9\n"); sm::writeFile("SurvivalMode/foods.txt", "Apple 25\n"); sm::writeFile("SurvivalMode/chances.txt", "LWSM_zed head custom_helmet\nLWSM_zed head_wears custom_helmet\nLWSM_zed head_usual VariedColWood\nLWSM_zed weapon custom_sword\nLWSM_zed weapon_wears custom_sword\nLWSM_zed weapon_usual Lava\n"); sm::writeFile("SurvivalMode/unlocks.txt", "LWSM_kai|enemies|3|||1|Kai\nLWSM_zed|enemies|5|||0|Zed\nLWSM_rex|find|1|||1|Rex\n"); }
    sm::writeFile("SurvivalMode/owners.txt", "custom_secret LWSM_kai\n");
    { capes::List l; l.tagged = true; capes::Cape c; c.owner = "item:custom_chest"; c.file = "LWSM_CAPE_TEST"; c.same = true; c.offset[13] = -.25f; l.all.push_back(c); c.owner = "part:pack"; c.file = "LWSM_CAPE_PACK"; c.same = false; l.all.push_back(c); sm::writeFile("SurvivalMode/capes.txt", capes::toText(l)); }
    { tex::Image im; im.w = im.h = 64; for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) for (int k = 0; k < 4; k++) im.px.push_back(uint8_t(k < 3 ? 190 : x > 15 && x < 48 && y > 15 && y < 48 ? 255 : 0)); auto b = tex::encodeDds(im, true); for (const char* n : {"custom_helmet", "custom_sword"}) sm::writeFile(std::string("SurvivalMode/models/") + n + ".icon.dds", std::string(b.begin(), b.end())); }
    {   // the helmet bends: all of it follows the second bone of this "body"
        rig::Skeleton k; k.bones = {{"Root", -1, {}}, {"Head", 0, {}}, {"Tip", 1, {.7, .7, 0}}}; k.draws = {{3, 3, 0, {1, 2}, -1, {}}}; sm::writeFile("SurvivalMode/models/body.rig", rig::toText(k));
        rig::Rigged r; r.anchor = 1; r.pos = {0, 0, 6}; r.normal = {1, 0, 8}; for (auto& v : quad(.5f, .9f).verts) { r.rest.push_back({v.p.x, v.p.y, v.p.z, 0, 0, 1}); rig::Weight w; w.bone[0] = 2; w.w[0] = 1; r.weights.push_back(w); } sm::writeFile("SurvivalMode/models/custom_helmet.helmet.bend", rig::toFile(r));
        for (auto& v : r.rest) v[0] += 40; for (const char* f : {"leg_r", "leg_l"}) { sm::writeFile(std::string("SurvivalMode/models/custom_legs.") + f + ".mesh", models::toFile(swapped)); sm::writeFile(std::string("SurvivalMode/models/custom_legs.") + f + ".bend", rig::toFile(r)); }  // out of the picture
    }
    // An arm of the player's own: what the game draws of the arm, and what takes its place. Its second bone is the one it is known by.
    const gsc::Stream armLayout{{{0, 6, 0}, {5, 5, 8}, {9, 7, 12}, {10, 8, 16}}, 20}; std::vector<limbs::Draw> armDraws(3); auto armOf = [&](float x0, float x1) { gsc::Mesh m = quad(x0, x1); std::vector<rig::Weight> w(4); for (auto& k : w) { k.bone[0] = 1; k.w[0] = 1; } const float none[2] = {}; return limbs::pack(m, w, armLayout, none); };
    for (int i = 0; i < 3; i++) { auto& d = armDraws[size_t(i)]; d.limb = limbs::RIGHT_ARM; d.role = i == 0 ? limbs::MAIN : i == 1 ? limbs::REST : limbs::SHADOW; d.first = uint32_t(i * 12); d.count = i == 0 ? 6 : i == 1 ? 9 : 12; d.slot = 1; d.spot = {.7, .7, 0}; }
    { limbs::Draw d; d.limb = limbs::HEAD; d.count = 15; d.slot = 1; d.spot = {.7, 0, 0}; armDraws.push_back(d); d.role = limbs::FACE; d.count = 18; d.slot = -1; d.spot = {}; d.stride = 20; armDraws.push_back(d); }  // a head, and the shell a face is on: another model, only known by its size and where it is
    { limbs::Model m; m.use = {0, limbs::NOTHING, 0, 0, 1}; m.meshes.push_back(armOf(.5f, .9f)); m.meshes.push_back(armOf(-1.6f, -1.2f)); sm::writeFile("SurvivalMode/models/claw.limb", limbs::toFile(m)); sm::writeFile("SurvivalMode/models/body.limbs", limbs::toText(armDraws)); }
    WNDCLASSW wc{}; wc.lpfnWndProc = DefWindowProcW; wc.lpszClassName = L"fake"; RegisterClassW(&wc);
    HWND w = CreateWindowW(L"fake", L"Fake game", WS_POPUP | WS_VISIBLE, 0, 0, 1280, 720, nullptr, nullptr, nullptr, nullptr);
    DXGI_SWAP_CHAIN_DESC sd{}; sd.BufferDesc.Width = 1280; sd.BufferDesc.Height = 720; sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 1; sd.OutputWindow = w; sd.Windowed = TRUE;
    IDXGISwapChain* sc; ID3D11Device* dev; ID3D11DeviceContext* ctx;
    if (overlaid) {  // the other program gets there first, straight from Windows' own file
        wchar_t p[MAX_PATH]; GetSystemDirectoryW(p, MAX_PATH); wcscat(p, L"\\d3d11.dll"); auto make = (decltype(&D3D11CreateDeviceAndSwapChain))GetProcAddress(LoadLibraryW(p), "D3D11CreateDeviceAndSwapChain"); DXGI_SWAP_CHAIN_DESC d = sd; d.OutputWindow = CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, 8, 8, nullptr, nullptr, nullptr, nullptr);
        if (FAILED(make(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &d, &sc, &dev, nullptr, nullptr))) return 2;
        overlay::install((*(void***)sc)[8]); sc->Release(); dev->Release(); DestroyWindow(d.OutputWindow);
    }
    HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &sd, &sc, &dev, nullptr, &ctx);
    if (FAILED(hr)) { printf("no d3d11 %lx\n", hr); return 2; }
    ID3D11Texture2D* bb; sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&bb);
    ID3D11RenderTargetView* rtv; dev->CreateRenderTargetView(bb, nullptr, &rtv);
    auto makeView = [&](const tex::Bytes& dds, bool late) {  // late: the picture arrives after the texture and its view exist
        D3D11_TEXTURE2D_DESC d{64, 64, 7, 1, DXGI_FORMAT_BC1_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE, 0, 0}; D3D11_SUBRESOURCE_DATA r[7]; const uint8_t* p = &dds[128];
        for (int i = 0; i < 7; i++) { UINT w = std::max(1, (64 >> i) / 4); r[i] = {p, w * 8, 0}; p += w * w * 8; }
        ID3D11Texture2D* t = nullptr; ID3D11ShaderResourceView* v = nullptr; CHECK(SUCCEEDED(dev->CreateTexture2D(&d, late ? nullptr : r, &t))); CHECK(SUCCEEDED(dev->CreateShaderResourceView(t, nullptr, &v)));
        if (late) for (int i = 0; i < 7; i++) ctx->UpdateSubresource(t, UINT(i), nullptr, r[i].pSysMem, r[i].SysMemPitch, 0);
        return v; };
    ID3D11ShaderResourceView *armorView = makeView(armorDds, false);
    auto buffer = [&](const void* p, size_t n, UINT bind) { D3D11_BUFFER_DESC d{UINT(n), D3D11_USAGE_DEFAULT, bind, 0, 0, 0}; D3D11_SUBRESOURCE_DATA r{p, 0, 0}; ID3D11Buffer* b = nullptr; dev->CreateBuffer(&d, &r, &b); return b; };
    ID3D11Buffer *vbs[2] = {buffer(native.data[0].data(), native.data[0].size(), D3D11_BIND_VERTEX_BUFFER), buffer(native.data[1].data(), native.data[1].size(), D3D11_BIND_VERTEX_BUFFER)}, *ibuf = buffer(native.idx.data(), native.idx.size() * 2, D3D11_BIND_INDEX_BUFFER);
    const char hlsl[] = "Texture2D t:register(t0);SamplerState s:register(s0);struct V{float4 p:SV_Position;float2 u:U;};V vs(float4 p:P,float2 u:U){V o;o.p=float4(p.xy,0.5,1);o.u=u;return o;}float4 ps(V v):SV_Target{return t.Sample(s,v.u);}";
    ID3DBlob *vsb = nullptr, *psb = nullptr; D3DCompile(hlsl, sizeof hlsl - 1, nullptr, nullptr, nullptr, "vs", "vs_4_0", 0, 0, &vsb, nullptr); D3DCompile(hlsl, sizeof hlsl - 1, nullptr, nullptr, nullptr, "ps", "ps_4_0", 0, 0, &psb, nullptr);
    ID3D11VertexShader* vsh; ID3D11PixelShader* psh; ID3D11InputLayout* lay; ID3D11RasterizerState* rs; ID3D11SamplerState* smp; dev->CreateVertexShader(vsb->GetBufferPointer(), vsb->GetBufferSize(), nullptr, &vsh); dev->CreatePixelShader(psb->GetBufferPointer(), psb->GetBufferSize(), nullptr, &psh);
    const D3D11_INPUT_ELEMENT_DESC el[] = {{"P", 0, DXGI_FORMAT_R16G16B16A16_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"U", 0, DXGI_FORMAT_R16G16_FLOAT, 1, 8, D3D11_INPUT_PER_VERTEX_DATA, 0}}; dev->CreateInputLayout(el, 2, vsb->GetBufferPointer(), vsb->GetBufferSize(), &lay);
    D3D11_RASTERIZER_DESC rd{}; rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE; dev->CreateRasterizerState(&rd, &rs); D3D11_SAMPLER_DESC sm0{}; sm0.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; sm0.AddressU = sm0.AddressV = sm0.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP; sm0.MaxLOD = 99; dev->CreateSamplerState(&sm0, &smp);
    ID3D11DeviceContext* deferred = nullptr; dev->CreateDeferredContext(0, &deferred); bool useDeferred = false, armorPass = true, shadowPass = false;
    ID3D11Texture2D* probe; { D3D11_TEXTURE2D_DESC d; bb->GetDesc(&d); d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; d.MiscFlags = 0; dev->CreateTexture2D(&d, nullptr, &probe); }
    // The same with the game's named constant buffers: one places a thing, the other holds the bones of a body.
    const char moving[] = "cbuffer g_InstanceVS_CB:register(b3){row_major float4x4 w;};cbuffer g_SkinningVS_CB:register(b5){float4 b[156];};struct V{float4 p:SV_Position;float2 u:U;};V placed(float4 p:P,float2 u:U){V o;float4 q=mul(float4(p.xyz,1),w);o.p=float4(q.xy,0.5,1);o.u=u;return o;}V skinned(float4 p:P,float2 u:U){V o;float4 a=float4(p.xyz,1);float4 q=mul(float4(dot(a,b[0]),dot(a,b[1]),dot(a,b[2]),1),w);o.p=float4(q.xy+9,0.5,1);o.u=u;return o;}";
    ID3D11VertexShader *placed = nullptr, *skinned = nullptr; for (auto [name, to] : {std::pair{"placed", &placed}, std::pair{"skinned", &skinned}}) { ID3DBlob *code = nullptr, *why = nullptr; D3DCompile(moving, sizeof moving - 1, nullptr, nullptr, nullptr, name, "vs_4_0", 0, 0, &code, &why); if (!code) { printf("%s\n", why ? (char*)why->GetBufferPointer() : "?"); return 2; } dev->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, to); }
    ID3D11Buffer* numbers[2][2]; for (int k = 0; k < 2; k++) for (int i = 0; i < 2; i++) { D3D11_BUFFER_DESC d{i ? 2496u : 64u, k ? D3D11_USAGE_DEFAULT : D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER, k ? 0u : UINT(D3D11_CPU_ACCESS_WRITE), 0, 0}; CHECK(SUCCEEDED(dev->CreateBuffer(&d, nullptr, &numbers[k][i]))); }
    bool bending = false, viaUpdate = false; float tipDown = 0, shift = 0;
    int left[3], right[3], below[3];  // color where the native and the swapped shape would be
    auto scene = [&] {
        ID3D11DeviceContext* c = useDeferred ? deferred : ctx; D3D11_VIEWPORT vp{0, 0, 1280, 720, 0, 1}; const UINT st[2] = {8, 12}, of[2] = {0, 0}; ID3D11ShaderResourceView* none = nullptr;
        c->OMSetRenderTargets(1, &rtv, nullptr); c->RSSetViewports(1, &vp); c->RSSetState(rs); c->IASetInputLayout(lay); c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); c->IASetVertexBuffers(0, 2, vbs, st, of); c->IASetIndexBuffer(ibuf, DXGI_FORMAT_R16_UINT, 0); c->VSSetShader(vsh, nullptr, 0); c->PSSetShader(psh, nullptr, 0); c->PSSetSamplers(0, 1, &smp);
        c->PSSetShaderResources(0, 1, &none);
        if (bending) {
            float place[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, shift, 0, 0, 1}, bones[624] = {}; for (int b = 0; b < 52; b++) for (int i = 0; i < 3; i++) bones[b * 12 + i * 5] = 1; bones[12 + 7] = -tipDown;  // the draw's second bone
            auto fill = [&](int i, const float* p, size_t n) { if (viaUpdate) return c->UpdateSubresource(numbers[1][i], 0, nullptr, p, 0, 0); D3D11_MAPPED_SUBRESOURCE m; if (SUCCEEDED(c->Map(numbers[0][i], 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { CHECK(!(uintptr_t(m.pData) & 15)); memcpy(m.pData, p, n); c->Unmap(numbers[0][i], 0); } };
            c->VSSetConstantBuffers(3, 1, &numbers[viaUpdate][0]); c->VSSetConstantBuffers(5, 1, &numbers[viaUpdate][1]);
            shift += 5; place[12] = shift; fill(0, place, 64); fill(1, bones, 2496); bones[12 + 7] = 3; c->VSSetShader(skinned, nullptr, 0); c->DrawIndexed(3, 3, 0);  // someone else, far away, comes first
            shift -= 5; place[12] = shift; fill(0, place, 64); bones[12 + 7] = -tipDown; fill(1, bones, 2496); c->DrawIndexed(3, 3, 0); c->VSSetShader(placed, nullptr, 0);
        }
        if (shadowPass) c->DrawIndexed(6, 0, 0);  // no texture: black where it lands
        if (armorPass) { c->PSSetShaderResources(0, 1, &armorView); c->DrawIndexed(6, 0, 0); }
        ID3D11Buffer* now[2]; UINT a[2], b[2]; c->IAGetVertexBuffers(0, 2, now, a, b); CHECK(now[0] == vbs[0] && now[1] == vbs[1] && a[0] == 8 && a[1] == 12); for (auto* x : now) if (x) x->Release();
        if (useDeferred) { ID3D11CommandList* l = nullptr; c->FinishCommandList(FALSE, &l); ctx->ExecuteCommandList(l, FALSE); l->Release(); ctx->OMSetRenderTargets(1, &rtv, nullptr); }
        D3D11_MAPPED_SUBRESOURCE m; ctx->CopyResource(probe, bb); if (SUCCEEDED(ctx->Map(probe, 0, D3D11_MAP_READ, 0, &m))) { for (int i = 0; i < 3; i++) { left[i] = ((uint8_t*)m.pData)[108 * m.RowPitch + 192 * 4 + i]; right[i] = ((uint8_t*)m.pData)[108 * m.RowPitch + 1088 * 4 + i]; below[i] = ((uint8_t*)m.pData)[612 * m.RowPitch + 1088 * 4 + i]; } ctx->Unmap(probe, 0); } };
    auto frame = [&](int n) { for (int i = 0; i < n; i++) { messages();
        const float c[4] = {.35f, .6f, .85f, 1}; ctx->OMSetRenderTargets(1, &rtv, nullptr); ctx->ClearRenderTargetView(rtv, c); scene();
        ID3D11RenderTargetView* now = nullptr; if (ownWay) fake::show(sc); else sc->Present(0, 0);
        ctx->OMGetRenderTargets(1, &now, nullptr); CHECK(now == rtv); if (now) now->Release(); Sleep(10); } };

    // Loading a level: shaders come and go, and other things take their places in memory.
    if (stress) {
        ID3DBlob* code = nullptr; D3DCompile(moving, sizeof moving - 1, nullptr, nullptr, nullptr, "placed", "vs_4_0", 0, 0, &code, nullptr); std::vector<ID3D11VertexShader*> gone; std::vector<uint8_t> dots(16 * 16 * 16 * 4, 90);
        for (int round = 0; round < 40; round++) {
            for (int i = 0; i < 300; i++) { ID3D11VertexShader* v = nullptr; dev->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &v); if (v) gone.push_back(v); }
            ctx->VSSetShader(nullptr, nullptr, 0); for (auto* v : gone) v->Release();
            gone.clear(); std::vector<IUnknown*> kept;
            for (int i = 0; i < 60; i++) {
                D3D11_TEXTURE3D_DESC d{16, 16, 16, 1, DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE, 0, 0}; D3D11_SUBRESOURCE_DATA r{dots.data(), 64, 1024}; ID3D11Texture3D *a = nullptr, *b = nullptr; ID3D11ShaderResourceView* v = nullptr;
                dev->CreateTexture3D(&d, &r, &a); dev->CreateTexture3D(&d, &r, &b); if (a && b) { ctx->CopyResource(b, a); dev->CreateShaderResourceView(b, nullptr, &v); kept.push_back(a); kept.push_back(b); } if (v) { ctx->PSSetShaderResources(1, 1, &v); kept.push_back(v); }
                D3D11_BUFFER_DESC q{256, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE, 0, 0, 0}; ID3D11Buffer *e = nullptr, *g = nullptr; dev->CreateBuffer(&q, nullptr, &e); dev->CreateBuffer(&q, nullptr, &g); if (e && g) { ctx->CopyResource(e, g); D3D11_SHADER_RESOURCE_VIEW_DESC w{}; w.Format = DXGI_FORMAT_R32_FLOAT; w.ViewDimension = D3D11_SRV_DIMENSION_BUFFER; w.Buffer.NumElements = 64; v = nullptr; dev->CreateShaderResourceView(e, &w, &v); if (v) { ctx->PSSetShaderResources(1, 1, &v); kept.push_back(v); } kept.push_back(e); kept.push_back(g); }
            }
            ID3D11ShaderResourceView* none = nullptr; ctx->PSSetShaderResources(1, 1, &none); for (auto* k : kept) k->Release();
            frame(1);
        }
        // An error the game expects and deals with isn't a crash.
        AddVectoredExceptionHandler(0, [](EXCEPTION_POINTERS* e) -> LONG { if (e->ExceptionRecord->ExceptionCode != EXCEPTION_ILLEGAL_INSTRUCTION) return EXCEPTION_CONTINUE_SEARCH; e->ContextRecord->Rip += 2; return EXCEPTION_CONTINUE_EXECUTION; });
        asm volatile("ud2"); for (int i = 0; i < 65; i++) { Sleep(100); frame(1); }
        if (sm::readFile("SurvivalMode/log.txt").find("item hooks: 1 of 1") != std::string::npos) { fake::loadItems(110); CHECK(fake::records == 4 && fake::savedOnes == 4); CHECK(sm::readFile("SurvivalMode/log.txt").find("61 items of the mod are left out of the game's list, because there is no room") != std::string::npos); }  // the game has too little room for the mod's items
        frame(3); fake::end(); printf(failed ? "%d FAILED\n" : "loading: all passed\n", failed); fflush(stdout); return failed;
    }
    if (overlaid) {
        for (int i = 0; i < 40; i++) { PostMessageW(w, WM_KEYDOWN, 'K', 1); PostMessageW(w, WM_KEYUP, 'K', 1); if (i == 20) { PostMessageW(w, WM_KEYDOWN, VK_F8, 1); PostMessageW(w, WM_KEYUP, VK_F8, 1); } frame(1); }
        CHECK(overlay::pictures == 40); CHECK(overlay::messages >= 40); std::string log = sm::readFile("SurvivalMode/log.txt"); CHECK(log.find("menu opened") != log.npos);
        fake::end(); printf(failed ? "%d FAILED\n" : "overlay: all passed\n", failed); fflush(stdout); return failed;
    }
    if (endless) {  // out of stack: a thread that calls itself forever
        SetUnhandledExceptionFilter([](EXCEPTION_POINTERS*) -> LONG { TerminateProcess(GetCurrentProcess(), 3); return 0; }); deeper(0);
    }
    if (crashes) { SetUnhandledExceptionFilter([](EXCEPTION_POINTERS*) -> LONG { TerminateProcess(GetCurrentProcess(), 3); return 0; }); volatile uintptr_t nowhere = 0x30; *(volatile int*)nowhere = 1; }

    static Health enemy, other, marked; Health& player = *(Health*)(fake::who + 0xAD0);
    player.hp() = 12; enemy.hp() = 100; other.hp() = 50;
    struct Counter { char pad[0x20]; int state; int pad2; int64_t shown, real; } studs{}, bricks{};
    // The game's object for all coins, and the first of its counters.
    static char coins[0x200]; auto count = [&](Counter& c) { uintptr_t at = uintptr_t(&c) - 0x40; memcpy(coins + 0x130, &at, 8); void* o = coins; memcpy(fake::image + 0x2AA0228, &o, 8); };

    frame(5);
    auto sky = [](const int* c) { return c[2] > 200 && c[0] < 110; }; auto brown = [](const int* c) { return c[0] > c[1] + 15 && c[1] > c[2] + 10; };
    if (!unknownVersion) {
        CHECK(sky(left) && brown(right));  // the Wood Helmet: Forge's shape and the material's color instead of the plain model
        useDeferred = true; frame(3); CHECK(sky(left) && brown(right)); useDeferred = false;
        armorPass = false; shadowPass = true; frame(1); CHECK(sky(left) && right[0] < 5 && right[2] < 5); shadowPass = false; armorPass = true;
        // The body moves its second bone: the helmet goes there too, on every kind of context, and wherever the character is.
        bending = true; frame(2); CHECK(sky(below) && brown(right)); tipDown = 1.4f; frame(1); CHECK(sky(left) && sky(right) && brown(below));
        for (int k = 0; k < 4; k++) { useDeferred = k & 1; viaUpdate = k & 2; tipDown = 0; frame(2); CHECK(sky(below) && brown(right)); tipDown = 1.4f; frame(1); CHECK(sky(right) && brown(below)); }
        useDeferred = viaUpdate = false; shift = -1.4f; frame(1); CHECK(brown(left) == false && sky(right) && sky(below)); shift = 0; armorPass = false; shadowPass = true; frame(1); CHECK(sky(right) && below[0] < 5 && below[2] < 5); shadowPass = false; armorPass = true;
        bending = false; frame(2); CHECK(sky(below) && brown(right));  // no body in sight: the model as it is
    }
    if (!unknownVersion) {  // arms with another shape: the game's own shaders and bones, with the buffers changed
        const char code[] = "Texture2D t:register(t0);SamplerState s:register(s0);cbuffer g_InstanceVS_CB:register(b3){row_major float4x4 w;};cbuffer g_SkinningVS_CB:register(b5){float4 b[156];};struct V{float4 p:SV_Position;float2 u:U;};V vs(float4 p:P,float2 u:U,uint4 i:I,float4 k:K){V o;float4 q=0,a=float4(p.xyz,1);for(int n=0;n<4;n++)q.xyz+=k[n]*float3(dot(a,b[i[n]*3]),dot(a,b[i[n]*3+1]),dot(a,b[i[n]*3+2]));o.p=float4(mul(float4(q.xyz,1),w).xy,0.5,1);o.u=u;return o;}";
        ID3DBlob *b = nullptr, *why = nullptr; D3DCompile(code, sizeof code - 1, nullptr, nullptr, nullptr, "vs", "vs_4_0", 0, 0, &b, &why); if (!b) { printf("%s\n", why ? (char*)why->GetBufferPointer() : "?"); return 2; }
        ID3D11VertexShader* v = nullptr; dev->CreateVertexShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &v); ID3D11InputLayout* il = nullptr; const D3D11_INPUT_ELEMENT_DESC e[] = {{"P", 0, DXGI_FORMAT_R16G16B16A16_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"U", 0, DXGI_FORMAT_R16G16_FLOAT, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"I", 0, DXGI_FORMAT_R8G8B8A8_UINT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"K", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0}}; dev->CreateInputLayout(e, 4, b->GetBufferPointer(), b->GetBufferSize(), &il);
        const limbs::Packed his = armOf(-.9f, -.5f); std::vector<uint16_t> idx; for (int d = 0; d < 3; d++) for (int i = 0; i < 12; i++) idx.push_back(his.idx[size_t(i) % 6]); ID3D11Buffer *vb = buffer(his.data.data(), his.data.size(), D3D11_BIND_VERTEX_BUFFER), *ib = buffer(idx.data(), idx.size() * 2, D3D11_BIND_INDEX_BUFFER);
        tex::Image red = grey, green = grey; for (size_t i = 0; i < red.px.size(); i += 4) { red.px[i + 1] = red.px[i + 2] = 10; green.px[i] = green.px[i + 2] = 10; } ID3D11ShaderResourceView *mine = makeView(tex::encodeDds(red, false, 9), false), *theirs = makeView(tex::encodeDds(green, false), false), *none = nullptr;
        float down = 0, faceAt = 0; bool me = true, someone = false, shadows = false, head = false; ID3D11PixelShader* paint = psh; auto arms = [&] {
            const float sky_[4] = {.35f, .6f, .85f, 1}; ctx->OMSetRenderTargets(1, &rtv, nullptr); ctx->ClearRenderTargetView(rtv, sky_); D3D11_VIEWPORT vp{0, 0, 1280, 720, 0, 1}; ctx->RSSetViewports(1, &vp); ctx->RSSetState(rs); ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); ctx->PSSetShader(paint, nullptr, 0); ctx->PSSetSamplers(0, 1, &smp); ctx->VSSetShader(v, nullptr, 0); ctx->IASetInputLayout(il); const UINT st = 20, of = 0; ctx->IASetVertexBuffers(0, 1, &vb, &st, &of); ctx->IASetIndexBuffer(ib, DXGI_FORMAT_R16_UINT, 0); ctx->VSSetConstantBuffers(3, 1, &numbers[1][0]); ctx->VSSetConstantBuffers(5, 1, &numbers[1][1]);
            for (int dark = 0; dark < (shadows ? 2 : 1); dark++) for (int who = 0; who < 2; who++) {
                if (!(who ? someone : me)) continue;
                float place[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, who ? 1.4f : 0, 0, 0, 1}, bones[624] = {}; for (int k = 0; k < 52; k++) for (int i = 0; i < 3; i++) bones[k * 12 + i * 5] = 1; if (!who) bones[12 + 7] = -down;
                ctx->UpdateSubresource(numbers[1][0], 0, nullptr, place, 0, 0); ctx->UpdateSubresource(numbers[1][1], 0, nullptr, bones, 0, 0); ctx->PSSetShaderResources(0, 1, dark ? &none : who ? &theirs : &mine);
                if (dark) ctx->DrawIndexed(12, 24, 0); else { ctx->DrawIndexed(6, 0, 0); ctx->DrawIndexed(9, 12, 0); }
            }
            if (head) for (int face = 0; face < 2; face++) {  // the face has a place of its own and a picture that is the game's
                float place[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, face ? faceAt : 0, 0, 0, 1}, bones[624] = {}; for (int k = 0; k < 52; k++) for (int i = 0; i < 3; i++) bones[k * 12 + i * 5] = 1;
                ctx->UpdateSubresource(numbers[1][0], 0, nullptr, place, 0, 0); ctx->UpdateSubresource(numbers[1][1], 0, nullptr, bones, 0, 0); ctx->PSSetShaderResources(0, 1, face ? &theirs : &mine); ctx->DrawIndexed(face ? 18 : 15, face ? 6 : 0, 0);
            }
            ID3D11Buffer* now; UINT a, o; ctx->IAGetVertexBuffers(0, 1, &now, &a, &o); CHECK(now == vb && a == 20 && !o); if (now) now->Release(); DXGI_FORMAT f; ctx->IAGetIndexBuffer(&now, &f, &o); CHECK(now == ib); if (now) now->Release();
            D3D11_MAPPED_SUBRESOURCE m; ctx->CopyResource(probe, bb); if (SUCCEEDED(ctx->Map(probe, 0, D3D11_MAP_READ, 0, &m))) { for (int i = 0; i < 3; i++) { left[i] = ((uint8_t*)m.pData)[108 * m.RowPitch + 192 * 4 + i]; right[i] = ((uint8_t*)m.pData)[108 * m.RowPitch + 1088 * 4 + i]; below[i] = ((uint8_t*)m.pData)[612 * m.RowPitch + 1088 * 4 + i]; } ctx->Unmap(probe, 0); } fake::show(sc); };
        auto times = [&](int n) { for (int i = 0; i < n; i++) { messages(); arms(); Sleep(5); } }; auto is = [](const int* c, int r, int g, int b_) { return std::abs(c[0] - r) < 25 && std::abs(c[1] - g) < 25 && std::abs(c[2] - b_) < 25; };
        times(4); CHECK(sky(left) && is(right, 200, 10, 10)); down = 1.4f; times(1); CHECK(sky(left) && sky(right) && is(below, 200, 10, 10));                      // the other shape, moved by the game's bones
        shadows = true; times(2); CHECK(sky(left) && sky(right) && is(below, 0, 0, 0)); someone = true; times(2); CHECK(sky(left) && is(right, 0, 0, 0) && is(below, 0, 0, 0));   // the shadow has the new shape too, and someone else's stays as it was
        shadows = false; times(1); CHECK(is(right, 10, 200, 10) && is(below, 200, 10, 10)); me = false; times(1); CHECK(is(right, 10, 200, 10) && sky(below) && sky(left)); CHECK(sm::readFile("SurvivalMode/log.txt").find("is drawn in place of the game's") != std::string::npos);
        someone = false; head = true; faceAt = .7f; times(2); CHECK(is(right, 200, 10, 10) && is(left, 10, 200, 10));  // another head, and the face where that one has it
        faceAt = 0; times(3); CHECK(is(right, 200, 10, 10) && is(left, 10, 200, 10) && !sky(left)); head = false; times(4); CHECK(sky(left) && sky(right)); CHECK(sm::readFile("SurvivalMode/log.txt").find("a face is on a head") != std::string::npos);
        {   // The game's body has pictures of how its surface is tilted and how glossy it is. They are of no use on another shape: that has an even surface, as glossy as the game's is on average
            const char lit[] = "Texture2D layer0_sampler:register(t0);Texture2D surface_sampler:register(t4);Texture2D specular_sampler:register(t11);SamplerState s:register(s0);float4 ps(float4 p:SV_Position,float2 u:U):SV_Target{return float4(surface_sampler.SampleLevel(s,u,0).xy,specular_sampler.SampleLevel(s,u,0).x+layer0_sampler.Sample(s,u).x*.0001,1);}";
            ID3DBlob *pb = nullptr, *no = nullptr; D3DCompile(lit, sizeof lit - 1, nullptr, nullptr, nullptr, "ps", "ps_4_0", 0, 0, &pb, &no); if (!pb) { printf("%s\n", no ? (char*)no->GetBufferPointer() : "?"); return 2; } ID3D11PixelShader* tilted = nullptr; dev->CreatePixelShader(pb->GetBufferPointer(), pb->GetBufferSize(), nullptr, &tilted);
            tex::Image tilt = grey, gloss = grey; for (size_t i = 0; i < tilt.px.size(); i += 4) { tilt.px[i] = 220; tilt.px[i + 1] = 40; tilt.px[i + 2] = 200; const uint8_t g = i / 4 % 8 < 4 ? 240 : 40; gloss.px[i] = gloss.px[i + 1] = gloss.px[i + 2] = g; }
            ID3D11ShaderResourceView *bump = makeView(tex::encodeDds(tilt, false), false), *shine = makeView(tex::encodeDds(gloss, false), false), *is4 = nullptr, *is11 = nullptr; ctx->PSSetShaderResources(4, 1, &bump); ctx->PSSetShaderResources(11, 1, &shine);
            down = 0; me = true; someone = false; paint = tilted; times(3); CHECK(is(right, 128, 128, 140)); ctx->PSGetShaderResources(4, 1, &is4); ctx->PSGetShaderResources(11, 1, &is11); CHECK(is4 == bump && is11 == shine); is4->Release(); is11->Release();
            printf("  an even surface: %d %d %d\n", right[0], right[1], right[2]); me = false; someone = true; times(3); CHECK(std::abs(right[0] - 220) < 25 && std::abs(right[1] - 40) < 25);  // someone else's stays as it is
            CHECK(sm::readFile("SurvivalMode/log.txt").find("have an even surface (pictures 810)") != std::string::npos); ID3D11ShaderResourceView* gone[12] = {}; ctx->PSSetShaderResources(0, 12, gone); ctx->PSSetShader(psh, nullptr, 0);
        }
    }
    // The game's way of drawing: a first pass that writes color, direction and surface, with the light in named buffers.
    auto worn = [&](auto&& wait) {
        auto log = [] { return sm::readFile("SurvivalMode/log.txt"); };
        const char lit[] = "cbuffer g_CameraVS_CB:register(b0){float4 cam[14];};cbuffer g_InstanceVS_CB:register(b3){row_major float4x4 w;};cbuffer g_SkinningVS_CB:register(b5){float4 b[156];};cbuffer g_LightsVS_CB:register(b6){float4 l[7];};cbuffer g_MiscGroup1VS_Frequent_CB:register(b7){float4 m[4];};"
            "cbuffer g_MaterialPS_CB:register(b0){float4 mat[29];};cbuffer g_LightsPS_CB:register(b1){float4 sun[5];};cbuffer g_MiscGroupPS_CB:register(b2){float4 eye[18];};TextureCube sceneEnvmap_samplerCube:register(t3);SamplerState s:register(s0);"
            "struct V{float4 p:SV_Position;float3 c:C;};V body(float4 p:P,float2 u:U){V o;float4 a=float4(p.xyz,1);float4 q=mul(float4(dot(a,b[0]),dot(a,b[1]),dot(a,b[2]),1),w);o.p=q.x*cam[0]+q.y*cam[1]+cam[3];o.c=max(0,l[6].xyz)*m[1].xyz;return o;}"
            "struct O{float4 a:SV_Target0,b:SV_Target1,c:SV_Target2;};O first(V v){O o;o.a=float4(v.c*sun[0].xyz*eye[5].y*mat[0].x+sceneEnvmap_samplerCube.SampleLevel(s,float3(0,1,0),0).rgb*.001,1);o.b=0;o.c=.5;return o;}";
        ID3D11VertexShader* bodyVs = nullptr; ID3D11PixelShader* firstPs = nullptr; { ID3DBlob *a = nullptr, *b = nullptr, *why = nullptr; D3DCompile(lit, sizeof lit - 1, nullptr, nullptr, nullptr, "body", "vs_4_0", 0, 0, &a, &why); D3DCompile(lit, sizeof lit - 1, nullptr, nullptr, nullptr, "first", "ps_4_0", 0, 0, &b, &why); if (!a || !b) { printf("%s\n", why ? (char*)why->GetBufferPointer() : "?"); failed++; return; } dev->CreateVertexShader(a->GetBufferPointer(), a->GetBufferSize(), nullptr, &bodyVs); dev->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &firstPs); }
        ID3D11Texture2D *tex[3], *read; ID3D11RenderTargetView* to[3]; { D3D11_TEXTURE2D_DESC d{64, 64, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET, 0, 0}; for (int i = 0; i < 3; i++) { dev->CreateTexture2D(&d, nullptr, &tex[i]); dev->CreateRenderTargetView(tex[i], nullptr, &to[i]); } d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; dev->CreateTexture2D(&d, nullptr, &read); }
        float cam[56] = {}, sh[28] = {}, misc[16] = {}, mat[116] = {}, sun[20] = {}, eye[72] = {}, place[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}, bones[624] = {}; for (int b = 0; b < 52; b++) for (int i = 0; i < 3; i++) bones[b * 12 + i * 5] = 1;
        cam[0] = cam[5] = 1; cam[14] = .5f; cam[15] = 1; cam[16] = cam[21] = cam[26] = 1; cam[30] = -3; for (int i = 0; i < 3; i++) { sh[i * 4 + 3] = .4f; misc[4 + i] = 1; sun[i] = .6f; eye[8 + i * 5] = 1; } sun[10] = 1; sun[19] = 1; eye[21] = 1; mat[0] = 1; mat[16] = .8f; mat[24] = 40; mat[26] = .4f; mat[27] = 1; mat[45] = .04f; misc[7] = 1;
        ID3D11Buffer *vcb[8] = {}, *pcb[3]; auto cb = [&](const float* p, size_t n) { return buffer(p, n, D3D11_BIND_CONSTANT_BUFFER); }; vcb[0] = cb(cam, 224); vcb[3] = numbers[1][0]; vcb[5] = numbers[1][1]; vcb[6] = cb(sh, 112); vcb[7] = cb(misc, 64); pcb[0] = cb(mat, 464); pcb[1] = cb(sun, 80); pcb[2] = cb(eye, 288);
        struct Spot { float light = 0; int c[4] = {}; }; ID3D11PixelShader* pass = firstPs; float away = 0;
        auto draw = [&] {
            const float none[4] = {}; for (auto* t : to) ctx->ClearRenderTargetView(t, none); D3D11_VIEWPORT vp{0, 0, 64, 64, 0, 1}; const UINT st[2] = {8, 12}, of[2] = {0, 0}; ID3D11ShaderResourceView* nothing[8] = {}; ctx->PSSetShaderResources(0, 8, nothing);
            ctx->OMSetRenderTargets(3, to, nullptr); ctx->RSSetViewports(1, &vp); ctx->RSSetState(rs); ctx->IASetInputLayout(lay); ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); ctx->IASetVertexBuffers(0, 2, vbs, st, of); ctx->IASetIndexBuffer(ibuf, DXGI_FORMAT_R16_UINT, 0);
            ctx->VSSetShader(bodyVs, nullptr, 0); ctx->PSSetShader(pass, nullptr, 0); ctx->VSSetConstantBuffers(0, 8, vcb); ctx->PSSetConstantBuffers(0, 3, pcb); ctx->PSSetSamplers(0, 1, &smp); ctx->UpdateSubresource(numbers[1][1], 0, nullptr, bones, 0, 0);
            place[12] = -1.4f; ctx->UpdateSubresource(numbers[1][0], 0, nullptr, place, 0, 0); ctx->DrawIndexed(3, 3, 0); place[12] = away; ctx->UpdateSubresource(numbers[1][0], 0, nullptr, place, 0, 0); ctx->DrawIndexed(3, 3, 0);  // someone nearby, then the player
            ID3D11VertexShader* v; ID3D11PixelShader* p; ID3D11Buffer *b[8], *q[3], *x[2]; ID3D11InputLayout* l; UINT a1[2], a2[2]; ctx->VSGetShader(&v, nullptr, nullptr); ctx->PSGetShader(&p, nullptr, nullptr); ctx->VSGetConstantBuffers(0, 8, b); ctx->PSGetConstantBuffers(0, 3, q); ctx->IAGetInputLayout(&l); ctx->IAGetVertexBuffers(0, 2, x, a1, a2);
            CHECK(v == bodyVs && p == pass && l == lay && !memcmp(b, vcb, sizeof b) && !memcmp(q, pcb, sizeof q) && x[0] == vbs[0] && x[1] == vbs[1] && a1[1] == 12); for (IUnknown* k : std::initializer_list<IUnknown*>{v, p, l, b[0], b[3], b[5], b[6], b[7], q[0], q[1], q[2], x[0], x[1]}) if (k) k->Release();
            ctx->OMSetRenderTargets(1, &rtv, nullptr); };
        auto look = [&](int x, int row = 9) { Spot s; for (int t : {0, 2}) { ctx->CopyResource(read, tex[t]); D3D11_MAPPED_SUBRESOURCE m; ctx->Map(read, 0, D3D11_MAP_READ, 0, &m); const uint8_t* p = (uint8_t*)m.pData + row * m.RowPitch + x * 4; if (!t) { float k = p[3] * .0221837424f; s.light = p[0] / 255.f * k * k; } else for (int i = 0; i < 4; i++) s.c[i] = p[i]; ctx->Unmap(read, 0); } return s; };
        auto until = [&](auto&& f) { return wait(120, [&] { draw(); return f(); }); };
        CHECK(until([&] { return look(54).c[3] == 192; })); const Spot wood = look(54), other = look(9); CHECK(wood.c[0] > wood.c[1] && wood.c[1] > wood.c[2] && wood.light > .01f && wood.light < .6f && other.c[3] != 192);  // brown and lit, on the player and nobody else
        { const Spot l = look(51, 6), w1 = look(57, 6), w2 = look(51, 13); CHECK(l.light > 1 && l.c[3] == 64 && l.c[0] > 200 && w1.light < .6f && w2.light < .6f && w1.c[3] == 192 && w2.c[3] == 192); }  // each piece has the material of its own
        CHECK(until([] { return fake::hat.hidden() && fake::hair.hidden() && fake::cape.hidden(); }) && !fake::torso.hidden() && fake::hat.b[0xB0] == 0x44);  // no hat or hair under a helmet, and one cape is enough
        // Boots a character always has on are under the ones the player wears. Without those both are back, not one of them.
        CHECK(until([] { return fake::boots[0].hidden() && fake::boots[1].hidden(); })); fake::pick("LWSM_place_003"); CHECK(until([] { return !fake::boots[0].hidden() && !fake::boots[1].hidden(); }) && fake::hat.hidden()); fake::pick("LWSM_place_003"); CHECK(until([] { return fake::boots[0].hidden() && fake::boots[1].hidden(); }));
        fake::dress(); CHECK(!fake::hat.hidden()); CHECK(fake::step() && fake::hat.hidden());                                       // another hat is hidden before it is drawn
        { bool flash = false; for (int i = 0; i < 150; i++) { CHECK(fake::step()); frame(1); flash = flash || !fake::hat.hidden(); } CHECK(!flash); }  // also when the player hasn't been in sight for a while
        fake::pick("LWSM_place_008"); CHECK(until([&] { return look(54).c[3] == 64; })); const Spot lava = look(54); printf("wood %.3f (%d %d %d), lava %.3f (%d %d %d)\n", wood.light, wood.c[0], wood.c[1], wood.c[2], lava.light, lava.c[0], lava.c[1], lava.c[2]); CHECK(lava.light > 1 && lava.c[0] > 200 && lava.c[2] < 80);  // gives off light
        { std::set<int> seen; for (int i = 0; i < 60 && seen.size() < 4; i++) { until([] { return true; }); Sleep(120); seen.insert(look(54).c[1]); } CHECK(seen.size() > 3); }                   // and flows. A bright spot can pass by for a few seconds, and looks the same all the while
        pass = psh; draw(); CHECK(!look(54).c[3]); pass = nullptr; draw(); pass = firstPs;                                          // not in the passes that add light
        fake::pick("LWSM_place_008"); CHECK(until([&] { return !look(54).c[3]; })); CHECK(fake::step() && fake::hat.b[0xB0] == 0x40 && fake::hair.b[0xB0] == 0x40);  // back at once
        fake::pick("LWSM_place_001"); away = 1; CHECK(wait(5, [] { return false; }) == false); draw(); CHECK(!look(54).c[3]); away = 0;   // that body isn't where the player is
        {   // The cape of the chestplate is hung on by the game itself: a cape of its own, so with its cloth, and next to what the character has on.
            using namespace fake; auto tint = [&](int m) { const auto t = capes::tintOf(sm::gMaterials[size_t(m)]); return hung && !memcmp(hung->tint, t.data(), 12); }; int at = 0; const int wood = sm::findMaterial("VariedColWood"), lava = sm::findMaterial("Lava");
            CHECK(until([] { return hung && hung->refs == 1; })); if (hung) { memcpy(&at, hung->b + 0x84, 4); CHECK(at == 31 && hung->file == "LWSM_CAPE_TEST" && hung->offset[13] == -.25f && hung->offset[0] == 1 && hung->b[0xB1] == 9 && layerOn == 10 && !hung->hidden() && tint(wood)); } CHECK(!plans && !handles && cape.hidden() && wrongCape.empty());
            { const int n = hangs, t = tints; wait(100, [] { return false; }); CHECK(hangs == n && tints == t); }  // once is enough
            { Hung* old = hung; const int n = hangs; dress(); CHECK(until([&] { return hangs == n + 1 && hung != old && cape.hidden(); })); CHECK(tint(wood) && !plans && !handles); if (old && old != hung) releaseThing(old); }  // the game makes the character's things anew, and it is back
            const int kept = blocks; pick("LWSM_place_002"); CHECK(until([] { return !hung && !cape.hidden(); })); CHECK(!plans && !handles && wrongCape.empty());  // the chestplate is off: so is its cape, and the character's own is back
            capeOn = false; CHECK(until([] { return hung != nullptr; })); { const int n = tints; wait(40, [] { return false; }); CHECK(hung && hung->file == "LWSM_CAPE_PACK" && tints == n && hung->tint[0] == .5f); }  // a cape on the character's own back piece, in the color its file has
            slowFiles = true; pick("LWSM_place_002"); CHECK(until([] { return !hung; })); wait(60, [] { return false; }); CHECK(!hung && plans == 1 && handles == 1); pick("LWSM_place_002"); slowFiles = false; CHECK(until([] { return hung && hung->file == "LWSM_CAPE_PACK"; }));  // changed again while the game was still reading
            pick("LWSM_place_002"); CHECK(until([] { return hung && hung->file == "LWSM_CAPE_TEST"; }) && !plans && !handles); capeOn = true; CHECK(wrongCape.empty() && blocks == kept); if (!wrongCape.empty()) printf("cape: %s\n", wrongCape.c_str());
            // It is drawn by the game's own shaders for its bones and its shape. Only what it looks like is up to the mod, and only where its color says so.
            std::string code(lit, sizeof lit - 1); code += "struct R{float4 p:SV_Position;float3 a:TEXCOORD0;float3 v:TEXCOORD1;float3 n:TEXCOORD2;float3 c:TEXCOORD3;};R robe(float4 p:P,float2 u:U){V b=body(p,u);R o;o.p=b.p;o.a=max(0,l[6].xyz);o.v=float3(p.xy,-3);o.n=float3(0,0,1);o.c=m[1].xyz;return o;}O dyed(R v){O o;o.a=float4(v.c*sun[0].xyz*eye[5].y*mat[0].x+sceneEnvmap_samplerCube.SampleLevel(s,float3(0,1,0),0).rgb*.001,1);o.b=0;o.c=.5;return o;}";
            ID3D11VertexShader *robe = nullptr, *was = bodyVs; ID3D11PixelShader* dyed = nullptr; { ID3DBlob *a = nullptr, *b = nullptr, *why = nullptr; D3DCompile(code.data(), code.size(), nullptr, nullptr, nullptr, "robe", "vs_4_0", 0, 0, &a, &why); D3DCompile(code.data(), code.size(), nullptr, nullptr, nullptr, "dyed", "ps_4_0", 0, 0, &b, &why); if (!a || !b) { printf("%s\n", why ? (char*)why->GetBufferPointer() : "?"); failed++; return; } dev->CreateVertexShader(a->GetBufferPointer(), a->GetBufferSize(), nullptr, &robe); dev->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &dyed); }
            bodyVs = robe; pass = dyed; auto color = [&](float r, float g, float b) { misc[4] = r; misc[5] = g; misc[6] = b; ctx->UpdateSubresource(vcb[7], 0, nullptr, misc, 0, 0); }; auto made = [&](int m, float dim) { const auto t = capes::tintOf(sm::gMaterials[size_t(m)]); color(t[0] * dim, t[1] * dim, t[2] * dim); };
            color(.6f, .3f, .1f); until([] { return true; }); draw(); const Spot dye = look(9); CHECK(dye.c[0] == dye.c[1] && dye.c[1] == dye.c[2]);  // any other cape stays as the game draws it
            made(lava, 1); draw(); const Spot hot = look(9); made(wood, 1); draw(); const Spot plank = look(9); made(wood, .7f); draw(); const Spot dim = look(9); printf("capes: lava %.3f (%d %d %d), wood %.3f (%d %d %d)\n", hot.light, hot.c[0], hot.c[1], hot.c[2], plank.light, plank.c[0], plank.c[1], plank.c[2]);
            CHECK(hot.light > 1 && hot.c[0] > 200 && hot.c[2] < 80 && plank.c[0] > plank.c[1] && plank.c[1] > plank.c[2] && plank.light < .6f && dim.c[0] == plank.c[0]); color(1, 1, 1); draw(); { const Spot q = look(9); CHECK(q.c[0] == dye.c[0]); }
            bodyVs = was; pass = firstPs; draw(); CHECK(log().find("the game's cape LWSM_CAPE_TEST is on the player, in place 31") != std::string::npos && log().find("a cape made of Lava is drawn") != std::string::npos);
        }
        const std::string l = sm::readFile("SurvivalMode/log.txt"); CHECK(l.find("with the game's light: solid") != l.npos && l.find("the material shaders are ready") != l.npos);
    };
    // Nothing is identified yet: other objects must be left alone even though a weapon is equipped.
    other.set(48); CHECK(other.hp() == 48);
    if (!unknownVersion) {  // recognised by the marker value alone
        *(int*)(marked.data + 0x7C) = 0x3C003266;
        int left = 0; for (int i = 0; i < 4; i++) { marked.hp() = 6; marked.set(5); left += marked.hp(); }
        CHECK(left == 20 || left == 21);
    }
    if (unknownVersion) *(int*)(player.data + 0x7C) = 0x3C003266;
    else { player.handle[12] = &fake::mine; enemy.handle[12] = &fake::theirs; }  // the game knows whose health it is
    if (unknownVersion) {
        player.set(11); CHECK(player.hp() == 11); game_setStuds(&studs, 50); CHECK(studs.real == 50 && studs.shown == 50);
        fake::loadItems(9999); CHECK(fake::records == 4 && fake::savedOnes == 4); CHECK(sm::readFile("SurvivalMode/log.txt").find("backpack isn't used") != std::string::npos);
        CHECK(!memcmp(before, fake::image, 0x1200000)); fake::end();
        frame(5); printf(failed ? "%d FAILED\n" : "unknown version: game untouched, no crash\n", failed); return failed;
    }
    // The game's own backpack, chests and characters. Nothing happens until the player has been there for a while.
    auto log = [] { return sm::readFile("SurvivalMode/log.txt"); }; auto wait = [&](int most, auto&& until) { for (int i = 0; i < most; i++) { CHECK(fake::step()); frame(1); if (until()) return true; } return false; };
    fake::loadItems(9999); const int kinds = quests ? 8 : 4; CHECK(fake::records == 61 + kinds && fake::savedOnes == kinds); CHECK(log().find("the game has loaded its items: " + std::to_string(kinds) + ", and 61 of the mod's, 61 of them kept out of saved games") != std::string::npos);
    CHECK(!fake::visible("LWSM_place_001") && !fake::visible("LWSM_place_050") && !fake::visible("LWSM_like_001") && fake::visible("Apple"));  // empty places never show
    { void* none = nullptr; memcpy(fake::controls + 0x20, &none, 8); wait(30, [] { return false; }); CHECK(!fake::have("LWSM_place_001") && log().find("character is found") == std::string::npos); void* stranger = (void*)0x123450; memcpy(fake::controls + 0x20, &stranger, 8); wait(5, [] { return false; }); CHECK(log().find("character is found") == std::string::npos); void* w = fake::who; memcpy(fake::controls + 0x20, &w, 8); }  // nobody to give things to, or someone the game doesn't know
    CHECK(wait(20, [] { return true; }) && fake::label("LWSM_place_001").empty()); CHECK(wait(900, [] { return fake::have("LWSM_place_001") == 2; }));
    CHECK(fake::label("LWSM_place_001") == "Wood Helmet" && fake::label("LWSM_place_008") == "Lava Helmet" && fake::have("LWSM_place_008") == 2 && fake::have("LWSM_place_004") == 2 && fake::visible("LWSM_place_004") && fake::label("LWSM_place_004") == "Wood Sword");
    CHECK(!fake::have("LWSM_place_005") && !fake::visible("LWSM_place_005") && !fake::visible("LWSM_place_006") && !fake::visible("LWSM_like_001") && fake::have("Apple") == 2 && fake::visible("Apple") && fake::visible("Sword"));  // what the player doesn't own is out of sight, and the game's own things are left alone
    // The places are what the player has now, with their own names, pictures and models, and stay out of the game's saved games.
    CHECK(fake::likeSword("LWSM_place_004") && fake::cleared == 5 && fake::text("LWSM_place_004", 0x428) == "LWSM\\M104_8195" && fake::text("LWSM_place_004", 0x430) == "item" && fake::picture("LWSM_place_004") == "Icons/LWSM\\I8195" && fake::picture("LWSM_place_005") == "Icons/LWSM_place_005" && fake::text("LWSM_place_001", 0x428) != fake::text("LWSM_place_008", 0x428) && fake::text("Sword", 0x428) == "LWSM\\M100" && fake::blocks == 6);
    for (const char* n : {"LWSM_place_001", "LWSM_place_004", "LWSM_place_008"}) CHECK(fake::owned[n].package == -1 && !fake::news.count(n));  // from the saved game, so nothing the player has to be told
    CHECK(fake::owned["Apple"].package == 0); CHECK(log().find("the player's character is found") != std::string::npos && log().find("5 of the player's 5 weapons and pieces of armor are in the backpack") != std::string::npos);
    fake::driving = true; fake::owned.erase("LWSM_place_008"); CHECK(wait(60, [] { return fake::have("LWSM_place_008") == 2; })); fake::driving = false;  // in a vehicle the player is still there
    CHECK(fake::icon("LWSM_part.Cap", false, "icons\\LWSM\\parts1.tsh") && fake::icon("LWSM_kai", true, "icons\\LWSM\\parts0.tsh") && fake::icon("Pirate_Hat", false, "icons\\customiserparts\\icontpage_hat.tsh") && fake::icon("Cowboy", true, "loaded") && fake::icon("LWSM_other", true, "loaded"));
    // Every item in every material is a model of its own to the game, made of the one file that is there.
    { using namespace fake; const std::string dir = "CHARS\\MISC\\ITEMS\\"; const auto shape = stored(false), skin = stored(true); auto differ = [](const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) { std::set<size_t> d; if (a.size() == b.size()) for (size_t i = 0; i < a.size(); i++) if (a[i] != b[i]) d.insert(i); return d; };
      for (size_t piece : {7, 24, 402, 4096, 1000000}) {
          auto a = load(dir + "LWSM\\M104_8195_DX11.GSC", piece), b = load(dir + "LWSM\\M104_8195_DX11.NXG_TEXTURES", piece), c = load("chars/misc/items/lwsm/m104_9000_dx11.nxg_textures", piece); CHECK(lastFound == "chars/misc/items/lwsm/m104_dx11.nxg_textures");
          CHECK(differ(a, shape) == std::set<size_t>({333, 334, 335})); { const auto d = differ(b, skin); CHECK(b.size() == skin.size() && c.size() == skin.size() && d.count(21) + d.count(22) + d.count(23) == 3); for (size_t i : d) if ((i < 21 || i > 23) && (i < kPic + 128 || i >= skin.size() - 40)) CHECK(!"only the ids and the picture change"); }
          for (size_t i : {400, 33168, 41360}) CHECK(models::findMark(&b[i]) == 8195 && models::findMark(&c[i]) == 9000);
          { tex::Image im; CHECK(tex::decode(std::vector<uint8_t>(b.begin() + kPic, b.end() - 40), im) && im.w == models::kSkin); int sum[3] = {}; for (int y = 60; y < 200; y++) for (int x = 60; x < 200; x++) for (int k = 0; k < 3; k++) sum[k] += im.px[size_t(y * im.w + x) * 4 + size_t(k)]; for (int& v : sum) v /= 140 * 140; if (piece == 4096) printf("on the model: wood %d %d %d\n", sum[0], sum[1], sum[2]); CHECK(sum[0] > sum[2] + 25 && sum[0] > sum[1]); }
          CHECK(a.size() == 700 && !memcmp(&a[333], &b[21], 16) && memcmp(&b[21], &c[21], 16)); CHECK(load(dir + "LWSM\\M104_DX11.GSC", piece) == shape && load("ICONS\\APPLE_DX11.TEX", piece) == empty());
      }
      // And the picture the game shows for it is of that item, in that material.
      auto shown = [](const std::string& place, size_t piece) { const std::string f = "ICONS\\" + picture(place.c_str()).substr(6) + "_DX11.TEX"; auto d = load(f, piece); tex::Image im; CHECK(lastFound == "ICONS\\LWSM\\I_DX11.TEX" && d.size() == empty().size() && d != empty() && tex::decode(d, im) && im.w == models::kPicture); im.px.resize(size_t(models::kPicture * models::kPicture) * 4); return im; };
      const auto wooden = shown("LWSM_place_004", 4096), hot = shown("LWSM_place_008", 7); CHECK(wooden.px == shown("LWSM_place_004", 13).px && wooden.px == shown("LWSM_place_001", 100000).px); auto px = [](const tex::Image& im, int at) { return &im.px[size_t(at * im.w + at) * 4]; };
      CHECK(!px(wooden, 0)[3] && !px(wooden, 127)[3] && px(wooden, 64)[3] > 250 && px(hot, 64)[3] > 250); { const uint8_t *a = px(wooden, 64), *b = px(hot, 64); printf("pictures: wood %d %d %d, lava %d %d %d\n", a[0], a[1], a[2], b[0], b[1], b[2]); CHECK(a[0] > a[2] + 15 && b[0] > a[0] + 20); }
      CHECK(load("ICONS\\LWSM\\I20000_DX11.TEX", 64) == empty() && load("ICONS\\LWSM\\I_DX11.TEX", 64) == empty() && load("ICONS\\LWSM\\I77_DX11.TEX", 64).empty() && log().find("the game reads its first picture of an item") != std::string::npos && log().find("the game reads its first picture on a model (Sword in Wood") != std::string::npos);
      CHECK(load(dir + "LWSM\\M999_8195_DX11.GSC", 64).empty() && load(dir + "OTHER\\M104_8195_DX11.GSC", 64).empty() && load(dir + "LWSM\\M104_12_DX11.GSC", 64).empty()); }
    enemy.hp() = 100; for (int i = 0; i < 8; i++) enemy.set(enemy.hp() - 1); CHECK(enemy.hp() == 92);  // empty hands
    fake::pick("LWSM_place_004"); CHECK(fake::inHand() == "LWSM_place_004"); wait(60, [] { return false; });
    fake::pick("LWSM_place_001"); player.hp() = 12; { int lost = 0; for (int i = 0; i < 12; i++) { player.hp() = 12; player.set(11); lost += 12 - player.hp(); } CHECK(lost == 9 || lost == 10); if (failed) printf("lost %d\n", lost); }  // off: 17% less instead of 23%
    fake::pick("LWSM_place_001"); CHECK(fake::inHand() == "LWSM_place_004" && log().find("backpack is in use: 60 of 60 places there, 0 of ") != std::string::npos);
    if (!interactive && !tools && !drops && !life) worn(wait);
    // The save file for this run starts with survival on and the Wood set: 23% protection, +25% damage.
    int lost = 0; notified = 0;
    for (int i = 0; i < 36; i++) { player.hp() = 12; player.set(11); lost += 12 - player.hp(); }
    CHECK(lost == 27 || lost == 28); if (failed) printf("lost %d\n", lost); CHECK(notified > 0);
    player.hp() = 12; player.set(0); CHECK(player.hp() == 0);
    player.set(12); CHECK(player.hp() == 12);
    enemy.hp() = 100; for (int i = 0; i < 8; i++) enemy.set(enemy.hp() - 1); CHECK(enemy.hp() == 90);

    game_setStuds(&bricks, 1); game_setStuds(&bricks, 2); CHECK(bricks.real == 2);
    for (int i = 1; i < 9; i++) game_setStuds(&bricks, i * 10);
    CHECK(log().find("stud counter identified") == std::string::npos); count(studs);  // counts in tens too, but isn't the player's studs
    game_setStuds(&studs, 5000); CHECK(studs.real == 5000 && studs.shown == 5000);
    CHECK(studs.state == 2); studs.state = 7; game_setStuds(&studs, 5010); CHECK(studs.state == 7);  // flags survive the hook
    const bool chests = argc > 1 && !strcmp(argv[1], "chests");
    if (!interactive && !chests && !tools && !drops && !life) {
        // Everything that digs or blasts, with the exact number of cells it changes, and what doesn't count: building, painting and other people.
        using namespace fake; CHECK(memcmp(before, image, 0x1200000)); static Column col[8]; for (auto& c : col) { std::vector<uint8_t> v(4096, AIR); for (int y = 0; y < 100; y++) v[size_t(y)] = y < 90 ? STONE : GRASS; store(c, v); }
        auto on = [&](int n, int base, int height, uint8_t type) { Palette p; for (int i = 0; i < n; i++) p.push_back({&col[i], base, height, type}); return p; };
        auto have = [&](const char* id) { frame(130); std::string t = sm::readFile("SurvivalMode/saves/slot1.txt"), k = std::string("cells ") + id + " "; size_t p = t.find(k); return p == t.npos ? 0 : atoi(t.c_str() + p + k.size()); };
        takeOutTool(0); CHECK(step()); int stone = 4800, grass = 0; CHECK(have("Stone") == stone && have("Grass_Plains") == grass);
        change(0xBD5DC0, on(4, 95, 5, AIR)); grass += 20; CHECK(have("Grass_Plains") == grass);                                    // spade, pickaxe
        change(0xBD71C0, on(4, 85, 40, AIR), 0x20, true); grass += 20; stone += 20; CHECK(have("Grass_Plains") == grass && have("Stone") == stone);  // pneumatic hammer: only what is there counts, not the air above
        change(0x118FE10, on(8, 80, 20, AIR)); grass += 40; stone += 60; CHECK(have("Grass_Plains") == grass && have("Stone") == stone);   // explosion
        change(0x1188C80, on(8, 78, 2, AIR)); change(0x1070290, on(8, 77, 1, AIR), 0x20, true); stone += 24;                      // things that dig where they land, a vehicle's drill
        direct(0x1070290, on(8, 76, 1, AIR)); direct(0x142B840, on(8, 75, 1, AIR)); stone += 16; CHECK(have("Stone") == stone);    // a vehicle's blade, something big thrown
        direct(0x1070290, on(1, 75, 5, STONE)); change(0x106F840, on(1, 70, 2, GRASS), 9); CHECK(have("Stone") == stone && have("Grass_Plains") == grass);  // what vehicles leave behind isn't paid for
        change(0, on(2, 80, 10, STONE), SPHERE, true); CHECK(cells(col[1])[85] == STONE); change(0, on(2, 80, 10, AIR), UNDO); change(0, on(2, 80, 10, STONE)); change(0, on(2, 80, 10, AIR)); CHECK(cells(col[1])[85] == AIR && have("Stone") == stone);  // building, taking it back, and taking away with a tool
        change(0, on(1, 60, 3, LAVA), 9); CHECK(cells(col[0])[60] == LAVA && cells(col[0])[62] == LAVA && have("Lava") == 0);      // painting takes nothing, whether the player has it or not
        { auto v = cells(col[7]); for (int y = 0; y < 3; y++) v[size_t(y)] = LAVA; v[10] = ODD; store(col[7], v); } Palette seven{{&col[7], 0, 3, AIR}, {&col[7], 10, 1, AIR}}; change(0xBD5DC0, seven); CHECK(have("Lava") == 3);
        change(0, on(3, 60, 3, LAVA), 9); change(0, on(3, 60, 3, STONE), 0x27); change(0, on(3, 60, 3, STONE), UNDO); CHECK(cells(col[2])[60] == STONE && have("Lava") == 3 && have("Stone") == stone);
        remote(on(8, 50, 5, AIR)); direct(0, on(8, 40, 5, AIR)); direct(0x10C17B0, on(8, 35, 3, AIR), true); CHECK(cells(col[3])[52] == AIR && cells(col[3])[42] == AIR && have("Stone") == stone);  // another player, the game itself, and a preview
        session[0x5A18] = 1; change(0, on(2, 30, 2, LAVA)); CHECK(cells(col[1])[30] == LAVA && have("Lava") == 3); session[0x5A18] = 0;   // together with others the world has to stay the same for all

        // What a character always has on doesn't wear out. The player's helmet does, and is gone from the backpack.
        for (int i = 0; i < 40; i++) { player.hp() = 12; player.set(11); }
        CHECK(wait(60, [] { return !fake::have("LWSM_place_003"); }) && wait(60, [] { fake::step(); return !fake::boots[0].hidden() && !fake::boots[1].hidden(); }));  // the leggings broke as well
        frame(3); CHECK(sky(left) && brown(right)); CHECK(wait(60, [] { return !fake::have("LWSM_place_001"); }) && !fake::visible("LWSM_place_001"));
    }
    if (tools) {  // Every click reaches the game, whatever is on the screen or in hand.
        using namespace fake;
        auto click = [&](DWORD down, DWORD up, int vk) { mouse_event(down, 0, 0, 0, 0); frame(2); const bool seen = GetAsyncKeyState(vk) & 0x8000; mouse_event(up, 0, 0, 0, 0); frame(1); CHECK(!(GetAsyncKeyState(vk) & 0x8000)); return seen; };
        auto clicks = [&] { for (int i = 0; i < 5; i++) CHECK(click(MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_LEFTUP, VK_LBUTTON) && click(MOUSEEVENTF_RIGHTDOWN, MOUSEEVENTF_RIGHTUP, VK_RBUTTON)); for (int i = 0; i < 3; i++) { keybd_event(VK_SPACE, 0, 0, 0); bool seen = false; for (int k = 0; k < 10 && !seen; k++) { frame(1); seen = GetAsyncKeyState(VK_SPACE) & 0x8000; } CHECK(seen); keybd_event(VK_SPACE, 0, KEYEVENTF_KEYUP, 0); frame(1); } };
        auto out = [&](int kind) { takeOutTool(kind); CHECK(step()); }; auto text = [&] { frame(130); return sm::readFile("SurvivalMode/saves/slot1.txt"); }; 
        SetForegroundWindow(w); SetCursorPos(640, 360); frame(5); clicks(); for (int kind : {7, 8, 0}) { out(kind); clicks(); }
        static Column ground; { std::vector<uint8_t> v(4096, AIR); std::fill(v.begin(), v.begin() + 90, uint8_t(STONE)); store(ground, v); }
        // The Discovery, Landscape, Copy, Build and Paint Tool do what they do without the mod: as often and as fast as the player likes, without
        // bricks, without wearing out, and nothing comes of what they change. The mod isn't in the way of putting things down and picking them up at all.
        {
            auto same = [&] { std::string s = text(); const size_t p = s.find("tally alive"); if (p != s.npos) s.erase(p, s.find('\n', p) - p); return s; }; const std::string before = same(); const size_t lines = log().size(); Tool* const theirs[] = {&lifter, &builder, &builder, &things, &copier}; const int kinds[] = {0, 7, 9, 8, 10}; CHECK(before.find("_tool") == std::string::npos);
            for (int k = 0; k < 5; k++) {
                out(kinds[k]); acts = 0; for (int what : {0, 1, 2}) for (int i = 0; i < 200; i++) CHECK(use(*theirs[k], what, i % 2)); CHECK(acts == 600);
                const int y = 100 + k * 10; change(0, Palette{{&ground, y, 5, LAVA}}); CHECK(cells(ground)[size_t(y)] == LAVA); change(0, Palette{{&ground, y, 5, STONE}}, 9); CHECK(cells(ground)[size_t(y)] == STONE); change(0, Palette{{&ground, y, 5, AIR}}); CHECK(cells(ground)[size_t(y)] == AIR); change(0, Palette{{&ground, y, 5, STONE}}, UNDO); change(0, Palette{{&ground, 20, 5, AIR}}, UNDO); change(0, Palette{{&ground, 20, 5, STONE}});  // built, painted, taken away, undone
            }
            putDowns = pickUps = 0; out(8); for (int i = 0; i < 40; i++) CHECK(putDown(things) && pickUp(things)); CHECK(putDowns == 40 && pickUps == 40); room = false; CHECK(!putDown(things)); room = true; out(-1);
            for (uint32_t at_ : {0x10B8730u, 0x10B6270u, 0xC859C0u, 0xC85C10u, 0xC84DE0u}) CHECK(image[at_] != 0xE9 && image[at_] != 0xFF);  // the game's own code there is as it was
            if (same() != before || log().size() != lines) printf("before\n%s\nnow\n%s\n%s\n", before.c_str(), same().c_str(), log().substr(lines).c_str()); CHECK(same() == before && log().size() == lines && !lyingBricks());
            out(-1); change(0x118FE10, Palette{{&ground, 20, 24, AIR}}); CHECK(same() != before);                                      // an explosion does count, with the same ground and the same player
        }
        CHECK(!flies(who) && !flights && flies(fake::other) && flights == 1);                                                             // the player stays on the ground, everyone else flies
        // A saved game without survival mode: every tool does what it does without the mod, as often and as fast as the player likes, and with
        // the game changing the ground from another thread while the tool is at work.
        sm::writeFile("SurvivalMode/saves/slot2.txt", "enabled 0\nversion 2\ntools 1\nsaved 1\n"); slot(1, 3); { const DWORD end = GetTickCount() + 2500; while (GetTickCount() < end) { CHECK(step()); frame(1); } } CHECK(log().find("survival mode for saved game 2 goes on: it is off") != std::string::npos);
        static Column plain; static std::atomic<int> dug, late; { std::vector<uint8_t> v(4096, AIR); std::fill(v.begin(), v.begin() + 900, uint8_t(STONE)); store(plain, v); }
        const std::string kept = sm::readFile("SurvivalMode/saves/slot2.txt"); acts = putDowns = pickUps = flights = 0; int used = 0; Tool* const all[] = {&lifter, &builder, &copier, &things}; const int kinds[] = {0, 7, 10, 8};
        meanwhile = [] { static int y = 890; const int before = dug; std::thread t([] { change(0, Palette{{&plain, y--, 1, AIR}}); dug++; }); const DWORD end = GetTickCount() + 1000; while (dug == before && GetTickCount() < end) Sleep(1); late += dug == before; t.detach(); };
        for (int k = 0; k < 4; k++) { things.doing() = 0; out(kinds[k]); for (int i = 0; i < 3; i++, used++) CHECK(use(*all[k], 0, true)); } meanwhile = nullptr; printf("off: %d uses, the ground changed %d times, %d too late\n", acts, int(dug), int(late)); CHECK(acts == used && dug == used && !late);
        for (size_t k = 0; k < 4; k++) { out(kinds[k]); for (int i = 0; i < 200; i++) CHECK(use(*all[k], 0, true)); }
        CHECK(acts == used + 800 && flies(who) && flights == 1); frame(130); CHECK(sm::readFile("SurvivalMode/saves/slot2.txt") == kept); out(-1);
    }
    if (quests) {
        using namespace fake; auto pass = [&](double s) { const DWORD end = GetTickCount() + DWORD(s * 1000); while (GetTickCount() < end) { CHECK(step()); frame(1); } };
        {   // What the game gives for good becomes gear, but not what there is a number of. Quests still count it, and get it.
            auto text = [&] { return sm::readFile("SurvivalMode/saves/slot2.txt"); }; auto gear = [&](const char* n) { const std::string t = text(), k = std::string("\nitem game_") + n + " "; int c = 0; for (size_t p = 0; (p = t.find(k, p)) != t.npos; p++) c++; return c; };
            auto place = [&](const std::string& n) { for (auto& t : types) if (!strncmp(t.b + 0x10, "LWSM_place", 10) && have(t.b + 0x10) >= 2) { const std::string l = label(t.b + 0x10); if (l.size() > n.size() && l.compare(l.size() - n.size(), n.size(), n) == 0) return std::string(t.b + 0x10); } return std::string(); };
            slot(0, 3); pass(1.5); for (const char* n : {"Torch", "Lamp", "Grenade"}) owned[n] = {n, 2}; sm::writeFile("SurvivalMode/saves/slot2.txt", "enabled 1\nversion 2\ntools 1\ncells Stone 1200\nsaved 1\n"); slot(1, 3); pass(5.5);
            printf("a torch is a %s now\n", place("Torch").empty() ? "thing nobody has" : label(place("Torch").c_str()).c_str()); CHECK(have("Torch") < 2 && have("Lamp") < 2 && have("Grenade") == 2 && !place("Torch").empty() && !place("Lamp").empty() && place("Grenade").empty() && gear("torch") == 1 && gear("lamp") == 1 && text().find("\ntheirs 1 Torch") != std::string::npos);
            auto owns = [&](uint32_t who_, const char* n) { return ((uint8_t (*)(List*, ItemType*, uintptr_t))from(who_, 0x13910D0))(&owned, typeNamed(n), 0); }; CHECK(owns(0x1510000, "Torch") && owns(0x1510000, "Candle") && !owns(0xB00000, "Torch"));
            struct { void *back, *next; const char* name; } n[3] = {{nullptr, &n[1], nullptr}, {&n[0], &n[2], "Candle"}, {&n[1], nullptr, nullptr}}; uint8_t wish[0x200] = {}, group[0x100] = {}; void *g = group, *first_ = &n[0], *last_ = &n[2]; memcpy(wish + 0xF0, &g, 8); memcpy(group + 0x78, &first_, 8); memcpy(group + 0x80, &last_, 8);
            CHECK(at<uint8_t (*)(uint8_t*, uint8_t*)>(0x15154D0)(wish, who) == 1 && have("Torch") >= 2); pass(1.3); CHECK(have("Torch") >= 2 && gear("torch") == 1); owned.erase("Torch"); pass(2.6); CHECK(!gear("torch") && place("Torch").empty() && log().find("Torch was given away") != std::string::npos && !owns(0x1510000, "Torch"));
            CHECK(at<uintptr_t (*)(List*, ItemType*, uintptr_t, uintptr_t)>(0x1391E50)(&owned, typeNamed("Lamp"), 0, 0) == 1); pass(2.6); CHECK(!gear("lamp") && place("Lamp").empty());
            // Something that only works with a lamp takes the one that is gear, and nothing when there is none.
            owned["Lamp"] = {"Lamp", 2}; pass(3.6); CHECK(gear("lamp") == 1 && have("Lamp") < 2); auto works = [&] { int state = 3; uint8_t ask = 1, a[16] = {}; at<uintptr_t (*)(uint8_t*, uint8_t*, uint8_t*, int*, uint8_t*)>(0xB8E880)(a, who, a, &state, &ask); return !state; }; CHECK(works() && have("Lamp") < 2); pass(2.6); CHECK(!gear("lamp") && place("Lamp").empty() && !works());
            // What a chest has falls out made of something, and is gear once it is picked up.
            { lying.clear(); chest = "Lamp"; for (int i = 0; i < 400 && open() != "Lamp"; i++) {} openChest(typeNamed("Lamp")); pass(.5); CHECK(lying.size() == 1 && lying[0].type.compare(0, 10, "LWSM_place") == 0 && have("Lamp") < 2 && !gear("lamp")); const std::string l = lying.empty() ? "" : label(lying[0].type.c_str()); printf("out of the chest falls a %s\n", l.c_str()); CHECK(l.size() > 5 && l.compare(l.size() - 5, 5, " Lamp") == 0); chest = ""; lying.clear(); }
            {   // Someone on one of the game's lists who isn't there any more is passed over.
                uint8_t* p = image + 0xFF200; for (int b : {0x53, 0x41, 0x57, 0x55, 0x48, 0x89, 0xCB, 0x49, 0x89, 0xD7, 0xEB, 0x44}) *p++ = uint8_t(b);
                auto end = [&](uint32_t at_, int r) { uint8_t* q = image + at_; for (int b : {0xB8, r, 0, 0, 0, 0x5D, 0x41, 0x5F, 0x5B, 0xC3}) *q++ = uint8_t(b); }; end(0xFF25F, 1); end(0xFF274, 2); end(0xFF2F6, 3);
                auto hears = at<int (*)(void*, uintptr_t)>(0xFF200); struct { void *a = nullptr, *b = nullptr, *who = nullptr; int flags = 1, pad = 0; const char* name = nullptr; } e; void* good[2] = {image + 0x17E56F0, nullptr}; void* bad[2] = {(void*)0xC21FE40A03C05029, nullptr}; memcpy(image + 0x17E5600, "Someone", 8); e.name = (const char*)image + 0x17E5600;
                e.who = good; CHECK(hears(&e, 5) == 1 && hears(&e, 0) == 3); e.flags = 0; CHECK(hears(&e, 0) == 2); pass(.1); const std::string was = log(); CHECK(was.find("listeners hooks: 1 of 1") != std::string::npos && was.find("passed over") == std::string::npos);
                e.who = bad; CHECK(hears(&e, 5) == 3 && hears(&e, 0) == 3); e.flags = 1; CHECK(hears(&e, 5) == 3); e.who = (void*)0x10; CHECK(hears(&e, 5) == 3); e.who = (void*)0x7000000008; CHECK(hears(&e, 5) == 3); e.who = nullptr; CHECK(hears(&e, 5) == 3); e.who = (uint8_t*)good + 1; CHECK(hears(&e, 5) == 3); e.who = good; CHECK(hears(&e, 5) == 1); pass(.2); CHECK(log().find("passed over (Someone") != std::string::npos);
            }
            // It wears with every use.
            owned["Torch"] = {"Torch", 2}; pass(3.6); CHECK(gear("torch") == 1 && have("Torch") < 2); auto left = [&] { const std::string t = text(); const size_t p = t.find("item game_torch "); int d = 0; if (p != t.npos) sscanf(t.c_str() + p, "item game_torch %*s %d", &d); return d; }; const int had = left(); at<uintptr_t (*)(uint8_t*, ItemType*, uintptr_t)>(0xB7EF49)(who, typeNamed(place("Torch").c_str()), 1); pass(.6);
            { const std::string torch = place("Torch"), material = text().substr(text().find("item game_torch ") + 16); const int much = strike(torch.c_str()); printf("special hearts: a torch takes %d\n", much); CHECK(much == (material.compare(0, 5, "Lava ") ? 0 : 3) && strike("Sword") == 3 && strike("Apple") == -1); }
            for (int i = 0; i < 3; i++) { clicking = true; pass(.5); clicking = false; pass(.3); } pass(2.6); printf("the torch had %d, now %d\n", had, left()); CHECK(had > 3 && left() == had - 3);
            // With survival mode off, the player has the game's own again, and with it on the gear.
            auto key = [&] { keybd_event(VK_F8, 0, 0, 0); frame(2); keybd_event(VK_F8, 0, KEYEVENTF_KEYUP, 0); pass(.3); }; auto press = [&](int x, int y) { SetCursorPos(x, y); pass(.2); mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0); pass(.15); mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0); pass(.6); };
            SetForegroundWindow(w); key(); press(258, 116); pass(2.6); CHECK(text().find("enabled 0") != std::string::npos && have("Torch") >= 2 && place("Torch").empty() && text().find("theirs 2 Torch") != std::string::npos); press(258, 116); key(); pass(2.6); CHECK(have("Torch") < 2 && gear("torch") == 1 && !place("Torch").empty());
            // The game tells about something new once, when the player gets it, and not again in the next world, where it has to be handed out anew.
            auto told = [&] { int n = 0; for (auto& x : news) if (!x.first.compare(0, 10, "LWSM_place")) n += x.second; return n; }; printf("news so far: %d\n", told()); CHECK(!told());
            key(); press(415, 171); press(649, 267); press(400, 198); press(400, 252); press(922, 315); key(); pass(3); std::string mine; for (auto& x : news) if (!x.first.compare(0, 10, "LWSM_place")) mine = x.first; printf("made %s: %d, told %d\n", mine.c_str(), have(mine.c_str()), told()); CHECK(!mine.empty() && label(mine.c_str()) == "Stone Torch" && gear("torch") == 2 && have(mine.c_str()) == 3 && news[mine] == 1 && told() == 1 && owned[mine].package == -1);
            for (auto i = owned.begin(); i != owned.end();) i = !i->first.compare(0, 10, "LWSM_place") ? owned.erase(i) : std::next(i); CHECK(!have(mine.c_str())); pass(3); CHECK(have(mine.c_str()) == 2 && !place("Torch").empty() && told() == 1);
        }
        CHECK(log().find("failed") == std::string::npos); CHECK(!badCalls);
    }
    if (life && !quests) {
        using namespace fake; auto pass = [&](double s) { const DWORD end = GetTickCount() + DWORD(s * 1000); while (GetTickCount() < end) { CHECK(step()); frame(1); } }; auto has = [&](const char* what) { return sm::readFile("SurvivalMode/saves/slot1.txt").find(what) != std::string::npos; };
        // What there was for all saved games together belongs to the first one that is played.
        CHECK(sm::readFile("SurvivalMode/save.txt").empty() && !sm::readFile("SurvivalMode/save.old.txt").empty() && has("enabled 1") && has("saved 1") && has("had custom_helmet Lava") && !has("had custom_chest Lava"));
        // Wounds: the player's stay, everybody else's heal. Food helps, if there is something to heal.
        uint8_t mine_[0x80] = {}, theirs_[0x80] = {}; { void *a = who, *b = fake::other; memcpy(mine_ + 0x68, &a, 8); memcpy(theirs_ + 0x68, &b, 8); } auto mend_ = at<uint8_t (*)(void*)>(0x12B3690); CHECK(mend_(mine_) == 1 && !mended && mend_(theirs_) == 1 && mended == 1);
        auto bite = [&] { pick("Apple"); if (inHand() != "Apple") pick("Apple"); pass(.1); clicking = true; pass(.1); clicking = false; pass(.1); }; owned["Apple"] = {"Apple", 2}; player.hp() = 12; bite(); CHECK(have("Apple") == 2 && player.hp() == 12); player.hp() = 5; bite(); CHECK(player.hp() == 8 && !have("Apple") && inHand() != "Apple"); player.hp() = 5; clicking = true; pass(.2); clicking = false; CHECK(player.hp() == 5); pass(1.2); CHECK(has("tally food 1"));
        // What the helmet can do, as long as it is on, and on top of nothing but itself.
        auto run = [] { at<uintptr_t (*)(uint8_t*)>(0xEB5AA0)(who); return speed(); }; auto leap = [] { return at<float (*)(uint8_t*, char)>(0xEAFA50)(who, 0); }; auto lava = [&] { player.hp() = 12; const uintptr_t r = at<uintptr_t (*)(void*, void*, void*)>(0xBF2D10)(nullptr, nullptr, nullptr); CHECK(r == 7); return player.hp(); };
        pass(.5); CHECK(run() == 15 && run() == 15 && leap() == 12 && given.size() == 1 && given.begin()->second == "Double_Jump" && lava() == 12); player.hp() = 12; player.set(8); CHECK(player.hp() < 12);
        pick("LWSM_place_001"); pass(.6); CHECK(speed() == 10 && run() == 10 && leap() == 8 && given.empty() && lava() < 12); pick("LWSM_place_001"); pass(.6); CHECK(speed() == 15 && given.size() == 1); { float far_; memcpy(&far_, moves + 0x298, 4); CHECK(far_ > 1e38f); }
        // The character editor. Nothing of the mod's is in its lists before it is the player's, and then only in the look it was had in.
        const std::string s = "Survival\\LWSM_"; auto id = [](const char* d, const char* m, const char* piece) { return sm::heldId(std::string(d) + "|" + m) + "_" + piece; };
        const std::string wood = id("custom_helmet", "VariedColWood", models::kPieceIds[0]), hot = id("custom_helmet", "Lava", models::kPieceIds[0]), gold = id("custom_helmet", "Sand", models::kPieceIds[0]), plate = id("custom_chest", "Lava", models::kPieceIds[1]);
        Res *own = addPart(hats, "Cowboy_Hat", 0, {"Cowboy"}), *w1 = addPart(hats, s + wood, 0, {}), *mask = addPart(hats, "Survival\\LWSM_kai_mask", 0, {"LWSM_kai"}), *w2 = addPart(hats, s + gold, 0, {}), *hair = addPart(hats, "Shared_Hair", 0, {"LWSM_kai", "Cowboy"}), *w3 = addPart(hats, s + hot, 0, {}), *loose_ = addPart(hats, "Survival\\LWSM_unused", 0, {}), *w4 = addPart(bodies, s + plate, 0, {}), *hero = addPart(bodies, "Survival\\LWSM_hero_print", 1, {"LWSM_survivor", "LWSM_kai"}), *print = addPart(bodies, "LWSM_kai_print", 1, {"LWSM_kai"});
        auto stateIs_ = [](Res* r) { return at<uint32_t (*)(Res*)>(0x122C330)(r); }; people["LWSM_kai"].state = 1; auto look_ = [&](double t) { turnPage(); CHECK(edit() == 3); const DWORD end = GetTickCount() + DWORD(t * 1000); while (GetTickCount() < end) { CHECK(edit() == 3); step(); frame(1); } }; look_(.1);
        CHECK(shown == std::vector<Res*>({own, w1, hair, w3}) && hats.count == 4 && bodies.count == 1 && bodies.first == hero && stateIs_(hero) == 0 && !offers(mask) && !offers(w2) && !offers(loose_));  // the game's own are as they were, locked or not
        auto stateIs = [](Res* r) { return at<uint32_t (*)(Res*)>(0x122C330)(r); }; CHECK(stateIs(w1) == 0 && stateIs(w3) == 0 && stateIs(w2) == 2 && stateIs(w4) == 2 && stateIs(mask) == 2 && stateIs(own) == 2 && stateIs(loose_) == 2);
        { std::set<Res*> some; for (int i = 0; i < 60; i++) some.insert(at<Res* (*)(Pool*, void*, void*)>(0x122BED0)(&hatPool, nullptr, nullptr)); CHECK(some == std::set<Res*>({w1, w3})); }
        pass(2.6); CHECK(hats.count == 7 && bodies.count == 3 && whole(hats) && whole(bodies) && inserted == 5);  // closed: the game finds its lists the way it made them
        people["LWSM_kai"].state = 2; look_(.1); CHECK(shown == std::vector<Res*>({own, w1, mask, hair, w3}) && bodies.count == 2 && bodies.first == hero && bodies.last == print); people["LWSM_kai"].state = 1; turnPage(); look_(.1); CHECK(!offers(mask) && stateIs(mask) == 2 && whole(hats)); pass(2.6);  // and in another saved game he may not be found yet
        // Its armor has a file and an icon for every material, made of the one that is stored.
        { const std::string dir = "CHARS\\SUPER_CHARACTER\\SURVIVAL\\LWSM_"; const auto a = load(dir + gold + "_DX11.GSC", 4096), b = load(dir + hot + "_DX11.GSC", 7), c = load(dir + gold + "_DX11.NXG_TEXTURES", 4096), d = load(dir + hot + "_DX11.NXG_TEXTURES", 4096); CHECK(a.size() == 700 && b.size() == 700 && a != b && c.size() == d.size() && c.size() == stored(true).size() && c != d && !memcmp(&a[333], &c[21], 16) && !memcmp(&b[333], &d[21], 16));
          if (failed) printf("sizes %zu %zu %zu %zu, looked for %s\n", a.size(), b.size(), c.size(), d.size(), lastFound.c_str());
          CHECK(models::findMark(&c[400]) >= 0x8000 && models::findMark(&d[400]) >= 0x8000 && models::findMark(&c[400]) != models::findMark(&d[400]) && load(dir + "nobody_head_DX11.GSC", 64).empty() && load(dir + wood + "_DX11.GSC", 64).empty());  // the wooden one has a file of its own
          const std::string icon1 = "LWSM_row." + gold; CHECK(at<uint8_t (*)(void*, const char*, const char*)>(0x52A5F0)(&hats, "x", icon1.c_str()) && iconName == "LWSM_ROW" && !iconFile.compare(0, 13, "icons\\LWSM\\R3") && icon1 != iconName); const std::string first_ = iconFile; CHECK(at<uint8_t (*)(void*, const char*, const char*)>(0x52A5F0)(&hats, "x", ("LWSM_row." + hot).c_str()) && iconFile != first_);
          auto sheet = [](std::string f) { f.replace(f.size() - 4, 4, "_DX11.TSH"); return load(f, 5000); }; const auto p = sheet(first_), q = sheet(iconFile); if (failed) printf("sheets %zu %zu %d %s\n", p.size(), q.size(), p != q, iconFile.c_str()); CHECK(p.size() > 256 * 256 / 2 && p.size() == q.size() && p != q && std::equal(p.begin(), p.begin() + 200, q.begin())); }
        // A character that has to be earned. Finding them isn't enough before that, and one of them needs nothing else.
        CHECK(!finding(101) && !events && people["LWSM_kai"].state == 1 && finding(103) && events == 1 && people["LWSM_rex"].state == 3); pass(1.2); CHECK(has("met LWSM_kai"));
        CHECK(heard.empty() && people["Pig"].state == 0); { const int n = 104, what = 0; uint8_t d[0x40] = {}; void *t = image + 0x17E56F0; memcpy(d, &t, 8); memset(d + 8, 255, 4); memcpy(d + 0x10, &n, 4); memcpy(d + 0x14, &what, 4); d[0x18] = 1; sayIt(image + 0x2AC5630, 0, d); } CHECK(people["Pig"].state == 1 && heard == "Pig found, "); people.erase("Pig"); heard.clear();  // an animal that is scanned is the game's own business
        {   // Somebody who can't find one gets it from the menu, and everyone who waits for that hears of it.
            auto key = [&] { keybd_event(VK_F8, 0, 0, 0); frame(2); keybd_event(VK_F8, 0, KEYEVENTF_KEYUP, 0); pass(.3); }; auto press = [&](int x, int y) { SetCursorPos(x, y); pass(.2); mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0); pass(.15); mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0); pass(.6); };
            SetForegroundWindow(w); pass(1.2); key(); press(763, 171); CHECK(heard.empty()); press(325, 313); printf("from the menu: %s\n", heard.c_str()); CHECK(heard == "Pig found, Pig unlocked, Chicken found, Chicken unlocked, " && people["Pig"].state == 3 && people["Chicken"].state == 3); pass(1.1);
            const std::string was = heard; press(325, 313); CHECK(heard == was && !have("ModelCannon")); key(); events = 1;
        }
        auto beat = [&](int n) { for (int i = 0; i < n; i++) { enemy.hp() = 1; enemy.set(0); } }; beat(2); pass(1.3); CHECK(!finding(101)); beat(1); pass(2.4); CHECK(has("earned LWSM_kai") && !has("earned LWSM_zed") && people["LWSM_kai"].state == 3 && people["LWSM_zed"].state < 1); beat(2); pass(2.4); CHECK(people["LWSM_zed"].state == 3 && unlocks == 2);
        // Others come with something else now and then, made of what is around there or what they usually have.
        lying.clear(); gather(60, 102); pass(4); { int helmets = 0, swords = 0; std::set<std::string> kinds; for (auto& f : crowd) { const auto on = hungOn(*f); CHECK(on.size() < 2 && f->hat.hidden() == !on.empty() && !f->legs.hidden() && !f->torso.hidden()); if (!on.empty()) { helmets++; kinds.insert(on[0]->file); CHECK(on[0]->file.find("Chars\\Super_Character\\Survival\\LWSM_") == 0 && on[0]->b[0xB1] == 3); } if (Held* h = handOf(f->c)) { swords++; const std::string l = label(h->type->b + 0x10); CHECK((l == "Stone Sword" || l == "Lava Sword") && !have(h->type->b + 0x10)); kinds.insert(l); } }
          printf("of 60 characters %d have a helmet and %d a sword, %zu kinds\n", helmets, swords, kinds.size()); CHECK(helmets >= 4 && helmets <= 28 && swords >= 4 && swords <= 28 && kinds.size() >= 3 && !plans && !handles && wrongCape.empty()); if (!wrongCape.empty()) printf("%s\n", wrongCape.c_str()); }
        for (auto& f : crowd) CHECK(layersOn[f->body] >> 17 & 1 && layersOn[f->body] >> 5 & 1 && !(layersOn[f->body] >> 16 & 1));
        { uint64_t m; memcpy(&m, folkKind + 0x320, 8); CHECK(m == (1 | 1 << 5 | 1 << 12 | 1 << 17)); }  // leggings they always wear, in a layer that was off
        gather(0, 102); pass(.6); { int left = 0; for (auto& t : types) left += label(t.b + 0x10) == "Stone Sword" && visible(t.b + 0x10); CHECK(!left); }
        {   // What someone has on does for them what it does for the player: it protects, makes them faster, and their weapon hurts more.
            gather(2, 102); uint8_t *zed = crowd[0]->c, *cowboy = fake::other; pass(1); auto quick = [&](int i) { float v; at<uintptr_t (*)(uint8_t*)>(0xEB5AA0)(crowd[size_t(i)]->c); memcpy(&v, crowd[size_t(i)]->moves + 0x290, 4); return v; };
            CHECK(quick(0) == 15 && quick(0) == 15 && at<float (*)(uint8_t*, char)>(0xEAFA50)(zed, 0) == 12 && at<float (*)(uint8_t*, char)>(0xEAFA50)(cowboy, 0) == 8); { int jumps = 0; for (auto& g : given) jumps += g.second == "someone's Double_Jump"; CHECK(jumps == 2); }
            auto lost = [&](Health& h, uint8_t* by, uint8_t* to, int hits) { int sum = 0; for (int i = 0; i < hits; i++) { h.hp() = 12; auto f = [&] { h.set(10); }; if (to) hitBy(by, to, 2, f); else f(); sum += 12 - h.hp(); } return sum; };
            theirs.character = zed; const int plain = lost(enemy, nullptr, nullptr, 100), hit = lost(enemy, cowboy, zed, 100), other_ = lost(enemy, zed, zed, 100); theirs.character = cowboy; const int bare = lost(enemy, cowboy, cowboy, 100), armed_ = lost(enemy, zed, cowboy, 100);
            const int me = lost(player, cowboy, who, 1), him = lost(player, zed, who, 1); printf("of 200: %d not from a hit, %d with their helmet, %d from their sword as well; %d without, %d from the sword. The player, of 2: %d and %d\n", plain, hit, other_, bare, armed_, me, him);
            CHECK(plain >= 200 && hit < 200 && hit > 120 && other_ > hit && bare == 200 && armed_ > 210 && him > me && me <= 2);
            { theirs.character = zed; enemy.hp() = 12; const uintptr_t r = at<uintptr_t (*)(void*, void*, void*)>(0xBF2D10)(nullptr, nullptr, nullptr); CHECK(r == 7); theirs.character = cowboy; }
            // Some of exactly that stays behind when they are defeated. Nothing of the kind comes from someone who has nothing.
            std::map<std::string, int> left; lying.clear(); for (int i = 0; i < 60; i++) { theirs.character = zed; enemy.hp() = 1; hitBy(cowboy, zed, 1, [&] { for (int k = 0; k < 9 && enemy.hp() > 0; k++) enemy.set(0); }); CHECK(enemy.hp() <= 0); pass(.03); for (auto& i_ : lying) { left[label(i_.type.c_str())]++; CHECK(!i_.real->button()); } lying.clear(); } theirs.character = cowboy; pass(.6); lying.clear();
            for (auto& l : left) printf("left behind: %d %s\n", l.second, l.first.c_str()); int hats_ = 0, blades = 0; for (auto& l : left) { hats_ += l.first == "Wood Helmet" ? l.second : 0; blades += l.first == "Lava Sword" ? l.second : 0; } CHECK(hats_ + blades >= 8 && hats_ + blades < 60);
        }
        gather(0, 102); pass(.6); CHECK([&] { for (auto& g : given) if (g.second != "Double_Jump") return false; return true; }());
        // Without "keep", being defeated leaves some of what the player has behind. Another saved game has nothing to do with this one.
        const std::string one = sm::readFile("SurvivalMode/saves/slot1.txt"); auto items = [](const std::string& t) { int n = 0; for (size_t at_ = 0; (at_ = t.find("\nitem ", at_)) != t.npos; at_++) n++; return n; }; printf("%d items\n", items(one)); CHECK(items(one) == 5);
        sm::writeFile("SurvivalMode/saves/slot2.txt", "enabled 1\nversion 2\ntools 1\nkeep 0\nitem custom_helmet Sand 50 9\nitem custom_sword Sand 50 10\ncells Stone 1200\nsaved 1\n"); slot(1, 3); pass(2.5); CHECK(sm::readFile("SurvivalMode/log.txt").find("saved game 2 goes on") != std::string::npos && label("LWSM_place_009") == sm::gMaterials[size_t(sm::findMaterial("Sand"))].name + " Helmet" && !have("LWSM_place_001"));
        owned["Apple"] = {"Apple", 2}; owned["Sword"] = {"Sword", 2}; owned["ModelCannon"] = {"ModelCannon", 2}; look_(.1); CHECK(offers(w2) && offers(w1) && !offers(w3)); people["LWSM_zed"].state = 1; pass(1.3); look_(.1); CHECK(offers(w2) && !offers(w1) && !offers(w3)); people["LWSM_zed"].state = 3; pass(1.3); look_(.1); CHECK(offers(w1) && sm::readFile("SurvivalMode/saves/slot2.txt").find("had custom_helmet VariedColWood") == std::string::npos); pass(1);  // and other armor in the character editor. What an unlocked character always wears is there too, without being the player's
        lying.clear(); player.hp() = 1; player.set(0); pass(.4); printf("%zu items and %d bricks are left behind\n", lying.size(), lyingBricks()); CHECK(lying.size() == 4 && lyingBricks() > 0 && !have("Apple") && !have("Sword") && have("ModelCannon") == 2);  // the Discovery Tool never gets lost
        player.set(12); pass(1.2); const std::string two = sm::readFile("SurvivalMode/saves/slot2.txt"); CHECK(!items(two) && two.find("cells Stone 1200") == std::string::npos && !have("LWSM_place_009"));
        lying.clear(); slot(0, 3); pass(2.5); CHECK(have("LWSM_place_001") == 2 && label("LWSM_place_001") == "Wood Helmet" && items(sm::readFile("SurvivalMode/saves/slot1.txt")) == 5);
        // A new game: nothing is there yet, and what happens in it stays apart from the others until the game has saved it.
        void* nobody = nullptr; memcpy(controls + 0x20, &nobody, 8); slot(-1, 3); pass(1); void* me = who; memcpy(controls + 0x20, &me, 8); pass(9); CHECK(log().find("a new game, which isn't saved yet") != std::string::npos && !have("LWSM_place_001") && items(sm::readFile("SurvivalMode/saves/slot1.txt")) == 5); slot(2, 7); pass(2.5); CHECK(log().find("the new game is saved as number 3") != std::string::npos && sm::readFile("SurvivalMode/saves/slot3.txt").find("enabled 0") != std::string::npos);
        // Deleted, and made anew in the same place.
        slot(2, 4); pass(2.6); slot(0, 5); pass(2.5); CHECK(log().find("saved game 1 was deleted") != std::string::npos && log().find("saved game 1 starts over") != std::string::npos && !items(sm::readFile("SurvivalMode/saves/slot1.txt")) && items(sm::readFile("SurvivalMode/saves/slot1.old.txt")) == 5 && !have("LWSM_place_001"));
        CHECK(heartsSet == 1 && overhead[0x240] == 4 && log().find("LWSM_zed has special hearts: 4") != std::string::npos);
        CHECK(log().find("failed") == std::string::npos); CHECK(!badCalls);
    }
    if (drops) {
        // What comes out of the ground lies there as bricks until the player walks over them.
        using namespace fake; static Column col[4]; auto fill = [&] { for (auto& c : col) { std::vector<uint8_t> v(4096, AIR); for (int y = 0; y < 100; y++) v[size_t(y)] = y < 90 ? STONE : GRASS; store(c, v); } };
        auto have = [&](const char* id) { frame(130); std::string t = sm::readFile("SurvivalMode/saves/slot1.txt"), k = std::string("cells ") + id + " "; size_t p = t.find(k); return p == t.npos ? 0 : atoi(t.c_str() + p + k.size()); };
        auto pass = [&](int n) { for (int i = 0; i < n; i++) CHECK(step()); }; auto stand = [&](float x, float y, float z) { at3[0] = x; at3[1] = y; at3[2] = z; };
        auto dig = [&](int y, int n) { Palette p; for (int i = 0; i < 4; i++) p.push_back({&col[i], y, n, AIR, i, i}); static int turn; if (turn++ % 2) direct(0x1070290, p); else change(0x118FE10, p); }; const float start[3] = {at3[0], at3[1], at3[2]};
        fill(); origin[0] = 3200 + 125; origin[1] = 60; origin[2] = 3200 - 70; const float x = 125 * .08f, z = -70 * .08f; stand(x + 3, 2, z); pass(1); const int stone = have("Stone"), grass = have("Grass_Plains");
        dig(60, 15); CHECK(have("Stone") == stone && !lyingBricks() && !asked); pass(6);                                                 // 60 cells: 5 bricks, once their model is there
        CHECK(asked == 1 && loadedFiles.size() == 1 && loadedFiles.begin()->rfind("CHARS\\MISC\\LWSM\\M120_", 0) == 0 && loadedFiles.begin()->find(".GSC") != std::string::npos); CHECK(lyingBricks() == 5);
        for (auto& b : loose) if (of<void*>(b, 0x28)) { const float *p = (float*)(b + 0x60); CHECK(p[0] > x - .01f && p[0] < x + .33f && p[2] > z - .01f && p[2] < z + .33f && p[1] > 60 * .032f && p[1] < 75 * .032f + .1f && fabsf((p[0] - x) - (p[2] - z)) < .01f); }  // each where it came out
        pass(8); CHECK(have("Stone") == stone && lyingBricks() == 5 && !jingles); stand(x + .15f, 2.2f, z + .15f); pass(16); printf("%d left, %d sounds, %d\n", lyingBricks(), jingles, have("Stone") - stone); CHECK(!lyingBricks() && jingles >= 1 && jingles <= 5 && have("Stone") == stone + 60);
        stand(x + .15f, 2.9f, z + .15f); dig(90, 7); pass(8); CHECK(asked == 2 && loadedFiles.size() == 2); pass(4); CHECK(have("Grass_Plains") == grass + 24); dig(97, 2); pass(4); CHECK(have("Grass_Plains") == grass + 36);  // what is left of a brick counts with the next
        // Nobody picks them up: gone after a while. No room: they wait.
        stand(x + 3, 2, z); dig(40, 6); pass(4); CHECK(lyingBricks() == 2); pass(700); CHECK(!lyingBricks() && have("Stone") == stone + 60);
        noRoom = true; pass(1); dig(30, 6); pass(4); CHECK(!lyingBricks()); noRoom = false; Sleep(600); pass(2); CHECK(lyingBricks() == 2);
        stand(x + .15f, 1, z + .15f); pass(18); printf("%d left, %d\n", lyingBricks(), have("Stone") - stone); CHECK(!lyingBricks() && have("Stone") == stone + 84);
        // Many at once: the game's own studs keep their room, and nothing is lost.
        stand(x + 3, 2, z); fill(); for (int y = 0; y < 90; y += 9) dig(y, 9); pass(4); const int most = lyingBricks(); printf("%d bricks lie there\n", most); CHECK(most >= 8 && most <= kRoom / 2); for (int i = 0; i < 40; i++) { stand(x + .15f, float(i % 12) * .3f, z + .15f); pass(14); } CHECK(!lyingBricks() && have("Stone") == stone + 84 + 360);
        for (auto& b : loose) if (!of<void*>(b, 0x28)) { of<void*>(b, 0x28) = b; of<float>(b, 0xEC) = 9; break; }
        pass(2); CHECK(lyingBricks() == 1); removePart(loose[0], 0, 0);                    // one of the game's own is left alone
        // Defeated enemies drop things where they stood. The game hands them over.
        float* there = (float*)(fake::other + 0x180); there[0] = 40; there[1] = 3; there[2] = -8; auto swords = [&] { frame(130); const std::string t = sm::readFile("SurvivalMode/saves/slot1.txt"); int n = 0; for (size_t at = 0; (at = t.find("\nitem ", at)) != t.npos; at++) n++; return n; };
        const int had = swords(); auto defeat = [&] { for (int i = 0; i < 400 && lying.empty(); i++) { enemy.hp() = 1; enemy.set(0); pass(1); } }; defeat(); CHECK(lying.size() == 1);
        if (lying.size() == 1) { const Item3 i = lying[0]; CHECK(i.pushed && fabsf(i.at[0] - 40) < .1f && fabsf(i.at[2] + 8) < .1f && i.at[1] > 3 && i.at[1] < 4 && visible(i.type.c_str()) && !label(i.type.c_str()).empty()); wait(40, [] { return false; }); CHECK(!fake::have(i.type.c_str()) && swords() == had && !buttons());  // nothing to press, and nothing happens from afar
            const int before = taken; stand(i.at[0] + .8f, i.at[1], i.at[2]); wait(40, [] { return false; }); CHECK(lying.empty() && taken == before + 1); wait(40, [] { return false; }); CHECK(swords() == had + 1 && fake::have(i.type.c_str()) && owned[i.type].package == -1 && taken == before + 1); }
        lying.clear(); noItems = true; for (int k = 0; k < 400; k++) { enemy.hp() = 1; enemy.set(0); pass(1); } const int kept = swords(); CHECK(kept <= had + 1 && lying.empty()); noItems = false; Sleep(600); pass(2); CHECK(!lying.empty() && swords() == kept); lying.clear();  // while nothing can be dropped it waits, and nobody is handed anything
        // The game can't load the model: bricks lie there as an item, and are worth the same once they are picked up.
        auto takeIt = [&](const char* what, int n) { CHECK(lying.size() == 1 && label(lying[0].type.c_str()) == std::string(what) + " Brick"); if (lying.empty()) return; const std::string id = lying[0].type; const int had = have(what); CHECK(!fake::have(id.c_str()) && !buttons()); const float* p = (float*)(lying[0].real->body + 0x60); stand(p[0], p[1], p[2] + .5f); wait(100, [] { return false; }); CHECK(lying.empty()); CHECK(have(what) == had + n && !fake::have(id.c_str()) && log().find("You found") == std::string::npos); lying.clear(); };
        missing = true; stand(x + 3, 2, z); for (auto& c : col) { std::vector<uint8_t> v(4096, AIR); for (int y = 0; y < 90; y++) v[size_t(y)] = LAVA; store(c, v); } dig(50, 15); pass(8); CHECK(!lyingBricks() && log().find("can't be loaded, so they lie there as items") != std::string::npos); takeIt("Lava", 60); missing = false;
        // Something in the game fails: bricks are items from then on, and everything else goes on.
        fill(); const int before = have("Stone"); brokenParts = true; stand(x + 3, 2, z); dig(50, 15); pass(4); CHECK(log().find("Dropping bricks failed") != std::string::npos); pass(2); dig(20, 3); pass(4); CHECK(have("Stone") == before && fake::step()); { int64_t n = 0; for (auto& i : lying) n += label(i.type.c_str()) == "Stone Brick"; CHECK(n == 1); } CHECK(log().find("The backpack failed") == std::string::npos);
        CHECK(!badCalls); stand(start[0], start[1], start[2]);
    }
    if (chests) {
        // The trader has gear in three places, for its price. What is bought is the player's, and the rest goes when the trader does.
        {
            using namespace fake; auto t = std::make_unique<Trader>(); auto items = [&] { frame(130); const std::string s = sm::readFile("SurvivalMode/saves/slot1.txt"); int n = 0; for (size_t at = 0; (at = s.find("\nitem ", at)) != s.npos; at++) n++; return n; }; const int had = items();
            at<void (*)(Trader*)>(0xC4BB10)(t.get()); int gear = 0; for (int i = 0; i < 6; i++) { Ware& w = t->wares[i]; if (!w.type()) { CHECK(i == 0); continue; } const std::string n = w.type()->b + 0x10; if (n == "Apple") { CHECK(w.price() == 7 && i < 3); continue; } gear++; CHECK(i >= 3 && n.find("LWSM_place_") == 0 && w.price() >= 250 && w.picture() == n && visible(n.c_str()) && !label(n.c_str()).empty() && !have(n.c_str()) && of<int>(w.b, 0xB8) == 1); printf("%s for %d\n", label(n.c_str()).c_str(), w.price()); }
            CHECK(gear == 3); wait(60, [] { return false; }); CHECK(items() == had && sm::readFile("SurvivalMode/saves/slot1.txt").find("waiting") == std::string::npos);
            const std::string bought = t->wares[4].type()->b + 0x10, left = t->wares[5].type()->b + 0x10; CHECK(buy(t->wares[4]) && !buy(t->wares[4])); wait(60, [] { return false; }); CHECK(items() == had + 1 && have(bought.c_str()) >= 2 && owned[bought].package == -1);
            at<void (*)(Trader*)>(0xC4A1D0)(t.get()); CHECK(!t->open); wait(60, [] { return false; }); CHECK(have(bought.c_str()) >= 2 && !have(left.c_str()));
            // Characters give gear for what they ask for, more often than not. The list that all of them share stays as it is.
            int with = 0; std::string given; std::vector<std::unique_ptr<Wish>> all; for (int i = 0; i < 40; i++) { all.push_back(std::make_unique<Wish>()); CHECK(at<float (*)(Wish*)>(0x15167D0)(all.back().get()) == .5f); const std::string g = gives(all.back().get()); CHECK(g == "Apple" || g.find("LWSM_place_") == 0); if (g != "Apple") { with++; given = g; } }
            printf("%d of 40 characters give gear\n", with); CHECK(with > 5 && with <= 15 && of<Wanted*>(group->b, 0xB0)->next->type == typeNamed("Apple"));
            for (auto& w : all) if (gives(w.get()) == given) { void* nobody[4] = {}; collect(&owned, typeNamed(given), nobody, 0); }
            for (auto& w : all) { CHECK(at<uintptr_t (*)(Wish*)>(0x15161B0)(w.get()) == uintptr_t(w.get())); CHECK(gives(w.get()).empty() || gives(w.get()) == "Apple"); } wait(60, [] { return false; }); CHECK(items() == had + 2 && have(given.c_str()) >= 2); CHECK(!badCalls);
        }
        // Chests: gear among other things, never what belongs to someone who hasn't been unlocked.
        auto openAll = [&](const char* want) { std::string last; bool apple = false; for (int i = 0; i < 400; i++) { const std::string n = fake::open(), l = fake::label(n.c_str()); apple = apple || n == "Apple"; CHECK(n != "LWSM_place_008" && n != "LWSM_place_004"); if (l.size() > strlen(want) && l.find(want) == l.size() - strlen(want)) last = n; } CHECK(apple); return last; };
        auto swords = [&] { frame(130); const std::string t = sm::readFile("SurvivalMode/saves/slot1.txt"); int n = 0; for (size_t at = 0; (at = t.find("\nitem custom_sword", at)) != t.npos; at++) n++; return n; };
        const int were = swords(); CHECK(openAll(" Secret").empty()); std::string got = openAll(" Sword"); CHECK(!got.empty() && fake::visible(got.c_str())); wait(60, [] { return false; }); CHECK(!fake::have(got.c_str()));  // seen in the chest, not picked up yet
        // What is in a chest falls out of it, the game's own things too. What a quest put there is handed over, as ever.
        { fake::lying.clear(); fake::openChest(fake::typeNamed(got)); CHECK(fake::sprayed == 1 && !fake::handed && !fake::have(got.c_str())); wait(20, [] { return false; }); CHECK(fake::lying.size() == 1 && fake::lying[0].type == got && !fake::have(got.c_str()) && swords() == were);
          fake::chest = "Apple"; for (int i = 0; i < 400 && fake::open() != "Apple"; i++) {} fake::openChest(fake::typeNamed("Apple")); wait(20, [] { return false; }); CHECK(fake::sprayed == 2 && !fake::handed && fake::lying.size() == 2 && fake::lying[1].type == "Apple");
          fake::openChest(fake::typeNamed("Apple")); CHECK(fake::handed == 1); }
        fake::owned[got] = {got.c_str(), 3}; wait(60, [] { return false; }); CHECK(swords() == were + 1 && fake::have(got.c_str()) && fake::likeSword(got.c_str()));
        fake::people["LWSM_kai"].state = 2; wait(60, [] { return false; }); CHECK(!openAll(" Secret").empty()); fake::chest = "Sword"; CHECK(fake::open() != ""); fake::chest = "";
        fake::first = nullptr; memset(fake::bag, 0, sizeof fake::bag); fake::pick(got.c_str()); CHECK(fake::inHand() == got);
        // A model of a place shows what is in hand, and a picture what is in its place: the player's wooden sword, then the one from the chest.
        { auto marked = [&](int n) { return makeView(tex::encodeDds(grey, false, n), false); }; auto usual = armorView; auto color = [&](const std::string& place) { fake::pick(place.c_str()); wait(40, [] { return false; }); const std::string f = fake::text(place.c_str(), 0x428); armorView = marked(atoi(f.c_str() + 10)); frame(40); return std::array<int, 3>{right[0], right[1], right[2]}; };
          fake::pick("LWSM_place_004"); if (fake::inHand() != "LWSM_place_004") fake::pick("LWSM_place_004"); wait(40, [] { return false; }); armorView = marked(atoi(fake::text("LWSM_place_004", 0x428).c_str() + 10)); frame(40); CHECK(sky(left) && brown(right)); const std::array<int, 3> before{right[0], right[1], right[2]}; const auto next = color(got); CHECK(sky(left) && (next != before || fake::label(got.c_str()) == "Wood Sword"));  // whatever material the chest had
           printf("%s: %d %d %d\n", fake::label(got.c_str()).c_str(), next[0], next[1], next[2]); armorView = usual; fake::pick(got.c_str()); }
        // Picking up one after the other: no kind has a limit of its own.
        fake::chest = "Apple"; { std::set<std::string> mine; for (int i = 0; i < 1500 && mine.size() < 9; i++) { const std::string n = fake::open(); if (fake::label(n.c_str()).find(" Sword") == std::string::npos) continue; fake::owned[n] = {n.c_str(), 3}; if (wait(40, [&] { return fake::owned[n].package == -1; }) && fake::have(n.c_str())) mine.insert(n); } printf("%zu picked up, %d in all\n", mine.size(), swords()); CHECK(mine.size() == 9 && swords() >= 11); for (auto& n : mine) CHECK(fake::have(n.c_str()) && fake::owned[n].package == -1);
          // All of them can be seen at the same time, each in its own material, whatever is in hand.
          std::map<std::string, std::string> model; std::set<std::string> models; std::set<std::array<int, 3>> colors; for (auto& n : mine) { const std::string f = fake::text(n.c_str(), 0x428), l = fake::label(n.c_str()); CHECK(!model.count(l) || model[l] == f); model[l] = f; models.insert(f); } CHECK(models.size() == model.size() && model.size() >= 7);
          auto usual = armorView; for (int pass = 0; pass < 2; pass++) for (auto& m : model) { armorView = makeView(tex::encodeDds(grey, false, atoi(m.second.c_str() + 10)), false); frame(pass ? 2 : 12); if (pass) { CHECK(sky(left)); colors.insert({right[0], right[1], right[2]}); } } armorView = usual; printf("%zu swords, %zu models, %zu colors\n", mine.size(), models.size(), colors.size()); CHECK(colors.size() + 2 >= models.size()); }
        // One of the game's functions fails: the game goes on without this part.
        fake::broken = true; wait(60, [] { return false; }); CHECK(log().find("The backpack failed") != std::string::npos); fake::chest = "Apple"; CHECK(fake::open() == "Apple" && fake::step());
    }
    if (!interactive) fake::end();
    frame(interactive ? 1 : 130);  // long enough for the once-a-second save
    if (interactive) { static fake::Column hill; std::vector<uint8_t> v(4096, fake::AIR); std::fill(v.begin(), v.begin() + 900, uint8_t(fake::STONE)); fake::store(hill, v); fake::direct(0x1070290, {{&hill, 300, 600, fake::AIR}}); }
    if (interactive) { for (int i = 0; i < 6; i++) { player.hp() = 12; player.set(11); } printf("ready\n"); fflush(stdout); for (int i = 0; i < 2500 && !(GetAsyncKeyState(VK_F10) & 0x8000); i++) { fake::step(); frame(1); } fake::end(); printf("studs %lld\n", (long long)studs.real); }
    printf(failed ? "%d FAILED\n" : "fake game: all passed\n", failed);
    return failed;
}
