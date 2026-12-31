// What armor can do for whoever wears it, what has to be done before one of the player's own characters unlocks, what characters may
// come with, and what can be eaten. Part of rules.h.
#pragma once

namespace sm {
// --- Passive abilities of armor ---------------------------------------------------------------------------------------------------
enum Perk { SWIFT, LEAP, DOUBLE_JUMP, WATER, LAVA, REGROW, REVIVE, SECOND_WIND, GUARD, MIGHT, LUCK, HARVEST, FORTUNE, MAGNET, SELF_REPAIR, KEPT, FEAST, PERK_COUNT };
struct PerkInfo { const char *id, *name, *what; int least, usual, most; bool fewer = false; };  // what: %d is the strength. most 0: there is no strength. fewer: a smaller number is better
inline constexpr PerkInfo kPerks[PERK_COUNT] = {
    {"swift", "Speed", "Moves %d%% faster", 5, 20, 100},
    {"leap", "High jump", "Jumps with %d%% more force", 5, 25, 100},
    {"double_jump", "Double jump", "Jumps a second time in the air", 0, 0, 0},
    {"water", "Walk on water", "Doesn't sink in water", 0, 0, 0},
    {"lava", "Lava proof", "Lava does no damage", 0, 0, 0},
    {"regrow", "Regeneration", "Gets a bit of health back every %d seconds", 2, 12, 300, true},
    {"revive", "Life steal", "%d%% chance to get a bit of health back when an enemy is defeated", 1, 30, 100},
    {"second_wind", "Second wind", "Survives a deadly hit once every %d seconds", 30, 300, 3600, true},
    {"guard", "Guard", "%d%% more chance to block a hit completely", 1, 10, 75},
    {"might", "Strength", "%d%% more damage with weapons", 5, 15, 200},
    {"luck", "Luck", "Finds gear %d%% more often", 10, 50, 300},
    {"harvest", "Harvest", "%d%% more bricks from terrain", 5, 25, 200},
    {"fortune", "Fortune", "%d%% more from studs", 5, 25, 300},
    {"magnet", "Magnet", "Picks bricks up from %d%% further away", 50, 150, 500},
    {"self_repair", "Self-repair", "Mends one point of its own durability every %d seconds", 1, 20, 600, true},
    {"kept", "Bound to you", "Never drops when you are defeated", 0, 0, 0},
    {"feast", "Good appetite", "Food gives %d%% more health", 10, 50, 300},
};
inline int perkById(const std::string& id) { for (int i = 0; i < PERK_COUNT; i++) if (id == kPerks[i].id) return i; return -1; }
inline int perkStrength(int perk, int n) { const PerkInfo& p = kPerks[perk]; return p.most ? std::clamp(n ? n : p.usual, p.least, p.most) : 1; }
inline std::string perkText(int perk, int n) { char b[160]; snprintf(b, sizeof b, kPerks[perk].what, perkStrength(perk, n)); return b; }
typedef std::map<int, int> Perks;  // perk -> strength
inline std::string perksToText(const Perks& all) { std::string o; for (auto& p : all) o += std::string("ability=") + kPerks[p.first].id + (kPerks[p.first].most ? " " + std::to_string(p.second) : "") + "\n"; return o; }
inline bool perkLine(Perks& all, const std::string& k, const std::string& v) {
    if (k != "ability") return false;
    std::istringstream s(v); std::string id; int n = 0; if (s >> id) { s >> n; if (const int p = perkById(id); p >= 0) all[p] = perkStrength(p, n); } return true;
}

// --- What unlocks a character -----------------------------------------------------------------------------------------------------
struct Unlock {
    enum Kind { FIND, STUDS, DEFEAT, ENEMIES, GEAR, BRICKS, FRIEND, FOOD, SURVIVE, KINDS };
    int kind = FIND, count = 1; std::string what, material;  // what: the item or the other character. material: of the item or the bricks, empty for any
    bool find = true;                                        // the character has to be found with the Discovery Tool as well
    bool own() const { return kind > STUDS; }                // the mod looks after it. The rest is what the game does anyway
};
struct UnlockInfo { const char *id, *name; int usual, most; };
inline constexpr UnlockInfo kUnlocks[Unlock::KINDS] = {
    {"find", "Find them with the Discovery Tool", 1, 1}, {"studs", "Find them, then buy them with studs", 1000, 10000000}, {"defeat", "Defeat them", 3, 100000}, {"enemies", "Defeat enemies of any kind", 25, 100000}, {"gear", "Get hold of an item", 1, 1},
    {"bricks", "Collect bricks", 500, 1000000}, {"friend", "Unlock another character of yours", 1, 1}, {"food", "Eat food", 10, 100000}, {"survive", "Survive without being defeated", 20, 100000}};
inline void sanitize(Unlock& u) { u.kind = std::clamp(u.kind, 0, int(Unlock::KINDS) - 1); u.count = std::clamp(u.count, 1, kUnlocks[u.kind].most); }
inline std::string unlockToText(const Unlock& u) {
    if (u.kind == Unlock::FIND) return "";
    std::string o = std::string("unlock=") + kUnlocks[u.kind].id + " " + std::to_string(u.count) + "\n"; if (!u.what.empty()) o += "unlock_what=" + u.what + "\n"; if (!u.material.empty()) o += "unlock_material=" + u.material + "\n"; if (u.own() && !u.find) o += "unlock_find=0\n"; return o;
}
inline bool unlockLine(Unlock& u, const std::string& k, const std::string& v) {
    if (k.compare(0, 6, "unlock")) return false;
    if (k == "unlock") { std::istringstream s(v); std::string id; s >> id >> u.count; for (int i = 0; i < Unlock::KINDS; i++) if (id == kUnlocks[i].id) u.kind = i; } else if (k == "unlock_what") u.what = v; else if (k == "unlock_material") u.material = v; else if (k == "unlock_find") u.find = v != "0";
    sanitize(u); return true;
}
// unlocks.txt: "<character>|<kind>|<count>|<what>|<material>|<find>|<name>"
struct Locked { Unlock how; std::string name; };
inline std::string unlocksToText(const std::map<std::string, Locked>& all) {
    std::string o; for (auto& x : all) { const Unlock& u = x.second.how; std::string n = x.second.name; for (char& c : n) if (c == '|' || uint8_t(c) < 32) c = ' '; o += x.first + "|" + kUnlocks[u.kind].id + "|" + std::to_string(u.count) + "|" + u.what + "|" + u.material + "|" + (u.find ? "1" : "0") + "|" + n + "\n"; } return o;
}
inline std::map<std::string, Locked> unlocksFromText(const std::string& text) {
    std::map<std::string, Locked> all; std::istringstream in(text);
    for (std::string l; std::getline(in, l);) {
        if (!l.empty() && l.back() == '\r') l.pop_back();
        std::vector<std::string> f(1); for (char c : l) if (c == '|') f.emplace_back(); else f.back() += c; if (f.size() != 7 || f[0].empty()) continue;
        Locked x; x.name = f[6]; unlockLine(x.how, "unlock", f[1] + " " + f[2]); x.how.what = f[3]; x.how.material = f[4]; x.how.find = f[5] != "0"; all[f[0]] = x;
    }
    return all;
}

// --- What characters may come with ------------------------------------------------------------------------------------------------
// Each time one appears, each kind of gear has this chance to be one of a list, in a material from around there. Otherwise it stays as it always is.
inline constexpr int kChance = 25, kKinds = 4;  // helmet, chestplate, leggings, weapon, in the order of the slots
// wears and usual: what they have otherwise, and its material. Empty for nothing, or for something that isn't gear.
struct Chances { std::vector<std::string> items[kKinds]; std::string wears[kKinds], usual[kKinds]; bool any() const { for (auto& i : items) if (!i.empty()) return true; return false; } bool gear() const { for (auto& i : wears) if (!i.empty()) return true; return false; } };
inline const char* const kChanceIds[kKinds] = {"head", "torso", "legs", "weapon"};
// chances.txt: "<character> <kind> <item> <item> ...", "<character> <kind>_wears <item>" and "<character> <kind>_usual <material>".
inline std::string chancesToText(const std::map<std::string, Chances>& all) {
    std::string o; for (auto& c : all) for (size_t k = 0; k < kKinds; k++) { if (!c.second.items[k].empty()) { o += c.first + " " + kChanceIds[k]; for (auto& i : c.second.items[k]) o += " " + i; o += "\n"; } if (!c.second.wears[k].empty()) o += c.first + " " + kChanceIds[k] + "_wears " + c.second.wears[k] + "\n"; if ((!c.second.items[k].empty() || !c.second.wears[k].empty()) && !c.second.usual[k].empty()) o += c.first + " " + kChanceIds[k] + "_usual " + c.second.usual[k] + "\n"; } return o;
}
inline std::map<std::string, Chances> chancesFromText(const std::string& text) {
    std::map<std::string, Chances> all; std::istringstream in(text);
    for (std::string l; std::getline(in, l);) { std::istringstream s(l); std::string who, kind, x; if (!(s >> who >> kind)) continue; for (size_t k = 0; k < kKinds; k++) if (kind == kChanceIds[k]) { while (s >> x) all[who].items[k].push_back(x); } else if (kind == std::string(kChanceIds[k]) + "_usual" && s >> x) all[who].usual[k] = x; else if (kind == std::string(kChanceIds[k]) + "_wears" && s >> x) all[who].wears[k] = x; }
    return all;
}

// --- Food -------------------------------------------------------------------------------------------------------------------------
// How much of the player's health something of the game gives back when it is eaten, in percent, going by its name. 0: that isn't food.
// strict: every word has to be one that food has in its name. "Orange Juice" is food, but an orange torch, a dragon's egg and a candy lance aren't.
inline int foodValue(const std::string& name, bool strict = true) {
    std::vector<std::string> words(1); for (size_t i = 0; i < name.size(); i++) { const char c = name[i]; const bool big = c >= 'A' && c <= 'Z'; if (big && i && name[i - 1] >= 'a' && name[i - 1] <= 'z') words.emplace_back(); if (big || (c >= 'a' && c <= 'z')) words.back() += big ? char(c + 32) : c; else if (!words.back().empty()) words.emplace_back(); }
    static const std::map<std::string, int> kFood = {
        {"apple", 25}, {"banana", 25}, {"berry", 25}, {"berries", 25}, {"blueberry", 25}, {"strawberry", 25}, {"cherry", 25}, {"cherries", 25}, {"grape", 25}, {"grapes", 25}, {"orange", 25}, {"lemon", 25}, {"pear", 25}, {"peach", 25}, {"coconut", 25}, {"pineapple", 35}, {"watermelon", 50}, {"melon", 50}, {"fruit", 25},
        {"carrot", 25}, {"corn", 25}, {"corncob", 25}, {"sweetcorn", 25}, {"tomato", 25}, {"potato", 25}, {"turnip", 25}, {"radish", 25}, {"beetroot", 25}, {"cabbage", 25}, {"lettuce", 25}, {"onion", 25}, {"vegetable", 25}, {"mushroom", 25},
        {"bread", 35}, {"loaf", 35}, {"baguette", 35}, {"croissant", 35}, {"bagel", 35}, {"pretzel", 25}, {"toast", 25}, {"muffin", 25}, {"cupcake", 25}, {"cookie", 25}, {"biscuit", 25}, {"donut", 25}, {"doughnut", 25}, {"candy", 15}, {"lollipop", 15}, {"lolly", 15}, {"chocolate", 25}, {"icecream", 25}, {"popsicle", 15}, {"popcorn", 25}, {"egg", 25}, {"cheese", 25}, {"honey", 25},
        {"cake", 60}, {"pie", 60}, {"pizza", 60}, {"burger", 60}, {"hamburger", 60}, {"hotdog", 50}, {"sandwich", 50}, {"taco", 50}, {"burrito", 50}, {"sushi", 50}, {"noodles", 50}, {"soup", 50}, {"stew", 60}, {"steak", 60}, {"meat", 60}, {"meatball", 50}, {"ham", 60}, {"bacon", 35}, {"sausage", 35}, {"ribs", 60}, {"drumstick", 50}, {"turkeyleg", 60}, {"chickenleg", 50}, {"meatleg", 60}, {"chickendrumstick", 50}, {"roast", 60}, {"kebab", 50}, {"fries", 25}, {"lunch", 50}, {"meal", 60}, {"milk", 25}, {"milkshake", 35}};
    // Things that are named after food, or that food is made with.
    static const std::set<std::string> kNot = {"sword", "axe", "gun", "launcher", "bazooka", "zooka", "cannon", "cutter", "slicer", "knife", "hat", "costume", "tree", "plant", "bush", "crate", "box", "basket", "stand", "stall", "cart", "van", "truck", "car", "shop", "sign", "man", "suit", "trap", "bomb", "grenade", "seed", "seeds", "monster", "house", "table", "tray", "plate", "rod", "wand", "staff", "hammer", "club", "bow", "shield", "bone", "costumes", "machine", "maker", "gold", "golden", "grapple", "grappling", "blaster", "pistol", "rifle", "balloon"};
    static const std::set<std::string> kPlain = {"the", "and", "with", "red", "green", "blue", "yellow", "white", "black", "pink", "purple", "brown", "dark", "light", "rainbow", "big", "small", "large", "half", "whole", "mini", "tiny", "giant", "slice", "piece", "bite", "chunk", "stick", "bar", "bowl", "cup", "mug", "jar", "bottle", "glass", "can", "pack", "cone", "scoop", "bunch", "cob", "leg", "wing", "drumstick", "chicken", "turkey", "beef", "pork", "lamb", "fish", "raw", "cooked", "fried", "boiled", "grilled", "roasted", "baked", "toasted", "hot", "iced", "ice", "cold", "frozen", "fresh", "ripe", "rotten", "sweet", "salty", "sour", "vanilla", "ginger", "cream", "creams", "sugar", "sauce", "juice", "jam", "butter", "peanut", "pumpkin", "caramel", "toffee", "mint", "food", "item", "snack", "breakfast", "dinner", "cane", "floss", "crumble", "tart", "dog", "shake", "bun", "french", "swiss", "birthday", "wedding", "christmas", "easter", "frosted", "glazed", "sprinkles", "sundae", "topping"};
    auto plain = [&](const std::string& t) { return t.size() < 3 || kPlain.count(t) || kFood.count(t) || (t.back() == 's' && (kPlain.count(t.substr(0, t.size() - 1)) || kFood.count(t.substr(0, t.size() - 1)))); };
    int best = 0; for (size_t i = 0; i < words.size(); i++) {
        std::string w = words[i]; if (kNot.count(w)) return 0;
        if (strict && !plain(w) && !(i + 1 < words.size() && kFood.count(w + words[i + 1])) && !(i && kFood.count(words[i - 1] + w))) { bool two = false; for (size_t k = 3; k + 2 < w.size(); k++) two = two || (plain(w.substr(0, k)) && plain(w.substr(k))); if (!two) return 0; }
        for (const std::string& t : {w, i + 1 < words.size() ? w + words[i + 1] : w, w.size() > 3 && w.back() == 's' ? w.substr(0, w.size() - 1) : w}) if (auto it = kFood.find(t); it != kFood.end()) best = std::max(best, it->second);
        // Names that are written as one word, like "meatball" or "applepie".
        if (w.size() > 6) for (auto& f : kFood) if (f.first.size() > 4 && (!w.compare(0, f.first.size(), f.first) || (w.size() > f.first.size() && !w.compare(w.size() - f.first.size(), f.first.size(), f.first)))) { bool other = false; for (auto& n : kNot) other = other || (n.size() > 2 && w.size() > n.size() && !w.compare(w.size() - n.size(), n.size(), n)); if (!other) best = std::max(best, f.second); }
    }
    return best;
}
// foods.txt: "<item> <percent>"
inline std::map<std::string, int> foodsFromText(const std::string& text) { std::map<std::string, int> all; std::istringstream in(text); for (std::string l; std::getline(in, l);) { while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back(); const size_t at = l.rfind(' '); if (at == l.npos || !at) continue; const int n = atoi(l.c_str() + at); if (n > 0) all[l.substr(0, at)] = std::min(n, 100); } return all; }
}  // namespace sm
