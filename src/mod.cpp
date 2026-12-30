// LEGO Worlds Survival Mode: the part that runs inside the game.
//
// The game loads d3d11.dll from its own folder first. This DLL takes that name, passes every call on to the real
// Direct3D 11 in System32, draws the survival menu on top of each frame, and hooks two places in the game's code: where
// it stores health and where it stores studs. scene.cpp shows the gear, terrain.cpp counts bricks, and native.cpp connects the
// game's own backpack, chests and building tools. Nothing on disk in the game is modified.
//
// The hook locations come from byte patterns published in Cheat Engine tables for the Steam DX11 build. A pattern has to
// match exactly once or that hook stays off, so a different game version loses features instead of crashing.
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <tlhelp32.h>
#include <atomic>
#include <cstdio>
#include <fstream>
#include <map>
#include <mutex>
#include "imgui.h"
#include "imgui_impl_dx11.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"
#include "patch.h"
#include "crash.h"

extern "C" __declspec(dllexport) const char LWSM_MOD_MARKER[] = "LWSM_SURVIVAL_MOD";  // Forge looks for this

static HMODULE g_real, g_self;
sm::fs::path g_dir;
std::mutex g_lock;   // guards g_game and the detection state below; game threads and the render thread both use them
sm::Survival g_game;
int g_care;

double seconds() { static LARGE_INTEGER f, a; LARGE_INTEGER t; static bool once = (QueryPerformanceFrequency(&f), QueryPerformanceCounter(&a), true); (void)once; QueryPerformanceCounter(&t); return double(t.QuadPart - a.QuadPart) / double(f.QuadPart); }
void logLine(const char* fmt, ...) {
    static std::mutex m; std::lock_guard<std::mutex> l(m);
    static FILE* f = _wfopen((g_dir / L"log.txt").c_str(), L"w");
    if (!f) return;
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(f, "%02d:%02d:%02d ", t.wHour, t.wMinute, t.wSecond);
    va_list a; va_start(a, fmt); vfprintf(f, fmt, a); va_end(a);
    fputc('\n', f); fflush(f);
}

// ---------------------------------------------------------------- game memory

static uint8_t* moduleBase() { return (uint8_t*)GetModuleHandleW(nullptr); }

template <class T> static bool peek(uintptr_t address, T& out) {
    SIZE_T n = 0;
    return address > 0xFFFF && ReadProcessMemory(GetCurrentProcess(), (void*)address, &out, sizeof(T), &n) && n == sizeof(T);
}
static uintptr_t g_playerSeen, g_studsObject;  // last confirmed objects, 0 until identified
static int64_t g_studs = -1;
static int g_healthEvents, g_studEvents;

// Whose health it is, the game knows (native.cpp). Where that isn't connected, the player's has a marker next to it.
static bool isPlayer(uintptr_t obj) {
    int marker = 0;
    return peek(obj + 0x7C, marker) && marker == 0x3C003266;
}

extern "C" int __attribute__((used)) lwsm_onHealth(uintptr_t obj, int oldHp, int newHp, const void* part) {
    sm::Spot where; std::string who; const int mine = native::isPlayers(part, &where, &who); const bool lava = native::inLava(); std::lock_guard<std::mutex> l(g_lock);
    g_healthEvents++;
    if (mine > 0 || (mine < 0 && isPlayer(obj))) {
        if (!g_playerSeen) logLine("player health identified (%d -> %d)", oldHp, newHp);
        g_playerSeen = obj;
        return g_game.onPlayerHealth(oldHp, newHp, rand() % 100, lava, where, unsigned(rand()));
    }
    // Until the player has been recognised once, this could be the player, and extra damage must not go to them.
    if (mine < 0 && !g_playerSeen) return newHp;
    int hp = g_game.onEnemyHealth(oldHp, newHp, rand() % 100);
    if (hp < oldHp && hp <= 0) g_game.enemyDefeated(rand() % 100, rand(), where, who);
    return hp;
}

extern "C" int64_t __attribute__((used)) lwsm_onStuds(uintptr_t obj, int64_t oldStuds, int64_t newStuds) {
    std::lock_guard<std::mutex> l(g_lock);
    g_studEvents++;
    if (obj != g_studsObject) {
        // The game has one object for all coins. The player's studs are in the first of its counters; others hold what is still on its way there.
        uintptr_t coins = 0, first = 0; if (!peek((uintptr_t)patch::gameBase() + 0x2AA0228, coins) || !peek(coins + 0x130, first) || !first || obj != first + 0x40) return newStuds;
        logLine("stud counter identified (%lld)", (long long)newStuds);
        g_studsObject = obj;
    }
    if (oldStuds > 0) g_game.studsFound(newStuds - oldStuds, rand() % 100, rand());
    g_studs = g_game.onStuds(oldStuds, newStuds);
    return g_studs;
}

// Called with g_lock held. The game's own setter writes the same two fields.
static bool spendStuds(int amount) {
    int64_t v[2];
    if (!g_studsObject || !peek(g_studsObject + 0x28, v) || v[0] != v[1] || v[0] != g_studs || g_studs < amount) return false;
    v[0] = v[1] = g_studs - amount;
    SIZE_T n = 0;
    if (!WriteProcessMemory(GetCurrentProcess(), (void*)(g_studsObject + 0x28), v, sizeof v, &n) || n != sizeof v) return false;
    g_studs = v[0];
    return true;
}

// The hooked code jumps here. Every register and flag the game may still need is kept.
extern "C" { extern void lwsm_healthStub(); extern void lwsm_studsStub(); void *lwsm_healthReturn, *lwsm_studsReturn; }
#define SAVE_ALL                                                                                                      \
    "pushfq\n push %rax\n push %rcx\n push %rdx\n push %r8\n push %r9\n push %r10\n push %r11\n push %rbp\n"           \
    "mov %rsp, %rbp\n and $-16, %rsp\n sub $0x80, %rsp\n"                                                             \
    "movups %xmm0, 0x20(%rsp)\n movups %xmm1, 0x30(%rsp)\n movups %xmm2, 0x40(%rsp)\n"                                \
    "movups %xmm3, 0x50(%rsp)\n movups %xmm4, 0x60(%rsp)\n movups %xmm5, 0x70(%rsp)\n"
#define RESTORE_ALL                                                                                                   \
    "movups 0x20(%rsp), %xmm0\n movups 0x30(%rsp), %xmm1\n movups 0x40(%rsp), %xmm2\n"                                \
    "movups 0x50(%rsp), %xmm3\n movups 0x60(%rsp), %xmm4\n movups 0x70(%rsp), %xmm5\n"                                \
    "mov %rbp, %rsp\n pop %rbp\n pop %r11\n pop %r10\n pop %r9\n pop %r8\n pop %rdx\n pop %rcx\n"
asm(".text\n.globl lwsm_healthStub\nlwsm_healthStub:\n" SAVE_ALL
    // rsi = health object, edi = old value, eax = ebx = new value, r14 = the part of its owner that holds it
    "mov %rsi, %rcx\n mov %edi, %edx\n mov %eax, %r8d\n mov %r14, %r9\n call lwsm_onHealth\n" RESTORE_ALL
    "lea 8(%rsp), %rsp\n popfq\n"
    "mov %eax, %ebx\n mov %eax, 0x48(%rsi)\n cmp %edi, %ebx\n jmp *lwsm_healthReturn(%rip)\n"
    ".globl lwsm_studsStub\nlwsm_studsStub:\n" SAVE_ALL
    // rbx = counter object, rdi = new value; the flags are tested right after the hook
    "mov %rbx, %rcx\n mov 0x28(%rbx), %rdx\n mov %rdi, %r8\n call lwsm_onStuds\n mov %rax, %rdi\n" RESTORE_ALL
    "pop %rax\n popfq\n mov %rdi, 0x30(%rbx)\n mov %rdi, 0x28(%rbx)\n jmp *lwsm_studsReturn(%rip)\n");

struct Hook { const char* name; std::vector<uint8_t> pattern; int offset, length; void (*stub)(); void** back; int matches = 0; bool active = false; };
static Hook g_hooks[] = {
    // movsx eax,bl / mov [rsi+48],eax / cmp ebx,edi
    {"health", {0x0F, 0xBE, 0xC3, 0x89, 0x46, 0x48, 0x3B, 0xDF}, 3, 5, lwsm_healthStub, &lwsm_healthReturn},
    // mov [rbx+30],rdi / mov [rbx+28],rdi / jne
    {"studs", {0x48, 0x89, 0x7B, 0x30, 0x48, 0x89, 0x7B, 0x28, 0x75}, 0, 8, lwsm_studsStub, &lwsm_studsReturn},
};

static uint8_t* allocNear(uint8_t* site) {
    SYSTEM_INFO si; GetSystemInfo(&si);
    uintptr_t step = si.dwAllocationGranularity, base = (uintptr_t)site & ~(step - 1);
    for (uintptr_t d = step; d < 0x70000000; d += step)
        for (uintptr_t at : {base - d, base + d})
            if (void* p = VirtualAlloc((void*)at, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE)) return (uint8_t*)p;
    return nullptr;
}

static void installHooks() {
    uint8_t* base = moduleBase();
    auto* nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
    wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH);
    char name[MAX_PATH * 3] = "";  // file name only: the folder can contain the player's user name
    WideCharToMultiByte(CP_UTF8, 0, wcsrchr(exe, L'\\') ? wcsrchr(exe, L'\\') + 1 : exe, -1, name, sizeof name, nullptr, nullptr);
    logLine("Survival Mode loaded into %s, build stamp %08lX, image size %lX", name, nt->FileHeader.TimeDateStamp, nt->OptionalHeader.SizeOfImage);
    for (Hook& h : g_hooks) {
        uint8_t* found = nullptr;
        auto* sec = IMAGE_FIRST_SECTION(nt);
        for (int i = 0; i < nt->FileHeader.NumberOfSections; i++) {
            if (!(sec[i].Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
            uint8_t *p = base + sec[i].VirtualAddress, *end = p + sec[i].Misc.VirtualSize;
            while ((p = std::search(p, end, h.pattern.begin(), h.pattern.end())) != end) { found = p++; h.matches++; }
        }
        if (h.matches != 1) { logLine("%s: pattern matched %d times, feature is off", h.name, h.matches); continue; }
        uint8_t* site = found + h.offset;
        uint8_t* near_ = allocNear(site);
        if (!near_) { logLine("%s: no memory near the game code, feature is off", h.name); continue; }
        const uint8_t jumpAbs[6] = {0xFF, 0x25, 0, 0, 0, 0};
        void* target = (void*)h.stub;
        memcpy(near_, jumpAbs, 6); memcpy(near_ + 6, &target, 8);
        *h.back = site + h.length;
        uint8_t jump[16]; memset(jump, 0x90, sizeof jump);
        int32_t rel = (int32_t)(near_ - (site + 5));
        jump[0] = 0xE9; memcpy(jump + 1, &rel, 4);
        patch::write(site, jump, h.length);
        h.active = *site == 0xE9;
        logLine("%s: hooked at +%llX (%s)", h.name, (unsigned long long)(site - base), h.active ? "ok" : "failed");
    }
}

// ---------------------------------------------------------------- saving

// Each of the game's saved games has a survival mode of its own, in a file with the same number. The game says which one is being played and
// which there are. All of this with g_lock held.
namespace saves {
enum { NOTHING = -9, NEW = -1, SINGLE = 4 };                          // NEW: a game that hasn't been saved yet. SINGLE: another version of the game, where that isn't known
static int g_now = NOTHING, g_asked = NOTHING; static double g_since; static unsigned g_before; static bool g_seen[4], g_gone[4]; static double g_last[4];
static bool known() { return g_now != NOTHING; }
static sm::fs::path file(int n) { return n == SINGLE ? g_dir / L"save.txt" : g_dir / L"saves" / (L"slot" + std::to_wstring(n + 1) + L".txt"); }
static sm::fs::path older(const sm::fs::path& p) { sm::fs::path o = p; o.replace_extension(L".old.txt"); return o; }
static void setAside(const sm::fs::path& p) { std::error_code ec; if (!sm::fs::exists(p, ec)) return; sm::fs::remove(older(p), ec); sm::fs::rename(p, older(p), ec); }
static void write() {
    if (!g_game.dirty || g_now == NOTHING || g_now == NEW) return;
    std::error_code ec; if (g_now != SINGLE) sm::fs::create_directories(g_dir / L"saves", ec);
    if (sm::writeFile(file(g_now), g_game.toText())) g_game.dirty = false;
}
static void adopt(const std::string& text) { g_game.fromText(text); g_game.messages.clear(); if (g_game.enabled && !g_game.toolsGiven) g_game.setEnabled(true); g_game.unlocked.clear(); g_game.locksKnown = false; }  // a save from before tools existed
static void open(int n, bool there) {
    const sm::fs::path p = file(n); std::error_code ec; std::string text = sm::readFile(p); const char* how = text.empty() ? "is new" : "goes on";
    g_game.fromText(text); if (n != SINGLE && !text.empty() && (g_gone[n] || (g_game.gameSaved && !there))) { setAside(p); text.clear(); how = "starts over, because the saved game it belonged to is gone"; }
    // Before each saved game had its own, there was one for all of them. It goes to the first that is played.
    if (n != SINGLE && text.empty() && there && !g_gone[n]) if (const std::string old = sm::readFile(g_dir / L"save.txt"); !old.empty()) { text = old; setAside(g_dir / L"save.txt"); how = "takes over what there was"; }
    adopt(text); g_now = n; if (n != SINGLE) { g_gone[n] = false; if (there) g_game.gameSaved = true; } g_game.dirty = g_game.dirty || !text.empty();
    logLine("survival mode for %s %s: it is %s, %zu items owned", n == SINGLE ? "all saved games" : ("saved game " + std::to_string(n + 1)).c_str(), how, g_game.enabled ? "on" : "off", g_game.bag.size());
}
static void follow() {  // every frame
    bool there[4] = {}; const int n = native::slot(there); const double now = seconds();
    if (n == -2) { if (g_now == NOTHING) open(SINGLE, true); return; }
    if (g_now == SINGLE) return;
    unsigned all = 0; for (int i = 0; i < 4; i++) { if (there[i]) { g_seen[i] = true; g_last[i] = now; all |= 1u << i; } else if (g_seen[i] && now - g_last[i] > 2) { g_seen[i] = false; g_gone[i] = true; logLine("saved game %d was deleted", i + 1); } }
    if (n == -3) return;
    if (n != g_asked) { g_asked = n; g_since = now; if (n < 0) g_before = all; }
    if (n >= 0 && g_now >= 0 && n != g_now) { write(); adopt(""); g_now = NOTHING; }
    if (!native::hasPlayer()) { g_since = now; return; }
    if (now - g_since < (n < 0 ? 5 : 1)) return;
    if (n == g_now && !(n >= 0 && g_gone[n])) { if (n >= 0 && there[n] && !g_game.gameSaved) { g_game.gameSaved = true; g_game.dirty = true; } return; }
    if (n < 0) { write(); adopt(""); g_now = NEW; g_before = all; logLine("a new game, which isn't saved yet"); return; }
    if (g_now == NEW && !(g_before >> n & 1)) { setAside(file(n)); g_now = n; g_gone[n] = false; g_game.gameSaved = there[n]; g_game.dirty = true; write(); logLine("the new game is saved as number %d", n + 1); return; }
    write(); open(n, there[n]);
}
}  // namespace saves

// ---------------------------------------------------------------- overlay

static ID3D11Device* g_device; static ID3D11DeviceContext* g_context; static HWND g_window;
std::atomic<bool> g_menuOpen{false};
static std::map<std::string, ID3D11ShaderResourceView*> g_icons;

static std::atomic<bool> g_menuKey{false};
// Every message the game takes from its queue comes by here first. True: it was dealt with and the game doesn't get it.
// The mod doesn't take over the window itself: other programs do that too, and two that both insist end up calling each other forever.
bool filterMessage(const MSG& g, LRESULT& r) {
    const UINT m = g.message; const WPARAM wp = g.wParam; r = 0;
    if ((m == WM_KEYDOWN || m == WM_SYSKEYDOWN) && (wp == VK_F8 || wp == VK_INSERT) && !(g.lParam & (1 << 30))) g_menuKey = true;
    if (!g_window || g.hwnd != g_window) return false;
    if (g_menuOpen) switch (m) {  // the menu reads input itself; the game shouldn't react underneath
        case WM_INPUT: r = DefWindowProcW(g.hwnd, m, wp, g.lParam); return true;
        case WM_KEYDOWN: case WM_KEYUP: case WM_CHAR: case WM_MOUSEMOVE: case WM_MOUSEWHEEL:
        case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_LBUTTONDBLCLK: case WM_RBUTTONDOWN: case WM_RBUTTONUP: case WM_RBUTTONDBLCLK:
        case WM_MBUTTONDOWN: case WM_MBUTTONUP: return true;
    }
    if (m == WM_CLOSE || (m == WM_SYSCOMMAND && (wp & 0xFFF0) == SC_CLOSE)) crash::closed();
    return false;
}

static ID3D11ShaderResourceView* icon(const sm::ItemDef& d, int material) {
    if (d.slot > sm::WEAPON) return nullptr;
    auto it = g_icons.find(d.id + "|" + std::to_string(material)); if (it != g_icons.end()) return it->second;
    static int made; static double from; if (seconds() - from > .015) { from = seconds(); made = 0; } if (made++ > 3) return nullptr;  // a few per picture, so a long list doesn't make the game wait
    return g_icons[d.id + "|" + std::to_string(material)] = scene::iconOf(g_device, d, material);
}

static void drawIcon(const sm::ItemDef& d, int material, float size) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float* c = sm::gMaterials[size_t(material)].rgb;
    ImU32 col = ImGui::GetColorU32(ImVec4(c[0], c[1], c[2], 1)), dark = ImGui::GetColorU32(ImVec4(c[0] * .55f, c[1] * .55f, c[2] * .55f, 1));
    auto box = [&](float x0, float y0, float x1, float y1, ImU32 k) { dl->AddRectFilled({p.x + x0 * size, p.y + y0 * size}, {p.x + x1 * size, p.y + y1 * size}, k, size * .08f); };
    if (d.slot <= sm::WEAPON) {
        dl->AddRectFilled(p, {p.x + size, p.y + size}, 0x30FFFFFF, size * .1f);
        if (auto* t = icon(d, material)) dl->AddImage((ImTextureID)t, p, {p.x + size, p.y + size});
    }
    else if (d.slot > sm::WEAPON) {  // tools: a grip with a different head each
        box(.3f, .55f, .5f, .95f, dark); box(.2f, .35f, .7f, .6f, col);
        if (d.slot == sm::BUILD) { box(.6f, .15f, .9f, .4f, col); box(.65f, .08f, .73f, .15f, col); box(.78f, .08f, .86f, .15f, col); }
        if (d.slot == sm::PAINT) box(.68f, .1f, .9f, .55f, ImGui::GetColorU32(ImVec4(.9f, .25f, .3f, 1)));
        if (d.slot == sm::LANDSCAPE) { box(.6f, .2f, .95f, .3f, ImGui::GetColorU32(ImVec4(.3f, .7f, .3f, 1))); box(.7f, .3f, .85f, .5f, dark); }
        if (d.slot == sm::DISCOVER) dl->AddCircle({p.x + .75f * size, p.y + .3f * size}, size * .18f, col, 0, size * .07f);
        if (d.slot == sm::COPY) { box(.6f, .1f, .8f, .35f, dark); box(.7f, .2f, .92f, .45f, col); }
    }
    ImGui::Dummy({size, size});
}

static void durabilityBar(const sm::Owned& o, float width) {
    float f = (float)o.durability / sm::statsFor(*g_game.def(o.def), o.material).durability;
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, f > .5f ? ImVec4(.3f, .75f, .3f, 1) : f > .2f ? ImVec4(.9f, .7f, .15f, 1) : ImVec4(.85f, .25f, .2f, 1));
    ImGui::ProgressBar(f, {width, 8}, "");
    ImGui::PopStyleColor();
}

static std::string abilities(const sm::ItemDef& d) { std::string o; for (auto& p : d.perks) o += (o.empty() ? "" : "\n") + std::string(sm::kPerks[p.first].name) + ": " + sm::perkText(p.first, p.second); return o; }
static std::string statText(const sm::ItemDef& d, int m) {
    sm::Stats s = sm::statsFor(d, m);
    if (d.slot > sm::WEAPON) { char b[80]; snprintf(b, sizeof b, "%.1f uses per second, %d durability", s.power / 100. / sm::kToolSeconds[d.slot - sm::BUILD], s.durability); return b; }
    return (d.slot == sm::WEAPON ? "+" + std::to_string(s.power) + "% damage dealt, " : "-" + std::to_string(s.power) + "% damage taken, ") +
           std::to_string(s.durability) + " durability" + (d.dig ? ", +" + std::to_string(d.dig) + "% bricks when digging" : "") + (d.perks.empty() ? "" : d.perks.size() == 1 ? ", 1 ability" : ", " + std::to_string(d.perks.size()) + " abilities");
}

static void brickPicture(int material, float size) {
    ImVec2 p = ImGui::GetCursorScreenPos(); const float* c = sm::gMaterials[size_t(material)].rgb; ImU32 col = ImGui::GetColorU32(ImVec4(c[0], c[1], c[2], 1)); auto* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled({p.x, p.y + size * .25f}, {p.x + size, p.y + size}, col, 2); for (float x : {.12f, .6f}) dl->AddRectFilled({p.x + size * x, p.y}, {p.x + size * (x + .28f), p.y + size * .25f}, col);
    ImGui::Dummy({size, size});
}
static bool matches(const std::string& name, const char* want) { auto low = [](std::string s) { for (char& c : s) c = char(tolower(uint8_t(c))); return s; }; return low(name).find(low(want)) != std::string::npos; }
static void materialsTab() {
    static char find[40]; static bool all; static int chosen = -1, amount = 10;
    ImGui::SetNextItemWidth(220); ImGui::InputTextWithHint("##find", "Search", find, sizeof find); ImGui::SameLine(); ImGui::Checkbox("Show the ones I haven't found", &all);
    int have = 0; for (char k : g_game.known) have += k; ImGui::SameLine(0, 30); ImGui::TextDisabled("%d of %d found", have, sm::materialCount());
    ImGui::TextDisabled("Click a material to drop some of its bricks."); ImGui::BeginChild("materials"); int columns = std::max(1, int(ImGui::GetContentRegionAvail().x / 250));
    if (ImGui::BeginTable("m", columns)) {
        for (int i = 0; i < sm::materialCount(); i++) {
            const sm::Material& m = sm::gMaterials[size_t(i)]; bool known = g_game.known[size_t(i)]; if ((!known && !all) || !matches(m.name, find)) continue;
            ImGui::TableNextColumn(); ImGui::PushID(i); ImVec2 at = ImGui::GetCursorPos(); if (ImGui::Selectable("##pick", false, 0, {0, 24}) && known && g_game.bricks(i) > 0) { chosen = i; ImGui::OpenPopup("throw"); }
            ImGui::SetItemTooltip("%s", sm::effectText(m).c_str()); ImGui::SetCursorPos(at); brickPicture(i, 20); ImGui::SameLine(); if (known) ImGui::Text("%s  %d", m.name.c_str(), g_game.bricks(i)); else ImGui::TextDisabled("%s", m.name.c_str());
            if (chosen == i && ImGui::BeginPopup("throw")) {
                const int have = g_game.bricks(i); amount = std::clamp(amount, 1, std::max(1, have)); ImGui::Text("%s", m.name.c_str()); ImGui::SetNextItemWidth(220); ImGui::SliderInt("##amount", &amount, 1, std::max(1, have), "%d", ImGuiSliderFlags_AlwaysClamp | (have > 500 ? ImGuiSliderFlags_Logarithmic : 0));
                ImGui::BeginDisabled(!g_game.bricksDrop || have < 1); if (ImGui::Button("Drop them")) { g_game.dropBricks(i, amount); ImGui::CloseCurrentPopup(); } ImGui::SameLine(); if (ImGui::Button("All")) amount = have; ImGui::EndDisabled(); ImGui::EndPopup();
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::EndChild();
}

// Food the player has, and what lets them eat it.
static void foodTab() {
    ImGui::TextWrapped("Wounds don't heal by themselves. Eat something: take it out of your backpack and attack with it in hand, or use the buttons here. Creatures and enemies leave food behind when they are defeated, and food you find in chests or get from others works too.");
    if (!native::eats()) { ImGui::TextWrapped("This game version is different, so eating doesn't work in it."); return; }
    ImGui::Spacing(); if (g_game.larder.empty()) ImGui::TextDisabled("You have nothing to eat.");
    for (size_t i = 0; i < g_game.larder.size(); i++) { auto& f = g_game.larder[i]; ImGui::PushID(int(i)); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(f.second.c_str()); ImGui::SameLine(220); ImGui::TextDisabled("%d%% of your health", g_game.foods[f.first]); ImGui::SameLine(420); ImGui::BeginDisabled(!g_game.enabled); if (ImGui::Button("Eat", {80, 0})) native::eat(f.first); ImGui::EndDisabled(); ImGui::PopID(); }
}
// What has to be done for the characters that need more than being found.
static void charactersTab() {
    if (g_game.names.empty()) { ImGui::TextWrapped("The characters you make in Survival Forge are listed here."); return; }
    for (auto& n : g_game.names) {
        const bool has = g_game.unlocked.count(n.first); ImGui::PushID(n.first.c_str()); ImGui::Text("%s", n.second.c_str()); ImGui::SameLine(240);
        if (has) ImGui::TextColored({.4f, .9f, .4f, 1}, "unlocked");
        else {
            const std::string task = g_game.task(n.first); auto l = g_game.locks.find(n.first); const auto p = g_game.progress(n.first);
            if (task.empty()) ImGui::TextDisabled("%s", g_game.met.count(n.first) ? "found, but not unlocked yet" : "find them with the Discovery Tool");
            else if (g_game.earned.count(n.first)) ImGui::TextDisabled("%s", g_game.met.count(n.first) ? "done. They are being unlocked" : "done. Now find them with the Discovery Tool");
            else { ImGui::PushTextWrapPos(); ImGui::Text("%c%s%s", toupper(uint8_t(task[0])), task.c_str() + 1, l->second.how.find ? ", and find them with the Discovery Tool" : ""); ImGui::PopTextWrapPos(); if (p.second > 1) { char b[60]; snprintf(b, sizeof b, "%lld of %lld", (long long)p.first, (long long)p.second); ImGui::ProgressBar(float(p.first) / float(p.second), {240, 0}, b); } if (!g_game.enabled && g_game.needsSurvival(n.first)) ImGui::TextDisabled("Only counts while survival mode is on"); }
        }
        ImGui::PopID(); ImGui::Separator();
    }
}
static void settingsTab() {
    if (ImGui::Checkbox("Keep everything when defeated", &g_game.keep)) g_game.dirty = true;
    ImGui::PushTextWrapPos(); ImGui::TextDisabled("When this is off, being defeated makes you drop %d random things you have where it happened. Up to %d bricks of a material count as one. Pick them up again before you leave, or they are gone.", sm::Survival::kLost, sm::Survival::kStack);
    ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();
    if (const auto lacks = native::lacking(); !lacks.empty()) {
        ImGui::TextUnformatted("Stuck in the first world?"); std::vector<std::string> animals, tool; std::string names;
        for (auto& x : lacks) if (x.second.find(' ') != std::string::npos) tool.push_back(x.first); else { animals.push_back(x.first); names += (names.empty() ? "the " : " and the ") + x.second; }
        if (!animals.empty() && ImGui::Button(("Discover " + names).c_str())) { logLine("the player asks for %s", names.c_str()); native::find(animals); }
        if (!animals.empty() && !tool.empty()) ImGui::SameLine();
        if (!tool.empty() && ImGui::Button("Get the Discovery Tool out")) { logLine("the player asks for the Discovery Tool"); native::find(tool); }
        ImGui::TextDisabled("Its quests only go on once you know both the pig and the chicken. This discovers and unlocks them for you, and the game counts it as if you had. The Discovery Tool goes into your backpack if you don't have it yet, and into your hand."); ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();
    }
    if (ImGui::Checkbox("The Discovery Tool works on everything while survival mode is off", &g_game.openTool)) g_game.dirty = true;
    ImGui::TextDisabled("Without the mod, the game itself refuses some characters and creatures until a quest is done, and those that attack until they are tranquilized. While survival mode is on, that stays as it is."); ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();
    if (saves::g_now == saves::NEW) ImGui::TextUnformatted("This is a new game. What you have here is kept once the game has saved it."); else if (saves::g_now != saves::SINGLE) ImGui::Text("This belongs to saved game %d. The others have their own.", saves::g_now + 1); else ImGui::TextUnformatted("This game version is different, so all saved games share one survival mode.");
    if (ImGui::Button("Start survival over...")) ImGui::OpenPopup("Start over?");
    ImGui::SameLine(); ImGui::TextDisabled("Only for this saved game."); ImGui::PopTextWrapPos();
    if (ImGui::BeginPopupModal("Start over?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Everything survival mode has given you in this saved game is gone for good:\nweapons, armor, tools, bricks, known materials and what you did for characters.\nThe game's own things and your settings stay.");
        if (ImGui::Button("Start over", {120, 0})) { g_game.startOver(); logLine("survival mode starts over"); ImGui::CloseCurrentPopup(); } ImGui::SameLine(); if (ImGui::Button("Cancel", {120, 0})) ImGui::CloseCurrentPopup(); ImGui::EndPopup();
    }
}

static void drawMenu() {
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos({io.DisplaySize.x / 2, io.DisplaySize.y / 2}, ImGuiCond_Appearing, {.5f, .5f});
    ImGui::SetNextWindowSize({std::min(800.f, io.DisplaySize.x * .9f), std::min(560.f, io.DisplaySize.y * .9f)}, ImGuiCond_Appearing);
    bool open = true;
    ImGui::Begin("Survival Mode", &open, ImGuiWindowFlags_NoCollapse);
    if (!saves::known()) { ImGui::TextWrapped("Load a saved game or start a new one. Each saved game has its own survival mode, so there is nothing to show until you are in one."); ImGui::End(); if (!open) g_menuOpen = false; return; }
    bool on = g_game.enabled;
    if (ImGui::Checkbox("Survival Mode is on", &on)) { g_game.setEnabled(on); logLine("the player switches survival mode %s", on ? "on" : "off"); }
    ImGui::SameLine(0, 30);
    if (g_studs >= 0) ImGui::Text("Studs: %lld", (long long)g_studs); else ImGui::TextDisabled("Pick up a few studs to use the workshop");
    if (!on) ImGui::TextColored({.4f, .9f, .4f, 1}, "Survival Mode is off: tools, building and flying have no limits.");
    else ImGui::TextDisabled("Armor %d%% less damage   Weapon +%d%% damage   Carrying %d of %d", g_game.protection(), g_game.weaponBonus(), g_game.carried, sm::Survival::kMaxCarried);
    if (ImGui::BeginTabBar("tabs")) {
        if (ImGui::BeginTabItem("My gear")) {
            ImGui::BeginChild("list");
            if (g_game.bag.empty()) ImGui::TextWrapped("Nothing here yet. Make something in the Workshop, or look in chests.");
            int dropped = -1; ImGuiListClipper rows; rows.Begin(int(g_game.bag.size())); while (rows.Step()) for (int i = rows.DisplayStart; i < rows.DisplayEnd; i++) {
                sm::Owned& o = g_game.bag[i];
                const sm::ItemDef& d = *g_game.def(o.def);
                bool worn = g_game.equipped[d.slot] == i;
                ImGui::PushID(i);
                drawIcon(d, o.material, 48); ImGui::SameLine();
                ImGui::BeginGroup();
                ImGui::Text("%s%s", g_game.label(o).c_str(), !worn ? "" : d.slot == sm::WEAPON ? "  (in hand)" : "  (equipped)");
                ImGui::TextDisabled("%s", statText(d, o.material).c_str()); if (!d.perks.empty()) ImGui::SetItemTooltip("%s", abilities(d).c_str());
                durabilityBar(o, 220);
                ImGui::EndGroup();
                ImGui::SameLine(std::max(330.f, ImGui::GetWindowWidth() - 390));
                if (d.slot == sm::WEAPON && native::active()) {  // the game decides what is in hand
                    ImGui::BeginDisabled(worn || (o.stand < 0 && !g_game.fits(d))); if (ImGui::Button(worn ? "In hand" : "Take out", {80, 0}) && g_game.bring(i)) native::hold(o.stand);
                    ImGui::EndDisabled();
                } else if (ImGui::Button(worn ? "Take off" : "Equip", {80, 0})) { if (worn) g_game.unequip(d.slot); else g_game.equip(i); }
                int cost = g_game.repairPrice(o), bricks = g_game.repairBricks(o);
                bool withBricks = bricks && g_game.bricks(o.material) >= bricks;
                ImGui::SameLine();
                ImGui::BeginDisabled(!cost || (!withBricks && g_studs < cost));
                char label[40]; if (!cost) strcpy(label, "Full"); else if (withBricks) snprintf(label, sizeof label, bricks == 1 ? "Repair (1 brick)" : "Repair (%d bricks)", bricks); else snprintf(label, sizeof label, "Repair (%d)", cost);
                if (ImGui::Button(label, {180, 0}) && (withBricks || spendStuds(cost))) { if (withBricks) g_game.gain(o.material, -int64_t(bricks) * sm::Survival::kBrick); o.durability = sm::statsFor(d, o.material).durability; g_game.dirty = true; }
                ImGui::EndDisabled();
                ImGui::SameLine(); ImGui::BeginDisabled(!g_game.gearDrops || !g_game.droppable(d)); if (ImGui::Button("Drop", {60, 0})) dropped = i; ImGui::EndDisabled();
                ImGui::SetItemTooltip("Puts it on the ground in front of you. It is gone if you leave it there.");
                ImGui::PopID();
                ImGui::Separator();
            }
            if (dropped >= 0) g_game.drop(dropped);
            if (!g_game.pack.empty()) {
                ImGui::SeparatorText("Everything else in your backpack"); std::string gone; ImGuiListClipper more; more.Begin(int(g_game.pack.size()));
                while (more.Step()) for (int i = more.DisplayStart; i < more.DisplayEnd; i++) { auto& x = g_game.pack[size_t(i)]; ImGui::PushID(x.first.c_str()); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(x.second.c_str()); ImGui::SameLine(330); ImGui::BeginDisabled(!g_game.enabled || !g_game.gearDrops); if (ImGui::Button("Drop", {60, 0})) gone = x.first; ImGui::EndDisabled(); ImGui::PopID(); }
                if (!gone.empty()) g_game.dropOther(gone);
            }
            ImGui::EndChild(); ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Food")) { foodTab(); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Workshop")) {
            static int mat = 0; static char find[40]; mat = std::clamp(mat, 0, sm::materialCount() - 1);
            if (!g_game.known[size_t(mat)]) for (int m = 0; m < sm::materialCount(); m++) if (g_game.known[size_t(m)]) { mat = m; break; }
            const sm::Material& material = sm::gMaterials[size_t(mat)];
            ImGui::SetNextItemWidth(320); ImGui::SetNextWindowSizeConstraints({320, 0}, {600, 360});
            if (ImGui::BeginCombo("Material", (material.name + "  (" + std::to_string(g_game.bricks(mat)) + " bricks)").c_str(), ImGuiComboFlags_HeightLargest)) {
                ImGui::SetNextItemWidth(-1); ImGui::InputTextWithHint("##find", "Search", find, sizeof find);
                std::vector<int> order; for (int m = 0; m < sm::materialCount(); m++) if (g_game.known[size_t(m)] && matches(sm::gMaterials[size_t(m)].name, find)) order.push_back(m);
                std::stable_sort(order.begin(), order.end(), [](int a, int b) { return g_game.bricks(a) > g_game.bricks(b); });
                for (int m : order) { ImGui::PushID(m); ImVec2 at = ImGui::GetCursorPos(); if (ImGui::Selectable("##m", m == mat, 0, {0, 22})) mat = m; ImGui::SetCursorPos(at); brickPicture(m, 18); ImGui::SameLine(); ImGui::Text("%s  %d", sm::gMaterials[size_t(m)].name.c_str(), g_game.bricks(m)); ImGui::PopID(); }
                ImGui::EndCombo();
            }
            ImGui::SameLine(0, 20); ImGui::TextDisabled("Break terrain to find more");
            ImGui::TextDisabled("%s", sm::effectText(material).c_str());
            ImGui::TextDisabled("The trader sells finished gear for studs. Some characters give it for an item they ask for.");
            static char wanted[40]; static int kind = 0; ImGui::SetNextItemWidth(165); ImGui::InputTextWithHint("##item", "Search items", wanted, sizeof wanted);
            const char* const kinds[] = {"Everything", "Armor", "Weapons", "Building tools", "My own"}; for (int k = 0; k < 5; k++) { ImGui::SameLine(0, k ? 8 : 16); ImGui::RadioButton(kinds[k], &kind, k); }
            std::vector<size_t> list;
            for (size_t i = 0; i < g_game.defs.size(); i++) { const sm::ItemDef& d = g_game.defs[i]; if (g_game.offered(d) && (kind == 0 || (kind == 1 && d.slot < sm::WEAPON) || (kind == 2 && d.slot == sm::WEAPON) || (kind == 3 && d.slot > sm::WEAPON) || (kind == 4 && d.custom)) && matches(d.name, wanted)) list.push_back(i); }
            { int closed = 0; for (auto& d : g_game.defs) closed += !d.hidden && g_game.locked(d); if (closed) ImGui::TextDisabled("%d more once you unlock the characters they belong to.", closed); }
            ImGui::BeginChild("shop"); if (list.empty()) ImGui::TextDisabled("Nothing like that.");
            ImGuiListClipper clip; clip.Begin(int(list.size()));
            while (clip.Step()) for (int row = clip.DisplayStart; row < clip.DisplayEnd; row++) {
                const size_t i = list[size_t(row)]; const sm::ItemDef& d = g_game.defs[i];
                ImGui::PushID((int)i);
                drawIcon(d, mat, 48); ImGui::SameLine();
                ImGui::BeginGroup();
                ImGui::Text("%s %s", material.name.c_str(), d.name.c_str());
                ImGui::TextDisabled("%s", statText(d, mat).c_str()); if (!d.perks.empty()) ImGui::SetItemTooltip("%s", abilities(d).c_str());
                ImGui::EndGroup();
                ImGui::SameLine(std::max(330.f, ImGui::GetWindowWidth() - 200));
                const int bricks = sm::statsFor(d, mat).bricks;
                char make[40]; snprintf(make, sizeof make, "Make (%d bricks)", bricks);
                ImGui::BeginDisabled(!g_game.known[size_t(mat)] || g_game.bricks(mat) < bricks);
                if (ImGui::Button(make, {180, 0})) g_game.craft(d, mat);
                ImGui::EndDisabled();
                ImGui::PopID();
                ImGui::Separator();
            }
            ImGui::EndChild(); ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Materials")) { materialsTab(); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Tools")) {
            const int now = native::tool();
            ImGui::Text("In your hands: %s", now < 0 ? "no building tool" : sm::kSlotNames[now]); ImGui::Spacing();
            if (!on) ImGui::TextWrapped("Survival Mode is off, so nothing here counts. The game's own tools have unlimited uses, building costs no bricks, and the Discovery Tool places everything you have discovered.");
            else for (int slot = sm::BUILD; slot < sm::SLOT_COUNT; slot++) {
                const int i = g_game.equipped[slot]; ImGui::TextDisabled("%s", sm::kSlotNames[slot]); ImGui::SameLine(170);
                if (i < 0) ImGui::TextUnformatted("none. Make one in the Workshop"); else ImGui::Text("%s, %d uses left", g_game.label(g_game.bag[size_t(i)]).c_str(), g_game.bag[size_t(i)].durability);
            }
            ImGui::Spacing();
            if (on) ImGui::TextWrapped("Building, painting and raising land use up bricks of the material you put down. Whatever breaks terrain makes its bricks drop there for you to pick up: tools, spades, pickaxes, pneumatic hammers, explosions and vehicles. The Discovery Tool only places what you picked up with it, %d things at most. What you take out of your backpack is always yours to use.", sm::Survival::kMaxCarried);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Characters")) { charactersTab(); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Settings")) { settingsTab(); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Loot")) {
            ImGui::TextDisabled("Ctrl+click a slider to type a number."); ImGui::Spacing();
            for (int i = 0; i < sm::RATE_COUNT; i++) {
                const sm::RateInfo& r = sm::kRates[i]; ImGui::PushID(i); ImGui::TextUnformatted(r.name); ImGui::SetNextItemWidth(320);
                if (ImGui::SliderInt("##rate", &g_game.rates[i], 0, r.most, i == sm::RATE_TRADER ? "%d" : "%d%%", ImGuiSliderFlags_AlwaysClamp | (r.most > 100 ? ImGuiSliderFlags_Logarithmic : 0))) g_game.dirty = true;
                ImGui::SameLine(); ImGui::BeginDisabled(g_game.rates[i] == r.usual); if (ImGui::SmallButton("Reset")) { g_game.rates[i] = r.usual; g_game.dirty = true; } ImGui::EndDisabled();
                ImGui::SameLine(); ImGui::PushTextWrapPos(); ImGui::TextDisabled("%s", r.what); ImGui::PopTextWrapPos(); ImGui::PopID();
            }
            ImGui::Spacing(); if (ImGui::Button("Reset all")) { g_game.usualRates(); g_game.dirty = true; }
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Status")) {
            auto row = [](const char* what, bool ok, const char* yes, const char* no) {
                ImGui::PushTextWrapPos(); ImGui::TextColored(ok ? ImVec4(.4f, .9f, .4f, 1) : ImVec4(1, .7f, .2f, 1), "%s: %s", what, ok ? yes : no); ImGui::PopTextWrapPos();
            };
            row("Health code", g_hooks[0].active, "found", "not found in this game version, so armor and weapons do nothing");
            row("Stud code", g_hooks[1].active, "found", "not found in this game version, so repairs can't cost studs");
            row("Terrain code", terrain::active(), "found", "not found in this game version, so bricks can't be collected or used up");
            row("Your character", native::hasPlayer() || g_playerSeen, "found", "not in a world yet");
            row("Stud counter", g_studsObject != 0, "recognised", "not recognised yet, pick up a few studs");
            row("Backpack code", native::active(), "found", "not found in this game version, so weapons and armor only work from this menu");
            if (native::hasPlayer()) { row("Bricks", g_game.bricksDrop, "drop where you dig", "go straight to you, because this game version is different"); row("Found gear", g_game.gearDrops, "drops on the ground", "goes straight to you, because this game version is different"); }
            char places[64]; snprintf(places, sizeof places, "room for %zu in the backpack, %zu in use", g_game.stands.size(), size_t(std::count_if(g_game.bag.begin(), g_game.bag.end(), [](const sm::Owned& o) { return o.stand >= 0; }))); row("Items", !g_game.stands.empty(), places, "not added yet. Press Install in Survival Forge again");
            row("Trader", native::traderSells(), "sells gear", "sells only the game's own things, because this game version is different"); row("Characters", native::friendsTrade(), "trade gear", "trade only the game's own things, because this game version is different");
            row("Food", native::eats(), "can be eaten", "can't be eaten in this game version"); row("Wounds", native::mends(), on ? "only heal with food" : "heal by themselves while survival mode is off", "heal by themselves, because this game version is different");
            row("Item models", scene::armorSeen(), "loaded", "none seen yet. Take something out of your backpack");
            if (g_care) ImGui::TextWrapped("The game crashed while starting, so %s. \"Install again\" in Survival Forge turns everything on again.", crash::kCare[g_care]);
            row("Materials", !sm::gBiomes.empty(), "read from your game", "the built-in list is used. Press Install in Survival Forge again to read your game's own");
            row("Building tools", native::toolsActive(), on ? "limited to what you made" : "unlimited, because survival mode is off", "not found in this game version, so they aren't limited");
            row("Flying", native::flyingActive(), on ? "off" : "on, because survival mode is off", "on. Either you chose that in Survival Forge, or this game version is different");
            ImGui::TextDisabled("Health changes seen: %d   Stud changes seen: %d", g_healthEvents, g_studEvents);
            ImGui::Spacing();
            ImGui::TextWrapped("If something here stays orange, open Survival Forge and press \"Save problem report\".");
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
    if (!open) g_menuOpen = false;
}

static bool g_opened;  // the menu, since the game started
static void drawHud(double now) {
    static std::string toast; static double until = 0;
    if (!g_game.messages.empty() && now >= until) { toast = g_game.messages.front(); g_game.messages.erase(g_game.messages.begin()); until = now + (g_game.messages.empty() ? 3 : 1.2); }
    ImVec2 size = ImGui::GetIO().DisplaySize;
    const int flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
    if (now < until) {
        ImGui::SetNextWindowPos({size.x / 2, size.y * .2f}, 0, {.5f, .5f}); ImGui::SetNextWindowBgAlpha(.7f);
        ImGui::Begin("##toast", nullptr, flags); ImGui::TextUnformatted(toast.c_str()); ImGui::End();
    } else if (!g_opened && (now < 30 || (saves::known() && !g_game.enabled))) {  // stays until the menu was found once
        ImGui::SetNextWindowPos({size.x / 2, 12}, 0, {.5f, 0}); ImGui::SetNextWindowBgAlpha(.7f);
        ImGui::Begin("##hint", nullptr, flags); ImGui::TextUnformatted("Press F8 or Insert for Survival Mode (on many laptops: Fn + F8)"); ImGui::End();
    }
    if (!g_game.enabled) return;
    ImGui::SetNextWindowPos({16, size.y - 16}, 0, {0, 1}); ImGui::SetNextWindowBgAlpha(.45f);
    ImGui::Begin("##hud", nullptr, flags);
    const int tool = native::tool();
    auto line = [](const char* what, int m) { ImGui::TextDisabled("%s", what); ImGui::SameLine(); brickPicture(m, 15); ImGui::SameLine(); ImGui::Text("%s  %d", sm::gMaterials[size_t(m)].name.c_str(), g_game.bricks(m)); };
    if (tool >= 0 && g_game.lastLaid >= 0) line("Building with", g_game.lastLaid);
    if (g_game.lastDug >= 0) line("Collected", g_game.lastDug);
    for (int s = 0; s < sm::GEAR_SLOTS + (tool >= 0); s++) {
        if (s) ImGui::SameLine();
        ImGui::BeginGroup();
        int i = g_game.equipped[s == sm::GEAR_SLOTS ? tool : s];
        if (i >= 0) { drawIcon(*g_game.def(g_game.bag[i].def), g_game.bag[i].material, 40); durabilityBar(g_game.bag[i], 40); }
        else { ImVec2 p = ImGui::GetCursorScreenPos(); ImGui::GetWindowDrawList()->AddRect(p, {p.x + 40, p.y + 40}, 0x50FFFFFF, 4); ImGui::Dummy({40, 40}); ImGui::Dummy({40, 8}); }
        ImGui::EndGroup();
    }
    ImGui::End();
}

static void readInput() {
    ImGuiIO& io = ImGui::GetIO();
    RECT r; GetClientRect(g_window, &r);
    io.DisplaySize = {(float)std::max<LONG>(r.right, 1), (float)std::max<LONG>(r.bottom, 1)};
    static LARGE_INTEGER freq, last; LARGE_INTEGER t;
    if (!freq.QuadPart) { QueryPerformanceFrequency(&freq); QueryPerformanceCounter(&last); }
    QueryPerformanceCounter(&t);
    io.DeltaTime = std::clamp((float)((double)(t.QuadPart - last.QuadPart) / freq.QuadPart), 0.0001f, 0.25f); last = t;
    // The picture can be in a window inside the game's own, so any window of the game counts.
    DWORD owner = 0; HWND front = GetForegroundWindow(); if (front) GetWindowThreadProcessId(front, &owner); bool focused = owner == GetCurrentProcessId();
    auto down = [&](int vk) { return focused && (GetAsyncKeyState(vk) & 0x8000); };
    // Two ways to notice the menu key, since games and other programs can swallow either one.
    static bool was; static double last_ = -1; bool key = down(VK_F8) || down(VK_INSERT), pressed = (key && !was) | g_menuKey.exchange(false); was = key;
    if (pressed && seconds() - last_ > .3) { last_ = seconds(); g_menuOpen = !g_menuOpen; if (!g_opened) logLine("menu opened"); g_opened = true; }
    io.MouseDrawCursor = g_menuOpen;
    if (!g_menuOpen) { io.AddMousePosEvent(-FLT_MAX, -FLT_MAX); return; }
    ClipCursor(nullptr);
    POINT p; GetCursorPos(&p); ScreenToClient(g_window, &p);
    io.AddMousePosEvent((float)p.x, (float)p.y);
    io.AddMouseButtonEvent(0, down(VK_LBUTTON));
    const struct { int vk; ImGuiKey key; } keys[] = {{VK_UP, ImGuiKey_UpArrow}, {VK_DOWN, ImGuiKey_DownArrow}, {VK_LEFT, ImGuiKey_LeftArrow}, {VK_RIGHT, ImGuiKey_RightArrow},
        {VK_RETURN, ImGuiKey_Enter}, {VK_SPACE, ImGuiKey_Space}, {VK_ESCAPE, ImGuiKey_Escape}, {VK_TAB, ImGuiKey_Tab}, {VK_PRIOR, ImGuiKey_PageUp}, {VK_NEXT, ImGuiKey_PageDown}};
    for (auto& k : keys) io.AddKeyEvent(k.key, down(k.vk));
    // Typing in a search box. The game may not pass typed characters on, so the keys are read directly.
    static bool held[256]; for (int vk : {VK_BACK, VK_DELETE}) io.AddKeyEvent(vk == VK_BACK ? ImGuiKey_Backspace : ImGuiKey_Delete, down(vk));
    for (int vk = VK_SPACE; vk <= 'Z'; vk++) if (vk == VK_SPACE || (vk >= '0' && vk <= '9') || vk >= 'A') { bool now = down(vk); if (now && !held[vk] && io.WantTextInput) io.AddInputCharacter(unsigned(vk >= 'A' ? vk + 32 : vk)); held[vk] = now; }
}

static void drawFrame(IDXGISwapChain* chain) {
    static thread_local bool roomy = false; if (!roomy) { roomy = true; crash::keepRoom(); }
    static bool first = true;
    if (first) {
        first = false;
        installHooks();
        std::lock_guard<std::mutex> l(g_lock);
        auto custom = sm::loadItems(g_dir / L"items");
        auto gear = sm::gearFromText(sm::readFile(g_dir / L"gear.txt")); sm::addGear(g_game.defs, gear);
        g_game.defs.insert(g_game.defs.end(), custom.begin(), custom.end()); g_game.defs.push_back(sm::looseBrick());
        sm::applyOwners(sm::readFile(g_dir / L"owners.txt"), g_game.defs); g_game.places(sm::standinsFromText(sm::readFile(g_dir / L"standins.txt")));
        g_game.useLocks(sm::unlocksFromText(sm::readFile(g_dir / L"unlocks.txt"))); g_game.chances = sm::chancesFromText(sm::readFile(g_dir / L"chances.txt")); g_game.foods = sm::foodsFromText(sm::readFile(g_dir / L"foods.txt"));
        srand(GetTickCount());
        logLine("%zu weapons and tools from the game, %zu custom items, %zu places in the backpack, %zu kinds of food, %zu characters with something to do first", gear.size(), custom.size(), g_game.stands.size(), g_game.foods.size(), g_game.locks.size());
    }
    ID3D11Device* dev = nullptr;
    if (FAILED(chain->GetDevice(__uuidof(ID3D11Device), (void**)&dev))) return;
    if (dev != g_device) {
        DXGI_SWAP_CHAIN_DESC sd; chain->GetDesc(&sd);
        if (g_device) { g_icons.clear(); ImGui_ImplDX11_Shutdown(); g_context->Release(); g_device->Release(); }
        else {
            ImGui::CreateContext();
            ImGui::GetIO().IniFilename = nullptr;
            ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
            ImGui::StyleColorsDark();
            ImGui::GetStyle().WindowRounding = 8; ImGui::GetStyle().FrameRounding = 4;
            ImFontConfig fc; fc.SizePixels = 17; ImGui::GetIO().Fonts->AddFontDefault(&fc);
        }
        g_device = dev; g_device->AddRef(); g_device->GetImmediateContext(&g_context);
        ImGui_ImplDX11_Init(g_device, g_context);
        g_window = sd.OutputWindow;
        logLine("overlay ready");
    }
    dev->Release();
    ID3D11Texture2D* back = nullptr; ID3D11RenderTargetView* view = nullptr;
    if (FAILED(chain->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&back))) return;
    g_device->CreateRenderTargetView(back, nullptr, &view);
    { std::lock_guard<std::mutex> l(g_lock); scene::beforeOverlay(g_device, g_context); }
    back->Release();
    if (!view) return;
    { static const double shown = seconds(); crash::alive(seconds() - shown); }
    input::hook();
    readInput();
    ImGui_ImplDX11_NewFrame();
    ImGui::NewFrame();
    {
        std::lock_guard<std::mutex> l(g_lock);
        double now = ImGui::GetTime();
        static double nextTick = 1;
        saves::follow(); if (now >= nextTick) { nextTick = now + 1; if (saves::known()) { g_game.tickSecond(); saves::write(); } }
        drawHud(now);
        if (g_menuOpen) drawMenu();
    }
    ImGui::Render();
    ID3D11RenderTargetView* oldViews[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {}; ID3D11DepthStencilView* oldDepth = nullptr;
    g_context->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, oldViews, &oldDepth);
    g_context->OMSetRenderTargets(1, &view, nullptr);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    g_context->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, oldViews, oldDepth);
    for (auto* v : oldViews) if (v) v->Release();
    if (oldDepth) oldDepth->Release();
    view->Release();
}

typedef HRESULT(STDMETHODCALLTYPE* PresentFn)(IDXGISwapChain*, UINT, UINT);
// Almost always one kind of swap chain, but other programs can put their own in between.
struct Kind { void** table; PresentFn present; }; static Kind g_kinds[8]; static std::atomic<int> g_kindCount; static std::mutex g_kindLock;
static HRESULT STDMETHODCALLTYPE hookedPresent(IDXGISwapChain* chain, UINT sync, UINT flags) {
    // Another program's Present may look this one up in the table and call it again. Then the picture is shown another way, or it would never end.
    static thread_local IDXGISwapChain* showing = nullptr;
    if (showing == chain) {
        IDXGISwapChain1* one = nullptr; if (FAILED(chain->QueryInterface(__uuidof(IDXGISwapChain1), (void**)&one))) return S_OK;
        DXGI_PRESENT_PARAMETERS none{}; HRESULT hr = one->Present1(sync, flags, &none); one->Release(); return hr;
    }
    static thread_local bool busy = false; PresentFn g_present = g_kinds[0].present; for (int i = 0; i < g_kindCount; i++) if (g_kinds[i].table == *(void***)chain) g_present = g_kinds[i].present;
    if (!busy && !(flags & DXGI_PRESENT_TEST)) { busy = true; drawFrame(chain); busy = false; }
    IDXGISwapChain* outer = showing; showing = chain; HRESULT hr = g_present(chain, sync, flags); showing = outer; return hr;
}
// In the game as it is on Steam there is one place that shows a picture: Present(chain, sync, 0). The mod gets its turn there, inside
// the game's own code, and leaves Windows' functions alone. So the overlays of Steam and others can't trip over it.
static HRESULT STDMETHODCALLTYPE shownByGame(IDXGISwapChain* chain, UINT sync) { if (chain) drawFrame(chain); return chain->Present(sync, 0); }
static bool hookGame() {
    static std::once_flag once; static bool in = false;
    std::call_once(once, [] {
        uint8_t* base = moduleBase(); if (void* image = (void*)GetProcAddress((HMODULE)base, "SurvivalTestImage")) base = *(uint8_t**)image;  // only tests/fake_game.cpp has one
        // xor edx,edx / mov rax,[rcx] / xor r8d,r8d / call [rax+40]. The game also jumps to the second one, with the sync interval in edx.
        const uint8_t code[] = {0x33, 0xD2, 0x48, 0x8B, 0x01, 0x45, 0x33, 0xC0, 0xFF, 0x50, 0x40}; uint8_t have[sizeof code], *site = base + 0xA967A; SIZE_T n = 0;
        if (!ReadProcessMemory(GetCurrentProcess(), site, have, sizeof have, &n) || n != sizeof have || memcmp(have, code, n)) return;
        uint8_t* near_ = allocNear(site); if (!near_) return;
        const uint8_t far_[6] = {0xFF, 0x25, 0, 0, 0, 0}; void* to = (void*)shownByGame; memcpy(near_, far_, 6); memcpy(near_ + 6, &to, 8);
        uint8_t call[9] = {0xE8, 0, 0, 0, 0, 0x0F, 0x1F, 0x40, 0}; int32_t rel = int32_t(near_ - (site + 7)); memcpy(call + 1, &rel, 4);
        patch::write(site + 2, call, sizeof call); in = site[2] == 0xE8; if (in) logLine("the mod runs where the game shows its pictures");
    });
    return in;
}

// ---------------------------------------------------------------- standing in for d3d11.dll

static FARPROC real(const char* name) {
    static std::once_flag once;
    std::call_once(once, [] {
        wchar_t path[MAX_PATH]; GetSystemDirectoryW(path, MAX_PATH); wcscat(path, L"\\d3d11.dll");
        g_real = LoadLibraryW(path);
    });
    return g_real ? GetProcAddress(g_real, name) : nullptr;
}

static void hookChain(IDXGISwapChain* chain) {
    if (!chain) return;
    std::lock_guard<std::mutex> l(g_kindLock); void** table = *(void***)chain; DWORD old; int n = g_kindCount; if (table[8] == (void*)hookedPresent || n == 8) return;
    for (int i = 0; i < n; i++) if (g_kinds[i].table == table) return;  // hooked before and changed by someone who passes calls on
    if (!VirtualProtect(&table[8], sizeof(void*), PAGE_READWRITE, &old)) return;
    g_kinds[n] = {table, (PresentFn)table[8]}; g_kindCount = n + 1; InterlockedExchangePointer(&table[8], (void*)hookedPresent); VirtualProtect(&table[8], sizeof(void*), old, &old); logLine("attached to the screen (%d)", n + 1);
}
// The swap chain the game really makes, in case it isn't like the throwaway one below.
typedef HRESULT(STDMETHODCALLTYPE* CreateChainFn)(IDXGIFactory*, IUnknown*, DXGI_SWAP_CHAIN_DESC*, IDXGISwapChain**);
static CreateChainFn g_createChain;
static HRESULT STDMETHODCALLTYPE hookedCreateChain(IDXGIFactory* f, IUnknown* dev, DXGI_SWAP_CHAIN_DESC* d, IDXGISwapChain** out) { HRESULT hr = g_createChain(f, dev, d, out); if (SUCCEEDED(hr) && out) hookChain(*out); return hr; }
static void hookFactory(ID3D11Device* dev) {
    static std::mutex m; std::lock_guard<std::mutex> l(m); if (g_createChain) return;
    IDXGIDevice* d = nullptr; IDXGIAdapter* a = nullptr; IDXGIFactory* f = nullptr;
    if (SUCCEEDED(dev->QueryInterface(__uuidof(IDXGIDevice), (void**)&d)) && SUCCEEDED(d->GetAdapter(&a)) && SUCCEEDED(a->GetParent(__uuidof(IDXGIFactory), (void**)&f))) {
        void** table = *(void***)f; DWORD old; if (VirtualProtect(&table[10], sizeof(void*), PAGE_READWRITE, &old)) { g_createChain = (CreateChainFn)table[10]; InterlockedExchangePointer(&table[10], (void*)hookedCreateChain); VirtualProtect(&table[10], sizeof(void*), old, &old); }
    }
    if (f) f->Release();
    if (a) a->Release();
    if (d) d->Release();
}

// Every swap chain shares one table of functions, so replacing Present on a throwaway one covers the game's too.
static void hookPresent() {
    static std::once_flag once;
    std::call_once(once, [] {
        HWND w = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 8, 8, nullptr, nullptr, nullptr, nullptr);
        DXGI_SWAP_CHAIN_DESC sd{};
        sd.BufferDesc.Width = sd.BufferDesc.Height = 8; sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 1; sd.OutputWindow = w; sd.Windowed = TRUE;
        IDXGISwapChain* chain = nullptr; ID3D11Device* dev = nullptr;
        auto create = (PFN_D3D11_CREATE_DEVICE_AND_SWAP_CHAIN)real("D3D11CreateDeviceAndSwapChain");
        HRESULT hr = create(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &sd, &chain, &dev, nullptr, nullptr);
        if (SUCCEEDED(hr)) {
            hookChain(chain); chain->Release(); dev->Release();
        } else logLine("could not attach to Direct3D (%08lX)", hr);
        DestroyWindow(w);
    });
}

static bool inGame() {
    wchar_t p[MAX_PATH]; GetModuleFileNameW(nullptr, p, MAX_PATH);
    return wcsstr(_wcslwr(p), L"lego_worlds") != nullptr;
}

extern "C" HRESULT WINAPI Proxy_D3D11CreateDevice(IDXGIAdapter* a, D3D_DRIVER_TYPE t, HMODULE s, UINT f, const D3D_FEATURE_LEVEL* l, UINT n, UINT v, ID3D11Device** d, D3D_FEATURE_LEVEL* o, ID3D11DeviceContext** c) {
    auto fn = (PFN_D3D11_CREATE_DEVICE)real("D3D11CreateDevice");
    if (!fn) return E_FAIL;
    HRESULT hr = fn(a, t, s, f, l, n, v, d, o, c);
    if (SUCCEEDED(hr) && d && inGame() && g_care < crash::NOTHING) { terrain::install(); native::install(g_care < crash::NO_BENDING); if (!hookGame()) { hookPresent(); hookFactory(*d); } scene::hookDevice(*d, c); }
    return hr;
}
extern "C" HRESULT WINAPI Proxy_D3D11CreateDeviceAndSwapChain(IDXGIAdapter* a, D3D_DRIVER_TYPE t, HMODULE s, UINT f, const D3D_FEATURE_LEVEL* l, UINT n, UINT v, const DXGI_SWAP_CHAIN_DESC* sd, IDXGISwapChain** sc, ID3D11Device** d, D3D_FEATURE_LEVEL* o, ID3D11DeviceContext** c) {
    auto fn = (PFN_D3D11_CREATE_DEVICE_AND_SWAP_CHAIN)real("D3D11CreateDeviceAndSwapChain");
    if (!fn) return E_FAIL;
    HRESULT hr = fn(a, t, s, f, l, n, v, sd, sc, d, o, c);
    if (SUCCEEDED(hr) && d && inGame() && g_care < crash::NOTHING) { terrain::install(); native::install(g_care < crash::NO_BENDING); if (!hookGame()) { hookPresent(); hookFactory(*d); if (sc) hookChain(*sc); } scene::hookDevice(*d, c); }
    return hr;
}
// The rest are passed through untouched. None takes more than ten arguments, and all are integers or pointers.
#define FORWARD(name)                                                                                                             \
    extern "C" UINT_PTR WINAPI Proxy_##name(UINT_PTR a, UINT_PTR b, UINT_PTR c, UINT_PTR d, UINT_PTR e, UINT_PTR f, UINT_PTR g, UINT_PTR h, UINT_PTR i, UINT_PTR j) { \
        auto fn = (UINT_PTR(WINAPI*)(UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR))real(#name); \
        return fn ? fn(a, b, c, d, e, f, g, h, i, j) : (UINT_PTR)(UINT)E_NOTIMPL;                                                  \
    }
FORWARD(D3D11On12CreateDevice)
FORWARD(D3D11CoreCreateDevice)
FORWARD(D3D11CoreCreateLayeredDevice)
FORWARD(D3D11CoreGetLayeredDeviceSize)
FORWARD(D3D11CoreRegisterLayers)
FORWARD(CreateDirect3D11DeviceFromDXGIDevice)
FORWARD(CreateDirect3D11SurfaceFromDXGISurface)

// The game hasn't opened its files yet. "Install again" in Survival Forge makes this one anew.
static void setContentAside() {
    std::error_code ec; const sm::fs::path game = g_dir.parent_path();
    for (int i = 0; i < 100; i++) {
        const sm::fs::path p = game / (i ? L"PATCH" + std::to_wstring(i - 1) + L".DAT" : std::wstring(L"PATCH.DAT")); char b[12] = {}; { std::ifstream f(p, std::ios::binary); if (!f.read(b, 12) || memcmp(b + 8, "LWSM", 4)) continue; }
        sm::fs::remove(g_dir / L"content.off", ec); sm::fs::rename(p, g_dir / L"content.off", ec); logLine(ec ? "the added game files couldn't be set aside" : "the added game files are set aside");
    }
}
BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = self;
        DisableThreadLibraryCalls(self);
        wchar_t p[MAX_PATH]; GetModuleFileNameW(self, p, MAX_PATH);
        g_dir = sm::fs::path(p).parent_path() / L"SurvivalMode";
        CreateDirectoryW(g_dir.c_str(), nullptr); if (inGame()) {
            g_care = crash::begin(g_dir); logLine("mod file opened by the game"); if (g_care) logLine("the game crashed while starting before, so for now %s", crash::kCare[g_care]);
            if (g_care < crash::NOTHING) input::early(self);
            else { setContentAside(); if (HANDLE t = CreateThread(nullptr, 0, [](void*) -> DWORD { Sleep(90000); crash::closed(); return 0; }, nullptr, 0, nullptr)) CloseHandle(t); }
        }
    } else if (reason == DLL_PROCESS_DETACH) crash::closed();
    return TRUE;
}
