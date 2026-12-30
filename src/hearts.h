// Special hearts. The game shows them above some characters in place of the usual red ones, and only some things hurt whoever has them.
#pragma once

namespace hearts {
enum Kind { USUAL, RED, SILVER, GOLD, BLUE, KINDS };
inline const char* const kIds[] = {"usual", "red", "silver", "gold", "blue"};
inline const char* const kTitles[] = {"As usual", "Red, with rules", "Silver", "Gold", "Blue crystal"};
inline constexpr int kInGame[] = {0, 0, 3, 4, 5};                                       // the game's own number of the look
struct Look { const char *full, *half, *empty; };
inline constexpr Look kLooks[] = {{"", "", ""}, {"HEART_FULL_NXG", "HEART_HALF_NXG", "HEART_TRANS_NXG"}, {"HEART_SILVER_NXG", "HEART_SILVER_TRANSHALF_NXG", "HEART_SILVER_TRANS_NXG"}, {"HEART_GOLD_FULL", "HEART_GOLD_TRANSHALF", "HEART_GOLD_TRANS"}, {"HEART_BLUE", "HEART_BLUE_HALF", "HEART_BLUE_TRANS"}};
inline int byId(const std::string& s) { for (int i = 0; i < KINDS; i++) if (s == kIds[i]) return i; return USUAL; }
inline constexpr int kMostDamage = 100;

// What the game's own creatures with such hearts are hurt by, as far as its files say.
struct Game {
    std::set<std::string> items[KINDS]; std::set<std::string> bolts;                     // bolts: what explosions and shots are called, as the game writes it
    struct One { int kind = USUAL; std::set<std::string> exact, part, bolts, uses; };
    std::map<std::string, One> abilities;

    void read(const std::string& text) {
        One* now = nullptr;
        for (auto& raw : content::lines(text)) {
            const std::string l = content::noComment(raw), u = content::upper(l); const auto w = content::words(l); if (w.empty()) continue; const std::string k = content::upper(w[0]);
            if (k == "ABILITY_START" && w.size() > 1) { now = &abilities[content::upper(w[1])]; continue; } if (k == "ABILITY_END") now = nullptr; if (!now) continue;
            if ((k == "SUBABILITY" || k == "ABILITY") && w.size() > 1) now->uses.insert(content::upper(w[1]));
            else if (k == "FULLHEARTTEXTURE") now->kind = u.find("SILVER") != u.npos ? SILVER : u.find("GOLD") != u.npos ? GOLD : u.find("BLUE") != u.npos ? BLUE : RED;
            else if ((k == "ADDITEM" || k == "ADDITEMRANGE" || k == "ADDBOLT") && w.size() > 1) {
                bool hurts = true; for (size_t i = 2; i + 1 < w.size(); i++) if (content::upper(w[i]) == "DAMAGECAUSED") hurts = atoi(w[i + 1].c_str()) != 0; if (!hurts || content::upper(w[1]) == "NONE") continue;
                if (k == "ADDBOLT") { const size_t cut = u.find("DAMAGECAUSED"); std::string s = content::trim(l.substr(0, cut)); while (!s.empty() && (s.back() == ',' || isspace(uint8_t(s.back())))) s.pop_back(); now->bolts.insert(s); } else (k == "ADDITEM" ? now->exact : now->part).insert(w[1]);
            }
        }
    }
    void gather(const std::string& name, One& into, int deep = 0) const {
        auto a = abilities.find(content::upper(name)); if (a == abilities.end() || deep > 6) return; const One& o = a->second; if (o.kind) into.kind = o.kind;
        into.exact.insert(o.exact.begin(), o.exact.end()); into.part.insert(o.part.begin(), o.part.end()); for (auto& u : o.uses) gather(u, into, deep + 1);
    }
    // sets: the abilities of each character of the game.
    void finish(const std::vector<std::vector<std::string>>& sets, const content::GameItems& all) {
        auto learn = [&](const std::vector<std::string>& s) {
            One o; for (auto& a : s) gather(a, o); if (o.kind < SILVER || (o.exact.empty() && o.part.empty())) return;
            for (auto& i : all.all) { bool in = false; for (auto& x : o.exact) in = in || content::same(x, i.id); for (auto& x : o.part) in = in || content::upper(i.id).find(content::upper(x)) != std::string::npos; if (in) items[o.kind].insert(i.id); }
        };
        for (auto& a : abilities) { learn({a.first}); bolts.insert(a.second.bolts.begin(), a.second.bolts.end()); } for (auto& s : sets) learn(s);
    }
};

// What hurts someone, in the lines of the app's own file: "game:<item>", "item:<own weapon>", "made:<material>", "explosions" and "hands".
inline std::vector<std::string> usual(int kind, const Game& g, const content::GameItems& all) {
    std::vector<std::string> v; if (kind < SILVER || kind >= KINDS) return v; const std::string word = kind == SILVER ? "silver" : kind == GOLD ? "gold" : "crystal";
    for (auto& i : all.all) if (g.items[kind].count(i.id) || (i.gear() && !sm::gamesTool(i.id) && i.id.compare(0, 12, "FirstPerson_") && (content::upper(i.id).find(content::upper(word)) != std::string::npos || content::upper(i.label).find(content::upper(word)) != std::string::npos))) v.push_back("game:" + i.id);
    for (auto& m : sm::gMaterials) if (sm::metalWord(m) == word) v.push_back("made:" + m.id);
    if (kind == GOLD) v.push_back("explosions"); return v;
}
// The lines for the game. missing: how many of the things no longer exist.
inline std::string rules(const std::vector<std::string>& hurts, int damage, const Game& g, const content::GameItems& all, const std::function<bool(const std::string&)>& own, int& missing) {
    std::set<std::string> names, bolts; missing = 0; const std::string much = std::to_string(std::clamp(damage, 1, kMostDamage));
    for (auto& h : hurts) {
        const size_t c = h.find(':'); const std::string k = h.substr(0, c), v = c == h.npos ? "" : h.substr(c + 1);
        if (k == "hands") names.insert("None"); else if (k == "explosions") { bolts = g.bolts; for (auto& i : all.all) if (i.blast > 0) names.insert(i.id); }
        else if (k == "game" && all.find(v)) names.insert(all.find(v)->id); else if (k == "item" && own(v)) names.insert(sm::kCountsItem + v); else if (k == "made" && sm::findMaterial(v) >= 0) names.insert(sm::kCountsMade + sm::gMaterials[size_t(sm::findMaterial(v))].id); else missing++;
    }
    std::string t; for (auto& n : names) t += "\t\tAddItem = \"" + n + "\", DamageCaused = " + much + "\r\n"; for (auto& b : bolts) t += "\t\t" + b + ", DamageCaused = " + much + "\r\n"; return t;
}
}  // namespace hearts
