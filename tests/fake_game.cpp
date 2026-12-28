// A stand-in for the game: a Direct3D 11 window whose health and stud setters are the exact machine code listed in the
// published tables. It proves the hooks, rules, overlay and saving work together. It can't prove the real game matches.
#include <windows.h>
#include <d3d11.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <initializer_list>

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

int main(int argc, char** argv) {
    bool unknownVersion = argc > 1 && !strcmp(argv[1], "unknown-version"), interactive = argc > 1 && !strcmp(argv[1], "show");
    char* base = (char*)GetModuleHandleW(nullptr);
    if (!(bigData < base + 0x2AB3750 && base + 0x2B04978 < bigData + sizeof bigData)) { printf("layout\n"); return 2; }
    if (unknownVersion) for (char* p : {(char*)game_setHealth, (char*)game_setStuds}) {  // same behaviour, different bytes
        DWORD o; VirtualProtect(p, 96, PAGE_EXECUTE_READWRITE, &o);
        for (int i = 0; i < 80; i++) if (!memcmp(p + i, "\x3B\xDF", 2)) memcpy(p + i, "\x39\xFB", 2);
        for (int i = 0; i < 80; i++) if (!memcmp(p + i, "\x48\x89\x7B\x30\x48\x89\x7B\x28", 8)) memcpy(p + i, "\x48\x89\x7B\x28\x48\x89\x7B\x30", 8);
    }
    WNDCLASSW wc{}; wc.lpfnWndProc = DefWindowProcW; wc.lpszClassName = L"fake"; RegisterClassW(&wc);
    HWND w = CreateWindowW(L"fake", L"Fake game", WS_POPUP | WS_VISIBLE, 0, 0, 1280, 720, nullptr, nullptr, nullptr, nullptr);
    DXGI_SWAP_CHAIN_DESC sd{}; sd.BufferDesc.Width = 1280; sd.BufferDesc.Height = 720; sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 1; sd.OutputWindow = w; sd.Windowed = TRUE;
    IDXGISwapChain* sc; ID3D11Device* dev; ID3D11DeviceContext* ctx;
    HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &sd, &sc, &dev, nullptr, &ctx);
    if (FAILED(hr)) { printf("no d3d11 %lx\n", hr); return 2; }
    ID3D11Texture2D* bb; sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&bb);
    ID3D11RenderTargetView* rtv; dev->CreateRenderTargetView(bb, nullptr, &rtv);
    auto frame = [&](int n) { for (int i = 0; i < n; i++) { MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
        const float c[4] = {.35f, .6f, .85f, 1}; ctx->OMSetRenderTargets(1, &rtv, nullptr); ctx->ClearRenderTargetView(rtv, c);
        ID3D11RenderTargetView* now = nullptr; sc->Present(0, 0); ctx->OMGetRenderTargets(1, &now, nullptr); CHECK(now == rtv); if (now) now->Release(); Sleep(10); } };

    static Health player, enemy, other, marked;
    player.hp() = 12; enemy.hp() = 100; other.hp() = 50;
    struct Counter { char pad[0x20]; int state; int pad2; int64_t shown, real; } studs{}, bricks{};
    // Build the published pointer paths.
    auto path = [&](size_t root, std::initializer_list<size_t> steps, char* target) {
        char* at = (char*)calloc(1, 0x1000); *(char**)(base + root) = at;
        for (const size_t* s = steps.begin(); s != steps.end() - 1; s++) {
            bool last = s == steps.end() - 2;
            char* next = last ? target - *(s + 1) : (char*)calloc(1, 0x1000);
            *(char**)(at + *s) = next; at = next;
        } };

    frame(5);
    // Nothing is identified yet: other objects must be left alone even though a weapon is equipped.
    other.set(48); CHECK(other.hp() == 48);
    if (!unknownVersion) {  // recognised by the marker value alone
        *(int*)(marked.data + 0x7C) = 0x3C003266;
        int left = 0; for (int i = 0; i < 4; i++) { marked.hp() = 6; marked.set(5); left += marked.hp(); }
        CHECK(left == 20 || left == 21);
    }
    path(0x2AB3750, {0x278, 0x8, 0x128, 0x78, 0x50, 0x8, 0xB18}, player.data + 0x48);
    if (unknownVersion) {
        player.set(11); CHECK(player.hp() == 11); game_setStuds(&studs, 50); CHECK(studs.real == 50 && studs.shown == 50);
        frame(5); printf(failed ? "%d FAILED\n" : "unknown version: game untouched, no crash\n", failed); return failed;
    }
    // The save file for this run starts with survival on and the Wood set: 23% protection, +25% damage.
    int lost = 0; notified = 0;
    for (int i = 0; i < 36; i++) { player.hp() = 12; player.set(11); lost += 12 - player.hp(); }
    CHECK(lost == 27 || lost == 28); CHECK(notified > 0);
    player.hp() = 12; player.set(0); CHECK(player.hp() == 0);
    player.set(12); CHECK(player.hp() == 12);
    enemy.hp() = 100; for (int i = 0; i < 8; i++) enemy.set(enemy.hp() - 1); CHECK(enemy.hp() == 90);

    game_setStuds(&bricks, 1); game_setStuds(&bricks, 2); CHECK(bricks.real == 2);
    path(0x2B04970, {0x7C8, 0xA0, 0x98, 0x0, 0x8, 0x28, 0x930}, (char*)&studs.real);
    game_setStuds(&studs, 5000); CHECK(studs.real == 5000 && studs.shown == 5000);
    CHECK(studs.state == 2); studs.state = 7; game_setStuds(&studs, 5010); CHECK(studs.state == 7);  // flags survive the hook
    frame(interactive ? 1 : 130);  // long enough for the once-a-second save
    if (interactive) { for (int i = 0; i < 6; i++) { player.hp() = 12; player.set(11); } printf("ready\n"); fflush(stdout); for (int i = 0; i < 2500 && !(GetAsyncKeyState(VK_F10) & 0x8000); i++) frame(1); printf("studs %lld\n", (long long)studs.real); }
    printf(failed ? "%d FAILED\n" : "fake game: all passed\n", failed);
    return failed;
}
