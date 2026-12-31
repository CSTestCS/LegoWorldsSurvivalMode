// What drops into the world and is the player's once picked up. Part of native.cpp.
//
// Bricks that come out of the ground use what the game uses for studs and hearts: a loose model with a place, a speed and some seconds
// to live, which the game lets fall, bounce, turn, blink and disappear. They have the shape of a Gold Brick, in the material they are
// made of. Weapons, armor and food are dropped the way enemies drop fruit and other items. All of it is picked up by walking over it, as fruit is.
// Should the first way not work for a brick, it lies there as an item too. What can't drop at all waits: the player is never handed
// what they find.
#pragma once

namespace drops {
static constexpr struct { uint32_t at; uint8_t start[5]; } kBricks[] = {
    {0x44F600, {0x48, 0x89, 0x4C, 0x24, 0x08}}, {0x455C90, {0x48, 0x83, 0xEC, 0x38, 0x48}}, {0x450440, {0x48, 0x8D, 0x05, 0xC1, 0xD3}}, {0x453E40, {0x33, 0xC0, 0x48, 0x39, 0x41}}, {0x453AB0, {0x40, 0x53, 0x48, 0x83, 0xEC}},
    {0x4522C0, {0x40, 0x53, 0x48, 0x83, 0xEC}}, {0x1F5710, {0x40, 0x57, 0x48, 0x83, 0xEC}}, {0x1F5650, {0x48, 0x83, 0xEC, 0x28, 0x48}}, {0x38B840, {0x40, 0x53, 0x48, 0x83, 0xEC}}, {0xE450B0, {0xC6, 0x81, 0xB0, 0x00, 0x00}},
    {0xE4ADE0, {0x48, 0x89, 0x5C, 0x24, 0x08}}, {0xE4DE60, {0x48, 0x8B, 0xC4, 0x55, 0x56}}, {0x58E6C0, {0x40, 0x57, 0x48, 0x83, 0xEC}}, {0xE76020, {0x48, 0x8B, 0xC4, 0x41, 0x56}}, {0x6D6DE0, {0x40, 0x53, 0x48, 0x83, 0xEC}},
    {0x7D3B30, {0xF6, 0x81, 0x14, 0x01, 0x00}}, {0x7B2CC0, {0xF3, 0x0F, 0x10, 0x05, 0x70}}, {0x7D6FB0, {0x4C, 0x8B, 0xDC, 0x56, 0x57}}, {0x796310, {0x48, 0x89, 0x74, 0x24, 0x10}}, {0xFDD950, {0xC2, 0x00, 0x00, 0xCC, 0xCC}},
};
static constexpr struct { uint32_t at; uint8_t start[5]; } kGear[] = {{0x522300, {0x40, 0x53, 0x48, 0x83, 0xEC}}, {0x796310, {0x48, 0x89, 0x74, 0x24, 0x10}}, {0xC8E520, {0x40, 0x57, 0x48, 0x83, 0xEC}}, {0xC8EAF0, {0x48, 0x89, 0x5C, 0x24, 0x08}}};
// What it takes to have an item picked up by walking over it.
static constexpr struct { uint32_t at; uint8_t start[5]; } kWalk[] = {{0x5A4CA0, {0x40, 0x53, 0x48, 0x83, 0xEC}}, {0xA1B540, {0x48, 0x8B, 0x01, 0x48, 0x3B}}, {0xC8E330, {0x40, 0x57, 0x48, 0x83, 0xEC}}, {0xC8E520, {0x40, 0x57, 0x48, 0x83, 0xEC}}};
static constexpr uint32_t kFiles = 0x2A8D2D8, kPartKinds = 0x2B06B48, kParts = 0x2B06208, kRoomForParts = 0x28E3A0C, kSounds = 0x2A98F58, kItemMaker = 0x2AA19D8, kStudSound = 0x2114704;  // global variables
static constexpr size_t kPart = 0x410;                                                  // the size of a loose model
static constexpr float kSeconds = 150, kUntouchable = .45f, kOwnWaits = 3;              // how long a brick stays, and how long it takes until something can be picked up, or what the player threw away themselves

static std::atomic<bool> g_bricks, g_gear, g_walk, g_sound;
static float some(float lo, float hi) { return lo + (hi - lo) * float(rand()) / float(RAND_MAX); }

// --- The brick in every material ----------------------------------------------------------------------------------------------------
// Each is a copy of one model, with a name of its own (copies.h). The game loads it in the background, the first time it is needed.
struct Model { alignas(16) uint8_t file[0x20] = {}, shape[0x10] = {}; int state = 0, tries = 0; double since = 0; };  // state: 0 not there, 1 loading, 2 there, 3 can't be used
static std::map<int, Model> g_models;                                                   // by material. Game thread only
static std::string g_object;                                                            // what the model is called in the mod's files
static void give(Model& m) { call(0x4522C0, (void*)m.file); memset(m.file, 0, sizeof m.file); memset(m.shape, 0, sizeof m.shape); m.state = m.tries < 4 ? 0 : 3; }
static int ready(int material, const std::string& path) {
    Model& m = g_models[material]; const double now = seconds();
    if (m.state == 2 && !call<uint8_t>(0x1F5650, (void*)m.shape)) give(m);                // the game threw it out
    if (m.state == 0) {
        if (path.empty() || g_object.empty()) return m.state = 3;
        m.tries++; m.since = now; alignas(16) uint8_t ask[0x400] = {}; uint8_t* disk = global(kFiles); if (!disk) disk = call<uint8_t*>(0x38B840); if (!disk) return m.state = 3;
        call(0x44F600, (void*)ask, path.c_str()); ask[0x19] = 0x13; call(0x455C90, disk, uintptr_t(0), (void*)(ask + 8), uintptr_t(0), uintptr_t(0), (void*)m.file); call(0x450440, (void*)ask); m.state = 1;
    }
    if (m.state == 1) {
        if (call<uint8_t>(0x453E40, (void*)m.file)) {
            uint8_t* scene = call<uint8_t*>(0x453AB0, (void*)m.file);
            if (scene && call<uint8_t>(0x1F5710, scene, (void*)m.shape, g_object.c_str(), uintptr_t(0)) && call<uint8_t>(0x1F5650, (void*)m.shape)) { m.state = 2; static bool told; if (!told) { told = true; logLine("bricks: the first model is there after %.2f seconds", now - m.since); } }
            else { static int told; if (told++ < 3) logLine("bricks: %s has no usable model (%d)", path.c_str(), !!scene); m.tries = 9; give(m); }
        } else if (const bool no = !at<uint8_t*>(m.file, 8) && !at<uint8_t*>(m.file, 0); no || now - m.since > 30) { static int told; if (told++ < 3) logLine("bricks: %s %s, so they lie there as items", path.c_str(), no ? "can't be loaded" : "takes too long to load"); m.tries = 9; give(m); }
    }
    return m.state;
}

// --- Bricks in the world --------------------------------------------------------------------------------------------------------------
struct Lying { int material; int64_t cells; bool own; float speed = 0; double since = 0; }; static std::map<uint8_t*, Lying> g_lying;  // game thread only
// The game says so when it takes one out of the world, for whatever reason.
static void gone(uint8_t* part, int) { g_lying.erase(part); }
static bool there(uint8_t* part) { return look(part, 0x1A0) == (uint8_t*)&gone && (look(part, 0x20) || look(part, 0x28)); }
static uint8_t* spawn(uint8_t* world, const Model& m, const float* at_, const float* speed) {
    alignas(16) uint8_t p[0x400] = {}; alignas(16) const float pos[4] = {at_[0], at_[1], at_[2], 1}, v[4] = {speed[0], speed[1], speed[2], 0};
    auto put = [&](size_t where, auto value) { memcpy(p + where, &value, sizeof value); };
    call(0xE450B0, (void*)p); call(0xE4ADE0, (void*)p, global(kPartKinds));
    put(0x08, (const void*)pos); put(0x10, (const void*)v); put(0x28, .06f); put(0x2C, .06f); put(0x38, (const void*)m.shape); put(0x48, -1);
    put(0x4C, 0x214);                                                                    // falls and bounces, and the game doesn't take it away early to make room. Not one of the kinds that its own collecting looks for
    put(0x60, (void*)nullptr); put(0x70, (void*)(g_base + 0xFDD950)); put(0x78, (void*)nullptr); put(0x98, (void*)nullptr); put(0x80, (void*)gone); put(0x90, (void*)(g_base + 0x6D6DE0)); put(0xA8, (void*)(g_base + 0x7D3B30));  // turning, and blinking near the end, as hearts do
    put(0x188, ((float(*)())(g_base + 0x7B2CC0))()); put(0x1FC, kSeconds); put(0x23C, 1.f);
    uint8_t* part = call<uint8_t*>(0xE4DE60, (void*)p, at<uint8_t*>(world, 0x1C0)); if (part) *(uint16_t*)(part + 0x146) = uint16_t(rand() * 2 + 1);
    call(0x58E6C0, (void*)p); return part;
}
// The sound of a stud, for whatever was picked up since the last frame. It wants the part of the world that loose things are in, which is
// what the game's own studs pass. If it ever fails there is no sound, and everything else goes on.
static bool g_rings; static float g_where[3];
static void ring(const float* where) { g_rings = true; memcpy(g_where, where, 12); }
static void jingle(uint8_t* who) {
    uint8_t *sounds = global(kSounds), *world = call<uint8_t*>(0x796310, who), *room = world ? at<uint8_t*>(world, 0x1C0) : nullptr; if (!sounds || !room) return;
    alignas(16) const float pos[4] = {g_where[0], g_where[1], g_where[2], 1};
    ((void (*)(void*, void*, const void*, const float*, uintptr_t, float, float, uintptr_t, uintptr_t))(g_base + 0x7D6FB0))(sounds, room, g_base + kStudSound, pos, 0, .8f, some(1.05f, 1.2f), 0, 0);
}
// Everything is picked up the way the game's fruit is: when the player comes within one unit of it, it flies to them, faster and faster,
// and is theirs when it arrives. No button.
static constexpr float kReach = 1, kRiding = 1.7f, kNear = .3f; static constexpr double kPull = .7; static float g_step;  // step: how long the last frame took
static float reachOf(bool riding, bool own) { float r = riding ? kRiding : kReach; if (!own) { std::lock_guard<std::mutex> l(g_lock); r *= 1 + float(g_game.perk(sm::MAGNET)) / 100; } return r; }
static bool within(const float* from, const float* me, float reach) { const float d[3] = {me[0] - from[0], me[1] - from[1], me[2] - from[2]}; return d[0] * d[0] + d[1] * d[1] + d[2] * d[2] < reach * reach; }
static float towards(const float* from, const float* me, float speed, float* go) {     // how far it is, and how fast in which direction it has to go
    const float d[3] = {me[0] - from[0], me[1] + .25f - from[1], me[2] - from[2]}, away = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); for (int i = 0; i < 3; i++) go[i] = away > 0 ? d[i] / away * speed : 0; return away;
}
// Where something drops: where it came from, or else next to the player.
static constexpr float kFar = 60;                                                        // further than anything the player digs up or beats
static void placeFor(sm::Spot from, const float* me, float* to, bool away = false, bool lost = true) {  // away: the player doesn't want it, so it lands out of reach
    if (from.known && !(std::fabs(from.at[0] - me[0]) < kFar && std::fabs(from.at[1] - me[1]) < kFar && std::fabs(from.at[2] - me[2]) < kFar)) { static int told; if (told < 3) { told++; logLine("something would drop at %.1f %.1f %.1f, but the player is at %.1f %.1f %.1f, so it drops next to them", from.at[0], from.at[1], from.at[2], me[0], me[1], me[2]); } from.known = false; }
    const bool here = lost && from.known && std::fabs(from.at[0] - me[0]) < .4f && std::fabs(from.at[1] - me[1]) < 1 && std::fabs(from.at[2] - me[2]) < .4f;  // the player was defeated right there: around them, not on top of them
    if (from.known && !here) { for (int i = 0; i < 3; i++) to[i] = from.at[i]; to[1] += .05f; return; }
    for (int tries = 0; tries < 12; tries++) {  // not inside a wall, if there is anywhere else
        const float turn = some(0, 6.283f), out = (away ? some(1.3f, 1.6f) : here ? some(1.2f, 1.7f) : .6f) * (tries < 6 ? 1 : .6f); to[0] = me[0] + std::sin(turn) * out; to[1] = me[1] + .45f; to[2] = me[2] + std::cos(turn) * out; if (terrain::isFree(to)) return;
    }
    to[0] = me[0]; to[2] = me[2];
}
// The other way for a brick. g_lock is held.
static void asItem(const sm::Loose& x, std::vector<sm::Loose>& later) { if (!g_gear || !g_game.looseItem(x, seconds())) later.push_back(x); }
static void bricks(uint8_t* who, const float* me, bool riding) {
    // What lies within reach is collected, a while after it dropped, so that it can be seen.
    std::map<std::pair<int, bool>, int64_t> got; std::vector<uint8_t*> reached; const float reach[2] = {reachOf(riding, false), reachOf(riding, true)}; const double now = seconds();
    for (auto it = g_lying.begin(); it != g_lying.end();) {
        uint8_t* part = it->first; if (!there(part)) { it = g_lying.erase(it); continue; }
        Lying& x = it->second; float from[3], go[3]; memcpy(from, part + 0x60, 12);
        if (!x.speed && at<float>(part, 0xE8) > (x.own ? kOwnWaits : kUntouchable) && within(from, me, reach[x.own])) { x.speed = 2; x.since = now; }
        if (x.speed) { x.speed += 2 * g_step; if (towards(from, me, x.speed, go) < std::max(kNear, x.speed * g_step) || now - x.since > kPull) reached.push_back(part); else memcpy(part + 0x70, go, 12); }
        ++it;
    }
    for (uint8_t* part : reached) { auto it = g_lying.find(part); if (it == g_lying.end()) continue; got[{it->second.material, it->second.own}] += it->second.cells; g_lying.erase(it); float where[3]; memcpy(where, part + 0x60, 12); ring(where); call(0xE76020, part, 2, uintptr_t(0)); }
    if (!got.empty()) { std::lock_guard<std::mutex> l(g_lock); for (auto& g : got) g_game.collected(g.first.first, g.second, g.first.second); static bool told; if (!told) { told = true; logLine("bricks: the first ones are picked up"); } }

    std::vector<sm::Loose> loose; std::map<int, std::string> paths;
    { std::lock_guard<std::mutex> l(g_lock); if (g_game.loose.empty()) return; loose.swap(g_game.loose); for (auto& x : loose) if (!paths.count(x.material)) { sm::Owned o; o.def = sm::kLooseBrick; o.material = x.material; o.shape = g_game.lookOf(o.def, o.material); const std::string m = g_game.modelOf(o); paths[x.material] = m.empty() ? "" : g_game.folder + m + ".GSC"; } }
    // The game has room for a number of loose models, and studs and hearts need some too. When there are many bricks already, one of the same material gets worth more.
    uint8_t* world = call<uint8_t*>(0x796310, who); const int room = global<int>(kRoomForParts); const size_t most = size_t(std::clamp(room / 4, 8, 60)); std::vector<sm::Loose> later, other; static double full;
    for (auto& x : loose) {
        const int state = ready(x.material, paths[x.material]); if (state == 3) { other.push_back(x); continue; }
        if (state != 2 || !world || !global(kParts) || seconds() < full) { later.push_back(x); continue; }
        if (g_lying.size() >= most) { bool added = false; for (auto& l : g_lying) if (l.second.material == x.material && l.second.own == x.own) { l.second.cells += x.cells; added = true; break; } if (!added) later.push_back(x); continue; }
        float where[3]; placeFor(x.from, me, where, x.away, x.own); const float turn = some(0, 6.283f), fast = some(.2f, .7f), speed[3] = {std::sin(turn) * fast, some(1.f, 1.8f), std::cos(turn) * fast};
        uint8_t* part = spawn(world, g_models[x.material], where, speed); if (!part) { full = seconds() + .5; later.push_back(x); static bool told; if (!told) { told = true; logLine("bricks: the game has no room for one right now"); } continue; }
        g_lying[part] = {x.material, x.cells, x.own}; static bool told; if (!told) { told = true; logLine("bricks: the first one drops, %.2f from the player. The game has room for %d loose things", std::sqrt((where[0] - me[0]) * (where[0] - me[0]) + (where[1] - me[1]) * (where[1] - me[1]) + (where[2] - me[2]) * (where[2] - me[2])), room); }
    }
    if (later.empty() && other.empty()) return;
    std::lock_guard<std::mutex> l(g_lock); for (auto& x : other) asItem(x, later); g_game.loose.insert(g_game.loose.begin(), later.begin(), later.end());
}

// --- Items that lie there -------------------------------------------------------------------------------------------------------------
// The game shows a button for an item that can be picked up, and a bit of the item says that it can. Fruit takes that bit off itself and
// looks for the player on its own. Here the same is done for everything the mod drops. What is fruit already does it before this gets to
// it, and says so in two other bits. The game keeps track of whether the item is still there: a handle to it is empty as soon as it isn't.
static constexpr uint16_t kButton = 0x80, kTaken = 0x600;
struct Found { uint8_t* item; alignas(16) uint8_t handle[0x20] = {}; int stand = -1; std::string type; bool own = false; uint16_t before = 0; double since = 0, near_ = 0, pulled = 0; float speed = 0; float last[3] = {}; Found() = default; Found(const Found&) = delete; };
static std::vector<std::unique_ptr<Found>> g_found;                                     // game thread only
static void watch(uint8_t* item, int stand, const std::string& type, bool own, const float* where) {
    if (!g_walk) return;
    auto f = std::make_unique<Found>(); f->item = item; f->stand = stand; f->type = type; f->own = own; f->before = look<uint16_t>(item, 0x440) & kTaken; f->since = seconds(); memcpy(f->last, where, 12);
    call(0x5A4CA0, (void*)f->handle, at<void* (*)(void*)>(at<uint8_t*>(item, 0), 0x308)(item)); g_found.push_back(std::move(f));
}
static void walkOver(const float* me, bool riding) {
    const double now = seconds(); const float reach[2] = {reachOf(riding, false), reachOf(riding, true)};
    for (size_t i = 0; i < g_found.size();) {
        Found& f = *g_found[i]; bool over = !at<void*>(f.handle, 0), got = false; if (!over) {
            uint16_t bits = at<uint16_t>(f.item, 0x440); over = at<void*>(f.item, 0x308) || (f.stand < 0 && (bits & kTaken & ~f.before)) || look(f.item, 0x1D0) != typeOf(f.type);  // someone has it, or it is fruit and on its way
            if (!over) {
                if (bits & kButton) { bits &= uint16_t(~kButton); memcpy(f.item + 0x440, &bits, 2); static bool told; if (!told) { told = true; logLine("items are picked up by walking over them"); } }
                uint8_t* body = at<uint8_t*>(f.item, 0x338); if (body) memcpy(f.last, body + 0x60, 12);
                if (!f.speed) { if (now - f.since > (f.own ? kOwnWaits : kUntouchable) && within(f.last, me, reach[f.own])) { if (!f.near_) f.near_ = now; else if (now - f.near_ > .1) { f.speed = 2; f.pulled = now; } } else f.near_ = 0; }
                if (f.speed) {
                    float go[3]; f.speed += 2 * g_step; got = towards(f.last, me, f.speed, go) < std::max(kNear, f.speed * g_step) || now - f.pulled > kPull || !body;
                    if (!got) {  // it goes through everything on its way, and doesn't fall
                        *(uint32_t*)(body + 0x114) |= 4; *(uint32_t*)(body + 0x154) &= ~1u; *(int*)(body + 0x138) = 0x2000; *(float*)(body + 0xD4) = 0; memcpy(body + 0x70, go, 12);
                        if (uint8_t* p = f.pulled == now ? at<uint8_t*>(body, 0x360) : nullptr) at<void (*)(void*)>(at<uint8_t*>(p, 0), 0x1F8)(p);
                    }
                }
            }
        }
        if (!over && !got) { i++; continue; }
        auto done = std::move(g_found[i]); g_found.erase(g_found.begin() + long(i));
        if (got) {
            const float gone_ = -1; memcpy(done->item + 0x484, &gone_, 4); if (uint8_t* all = call<uint8_t*>(0xC8E520)) call(0xC8E330, all, done->item);  // out of the world, the way fruit goes
            if (done->stand >= 0) { std::lock_guard<std::mutex> l(g_lock); g_game.pickedUp(done->stand); }
            else if (uint8_t *list = global(kOwned), *kind = typeOf(done->type); list && kind) native::give(list, kind, false);
            ring(done->last); static int told; if (told < 10) { told++; logLine("the player walks over a %s and has it", done->type.c_str()); }
        }
        call(0xA1B540, (void*)done->handle, uintptr_t(0));
    }
}

// --- Weapons and armor ----------------------------------------------------------------------------------------------------------------
static bool gear(uint8_t* who, const float* me, const sm::Dropped& x) {
    std::string type, label, like, model;
    { std::lock_guard<std::mutex> l(g_lock); const sm::Stand* s = g_game.standOf(x.stand); const sm::Owned* o = nullptr; for (auto& w : g_game.waiting) if (w.stand == x.stand) o = &w; if (!s || !o) return true; type = s->type; label = g_game.label(*o); like = g_game.like[o->def]; model = g_game.modelOf(*o); }
    uint8_t *list = global(kOwned), *kind = typeOf(type), *world = call<uint8_t*>(0x796310, who), *maker = global(kItemMaker); if (!list || !kind || !world || !maker) return false;
    takeAway(list, who, kind); if (!become(kind, like, model)) return false;
    show(kind, label); float to[3]; placeFor(x.from, me, to, x.away); alignas(16) const float pos[4] = {to[0], to[1] + .1f, to[2], 1};
    auto make = at<uint8_t* (*)(void*, void*, void*, uintptr_t, uintptr_t, const float*)>(at<uint8_t*>(maker, 0), 0x1A8); uint8_t* item = make(maker, world, kind, 0, 0, pos); if (!item) return false;
    if (uint8_t* body = call<uint8_t*>(0xC8E520, item)) { const float turn = some(0, 6.283f); alignas(16) const float speed[4] = {std::sin(turn) * 1.2f, 2.2f, std::cos(turn) * 1.2f, 0}; call(0xC8EAF0, body, item, (const void*)speed); }
    watch(item, x.stand, type, x.own, pos); static int told; if (told < 10) { told++; logLine("a %s drops", label.c_str()); }
    return true;
}
// Something of the game's own, like food. If it was the player's, it isn't any more once it lies there.
static void meal(uint8_t* who, const float* me, const sm::Meal& x) {
    uint8_t *list = global(kOwned), *kind = typeOf(x.type), *world = call<uint8_t*>(0x796310, who), *maker = global(kItemMaker); if (!list || !kind || !world || !maker || (x.theirs && stateOf(list, x.type.c_str()) < 2)) return;
    float to[3]; placeFor(x.from, me, to, x.away); alignas(16) const float pos[4] = {to[0], to[1] + .1f, to[2], 1};
    auto make = at<uint8_t* (*)(void*, void*, void*, uintptr_t, uintptr_t, const float*)>(at<uint8_t*>(maker, 0), 0x1A8); uint8_t* item = make(maker, world, kind, 0, 0, pos); if (!item) return;
    if (uint8_t* body = call<uint8_t*>(0xC8E520, item)) { const float turn = some(0, 6.283f); alignas(16) const float speed[4] = {std::sin(turn), 2, std::cos(turn), 0}; call(0xC8EAF0, body, item, (const void*)speed); }
    if (x.theirs) lose(list, who, kind);
    watch(item, -1, x.type, x.theirs, pos);
    static int told; if (told < 5) { told++; logLine("%s drops%s", x.type.c_str(), x.theirs ? " out of the player's backpack" : ""); }
}
static void gears(uint8_t* who, const float* me) {
    { std::vector<sm::Meal> food; { std::lock_guard<std::mutex> l(g_lock); food.swap(g_game.meals); } for (auto& x : food) meal(who, me, x); }
    std::vector<sm::Dropped> all; { std::lock_guard<std::mutex> l(g_lock); all.swap(g_game.dropped); }
    static double again; if (seconds() < again) { std::lock_guard<std::mutex> l(g_lock); g_game.dropped.insert(g_game.dropped.begin(), all.begin(), all.end()); return; }
    std::vector<sm::Dropped> later; for (auto& x : all) if (!gear(who, me, x)) { static int told; if (told++ < 3) logLine("an item can't be dropped right now, so it waits"); x.tries++; later.push_back(x); }
    if (later.empty()) return;
    again = seconds() + .5; std::lock_guard<std::mutex> l(g_lock); g_game.dropped.insert(g_game.dropped.begin(), later.begin(), later.end());
}
// --- Chests -------------------------------------------------------------------------------------------------------------------------
// Someone who opens a chest holds up what is in it, and then the game says that it is theirs. Instead, it falls to the ground there.
typedef void (*HandFn)(uint8_t*); static HandFn g_hand; static std::string g_inside; static std::atomic<bool> g_chests;  // g_inside: what the game's own list gave last
static void hkHand(uint8_t* entry) {
    bool done = false; if (g_on && g_gear && g_chests) safely("What is in a chest", [&] {
        uint8_t *type = look(entry, 0x50), *who = look(entry, 0x38), *amount = look(entry, 0x28); if (!type || !amount || who != player()) return;
        const std::string name = nameOf(type); sm::Spot from; const float at_[3] = {look<float>(who, 0x180), look<float>(who, 0x184), look<float>(who, 0x188)}; const std::vector<int> around = terrain::around(at_); { std::lock_guard<std::mutex> l(g_lock); if (!g_game.enabled) return; done = g_game.outOfChest(name, from); }
        if (!done && name == g_inside && !sm::gamesTool(name) && !firstWorld()) { std::lock_guard<std::mutex> l(g_lock); if (!g_game.gearFromChest(name, around, unsigned(rand()) * 32768u + unsigned(rand()), from)) g_game.meals.push_back({name, from, true}); done = true; }
        g_inside.clear(); if (!done) return;
        static int told; if (told < 10) { told++; logLine("%s falls out of a chest", name.c_str()); }
        call(0xB9E720, entry, look<int>(amount, 0x48), look<int>(amount, 0x4C), 100, uintptr_t(0));  // the studs that come with it
    }, &g_chests);
    if (!done) g_hand(entry);
}

// Once per frame of the game, with the player there or not.
static void frame(uint8_t* who, bool riding) {
    bool brick = g_on && g_bricks, item = g_on && g_gear;
    {
        std::lock_guard<std::mutex> l(g_lock); static bool ever; ever = ever || g_on; const bool model = g_game.shapeOf(sm::kLooseBrick); g_game.gearDrops = ever; g_game.bricksDrop = ever && model; brick = brick && model;  // without any model of a brick in the game's data there is nothing that could lie there
        if (!brick && item && who && !g_game.loose.empty()) { std::vector<sm::Loose> later, all; all.swap(g_game.loose); for (auto& x : all) asItem(x, later); g_game.loose.insert(g_game.loose.end(), later.begin(), later.end()); }
        if (g_game.stands.empty() ? false : g_object.empty()) g_object = "?";
    }
    if (!who || (!brick && !item)) return;
    const float me[3] = {look<float>(who, 0x180), look<float>(who, 0x184), look<float>(who, 0x188)};
    if (g_object == "?") { std::string first; { std::lock_guard<std::mutex> l(g_lock); first = g_game.stands[0].type; } safely("The name of the models", [&] { uint8_t* t = typeOf(first); const char* n = t ? at<const char*>(t, 0x430) : nullptr; g_object = n ? n : ""; }); }
    if (brick) safely("Dropping bricks", [&] { bricks(who, me, riding); }, &g_bricks);
    if (item) safely("Dropping items", [&] { gears(who, me); }, &g_gear);
    static double before; const double now = seconds(); g_step = std::clamp(float(now - before), 0.f, .1f); before = now;
    if (g_on && g_walk && !g_found.empty()) safely("Picking items up", [&] { walkOver(me, riding); }, &g_walk);
    if (std::exchange(g_rings, false) && g_sound) safely("The sound of what is picked up", [&] { jingle(who); }, &g_sound);
}
static void install(bool test) {
    auto fits = [&](auto& list, const char* what) { for (auto& u : list) if (!test && !patch::same(g_base + u.at, u.start, 5)) { logLine("%s: the game's code at %x is different, so this way of dropping them is off", what, u.at); return false; } return true; };
    g_bricks = fits(kBricks, "bricks"); g_sound = bool(g_bricks); g_gear = fits(kGear, "items"); g_walk = g_gear && fits(kWalk, "walking over items");
    if (const uint8_t studs[] = {0x48, 0x89, 0x6C, 0x24, 0x20, 0x41, 0x54}; test || patch::same(g_base + 0xB9E720, studs, sizeof studs)) g_chests = patch::put(g_base, {{0xB9E3F0, {0x40, 0x57, 0x48, 0x83, 0xEC, 0x60, 0x48, 0xC7, 0x44, 0x24, 0x30, 0xFE, 0xFF, 0xFF, 0xFF}, (void*)hkHand, (void**)&g_hand}}, "chest");
}
}  // namespace drops
