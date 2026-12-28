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
inline constexpr float kToolSeconds[TOOL_COUNT] = {0.25f, 0.25f, 0.6f, 0.8f, 2.0f};  // time one use takes, before material

enum Action { PLACE, REMOVE, CLONE };

struct ItemDef {
    std::string id, name;
    int slot = HEAD;
    int power = 10;        // armor: % damage removed. weapon: % extra damage. tool: % speed. All before material.
    int durability = 60;   // hits before breaking, before material
    int price = 500;       // studs, before material
    float materialTint = 1.0f;              // 0 = keep the texture's own colors, 1 = fully material colored
    float pos[3] = {0, 0, 0}, rot[3] = {0, 0, 0}, scale = 1.0f;
    bool custom = false;
};

inline std::vector<ItemDef> builtinItems() {
    auto make = [](const char* id, const char* name, int slot, int power, int dur, int price) {
        ItemDef d; d.id = id; d.name = name; d.slot = slot; d.power = power; d.durability = dur; d.price = price;
        return d;
    };
    return {make("helmet", "Helmet", HEAD, 12, 60, 400),  make("chestplate", "Chestplate", TORSO, 20, 80, 800),
            make("leggings", "Leggings", LEGS, 14, 70, 600), make("sword", "Sword", WEAPON, 50, 80, 700),
            make("hammer", "Hammer", WEAPON, 90, 45, 900),
            make("build_tool", "Build Tool", BUILD, 100, 120, 500), make("paint_tool", "Paint Tool", PAINT, 100, 100, 400),
            make("landscape_tool", "Landscape Tool", LANDSCAPE, 100, 60, 700), make("discovery_tool", "Discovery Tool", DISCOVER, 100, 40, 600),
            make("copy_tool", "Copy Tool", COPY, 100, 12, 1200)};
}

struct Stats { int power, durability, price, bricks; };

inline Stats statsFor(const ItemDef& d, int material) {
    const Material& m = gMaterials[(size_t)material];
    int power = (int)std::lround(d.power * m.power);
    return {d.slot >= WEAPON ? std::max(power, d.slot > WEAPON ? 10 : 0) : std::min(power, 40), std::max(1, (int)std::lround(d.durability * m.durability)),
            std::max(0, (int)std::lround(d.price * m.price)), std::clamp(d.price / 40, 4, 60)};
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

inline void sanitize(ItemDef& d) {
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
      << "\nprice=" << d.price << "\nmaterial_tint=" << d.materialTint << "\nposition=" << d.pos[0] << ' ' << d.pos[1] << ' '
      << d.pos[2] << "\nrotation=" << d.rot[0] << ' ' << d.rot[1] << ' ' << d.rot[2] << "\nscale=" << d.scale << "\n";
    return o.str();
}

inline ItemDef itemFromText(const std::string& id, const std::string& text) {
    ItemDef d; d.id = id; d.name = id; d.custom = true;
    std::istringstream in(text);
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
        else if (k == "material_tint") s >> d.materialTint;
        else if (k == "position") s >> d.pos[0] >> d.pos[1] >> d.pos[2];
        else if (k == "rotation") s >> d.rot[0] >> d.rot[1] >> d.rot[2];
        else if (k == "scale") s >> d.scale;
    }
    sanitize(d);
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

struct Owned { std::string def; int material = 0; int durability = 1; };

struct Survival {
    bool enabled = false, starterGiven = false, toolsGiven = false;
    std::vector<ItemDef> defs = builtinItems();
    std::vector<Owned> bag;
    int equipped[SLOT_COUNT] = {-1, -1, -1, -1, -1, -1, -1, -1, -1};
    std::vector<int> bricks = std::vector<int>(gMaterials.size());   // per material
    std::vector<char> known = std::vector<char>(gMaterials.size());  // materials collected at least once: gear can be made of them
    int carried = 0;  // carried: props and creatures picked up with the Discovery Tool
    static constexpr int kMaxCarried = 12, kMaxBricks = 9999, kCopyBricks = 20, kLandBricks = 3;
    int charged = 0;  // bricks the last tool use cost
    std::vector<std::string> messages;  // drained by the overlay
    bool dirty = false;
    double takenCarry = 0, dealtCarry = 0, studCarry = 0;
    int mendClock = 0;

    const ItemDef* def(const std::string& id) const {
        for (auto& d : defs) if (d.id == id) return &d;
        return nullptr;
    }
    std::string label(const Owned& o) const {
        const ItemDef* d = def(o.def);
        return gMaterials[(size_t)o.material].name + " " + (d ? d->name : o.def);
    }
    void add(const ItemDef& d, int material) { bag.push_back({d.id, material, statsFor(d, material).durability}); dirty = true; }

    void setEnabled(bool on) {
        enabled = on; dirty = true;
        if (on && !starterGiven) {
            starterGiven = true;
            for (const char* id : {"helmet", "chestplate", "leggings", "sword"}) {
                add(*def(id), 0);
                equip((int)bag.size() - 1);
            }
            messages.push_back("Survival Mode: you got a Wood starter set");
        }
        if (on && !toolsGiven) {
            toolsGiven = true;
            for (const char* id : {"build_tool", "paint_tool", "landscape_tool", "discovery_tool", "copy_tool"}) {
                add(*def(id), 0);
                equip((int)bag.size() - 1);
            }
            for (auto& start : {std::pair<const char*, int>{"VariedColWood", 40}, {"Stone", 40}, {"Grass", 20}, {"Sand", 20}})
                if (int i = findMaterial(start.first); i >= 0) { bricks[(size_t)i] += start.second; known[(size_t)i] = 1; }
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
        dirty = true;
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
        double extra = gain * materialSum(STUDS, GEAR_SLOTS) / 100.0 + studCarry;
        int64_t whole = (int64_t)std::floor(extra + 1e-9);
        studCarry = extra - whole;
        return newStuds + whole;
    }
    void gainBricks(int kind, int n) {
        if (kind < 0 || kind >= (int)bricks.size()) return;
        bricks[(size_t)kind] = std::clamp(bricks[(size_t)kind] + n, 0, kMaxBricks); dirty = true;
        if (n > 0) discover(kind);
    }
    void discover(int kind) {
        if (known[(size_t)kind]) return;
        known[(size_t)kind] = 1; dirty = true;
        messages.push_back("New material: " + gMaterials[(size_t)kind].name + ". You can make gear from it now (F8)");
    }
    // Something made of this material was broken. Returns how many bricks came out.
    int collect(int kind, int n, int roll100, int slot = -1) {
        if (!enabled || kind < 0) return 0;
        int lucky = materialSum(GATHER, GEAR_SLOTS) + (slot >= BUILD && equipped[slot] >= 0 ? madeOf(equipped[slot]).has(GATHER) : 0);
        if ((roll100 * 37 + 11) % 100 < lucky) n++;
        gainBricks(kind, n); return n;
    }
    // Hitting the ground or a wall knocks bricks off it, more often with a weapon than with bare hands, and wears the weapon.
    bool chip(int kind, int roll100, int gear) {
        if (!enabled || kind < 0) return false;
        bool armed = equipped[WEAPON] >= 0; if (roll100 >= (armed ? 40 : 15)) return false;
        collect(kind, 1, roll100); if (armed) wear(WEAPON, 1);
        if (gear % 100 == 0) findGear(kind, gear / 100);
        return true;
    }
    // Studs fall out of things that break, and bricks of what they were made of come along.
    void findBricks(int64_t gain, int kind, int roll100, int gear) {
        if (!enabled || kind < 0 || gain < 10 || gain > 10000) return;
        collect(kind, gain >= 10000 ? 10 : gain >= 1000 ? 5 : gain >= 100 ? 3 : 1, roll100);
        if (gain >= 1000 && roll100 < (gain >= 10000 ? 60 : 20)) findGear(kind, gear);
    }
    void enemyDefeated(int kind, int roll100, int gear) { if (enabled && kind >= 0 && roll100 < 12) findGear(kind, gear); }
    // Finished gear made from the local material, somewhat used.
    void findGear(int kind, int pick) {
        if (!enabled || kind < 0 || bag.size() >= 300 || defs.empty()) return;
        const ItemDef& d = defs[(size_t)pick % defs.size()]; add(d, kind);
        Owned& o = bag.back(); o.durability = std::max(1, o.durability * (40 + pick / 7 % 61) / 100);
        messages.push_back("You found a " + label(o) + "!"); discover(kind);
    }

    // A tool is about to be used. Returns false, with the reason, if it can't be; otherwise charges for it.
    // kind is the material the tool is aimed at or building with, or -1 if that isn't known.
    bool useTool(int slot, Action action, int kind, int roll100, std::string& why) {
        if (!enabled) return true;
        int i = equipped[slot];
        if (i < 0) { why = std::string("You need a ") + kSlotNames[slot] + " (F8, Workshop)"; return false; }
        const Material& m = madeOf(i);
        int cost = 0;
        if (action == PLACE && kind >= 0) cost = slot == BUILD || slot == PAINT ? 1 : slot == LANDSCAPE ? kLandBricks : slot == COPY ? kCopyBricks : 0;
        bool free = roll100 < m.has(STUDS);  // rich materials sometimes build for free
        if (cost && bricks[(size_t)kind] < cost) { why = "Not enough " + gMaterials[(size_t)kind].name + " bricks" + (cost > 1 ? " (" + std::to_string(cost) + " needed)" : ""); return false; }
        if (slot == DISCOVER) {
            if (action == CLONE) { why = "Pick things up instead of copying them"; return false; }
            if (action == PLACE && carried < 1) { why = "You aren't carrying anything to place"; return false; }
            if (action == REMOVE && carried >= kMaxCarried) { why = "Your hands are full"; return false; }
            carried += action == PLACE ? -1 : 1;
        }
        if (cost && !free) bricks[(size_t)kind] -= cost;
        charged = free ? 0 : cost;
        if ((slot == BUILD || slot == LANDSCAPE) && action == REMOVE && kind >= 0) collect(kind, slot == BUILD ? 1 : kLandBricks, roll100, slot);
        dirty = true;
        if (roll100 >= 100 - m.has(BLOCK) - m.has(CRIT)) return true;  // some materials don't always wear
        wear(slot, 1);
        return true;
    }
    // The game used a different material than was charged for: put that right.
    void correct(int from, int to, int n) {
        if (!enabled || n <= 0 || to < 0 || from == to) return;
        if (from >= 0) gainBricks(from, n);
        if (bricks[(size_t)to] < n) messages.push_back("Out of " + gMaterials[(size_t)to].name + " bricks");
        gainBricks(to, -n);
    }
    double toolDelay(int slot) const {
        int i = equipped[slot];
        return i < 0 ? 0 : kToolSeconds[slot - BUILD] * 100.0 / statsFor(*def(bag[i].def), bag[i].material).power;
    }
    bool craft(const ItemDef& d, int material) {
        int n = statsFor(d, material).bricks;
        if (!known[(size_t)material] || bricks[(size_t)material] < n) return false;
        bricks[(size_t)material] -= n; add(d, material); return true;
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
        o << "enabled " << enabled << "\nstarter " << starterGiven << "\ntools " << toolsGiven << "\ncarried " << carried << "\n";
        for (size_t i = 0; i < bricks.size(); i++) if (known[i] || bricks[i]) o << "brick " << gMaterials[i].id << ' ' << bricks[i] << "\n";
        for (auto& b : bag) o << "item " << b.def << ' ' << gMaterials[(size_t)b.material].id << ' ' << b.durability << "\n";
        o << "equipped";
        for (int e : equipped) o << ' ' << e;
        o << "\n";
        return o.str();
    }
    // Items whose definition was deleted in Forge are dropped here, and equipped indexes are re-mapped.
    void fromText(const std::string& text) {
        std::istringstream in(text);
        std::vector<int> remap;
        bag.clear(); bricks.assign(gMaterials.size(), 0); known.assign(gMaterials.size(), 0);
        for (int& e : equipped) e = -1;
        for (std::string line; std::getline(in, line);) {
            std::istringstream s(line);
            std::string key; s >> key;
            if (key == "enabled") s >> enabled;
            else if (key == "starter") s >> starterGiven;
            else if (key == "tools") s >> toolsGiven;
            else if (key == "carried") { s >> carried; carried = std::clamp(carried, 0, kMaxCarried); }
            else if (key == "brick") {
                std::string id; int n = 0; s >> id >> n; int m = findMaterial(id);
                if (m >= 0) { bricks[(size_t)m] = std::clamp(n, 0, kMaxBricks); known[(size_t)m] = 1; }
            } else if (key == "bricks") {  // from the first version, which had eight kinds of its own
                for (const char* id : {"wood", "stone", "iron", "gold", "crystal", "obsidian", "leaf", "clay"}) { int n, m = findMaterial(id); if (s >> n && n > 0 && m >= 0) { bricks[(size_t)m] = std::min(n, kMaxBricks); known[(size_t)m] = 1; } }
            }
            else if (key == "item") {
                Owned o; std::string mat; s >> o.def >> mat >> o.durability;
                int m = findMaterial(mat);
                const ItemDef* d = def(o.def);
                if (!s || m < 0 || !d) { remap.push_back(-1); continue; }
                o.material = m; known[(size_t)m] = 1;
                o.durability = std::clamp(o.durability, 1, statsFor(*d, m).durability);
                remap.push_back((int)bag.size());
                bag.push_back(o);
            } else if (key == "equipped") {
                for (int slot = 0, e; slot < SLOT_COUNT && s >> e; slot++)
                    if (e >= 0 && e < (int)remap.size() && remap[e] >= 0 && def(bag[remap[e]].def)->slot == slot) equipped[slot] = remap[e];
            }
        }
        dirty = false;
    }
};
}  // namespace sm
