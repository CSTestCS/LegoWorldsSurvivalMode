// The cape of the player's chestplate, or of one of the player's own back and neck pieces. It is a cape of the game (capes.h), and the
// game itself hangs it on the character, the way it hangs any other: so it has the bones and the cloth of the original, and swings and
// flutters like it. This goes on next to what the character has on. The outfit that is saved stays as it is.
// Included by native.cpp. Everything here is on the game's thread.
#pragma once

namespace cape {
static std::atomic<bool> g_on{false}; static capes::List g_all;
static constexpr struct { uint32_t at; uint8_t start[5]; } kNeeds[] = {
    {0xD2D750, {0x40, 0x53, 0x48, 0x83, 0xEC}}, {0xCF2800, {0xF3, 0x0F, 0x10, 0x15, 0xB4}}, {0xD5EEE0, {0x48, 0x89, 0x5C, 0x24, 0x10}}, {0x0EA580, {0x89, 0x11, 0x48, 0x8B, 0xC1}}, {0xD2A850, {0x48, 0x8B, 0xC4, 0x56, 0x57}},
    {0xD38A00, {0x40, 0x55, 0x56, 0x57, 0x41}}, {0x453E40, {0x33, 0xC0, 0x48, 0x39, 0x41}}, {0xEE33E0, {0x40, 0x57, 0x48, 0x83, 0xEC}},
    {0xD134A0, {0x48, 0x8B, 0xC4, 0x48, 0x89}}, {0xD20830, {0x48, 0x89, 0x5C, 0x24, 0x08}}, {0xD1B030, {0x48, 0x89, 0x54, 0x24, 0x10}}, {0xCE8310, {0x48, 0x89, 0x5C, 0x24, 0x08}},
};
// thing: what hangs on the body, in the place with that number. plan: what the game makes it from, kept until its files are read.
struct Files { void *first[2], *last[2], **from, **to; int count; int pad[3]; };  // one of the game's lists: what is being read, between two ends that hold nothing
static Files g_files;
static struct { const capes::Cape* cape = nullptr; uint8_t *body = nullptr, *thing = nullptr, *plan = nullptr; int place = -1; double since = 0; bool told = false; } g_now;
static bool ours(const uint8_t* p) { return p && p == g_now.thing; }
// Any cape of a character: a small character of its own that hangs from the neck.
static bool isCape(const uint8_t* p) { return look<int>(p, 0x80) == 4 && look<uint8_t>(p, 0xB1) == 9 && look<int>(p, 0xB4) == 10; }

// Whether the cape of the armor hangs there, so that one of the character's own would be a second one.
static bool fromArmor() { return g_now.thing && g_now.cape && !g_now.cape->owner.compare(0, 5, "item:"); }
static void release(uint8_t* p) { if (p) ((void (*)(void*))at<void**>(p, 0)[3])(p); }
static void startFiles() { g_files = {}; g_files.from = g_files.first; g_files.to = g_files.last; g_files.first[1] = g_files.last; g_files.last[0] = g_files.first; }
static bool filesRead() { if (!g_files.count) return false; for (void** n = (void**)g_files.from[1]; n != g_files.to; n = (void**)n[1]) if (!call<uint8_t>(0x453E40, n + 2)) return false; return true; }
static void dropPlan() { if (g_files.count) call(0xEE33E0, &g_files); if (uint8_t* p = std::exchange(g_now.plan, nullptr)) ((void (*)(void*, int))at<void**>(p, 0)[0])(p, 1); }
static void takeOff() {
    dropPlan(); if (!g_now.thing) return;
    uint8_t* off = nullptr; call(0xD1B030, g_now.body, &off, g_now.place); release(off); g_now.thing = nullptr; g_now.place = -1;
}
static std::string textAt(const uint8_t* p) { std::string s; if (p) for (size_t i = 0; i < 200; i++) { const char c = look<char>(p, i); if (!c) break; s += c; } return s; }
// The cape that belongs on the player now, and what it is made of when that is up to the armor.
static const capes::Cape* wanted(uint8_t* kind, uint8_t* pool, int& material) {
    {
        std::lock_guard<std::mutex> l(g_lock); const int i = g_game.enabled ? g_game.equipped[sm::TORSO] : -1;
        if (i >= 0 && size_t(i) < g_game.bag.size()) { const sm::Owned& o = g_game.bag[size_t(i)]; material = std::clamp(o.material, 0, sm::materialCount() - 1); return g_all.of("item:" + o.def); }
    }
    bool any = false; for (auto& c : g_all.all) any = any || !c.owner.compare(0, 5, "part:"); if (!any) return nullptr;
    const capes::Cape* found = nullptr; bool own = false; each(pool, 0x100, [&](uint8_t* p) {
        uint8_t* d = call<uint8_t*>(0xD2D750, kind, look<int>(p, 8)); if (!d) return; own = own || (look<int>(d, 0x20) == 4 && look<uint8_t>(d, 0x24) == 9 && look<int>(d, 0x28) == 10);
        const std::string file = textAt(look(d, 0x78)); const size_t at = file.rfind("LWSM_"); if (at != file.npos) if (auto* c = g_all.of("part:" + file.substr(at + 5))) found = c;
    });
    return own ? nullptr : found;  // the character has a cape of its own on
}
static void tick(uint8_t* who) {
    uint8_t *body = look(who, 0x80), *kind = body ? call<uint8_t*>(0xA08DC0, who) : nullptr, *pool = kind ? call<uint8_t*>(0xD34350, kind) : nullptr; if (!pool) return;
    if (body != g_now.body) { g_now.body = body; g_now.thing = nullptr; g_now.place = -1; }
    // The game makes a character's things anew now and then, and only knows the ones it had before.
    std::set<int> taken; bool there = false; each(body, 0x360, [&](uint8_t* p) { const int place = look<int>(p, 0x84); taken.insert(place); there = there || (ours(p) && place == g_now.place && isCape(p) && look(p, 0x10) == body); }); if (!there) g_now.thing = nullptr;
    int material = 0; const capes::Cape* want = wanted(kind, pool, material); if (want != g_now.cape) { takeOff(); g_now.cape = want; g_now.since = seconds(); g_now.told = false; } if (!want) return;
    if (!g_now.thing) {
        if (!g_now.plan) {
            // In the place for capes if that is free. The character keeps everything it has on, so otherwise it is one that nothing is in.
            int place = -1, last = 0; each(pool, 0x100, [&](uint8_t* p) { const int n = look<int>(p, 8); if (n < 0 || n > 200) return; last = std::max(last, n); if (taken.count(n) || call<uint8_t*>(0xD2D750, kind, n)) return; if (place < 0 || textAt(look(p, 0x10)) == "Cape") place = n; });
            g_now.place = place >= 0 ? place : last + 1;
            uint8_t* d = call<uint8_t*>(0x12C390, memory(), size_t(0xD0), 16, 1, "", uintptr_t(0)); if (!d) return; call(0xCF2800, d, g_now.place); g_now.plan = d;
            d[0x24] = uint8_t(want->locator); memcpy(d + 0x28, &want->layer, 4); memcpy(d + 0x38, want->offset, 64); call(0xD5EEE0, d, want->file.c_str(), (const char*)nullptr, 4, (const char*)nullptr);
            startFiles(); ((void (*)(void*, void*, int))at<void**>(d, 0)[3])(d, &g_files, 0);  // reads all that belongs to it: the model, its pictures, the bones and the cloth. That takes the game a moment
        } else if (taken.count(g_now.place)) { dropPlan(); return; }
        uint8_t* made = nullptr; if (filesRead()) { uint64_t how = 0; call(0x0EA580, &how, 0, 1); call(0xD2A850, g_now.plan, &how, 1); call(0xD134A0, body, &made, g_now.plan, 0.f); }
        if (!made) { if (!g_now.told && seconds() - g_now.since > 20) { g_now.told = true; logLine("the cape %s isn't there yet", want->file.c_str()); } return; }
        g_now.thing = made; release(made); call(0xD20830, body, want->layer, 1); dropPlan(); scene::capesTagged();
        static int told; if (told < 5) { told++; logLine("the game's cape %s is on the player, in place %d", want->file.c_str(), g_now.place); }
    }
    if (want->same) {  // the game gives it another tint like it does that itself
        uint8_t* model = look(look(g_now.thing, 0xA8), 0x88); if (!model || look<int>(model, 0xA0) != 3) return;
        const auto t = capes::tintOf(sm::gMaterials[size_t(material)]); alignas(16) const float to[4] = {t[0], t[1], t[2], 1}; const uint8_t* have = look(model, 0x160); bool same = have != nullptr; for (size_t i = 0; i < 3; i++) same = same && look<float>(have, i * 4) == to[i];
        if (!same) call(0xCE8310, model, to);
    }
}
static void install(bool test) {
    g_all = capes::fromText(sm::readFile(g_dir / L"capes.txt")); if (g_all.all.empty()) return;
    for (auto& u : kNeeds) if (!test && !patch::same(g_base + u.at, u.start, 5)) { logLine("capes: the game's code at %x is different, so they are off", u.at); return; }
    g_on = true; logLine("%zu capes for the player", g_all.all.size());
}
}  // namespace cape
