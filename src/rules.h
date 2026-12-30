// Survival rules shared by the in-game mod and the Forge app.
// Plain C++ with no Windows or game dependencies, so tests/rules_test.cpp can run it anywhere.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#include "materials.h"

namespace sm {
namespace fs = std::filesystem;

enum Slot { HEAD, TORSO, LEGS, WEAPON, BUILD, PAINT, LANDSCAPE, DISCOVER, COPY, SLOT_COUNT };
inline constexpr int GEAR_SLOTS = BUILD, TOOL_COUNT = SLOT_COUNT - BUILD;  // worn gear first, then the game's tools
inline const char* const kSlotIds[SLOT_COUNT] = {"head", "torso", "legs", "weapon", "build", "paint", "landscape", "discover", "copy"};
inline const char* const kSlotNames[SLOT_COUNT] = {"Head", "Torso", "Legs", "Weapon", "Build tool", "Paint tool", "Landscape tool", "Discovery tool", "Copy tool"};
inline constexpr float kToolSeconds[TOOL_COUNT] = {0.25f, 0.25f, 0.3f, 0.8f, 2.0f};  // time between two uses while the button is held, before material

enum Cause { BY_TOOL, BY_HAND, BY_FORCE, BY_UNDO };  // what changed the ground: a building tool, a spade or pickaxe, a blast or vehicle, or taking a change back

// Something added to an item or part: another imported model, or a cape and the like from the game. Each has a look of its own.
struct Extra {
    enum Look { SAME, OWN, MATERIAL, COLOR };  // the item's material, as it is, a material that never changes, or a color
    int number = 0;                            // imported ones are <item>.<number>.fbx and .png
    std::string model;                         // from the game: "part:<key>"
    float pos[3] = {0, 0, 0}, rot[3] = {0, 0, 0}, scale = 1; int look = SAME; std::string material; float color[3] = {1, 1, 1};
    bool along() const { return model.empty(); }  // it moves with the main model. What comes from the game stays where the game has it
};
inline constexpr size_t kExtras = 15;  // with the item itself, as many as fit next to each other on one picture

inline int sideOf(size_t pieces) { int n = 1; while (size_t(n * n) < pieces) n *= 2; return n; }  // how many of them are next to each other

struct ItemDef {
    std::string id, name;
    int slot = HEAD;
    int power = 10;        // armor: % damage removed. weapon: % extra damage. tool: % speed. All before material.
    int durability = 60;   // hits before breaking, before material
    int price = 500;       // studs, before material
    float materialTint = 1.0f;              // 0 = keep the texture's own colors, 1 = fully material colored
    float pos[3] = {0, 0, 0}, rot[3] = {0, 0, 0}, scale = 1.0f;
    bool custom = false;
    bool game = false;     // one of the game's own weapons or tools, read from its files by Forge
    bool hidden = false;   // still works when owned, but isn't offered
    int dig = 0;           // % more bricks when ground is broken with it by hand
    std::string source;    // the game's own name for it
    std::string model;     // custom items that look like something from the game: "part:<key>" or "item:<name>"
    bool bends = false;    // armor that bends with the body instead of hanging on it in one piece
    std::string like;      // custom weapons: the game's item it is used like (how it is swung, thrown or fired). Empty: a sword
    std::vector<Extra> extras;
    std::vector<std::string> owners;  // the player's own characters that come with it: it is locked until one of them is
};

inline bool bendsUsually(int slot) { return slot == TORSO || slot == LEGS; }  // a helmet turns with the head as it is
// The game's own building tools, as survival gear. Weapons come from the game, armor and everything else from what the player made.
inline std::vector<ItemDef> builtinItems() {
    auto make = [](const char* id, const char* name, int slot, int power, int dur, int price) {
        ItemDef d; d.id = id; d.name = name; d.slot = slot; d.power = power; d.durability = dur; d.price = price; d.bends = bendsUsually(slot);
        return d;
    };
    return {make("build_tool", "Build Tool", BUILD, 100, 120, 500), make("paint_tool", "Paint Tool", PAINT, 100, 100, 400),
            make("landscape_tool", "Landscape Tool", LANDSCAPE, 100, 60, 700), make("discovery_tool", "Discovery Tool", DISCOVER, 100, 40, 600),
            make("copy_tool", "Copy Tool", COPY, 100, 12, 1200)};
}
// What the ground leaves behind: the shape of a Gold Brick, in every material. Never in a backpack.
inline const char* const kLooseBrick = "material_brick";
inline ItemDef looseBrick() { ItemDef d; d.id = kLooseBrick; d.name = "Brick"; d.slot = WEAPON; d.hidden = true; return d; }

struct Stats { int power, durability, price, bricks; };

inline Stats statsFor(const ItemDef& d, int material) {
    const Material& m = gMaterials[(size_t)material];
    int power = (int)std::lround(d.power * m.power);
    return {d.slot >= WEAPON ? std::max(power, d.slot > WEAPON ? 10 : 0) : std::min(power, 40), std::max(1, (int)std::lround(d.durability * m.durability)),
            std::max(0, (int)std::lround(d.price * m.price)), std::clamp(d.price / 2, 50, 1500)};
}

inline std::string safeId(const std::string& name) {
    std::string out;
    for (unsigned char c : name) {
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + 32);
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) out += (char)c;
        else if (!out.empty() && out.back() != '_') out += '_';
        if (out.size() >= 40) break;
    }
    while (!out.empty() && out.back() == '_') out.pop_back();
    return out;
}

inline float finite(float v, float lo, float hi, float fallback) {
    return std::isfinite(v) ? std::clamp(v, lo, hi) : fallback;
}

inline const char* const kLookIds[] = {"same", "own", "material", "color"};
inline void sanitize(std::vector<Extra>& all) {
    if (all.size() > kExtras) all.resize(kExtras);
    for (auto& e : all) { e.scale = finite(e.scale, .0001f, 1000, 1); e.look = std::clamp(e.look, 0, 3); for (int i = 0; i < 3; i++) { e.pos[i] = finite(e.pos[i], -20, 20, 0); e.rot[i] = finite(e.rot[i], -360, 360, 0); e.color[i] = finite(e.color[i], 0, 1, 1); } }
}
inline std::string extrasToText(const std::vector<Extra>& all) {
    std::ostringstream o; auto three = [&](const char* k, const float* v) { o << k << v[0] << ' ' << v[1] << ' ' << v[2] << "\n"; };
    for (auto& e : all) { o << "extra=" << e.number << (e.model.empty() ? "" : " ") << e.model << "\n"; three("extra_position=", e.pos); three("extra_rotation=", e.rot); o << "extra_scale=" << e.scale << "\nextra_look=" << kLookIds[e.look] << "\n"; if (!e.material.empty()) o << "extra_material=" << e.material << "\n"; three("extra_color=", e.color); }
    return o.str();
}
inline bool extraLine(std::vector<Extra>& all, const std::string& k, const std::string& v) {  // false: this line is about something else
    if (k.compare(0, 5, "extra")) return false;
    std::istringstream s(v); if (k == "extra") { Extra e; s >> e.number; e.number = std::clamp(e.number, 0, 999); const size_t at = v.find(' '); if (at != v.npos) e.model = v.substr(at + 1); if (e.number || !e.model.empty()) all.push_back(e); return true; }
    if (all.empty()) return true;
    Extra& e = all.back(); if (k == "extra_position") s >> e.pos[0] >> e.pos[1] >> e.pos[2]; else if (k == "extra_rotation") s >> e.rot[0] >> e.rot[1] >> e.rot[2]; else if (k == "extra_scale") s >> e.scale; else if (k == "extra_color") s >> e.color[0] >> e.color[1] >> e.color[2]; else if (k == "extra_material") e.material = v; else if (k == "extra_look") for (int i = 0; i < 4; i++) if (v == kLookIds[i]) e.look = i;
    return true;
}
inline void sanitize(ItemDef& d) {
    sanitize(d.extras);
    for (char& c : d.name) if ((unsigned char)c < 32) c = ' ';
    if (d.name.size() > 60) d.name.resize(60);
    d.slot = std::clamp(d.slot, 0, SLOT_COUNT - 1);
    d.power = d.slot > WEAPON ? std::clamp(d.power, 10, 400) : std::clamp(d.power, 0, d.slot == WEAPON ? 500 : 40);
    d.durability = std::clamp(d.durability, 1, 10000);
    d.price = std::clamp(d.price, 0, 1000000);
    d.materialTint = finite(d.materialTint, 0, 1, 1);
    d.scale = finite(d.scale, 0.0001f, 1000, 1);
    for (int i = 0; i < 3; i++) {
        d.pos[i] = finite(d.pos[i], -20, 20, 0);
        d.rot[i] = finite(d.rot[i], -360, 360, 0);
    }
}

inline std::string readFile(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

// Writes next to the target and then swaps, so a crash can't leave half a file.
inline bool writeFile(const fs::path& p, const std::string& data) {
    fs::path tmp = p; tmp += ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        f.write(data.data(), (std::streamsize)data.size());
        f.flush();
        if (!f) return false;
    }
    std::error_code ec;
    fs::rename(tmp, p, ec);
    if (ec) { std::error_code ignored; fs::remove(tmp, ignored); }
    return !ec;
}

inline std::string itemToText(const ItemDef& d) {
    std::ostringstream o;
    o << "name=" << d.name << "\nslot=" << kSlotIds[d.slot] << "\npower=" << d.power << "\ndurability=" << d.durability
      << "\nprice=" << d.price << "\nmaterial_amount=" << d.materialTint << "\nposition=" << d.pos[0] << ' ' << d.pos[1] << ' '
      << d.pos[2] << "\nrotation=" << d.rot[0] << ' ' << d.rot[1] << ' ' << d.rot[2] << "\nscale=" << d.scale << "\n";
    if (d.dig) o << "dig=" << d.dig << "\n";
    if (!d.model.empty()) o << "model=" << d.model << "\n";
    if (d.slot < WEAPON) o << "bends=" << d.bends << "\n";
    if (!d.like.empty()) o << "like=" << d.like << "\n";
    if (d.game && !d.source.empty()) o << "source=" << d.source << "\n";
    return o.str() + extrasToText(d.extras);
}

inline ItemDef itemFromText(const std::string& id, const std::string& text) {
    ItemDef d; d.id = id; d.name = id; d.custom = true;
    std::istringstream in(text); int bends = -1;
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        std::istringstream s(v);
        if (k == "name" && !v.empty()) d.name = v;
        else if (k == "slot") { for (int i = 0; i < SLOT_COUNT; i++) if (v == kSlotIds[i]) d.slot = i; }
        else if (k == "power") s >> d.power;
        else if (k == "durability") s >> d.durability;
        else if (k == "price") s >> d.price;
        else if (k == "material_amount") s >> d.materialTint;
        else if (k == "position") s >> d.pos[0] >> d.pos[1] >> d.pos[2];
        else if (k == "rotation") s >> d.rot[0] >> d.rot[1] >> d.rot[2];
        else if (k == "scale") s >> d.scale;
        else if (k == "dig") { s >> d.dig; d.dig = std::clamp(d.dig, 0, 500); }
        else if (k == "model") d.model = v;
        else if (k == "like") d.like = v;
        else if (k == "source") d.source = v;
        else if (k == "bends") bends = v == "1";
        else extraLine(d.extras, k, v);
    }
    d.bends = d.slot < WEAPON && (bends < 0 ? bendsUsually(d.slot) : bends == 1); sanitize(d);
    return d;
}

// Custom items live in SurvivalMode/items as <id>.txt, an icon, and optionally <id>.fbx and <id>.png.
inline std::string iconName(const std::string& id) { return id + ".icon.png"; }

inline std::vector<ItemDef> loadItems(const fs::path& dir) {
    std::vector<ItemDef> out;
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->path().extension() != ".txt") continue;
        auto u8 = it->path().stem().u8string();
        std::string id(u8.begin(), u8.end());
        if (id.empty() || safeId(id) != id) continue;
        out.push_back(itemFromText("custom_" + id, readFile(it->path())));
    }
    std::sort(out.begin(), out.end(), [](const ItemDef& a, const ItemDef& b) { return a.name < b.name; });
    return out;
}

// The game's own weapons and tools. Forge lists them in SurvivalMode/gear.txt; what the player changed about one is in SurvivalMode/gear/<id>.txt.
inline std::string gearToText(const std::vector<ItemDef>& v) { std::string o; for (auto& d : v) o += "id=" + d.id + "\n" + itemToText(d) + "\n"; return o; }
inline ItemDef gearDef(const std::string& id, const std::string& text) { ItemDef d = itemFromText(id, "slot=weapon\n" + text); d.custom = false; d.game = true; d.slot = WEAPON; sanitize(d); return d; }
inline std::vector<ItemDef> gearFromText(const std::string& text) {
    std::vector<ItemDef> v; size_t p = 0;
    while (p < text.size()) { size_t e = std::min(text.find("\n\n", p), text.size()), nl = text.find('\n', p); if (!text.compare(p, 8, "id=game_") && nl < e) { std::string id = text.substr(p + 3, nl - p - 3); if (safeId(id) == id) v.push_back(gearDef(id, text.substr(nl + 1, e - nl - 1))); } p = e + 2; }
    return v;
}
inline void addGear(std::vector<ItemDef>& defs, const std::vector<ItemDef>& gear) { defs.insert(defs.end(), gear.begin(), gear.end()); }
// The weapon earlier versions of the mod gave every new player.
inline std::string starterWeapon(const std::vector<ItemDef>& defs) {
    const ItemDef* best = nullptr; auto rank = [](const ItemDef& d) { std::string n = d.id; return d.price + (n.find("sword") == n.npos ? 1000000 : 0) + (d.dig ? 2000000 : 0) + (n.find("light") != n.npos || n.find("laser") != n.npos ? 500000 : 0); };
    for (auto& d : defs) if (d.game && (!best || rank(d) < rank(*best))) best = &d;
    return best ? best->id : "sword";
}

struct Owned { std::string def; int material = 0; int durability = 1, stand = -1, shape = -1; bool offer = false; double until = 0; };  // stand: its place in the backpack. shape: the number of the model that shows it
struct Stand { int number = 0; std::string type; unsigned last = 0; };                 // a place in the backpack: an item in the game's list that can be anything. last: when it was given to something
struct Shape { int number = 0; std::string file, def; std::vector<size_t> sceneIds, textureIds, marks; };  // a model file of the game's kind, and where in it and in its textures the bytes are that differ from copy to copy (copies.h)
inline constexpr int kCopies = 0x2000;                                                 // the first number of a copy. Smaller ones are files
struct FixedLook { int material = 0, piece = 0; std::string def; };                    // what one of the player's own characters always carries or wears
struct Standins { std::vector<Stand> stands; std::vector<Shape> shapes; std::map<std::string, std::string> like; std::set<std::string> patterns; std::map<int, FixedLook> looks; std::map<int, std::string> bodies; std::map<std::string, int> icons; };
// standins.txt: "slot <number> <type>" for the places, "model <number> <file> <def>" for the models, "like <def> <type>" for the item in the game's list
// that is used the way this one is, "bytes <number> <id|texture|mark> <where> ..." for what a copy changes, "pattern <type>" for those of them that are the mod's, "look <number> <material> <def> <piece>" for the characters', "body <number> <part>" for bodies, arms and legs with a shape of their own, "icon <sheet> <name>" for the character editor.
inline Standins standinsFromText(const std::string& text) {
    Standins r; std::istringstream in(text); auto fine = [](int n) { return n > 0 && n < 0x8000; };
    for (std::string l; std::getline(in, l);) {
        std::istringstream s(l); std::string k, a, b; int n = 0, piece = 0; if (!(s >> k)) continue;
        if (k == "slot") { if (s >> n >> a && fine(n)) r.stands.push_back({n, a, 0}); } else if (k == "model") { if (s >> n >> a >> b && fine(n)) r.shapes.push_back({n, a, b}); }
        else if (k == "bytes") { if (s >> n >> a) for (auto& m : r.shapes) if (m.number == n) { auto& to = a == "id" ? m.sceneIds : a == "texture" ? m.textureIds : m.marks; for (size_t at; s >> at;) to.push_back(at); } }
        else if (k == "like") { if (s >> a >> b) r.like[a] = b; } else if (k == "pattern") { if (s >> a) r.patterns.insert(a); }
        else if (k == "body") { if (s >> n >> a && fine(n)) r.bodies[n] = a; }
        else if (k == "icon") { if (s >> n >> a && n >= 0) { for (char& c : a) c = char(std::toupper(uint8_t(c))); r.icons[a] = n; } }
        else if (k == "look" && s >> n >> a >> b >> piece && fine(n) && piece >= 0 && piece < 5) if (int m = findMaterial(a); m >= 0) r.looks[n] = {m, piece, b};
    }
    return r;
}
// owners.txt: "<item> <character> <character> ..."
inline void applyOwners(const std::string& text, std::vector<ItemDef>& defs) { std::istringstream in(text); for (std::string l; std::getline(in, l);) { std::istringstream s(l); std::string id, who; if (!(s >> id)) continue; for (auto& d : defs) if (d.id == id) { d.owners.clear(); while (s >> who) d.owners.push_back(who); break; } } }

struct Spot { int material = -1; float at[3] = {}; bool known = false; };             // a place in the world
struct Loose { int material = 0; int64_t cells = 0; Spot from; };                       // bricks that are about to drop
struct Dropped { int stand = 0; Spot from; };                                           // and an item that is

// How often things are found, which the player decides. Each is a percentage, but for what the trader brings.
enum Rate { RATE_ENEMIES, RATE_DIGGING, RATE_STUDS, RATE_CHESTS, RATE_BRICKS, RATE_WORTH, RATE_FRIENDS, RATE_TRADER, RATE_COUNT };
struct RateInfo { const char *id, *name, *what; int usual, most; };
inline constexpr RateInfo kRates[RATE_COUNT] = {
    {"enemies", "Gear from defeated enemies", "How often one drops a weapon or a piece of armor.", 12, 100},
    {"digging", "Gear from digging", "The most a big hole gives. Small ones give less.", 2, 100},
    {"studs", "Gear with big studs", "For studs worth 1,000 or more. Three times as often for 10,000.", 20, 100},
    {"chests", "Gear in chests", "How often a chest has gear instead of one of the game's things.", 45, 100},
    {"bricks", "Bricks from terrain", "100% is one for one.", 100, 1000},
    {"worth", "Value of studs", "100% is what the game gives.", 100, 1000},
    {"friends", "Characters who trade gear", "How often someone who asks for an item gives gear for it, instead of one of the game's things.", 60, 100},
    {"trader", "Gear the trader brings", "How many of the six places have gear, if the trader doesn't need them for hearts, gold bricks and characters.", 3, 6},
};

struct Survival {
    bool enabled = false, toolsGiven = false;
    std::vector<ItemDef> defs = builtinItems();
    std::vector<Owned> bag, waiting;  // waiting: handed out by a chest, but not picked up yet
    std::vector<Stand> stands; std::vector<Shape> shapes; std::map<std::string, std::string> like; std::set<std::string> patterns, unlocked; bool locksKnown = false;  // unlocked: the player's own characters that have been unlocked in the game
    int equipped[SLOT_COUNT] = {-1, -1, -1, -1, -1, -1, -1, -1, -1};
    std::vector<int64_t> cells = std::vector<int64_t>(gMaterials.size());  // per material, in the game's smallest pieces: one stud wide, one plate high
    std::vector<char> known = std::vector<char>(gMaterials.size());  // materials collected at least once: gear can be made of them
    int carried = 0;  // carried: props and creatures picked up with the Discovery Tool
    static constexpr int kMaxCarried = 12, kMaxBricks = 999999, kBrick = 12;  // a 2x2 brick is 12 cells
    int lastDug = -1, lastLaid = -1;  // the materials last collected and last built with
    // What comes out of the ground lies in the world until the player picks it up. The in-game part takes both lists and says when something
    // was collected. bricksDrop and gearDrops: the game can do that. Without it everything goes straight to the player.
    bool bricksDrop = false, gearDrops = false; std::vector<Loose> loose; std::vector<Dropped> dropped;
    std::vector<int64_t> crumbs = std::vector<int64_t>(gMaterials.size()), owed = crumbs;  // crumbs: less than a brick so far. owed: put back into the ground by undoing, though it wasn't picked up yet
    static constexpr int kPieces = 8; static constexpr size_t kMostLoose = 64;
    int rates[RATE_COUNT]; Survival() { usualRates(); } void usualRates() { for (int i = 0; i < RATE_COUNT; i++) rates[i] = kRates[i].usual; }
    std::vector<std::string> messages;  // drained by the overlay
    bool dirty = false;
    double takenCarry = 0, dealtCarry = 0, studCarry = 0, nextWear = 0, nextToolWear = 0, nextRefusal = 0;
    int mendClock = 0; unsigned clock = 0;

    const ItemDef* def(const std::string& id) const {
        for (auto& d : defs) if (d.id == id) return &d;
        return nullptr;
    }
    bool locked(const ItemDef& d) const { if (d.owners.empty() || !locksKnown) return false; for (auto& o : d.owners) if (unlocked.count(o)) return false; return true; }
    bool offered(const ItemDef& d) const { return !d.hidden && !locked(d); }
    // Every weapon and piece of armor is an item of the game itself. Forge adds as many places for them to the game's list of items as it
    // has numbers for. Any place can be anything, any number of times: what an item is gets decided when it is made or found. What the
    // player has beyond that is kept here and gets a place when one is free, or when the player asks for it.
    void places(const Standins& p) { stands = p.stands; shapes = p.shapes; like = p.like; patterns = p.patterns; }
    const Stand* standOf(int number) const { for (auto& s : stands) if (s.number == number) return &s; return nullptr; }
    const Shape* shapeOf(const std::string& id) const { for (auto& s : shapes) if (s.def == id) return &s; return nullptr; }
    // Every item has a model of its own for every material it is made of. Which number that is gets decided when it is first needed, and stays until the game closes.
    std::map<std::pair<std::string, int>, int> looks;
    int lookOf(const std::string& id, int material) {
        auto it = looks.find({id, material}); if (it != looks.end()) return it->second;
        const Shape* s = shapeOf(id); if (!s) return -1;
        const int n = kCopies + int(looks.size()); if (n >= 0x8000 || s->sceneIds.empty() || s->textureIds.empty() || s->marks.empty()) return s->number;  // the file as it is
        return looks[{id, material}] = n;
    }
    std::string modelOf(const Owned& o) const { const Shape* s = shapeOf(o.def); return !s ? "" : o.shape >= kCopies ? s->file + "_" + std::to_string(o.shape) : s->file; }
    bool fits(const ItemDef& d) const { if (d.slot > WEAPON || !like.count(d.id)) return false; return shapeOf(d.id) != nullptr; }
    // The place that has been empty the longest, since the game may still show what was in one a moment ago.
    Stand* freeStand() { std::set<int> used; for (auto* l : {&bag, &waiting}) for (auto& o : *l) used.insert(o.stand); Stand* best = nullptr; for (auto& s : stands) if (!used.count(s.number) && (!best || s.last < best->last)) best = &s; return best; }
    bool settle(Owned& o) {
        const ItemDef* d = def(o.def); if (!d || !fits(*d)) return false;
        if (o.stand < 0) { Stand* s = freeStand(); if (!s) return false; o.stand = s->number; s->last = ++clock; dirty = true; }
        o.shape = lookOf(o.def, o.material);
        return true;
    }
    // Makes an item that isn't in use give up its place: the one that got it first.
    bool vacate() {
        Owned* first = nullptr; unsigned when = 0; for (size_t i = 0; i < bag.size(); i++) { const Stand* s = standOf(bag[i].stand); if (!s || (first && s->last >= when)) continue; bool worn = false; for (int e : equipped) worn = worn || e == int(i); if (!worn) { first = &bag[i]; when = s->last; } }
        if (!first) return false;
        first->stand = first->shape = -1; dirty = true; return true;
    }
    bool bring(int index) { if (index < 0 || index >= int(bag.size())) return false; Owned& o = bag[size_t(index)]; const ItemDef* d = def(o.def); return o.stand >= 0 || (d && fits(*d) && (settle(o) || (vacate() && settle(o)))); }
    // What the stored files show themselves, should the game ever use one as it is: what is in hand, or else what a chest gave last, or else what the player got last.
    std::map<int, const Owned*> shown() const { std::map<int, const Owned*> m; auto put = [&](const Owned& o) { if (const Shape* s = o.stand >= 0 ? shapeOf(o.def) : nullptr) m[s->number] = &o; }; for (auto* l : {&bag, &waiting}) for (auto& o : *l) put(o); if (int i = equipped[WEAPON]; i >= 0) put(bag[size_t(i)]); return m; }
    int indexOf(int stand) const { for (size_t i = 0; i < bag.size(); i++) if (stand >= 0 && bag[i].stand == stand) return int(i); return -1; }
    void giveStands() { for (auto& o : bag) if ((o.stand < 0 || o.shape < 0) && def(o.def) && fits(*def(o.def)) && !settle(o)) break; }
    // What the player really has in hand, as the game says: one of these items, or -1 for anything else.
    void held(int stand) { int i = indexOf(stand); if (i >= 0 && def(bag[size_t(i)].def)->slot != WEAPON) i = -1; if (equipped[WEAPON] != i) { equipped[WEAPON] = i; dirty = true; } }
    // Puts armor on, or takes it off when it is worn already.
    void toggleWorn(int index) {
        if (index < 0 || index >= (int)bag.size()) return;
        const ItemDef* d = def(bag[(size_t)index].def); if (!d || d->slot >= WEAPON) return;
        bool on = equipped[d->slot] != index; messages.push_back((on ? "You put on the " : "You took off the ") + label(bag[(size_t)index])); if (on) equip(index); else unequip(d->slot);
    }
    std::string label(const Owned& o) const {
        const ItemDef* d = def(o.def);
        return gMaterials[(size_t)o.material].name + " " + (d ? d->name : o.def);
    }
    void add(const ItemDef& d, int material) { bag.push_back({d.id, material, statsFor(d, material).durability}); settle(bag.back()); dirty = true; }

    void setEnabled(bool on) {
        enabled = on; dirty = true;
        if (on && !toolsGiven) {
            toolsGiven = true;
            for (const char* id : {"build_tool", "paint_tool", "landscape_tool", "discovery_tool", "copy_tool"}) {
                add(*def(id), 0);
                equip((int)bag.size() - 1);
            }
        }
    }
    void equip(int index) {
        if (index < 0 || index >= (int)bag.size()) return;
        if (const ItemDef* d = def(bag[index].def)) { equipped[d->slot] = index; dirty = true; }
    }
    void unequip(int slot) { equipped[slot] = -1; dirty = true; }
    void remove(int index) {
        bag.erase(bag.begin() + index);
        for (int& e : equipped) { if (e == index) e = -1; else if (e > index) e--; }
        giveStands(); dirty = true;
    }
    void wear(int slot, int amount) {
        int i = equipped[slot];
        if (i < 0) return;
        dirty = true;
        if ((bag[i].durability -= amount) <= 0) {
            messages.push_back(label(bag[i]) + " broke!");
            remove(i);
        }
    }
    int protection() const {
        int total = 0;
        for (int s = 0; s < WEAPON; s++) if (equipped[s] >= 0) total += statsFor(*def(bag[equipped[s]].def), bag[equipped[s]].material).power;
        return std::min(total, 80);
    }
    int weaponBonus() const {
        int i = equipped[WEAPON];
        return i < 0 ? 0 : statsFor(*def(bag[i].def), bag[i].material).power;
    }
    // Pickaxes and shovels bring up more, better ones more still.
    int digBonus() const { int i = equipped[WEAPON]; return i < 0 ? 0 : (int)std::lround(def(bag[i].def)->dig * madeOf(i).power); }
    const Material& madeOf(int index) const { return gMaterials[(size_t)bag[(size_t)index].material]; }
    int materialSum(Bonus b, int slots) const {
        int total = 0;
        for (int s = 0; s < slots; s++) if (equipped[s] >= 0) total += madeOf(equipped[s]).has(b);
        return total;
    }

    // Each of these takes the old and new value the game is about to store and returns the value to store instead.
    // Health is a small whole number, so fractions carry over to the next hit.
    int onPlayerHealth(int oldHp, int newHp, int roll100) {
        int damage = oldHp - newHp;
        if (!enabled || damage <= 0 || oldHp <= 0) return newHp;
        // Falling out of the world and similar empties the bar in one go. Softening that could strand the player.
        if (newHp <= 0 && damage >= 8) return newHp;
        bool armored = equipped[HEAD] >= 0 || equipped[TORSO] >= 0 || equipped[LEGS] >= 0;
        if (!armored) return newHp;
        double hurt = damage * (1.0 - protection() / 100.0) + takenCarry;
        if (roll100 < materialSum(BLOCK, WEAPON)) {
            messages.push_back("Blocked!");
            hurt = 0;
        }
        int whole = std::min((int)std::floor(hurt + 1e-9), damage);
        takenCarry = std::clamp(hurt - whole, 0.0, 1.0);
        for (int s = 0; s < WEAPON; s++) if (equipped[s] >= 0 && roll100 < 100 - madeOf(equipped[s]).has(CRIT)) wear(s, damage);
        return oldHp - whole;
    }
    int onEnemyHealth(int oldHp, int newHp, int roll100 = 99) {
        int damage = oldHp - newHp;
        if (!enabled || damage <= 0 || oldHp <= 0 || equipped[WEAPON] < 0) return newHp;
        double extra = damage * weaponBonus() / 100.0 + dealtCarry;
        if (roll100 < madeOf(equipped[WEAPON]).has(CRIT)) { extra += damage * (1 + weaponBonus() / 100.0); messages.push_back("Critical hit!"); }
        int whole = (int)std::floor(extra + 1e-9);
        dealtCarry = extra - whole;
        wear(WEAPON, 1);
        return newHp <= 0 ? newHp : std::max(0, newHp - whole);
    }
    int64_t onStuds(int64_t oldStuds, int64_t newStuds) {
        int64_t gain = newStuds - oldStuds;
        // From 0, or a jump bigger than the largest stud, is a save being loaded and not a pickup.
        if (!enabled || gain <= 0 || gain > 10000 || oldStuds <= 0) return newStuds;
        double extra = gain * ((100 + materialSum(STUDS, GEAR_SLOTS)) * rates[RATE_WORTH] / 100.0 - 100) / 100.0 + studCarry;
        int64_t whole = (int64_t)std::floor(extra + 1e-9);
        studCarry = extra - whole;
        return newStuds + whole;
    }
    int bricks(int kind) const { return int(cells[(size_t)kind] / kBrick); }
    void gain(int kind, int64_t n) { cells[(size_t)kind] = std::clamp<int64_t>(cells[(size_t)kind] + n, 0, int64_t(kMaxBricks) * kBrick); dirty = true; if (n > 0) discover(kind); }
    void discover(int kind) {
        if (known[(size_t)kind]) return;
        known[(size_t)kind] = 1; dirty = true;
        messages.push_back("New material: " + gMaterials[(size_t)kind].name + ". You can make gear from it now (F8)");
    }
    // Some of a material came loose. It drops as bricks, up to kPieces at once, each worth its share.
    void shed(int kind, int64_t n, const std::vector<Spot>& spots) {
        int64_t& have = crumbs[size_t(kind)]; have += n; const int64_t whole = have / kBrick; if (whole <= 0) return;
        have -= whole * kBrick; std::vector<const Spot*> here; for (auto& s : spots) if (s.material == kind) here.push_back(&s);
        const int64_t pieces = std::min<int64_t>(whole, kPieces);
        for (int64_t i = 0; i < pieces; i++) {
            const int64_t worth = (whole / pieces + (i < whole % pieces)) * kBrick;
            if (loose.size() >= kMostLoose) { Loose* same = nullptr; for (auto& l : loose) if (l.material == kind) same = &l; if (same) { same->cells += worth; continue; } }
            loose.push_back({kind, worth, here.empty() ? Spot{} : *here[size_t(i) % here.size()]});
        }
    }
    // The player picked bricks up.
    void collected(int kind, int64_t n) { int64_t& debt = owed[size_t(kind)]; const int64_t back = std::min(debt, n); debt -= back; if (n > back) gain(kind, n - back); lastDug = kind; dirty = true; }
    // The ground changed. dug and laid count cells of each material; refused is a material that ran out on the way, or -1.
    void terrainChanged(Cause cause, const std::vector<int>& dug, const std::vector<int>& laid, int refused, int tool, double now, int roll1000, int pick, const std::vector<Spot>& spots = {}) {
        if (!enabled) return;
        int lucky = cause == BY_UNDO ? 0 : materialSum(GATHER, GEAR_SLOTS) + (cause == BY_HAND ? digBonus() : 0) + (cause == BY_TOOL && tool >= 0 && equipped[tool] >= 0 ? madeOf(equipped[tool]).has(GATHER) : 0);
        int64_t total = 0, most = 0; int main = -1;
        for (size_t i = 0; i < cells.size(); i++) {
            int64_t in = (dug[i] + dug[i] * int64_t(lucky) / 100) * (cause == BY_UNDO ? 100 : rates[RATE_BRICKS]) / 100; if (!in && !laid[i]) continue;
            if (laid[i] && cause == BY_TOOL) lastLaid = int(i);
            total += dug[i]; if (dug[i] > most) { most = dug[i]; main = int(i); }
            if (in) { if (bricksDrop && cause != BY_UNDO) shed(int(i), in, spots); else gain(int(i), in); }
            if (laid[i]) { if (bricksDrop && cause == BY_UNDO) owed[i] += std::max<int64_t>(0, laid[i] - cells[i]); gain(int(i), -int64_t(laid[i])); }
        }
        if (refused >= 0) { lastLaid = refused; if (now >= nextRefusal) { nextRefusal = now + 2; messages.push_back("Out of " + gMaterials[(size_t)refused].name + " bricks"); } }
        if (cause == BY_TOOL && tool >= BUILD && (main >= 0 || std::any_of(laid.begin(), laid.end(), [](int n) { return n > 0; }))) wearTool(tool, now, roll1000 / 10);
        if (main < 0 || cause == BY_UNDO) return;
        if (!bricksDrop) lastDug = main;
        if (cause == BY_HAND && now >= nextWear) { nextWear = now + .5; wear(WEAPON, 1); }
        if (roll1000 < std::min<int64_t>(rates[RATE_DIGGING] * 10, total * rates[RATE_DIGGING] / (kBrick * 10))) { Spot from; for (auto& s : spots) if (s.material == main) from = s; findGear(main, pick, from); }  // the more comes loose, the better the odds
    }
    bool worksForFree(int tool, int roll100) const { return tool >= BUILD && equipped[tool] >= 0 && roll100 < madeOf(equipped[tool]).has(STUDS); }  // rich materials sometimes build for free
    // Big studs and defeated enemies sometimes come with gear, made of what was dug up last or else of something known.
    int local(int pick) const { if (lastDug >= 0) return lastDug; std::vector<int> k; for (size_t i = 0; i < known.size(); i++) if (known[i]) k.push_back(int(i)); return k.empty() ? -1 : k[size_t(pick) % k.size()]; }
    void studsFound(int64_t gain, int roll100, int pick) { if (enabled && gain >= 1000 && gain <= 10000 && roll100 < rates[RATE_STUDS] * (gain >= 10000 ? 3 : 1)) findGear(local(pick / 1000), pick); }
    void enemyDefeated(int roll100, int pick, const Spot& from = {}) { if (enabled && roll100 < rates[RATE_ENEMIES]) findGear(local(pick / 1000), pick, from); }
    // Finished gear made from the local material, somewhat used.
    const ItemDef* anyGear(int pick, bool chest) const {
        // There are far more weapons than armor and building tools, so first pick what it is. The player's own things come up more often.
        std::vector<const ItemDef*> kinds[3]; for (auto& x : defs) if (offered(x) && !(chest && !fits(x))) kinds[x.slot > WEAPON ? 2 : x.slot < WEAPON || x.custom ? 1 : 0].push_back(&x);
        static const int order[10] = {1, 0, 0, 1, 2, 0, 1, 0, 2, 0}; auto* from = &kinds[order[pick % 10]]; for (int k = 0; k < 3 && from->empty(); k++) from = &kinds[k];
        return from->empty() ? nullptr : (*from)[(size_t)(pick / 10) % from->size()];
    }
    // What a chest gives: any material the game has, common ones more often. Returns the number of the game item, or -1.
    int chestLoot(int pick, int roll1000) { return hold(pick, roll1000, 50 + pick / 7 % 51); }
    // Something new that the trader or someone else has. It isn't the player's until the game says that they have it.
    int offer(int pick, int roll1000) { size_t n = 0; for (auto& o : waiting) n += o.offer; return n >= std::max<size_t>(6, stands.size() / 4) ? -1 : hold(pick, roll1000, 100, true); }
    // Room for something the player finds: what is no longer on offer goes first.
    bool dropOffer() { size_t best = waiting.size(); for (size_t i = 0; i < waiting.size(); i++) if (waiting[i].offer && waiting[i].until > 0 && (best == waiting.size() || waiting[i].until < waiting[best].until)) best = i; if (best == waiting.size()) return false; waiting.erase(waiting.begin() + long(best)); return true; }
    bool squeeze() { return settle(waiting.back()) || (dropOffer() && settle(waiting.back())) || (vacate() && settle(waiting.back())); }
    int askingPrice(const Owned& o) const { const ItemDef* d = def(o.def); return d ? std::max(250, (statsFor(*d, o.material).price * 3 + 25) / 50 * 50) : 250; }
    // It isn't on offer any more. Until then it may still turn out to be sold.
    void withdraw(int stand, double until) { for (size_t i = 0; i < waiting.size(); i++) if (waiting[i].stand == stand && waiting[i].offer) { if (until > 0) waiting[i].until = until; else waiting.erase(waiting.begin() + long(i)); return; } }
    void expire(double now) { waiting.erase(std::remove_if(waiting.begin(), waiting.end(), [&](const Owned& o) { return o.offer && o.until > 0 && now >= o.until; }), waiting.end()); }
    void makeRoom() { size_t n = 0; for (auto& o : waiting) n += !o.offer; if (n < 40) return; for (size_t i = 0; i < waiting.size(); i++) if (!waiting[i].offer) { waiting.erase(waiting.begin() + long(i)); return; } }  // the first was never picked up
    int hold(int pick, int roll1000, int condition, bool offered = false) {
        if (!enabled || stands.empty() || pick < 0) return -1;
        const ItemDef* d = anyGear(pick, true); if (!d) return -1;
        double all = 0; for (auto& m : gMaterials) all += 1 / (.4 + m.price);
        double at = all * roll1000 / 1000; int kind = lastDug >= 0 && pick % 3 == 0 ? lastDug : 0; if (!(lastDug >= 0 && pick % 3 == 0)) for (size_t i = 0; i < gMaterials.size(); i++) if ((at -= 1 / (.4 + gMaterials[i].price)) < 0) { kind = int(i); break; }
        makeRoom(); waiting.push_back({d->id, kind, std::max(1, statsFor(*d, kind).durability * condition / 100)}); waiting.back().offer = offered; dirty = true;
        if (offered ? !settle(waiting.back()) : !squeeze()) { waiting.pop_back(); return -1; }
        return waiting.back().stand;
    }
    // The player picked up what a chest gave.
    void pickedUp(int stand) {
        for (size_t i = 0; i < waiting.size(); i++) if (waiting[i].stand == stand) { const bool traded = waiting[i].offer; bag.push_back(waiting[i]); bag.back().offer = false; bag.back().until = 0; waiting.erase(waiting.begin() + long(i)); messages.push_back((traded ? "You got a " : "You found a ") + label(bag.back()) + "!"); discover(bag.back().material); dirty = true; return; }
    }
    void findGear(int kind, int pick, const Spot& from = {}) {
        if (!enabled || kind < 0 || bag.size() >= 5000) return;
        if (const ItemDef* d = gearDrops && !stands.empty() ? anyGear(pick, true) : nullptr) {
            makeRoom(); waiting.push_back({d->id, kind, std::max(1, statsFor(*d, kind).durability * (40 + pick / 7 % 61) / 100)}); dirty = true;
            if (squeeze()) { dropped.push_back({waiting.back().stand, from}); return; }
            waiting.pop_back();
        }
        const ItemDef* found = anyGear(pick, false); if (!found) return;
        const ItemDef& d = *found; add(d, kind);
        Owned& o = bag.back(); o.durability = std::max(1, o.durability * (40 + pick / 7 % 61) / 100);
        messages.push_back("You found a " + label(o) + "!"); discover(kind);
    }

    // The game's tools. Bricks are counted when the ground changes, and that is what wears out the tools that change it.
    bool hasTool(int slot, std::string& why) const {
        if (!enabled || equipped[slot] >= 0) return true;
        why = std::string("You need a ") + kSlotNames[slot] + " (F8, Workshop)"; return false;
    }
    void wearTool(int slot, double now, int roll100) {
        if (!enabled || equipped[slot] < 0 || now < nextToolWear) return;
        nextToolWear = now + .35; dirty = true; const Material& m = madeOf(equipped[slot]);
        if (roll100 < 100 - m.has(BLOCK) - m.has(CRIT)) wear(slot, 1);  // some materials don't always wear
    }
    // Things from the Discovery Tool: only what was picked up in the world can be put down.
    bool canPlace(std::string& why) const { if (!hasTool(DISCOVER, why)) return false; if (enabled && carried < 1) { why = "You aren't carrying anything to place. Pick something up first"; return false; } return true; }
    bool canPickUp(std::string& why) const { if (!hasTool(DISCOVER, why)) return false; if (enabled && carried >= kMaxCarried) { why = "Your hands are full"; return false; } return true; }
    void moved(bool up, double now, int roll100) { if (!enabled) return; carried = std::clamp(carried + (up ? 1 : -1), 0, kMaxCarried); dirty = true; wearTool(DISCOVER, now, roll100); }
    double toolDelay(int slot) const {
        int i = equipped[slot];
        return i < 0 ? 0 : kToolSeconds[slot - BUILD] * 100.0 / statsFor(*def(bag[i].def), bag[i].material).power;
    }
    bool craft(const ItemDef& d, int material) {
        int n = statsFor(d, material).bricks;
        if (!known[(size_t)material] || bricks(material) < n || !offered(d)) return false;
        gain(material, -int64_t(n) * kBrick); add(d, material); return true;
    }
    int repairBricks(const Owned& o) const {
        const ItemDef* d = def(o.def); if (!d) return 0;
        Stats s = statsFor(*d, o.material); return (int)std::ceil(s.bricks * 0.5 * std::max(0, s.durability - o.durability) / s.durability);
    }
    void tickSecond() {
        if (!enabled) return;
        mendClock++;
        for (int e : equipped) {
            if (e < 0) continue;
            int every = madeOf(e).has(MEND);
            if (every && mendClock % every == 0 && bag[e].durability < statsFor(*def(bag[e].def), bag[e].material).durability) {
                bag[e].durability++; dirty = true;
            }
        }
    }
    int repairPrice(const Owned& o) const {
        const ItemDef* d = def(o.def);
        if (!d) return 0;
        Stats s = statsFor(*d, o.material);
        return (int)std::ceil(s.price * 0.5 * std::max(0, s.durability - o.durability) / s.durability);
    }

    std::string toText() const {
        std::ostringstream o;
        o << "enabled " << enabled << "\nversion 2\ntools " << toolsGiven << "\ncarried " << carried << "\n";
        for (size_t i = 0; i < cells.size(); i++) if (known[i] || cells[i]) o << "cells " << gMaterials[i].id << ' ' << cells[i] << "\n";
        for (auto& b : bag) o << "item " << b.def << ' ' << gMaterials[(size_t)b.material].id << ' ' << b.durability << ' ' << b.stand << "\n";
        for (int i = 0; i < RATE_COUNT; i++) if (rates[i] != kRates[i].usual) o << "rate " << kRates[i].id << ' ' << rates[i] << "\n";
        for (auto& b : waiting) if (!b.offer) o << "waiting " << b.def << ' ' << gMaterials[(size_t)b.material].id << ' ' << b.durability << ' ' << b.stand << "\n";
        o << "equipped";
        for (int e : equipped) o << ' ' << e;
        o << "\n";
        return o.str();
    }
    // Items whose definition was deleted in Forge are dropped here, and equipped indexes are re-mapped.
    void fromText(const std::string& text) {
        std::istringstream in(text);
        std::vector<int> remap; int version = 1; bool kit = true;
        usualRates(); bag.clear(); waiting.clear(); loose.clear(); dropped.clear(); crumbs.assign(gMaterials.size(), 0); owed = crumbs; cells.assign(gMaterials.size(), 0); known.assign(gMaterials.size(), 0);
        for (int& e : equipped) e = -1;
        for (std::string line; std::getline(in, line);) {
            std::istringstream s(line);
            std::string key; s >> key;
            if (key == "enabled") s >> enabled;
            else if (key == "version") s >> version;
            else if (key == "tools") s >> toolsGiven;
            else if (key == "rate") { std::string id; int n; if (s >> id >> n) for (int i = 0; i < RATE_COUNT; i++) if (id == kRates[i].id) rates[i] = std::clamp(n, 0, kRates[i].most); }
            else if (key == "carried") { s >> carried; carried = std::clamp(carried, 0, kMaxCarried); }
            else if (key == "cells" || key == "brick") {  // "brick" is from before bricks were counted exactly, when each stood for about ten
                std::string id; int64_t n = 0; s >> id >> n; int m = findMaterial(id); if (m < 0) continue;
                cells[(size_t)m] = std::clamp<int64_t>(n, 0, int64_t(kMaxBricks) * kBrick / (key == "brick" ? 10 * kBrick : 1)) * (key == "brick" ? 10 * kBrick : 1); known[(size_t)m] = 1;
            } else if (key == "bricks") {  // from the first version, which had eight kinds of its own
                for (const char* id : {"wood", "stone", "iron", "gold", "crystal", "obsidian", "leaf", "clay"}) { int n, m = findMaterial(id); if (s >> n && n > 0 && m >= 0) { cells[(size_t)m] = int64_t(std::min(n, 9999)) * 10 * kBrick; known[(size_t)m] = 1; } }
            }
            else if (key == "waiting") {
                Owned o; std::string mat; if (!(s >> o.def >> mat >> o.durability >> o.stand)) continue;
                o.material = findMaterial(mat); bool taken = !standOf(o.stand) || indexOf(o.stand) >= 0; for (auto& w : waiting) taken = taken || w.stand == o.stand; if (o.material >= 0 && !taken && def(o.def) && fits(*def(o.def))) waiting.push_back(o);
            }
            else if (key == "item") {
                Owned o; std::string mat; s >> o.def >> mat >> o.durability;
                int m = findMaterial(mat);
                const ItemDef* d = def(o.def);
                if (!s || m < 0 || !d) { remap.push_back(-1); continue; }
                if (version < 2 && kit && m == 0 && o.def == starterWeapon(defs)) { kit = false; remap.push_back(-1); dirty = true; continue; }  // earlier versions gave everyone a set of wooden gear
                if (!(s >> o.stand)) o.stand = -1;
                if (!standOf(o.stand) || indexOf(o.stand) >= 0 || !fits(*d)) o.stand = -1;
                o.material = m; known[(size_t)m] = 1;
                o.durability = std::clamp(o.durability, 1, statsFor(*d, m).durability);
                remap.push_back((int)bag.size());
                bag.push_back(o);
            } else if (key == "equipped") {
                for (int slot = 0, e; slot < SLOT_COUNT && s >> e; slot++)
                    if (e >= 0 && e < (int)remap.size() && remap[e] >= 0 && def(bag[remap[e]].def)->slot == slot) equipped[slot] = remap[e];
            }
        }
        for (auto* l : {&bag, &waiting}) for (auto& o : *l) if (o.stand >= 0) { for (auto& s : stands) if (s.number == o.stand) s.last = ++clock; settle(o); }
        giveStands(); dirty = version < 2;
    }
};
}  // namespace sm
