// Everything that becomes native game content: reads the player's own game files, and builds the PATCHn.DAT that adds
// characters, parts, armor models and rule changes. The original files are never changed.
#pragma once
#include <array>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include "biome.h"
#include "capes.h"
#include "cd.h"
#include "dat.h"
#include "gsc.h"
#include "limbs.h"
#include "models.h"
#include "rules.h"
#include "tex.h"

namespace content {
namespace fs = std::filesystem;
typedef std::vector<uint8_t> Bytes;
struct Problem : std::runtime_error { using std::runtime_error::runtime_error; };

inline std::string upper(std::string s) { for (char& c : s) c = c >= 'a' && c <= 'z' ? char(c - 32) : c; return s; }
inline bool same(const std::string& a, const std::string& b) { return upper(a) == upper(b); }
inline std::string stem(const std::string& p) { size_t a = p.find_last_of("\\/"), b = p.rfind('.'); a = a == p.npos ? 0 : a + 1; return p.substr(a, b == p.npos || b < a ? b : b - a); }
inline std::string folder(const std::string& p) { size_t a = p.find_last_of("\\/"); return a == p.npos ? "" : p.substr(0, a + 1); }
inline bool ends(const std::string& s, const std::string& e) { return s.size() >= e.size() && !s.compare(s.size() - e.size(), e.size(), e); }
inline std::string text(const Bytes& b) { return std::string(b.begin(), b.end()); }
inline Bytes bytes(const std::string& s) { return Bytes(s.begin(), s.end()); }
inline std::string trim(const std::string& s) { size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n"); return a == s.npos ? "" : s.substr(a, b - a + 1); }
inline std::string noComment(std::string l) { for (const char* c : {"//", ";"}) { size_t q = 0; bool in = false; for (; q < l.size(); q++) { if (l[q] == '"') in = !in; if (!in && !l.compare(q, strlen(c), c)) break; } l.resize(std::min(q, l.size())); } return trim(l); }
inline std::vector<std::string> lines(const std::string& t) { std::vector<std::string> o; std::istringstream in(t); for (std::string l; std::getline(in, l);) { if (!l.empty() && l.back() == '\r') l.pop_back(); o.push_back(l); } return o; }
inline std::string inQuotes(const std::string& l, size_t from = 0) { size_t a = l.find('"', from), b = a == l.npos ? a : l.find('"', a + 1); return b == l.npos ? "" : l.substr(a + 1, b - a - 1); }

// --- The player's files -------------------------------------------------------------------------------------------------
class Files {
    struct Source { std::unique_ptr<dat::Archive> dat; std::string name; };
    std::vector<Source> src_; fs::path dir_;
public:
    std::set<std::string> names; std::vector<std::string> skipped, packages; int archives = 0;  // packages: where the extra content of each DLC is, as "ADDITIONALCONTENT\\<name>\\"
    static constexpr const char* kTag = "LWSM";
    static constexpr const char* kTitle = " Survival Forge 8";  // a new number when older files have to be made again
    static bool isOurs(const fs::path& p) { std::ifstream f(p, std::ios::binary); char b[12] = {}; f.read(b, 12); return f && !memcmp(b + 8, kTag, 4); }
    static bool outdated(const fs::path& dir) {  // files of ours made by an earlier version
        for (auto& p : patches(dir)) if (isOurs(p.second)) { std::ifstream f(p.second, std::ios::binary); char b[64] = {}; f.read(b, 63); if (std::string(b + 12) != kTitle) return true; }
        return false;
    }
    // -1: not a patch. PATCH.DAT counts as 0, PATCH0.DAT as 1, and so on.
    static int patchNumber(const std::string& n) { std::string u = upper(n); if (u.compare(0, 5, "PATCH") || !ends(u, ".DAT")) return -1; u = u.substr(5, u.size() - 9); if (u.empty()) return 0; if (u.size() > 3 || u.find_first_not_of("0123456789") != u.npos) return -1; return std::stoi(u) + 1; }
    static std::string patchName(int n) { return n ? "PATCH" + std::to_string(n - 1) + ".DAT" : "PATCH.DAT"; }
    static std::vector<std::pair<int, fs::path>> patches(const fs::path& dir) {
        std::vector<std::pair<int, fs::path>> v; std::error_code ec;
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) { int n = patchNumber(name8(it->path())); if (n >= 0) v.push_back({n, it->path()}); }
        std::sort(v.begin(), v.end()); return v;
    }
    static std::string name8(const fs::path& p) { auto u = p.filename().u8string(); return std::string(u.begin(), u.end()); }

    void open(const fs::path& dir, const std::function<void(const std::string&)>& progress = {}) {
        dir_ = dir; std::vector<std::pair<int, fs::path>> v; std::error_code ec;
        for (auto& p : patches(dir)) if (!isOurs(p.second)) v.push_back({1000 + p.first, p.second});
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
            std::string u = upper(name8(it->path())); const bool dlc = !u.compare(0, 3, "DLC"); if ((!dlc && u.compare(0, 4, "GAME")) || !ends(u, ".DAT")) continue;
            const size_t k = dlc ? 3 : 4; u = u.substr(k, u.size() - k - 4); if (u.size() > 3 || u.find_first_not_of("0123456789") != u.npos) continue;
            v.push_back({(dlc ? 500 : 0) + (u.empty() ? 0 : std::stoi(u) + 1 > 499 ? 499 : std::stoi(u) + 1), it->path()});  // the DLCs come after the game itself, patches after everything
        }
        std::sort(v.rbegin(), v.rend());  // later archives hold the newer copy of a file
        for (auto& p : v) {
            std::string n = name8(p.second); if (progress) progress(n);
            try {
#ifdef _WIN32
                src_.push_back({std::make_unique<dat::Archive>(p.second.wstring(), true), n});
#else
                src_.push_back({std::make_unique<dat::Archive>(p.second.string(), true), n});
#endif
                archives++; for (auto& s : src_.back().dat->names) names.insert(dat::norm(s)); src_.back().dat->names.clear();
            } catch (std::exception& e) { skipped.push_back(n + ": " + e.what()); }
        }
        const std::string at = "ADDITIONALCONTENT\\"; for (auto it = names.lower_bound(at); it != names.end() && !it->compare(0, at.size(), at);) { size_t e = it->find('\\', at.size()); if (e == it->npos) { ++it; continue; } packages.push_back(it->substr(0, e + 1)); it = names.lower_bound(it->substr(0, e) + "]"); }  // "]" sorts right behind "\"
    }
    // Extra content keeps its files in a folder of its own, in the same places as the game's.
    std::string real(const std::string& path) const { std::string p = dat::norm(path); if (names.count(p)) return p; for (auto& k : packages) if (names.count(k + p)) return k + p; return ""; }
    fs::path loose(const std::string& path) const { std::string p = path; for (char& c : p) if (c == '\\') c = '/'; return dir_ / p; }
    bool has(const std::string& path) const { std::error_code ec; if (fs::is_regular_file(loose(path), ec)) return true; for (auto& s : src_) if (s.dat->has(path)) return true; return !real(path).empty(); }
    Bytes read(const std::string& path) const {
        std::error_code ec; if (fs::is_regular_file(loose(path), ec)) return bytes(sm::readFile(loose(path)));  // unpacked installs
        for (auto& s : src_) if (s.dat->has(path)) { try { return s.dat->read(path); } catch (std::exception& e) { throw Problem(path + " in " + s.name + ": " + e.what()); } }
        if (std::string p = real(path); !p.empty() && p != dat::norm(path)) return read(p);
        throw Problem("The game files don't contain " + path);
    }
    std::string readText(const std::string& path) const { return text(read(path)); }
};

}  // namespace content
#include "gameitems.h"
#include "hearts.h"

namespace content {
// --- The catalog: characters, parts, weapons ------------------------------------------------------------------------------
struct Character { std::string id, dir, label; int hash = 0; std::string anims, items, voice; std::vector<std::string> abilities; bool hostile = false; };
struct Tinted { std::string path; bool tinted = false; int tint = 0; };
struct Part { int pool = 0; Tinted main; std::vector<Tinted> linked; std::string special, icon, name, key, xml; int locator = -1, layer = -1; std::vector<int> owners; size_t at = 0, end = 0;
    bool both() const { return main.path.empty() && !main.tinted; }  // bones instead of a limb: a switch in the character file, which goes for both sides
};
struct Pool { std::string name, title; std::vector<int> materials; bool body = false; };

inline std::string attr(const std::string& tag, const char* name) { std::string k = std::string(" ") + name + "=\""; size_t a = tag.find(k); if (a == tag.npos) return ""; a += k.size(); size_t b = tag.find('"', a); return b == tag.npos ? "" : tag.substr(a, b - a); }
inline Tinted tinted(const std::string& tag) { Tinted t; t.path = attr(tag, "path"); std::string v = attr(tag, "tint"); if (!v.empty()) { t.tinted = true; t.tint = int(std::strtoll(v.c_str(), nullptr, 10)); } return t; }
inline std::string pretty(std::string s) {
    for (char& c : s) if (c == '_') c = ' ';
    std::string o; for (size_t i = 0; i < s.size(); i++) { if (i && isupper(uint8_t(s[i])) && islower(uint8_t(s[i - 1]))) o += ' '; o += s[i]; }
    return trim(o);
}

struct Shade { std::string name; float rgb[3]; int uses = 0; };  // a color the game itself gives to parts

typedef std::vector<std::pair<float, float>> Seam;  // where on its picture the front of a torso meets the back
struct Catalog {
    std::vector<Pool> pools; std::vector<Part> parts; std::vector<Character> chars;
    std::map<int, int> byHash; std::map<std::string, std::string> labels, texts; GameItems items; hearts::Game hearts; std::vector<Shade> shades; std::vector<std::string> xmls, themes; Seam seam;
    std::vector<std::string> notes;
    static inline const char* const kMainXml = "CHARS\\CUSTOMISERPARTS_AUTOGENERATED\\MINIFIGCUSTOMISERPARTS_AUTOGENERATED.XML";

    int pool(const std::string& n) {
        for (size_t i = 0; i < pools.size(); i++) if (pools[i].name == n) return int(i);
        static const struct { const char *n, *t; std::vector<int> m; } known[] = {{"Head Front", "Head", {1, 2}}, {"Body Front", "Torso", {3, 4}}, {"Right Arm", "Arms", {5, 24}}, {"Right Hand", "Hands", {6, 26}}, {"Hips", "Hips", {7}}, {"Right Leg", "Legs", {8, 25}}, {"Extra 11", "Torso detail", {11}},
            {"FaceTex", "Face", {}}, {"Face", "Face (modelled)", {}}, {"Torso_Attachment", "Back", {}}, {"SkinnedSkirt", "Long skirt", {}}, {"SkinnedBeard", "Beard or neck", {}}, {"LegRight_Attachment", "Right leg extra", {}}, {"HeadAndTorso_Swap", "Hood", {}}, {"ComplexCape", "Big cape", {}}};
        Pool p{n, pretty(n), {}, false}; for (auto& k : known) if (n == k.n) { p.title = k.t; p.materials = k.m; p.body = !k.m.empty(); }
        pools.push_back(p); return int(pools.size()) - 1;
    }
    const Part* part(const std::string& key) const { for (auto& p : parts) if (p.key == key) return &p; return nullptr; }
    const Character* find(const std::string& id) const { for (auto& c : chars) if (same(c.id, id)) return &c; return nullptr; }
    // The parts a character is made of, per pool.
    std::map<std::string, std::string> outfit(const std::string& id) const { std::map<std::string, std::string> o; int h = cd::nameHash(id); for (auto& p : parts) for (int w : p.owners) if (w == h && !o.count(pools[size_t(p.pool)].name)) o[pools[size_t(p.pool)].name] = p.key; return o; }

    void load(const Files& f, const std::function<void(const std::string&)>& progress = {}) {
        if (progress) progress("names");
        loadLabels(f);
        if (progress) progress("characters");
        loadCharacters(f);
        if (progress) progress("parts");
        std::set<std::string> x; x.insert(kMainXml); for (auto& n : f.names) if (n.find("CUSTOMISERPARTS_AUTOGENERATED\\MINIFIGCUSTOMISERPARTS_AUTOGENERATED.XML") != n.npos) x.insert(n);
        if (!f.has(kMainXml)) throw Problem("The character customizer list isn't in the game files.");
        for (auto& n : x) try { loadParts(n, f.readText(n)); xmls.push_back(n); } catch (std::exception& e) { notes.push_back(e.what()); }
        loadThemes(f);
        if (progress) progress("weapons and tools");
        std::map<std::string, std::string> names = labels; names.insert(texts.begin(), texts.end()); items.load(f, names, notes); texts.clear();
        for (auto& c : chars) for (auto& l : lines(c.items)) { auto w = words(l); if (w.size() > 1 && upper(w[0]) == "DEFAULT_ITEM" && !items.find(w[1])) { GameItem i; i.id = w[1]; i.label = GameItems::nice(w[1]); i.kind = GameItems::kindOf(i); items.all.push_back(i); } }  // carried by someone, though no list has it
        loadShades(); loadHearts(f);
    }
    // Which hearts the game's own creatures have, and what hurts them.
    void loadHearts(const Files& f) {
        for (auto& n : f.names) if (ends(n, ".TXT") && (!n.compare(0, 10, "ABILITIES\\") || n.find("\\ABILITIES\\") != n.npos)) try { hearts.read(f.readText(n)); } catch (std::exception&) {}
        std::vector<std::vector<std::string>> sets; for (auto& c : chars) sets.push_back(c.abilities); hearts.finish(sets, items);
    }
    // Every color the game's own list of character parts uses, most used first.
    void loadShades() {
        std::map<int, int> uses; for (auto& p : parts) { if (p.main.tinted) uses[p.main.tint] += 1 + int(p.owners.size()); for (auto& l : p.linked) if (l.tinted) uses[l.tint]++; }
        for (auto& u : uses) { cd::Color c = cd::fromTint(u.first); shades.push_back({"", {c.r, c.g, c.b}, u.second}); }
        std::stable_sort(shades.begin(), shades.end(), [](const Shade& a, const Shade& b) { return a.uses > b.uses; });
    }
    void loadLabels(const Files& f) {
        std::vector<std::string> all; for (auto& k : f.packages) all.push_back(k + "STUFF\\TEXT\\TEXT.CSV"); all.push_back("STUFF\\TEXT\\TEXT.CSV"); all.push_back("STUFF\\TEXT\\PATCH.CSV");
        for (auto& n : all) {
            if (!f.has(n)) continue;
            std::string t = f.readText(n); size_t p = 0;
            while (p < t.size()) {
                size_t e = t.find('\n', p); if (e == t.npos) e = t.size();
                if (t[p] == '"') { std::string v[4]; size_t q = p; int k = 0; for (; k < 4; k++) { if (q >= e || t[q] != '"') break; size_t z = t.find('"', q + 1); if (z == t.npos || z > e) break; v[k] = t.substr(q + 1, z - q - 1); q = z + 2; } if (k == 4 && !v[3].empty()) (v[2] == "Char" ? labels : texts)[upper(v[0])] = v[3]; }
                p = e + 1;
            }
        }
    }
    void loadCharacters(const Files& f) {
        for (auto& n : f.names) {
            if (!ends(n, ".TXT") || n.find("CHARS\\MINIFIG\\") == n.npos) continue;
            std::string cdPath = n.substr(0, n.size() - 3) + "CD"; if (!f.has(cdPath)) continue;
            Character c; c.id = stem(n); c.dir = folder(n); c.hash = cd::nameHash(c.id); if (byHash.count(c.hash)) continue;
            std::string t; try { t = f.readText(n); } catch (std::exception& e) { notes.push_back(e.what()); continue; }
            std::string tag; bool section = false, heading = false;
            for (auto& raw : lines(t)) {
                std::string l = noComment(raw), u = upper(l);
                // The file is divided by "// Player Items" style headings between lines of dashes.
                if (l.empty()) { std::string h = trim(raw); if (!h.compare(0, 4, "//--")) { heading = !heading; continue; } if (heading && h.size() > 2) section = upper(h).find("PLAYER ITEMS") != h.npos; continue; }
                heading = false;
                if (u.compare(0, 17, "NAME_OVERRIDE_TAG") == 0) tag = upper(trim(l.substr(17)));
                else if (u.compare(0, 4, "SFX_") == 0) c.voice += l + "\r\n";
                else if (u.compare(0, 7, "ABILITY") == 0) { std::string a = inQuotes(l); if (a.compare(0, 17, "AudioReactionData") == 0) c.voice += l + "\r\n"; else if (!a.empty()) c.abilities.push_back(a); std::string ua = upper(a); if (ua.find("AGGRESSIVE") != a.npos || ua.find("HOSTILE") != a.npos || ua.find("ENEMY") != a.npos || ua.find("OPPONENT") != a.npos || ua.find("TROUBLEMAKER") != a.npos) c.hostile = true; }
                else if (u != "CLEAR_DEFAULT_ITEMS" && (section || u.compare(0, 4, "ITEM") == 0 || u.compare(0, 12, "DEFAULT_ITEM") == 0 || u.compare(0, 8, "ADD_ITEM") == 0)) c.items += l + "\r\n";
            }
            auto lb = labels.find(tag.empty() ? upper(c.id) : tag); c.label = lb != labels.end() ? lb->second : pretty(c.id);
            byHash[c.hash] = int(chars.size()); chars.push_back(c);
        }
        if (chars.empty()) throw Problem("No characters were found in the game files.");
        std::sort(chars.begin(), chars.end(), [](const Character& a, const Character& b) { return a.label < b.label; });
        for (size_t i = 0; i < chars.size(); i++) byHash[chars[i].hash] = int(i);
    }
    void loadParts(const std::string& file, const std::string& t) {
        size_t p = 0; std::set<std::string> have; for (auto& q : parts) have.insert(q.key);
        while ((p = t.find("<resource_pool name=\"", p)) != t.npos) {
            size_t close = t.find("</resource_pool>", p); if (close == t.npos) break;
            size_t he = t.find('>', p); std::string pn = attr(t.substr(p, he - p), "name"); int pi = pool(pn); size_t q = he;
            while ((q = t.find("<resource ", q)) != t.npos && q < close) {
                size_t te = t.find('>', q), e = t.find("</resource>", q); if (te == t.npos) break;
                Part a; a.pool = pi; a.xml = file; a.at = q; bool empty = t[te - 1] == '/'; std::string tag = t.substr(q, te - q);
                a.main = tinted(tag); a.special = attr(tag, "special_name"); a.icon = attr(tag, "icon_path");
                std::string l = attr(tag, "locator_id"), y = attr(tag, "layer_id"); if (!l.empty()) a.locator = atoi(l.c_str()); if (!y.empty()) a.layer = atoi(y.c_str());
                a.end = empty || e == t.npos ? te + 1 : e + 11;
                if (!empty) for (size_t r = te; (r = t.find('<', r + 1)) != t.npos && r < a.end;) { size_t re = t.find('>', r); if (re == t.npos) break; std::string x = t.substr(r, re - r); if (!x.compare(0, 16, "<linked_resource")) a.linked.push_back(tinted(x)); else if (!x.compare(0, 10, "<character")) a.owners.push_back(int(std::strtoll(attr(x, "name").c_str(), nullptr, 10))); }
                a.key = pn + "|" + a.main.path + "|" + a.special + "|" + (a.main.tinted ? std::to_string(a.main.tint) : "-") + "|" + a.icon;
                std::string nm = a.icon.empty() ? stem(a.main.path) : a.icon; if (!a.icon.empty()) { size_t cut = nm.rfind('_'); if (cut != nm.npos && cut) nm.resize(cut); }
                for (int h : a.owners) if (nm.empty() && byHash.count(h)) nm = chars[size_t(byHash[h])].id;
                a.name = pretty(nm); q = a.end;
                if (have.insert(a.key).second) parts.push_back(a);
            }
            p = close;
        }
    }
    void loadThemes(const Files& f) {
        const std::string d = "STUFF\\TERRAFORM\\THEMES\\"; if (!f.has(d + "INDEX.TXT")) { notes.push_back("Biome themes weren't found, so new characters can't be placed in worlds."); return; }
        for (auto& l : lines(f.readText(d + "INDEX.TXT"))) { std::string c = noComment(l); size_t e = upper(c).find(".TXT"); if (e == c.npos) continue; std::string n = c.substr(0, e); if (f.has(d + n + ".TXT") && std::find(themes.begin(), themes.end(), n) == themes.end()) themes.push_back(n); }
    }
};

// --- What the player creates ------------------------------------------------------------------------------------------------
struct Choice {
    std::string key; bool recolor = false; float color[3] = {1, 1, 1};
    float pos[3] = {}, rot[3] = {}, scale = 1;                                         // moved, turned and resized on this character. Pictures: across, up and size
    float offset[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};  // the same for the game, worked out by the app
    bool moved() const { for (int i = 0; i < 3; i++) if (pos[i] != 0 || rot[i] != 0) return true; return scale != 1; }
};
enum Mood { FRIENDLY, FIGHTS_BACK, HOSTILE };
inline const char* const kMoods[] = {"Friendly", "Fights back", "Attacks you"};
struct NewCharacter {
    std::string id, name = "New character", moves, weapon, voice; std::map<std::string, Choice> parts;
    int health = 4, damage = 1, mood = FRIENDLY, price = 5000; float weight = .5f; std::string armor[3]; std::vector<std::string> themes;  // empty: every biome
    bool spawns = true; sm::Unlock unlock; int hearts = hearts::USUAL, hit = 1; std::vector<std::string> hurts;                    // special hearts, how much each hit takes, and what hurts them (nothing here: everything)
    std::vector<std::string> maybe[sm::kKinds];  // maybe: helmets, chestplates, leggings and weapons they come with now and then, in any material
    bool hero() const { return id == "survivor"; }                                        // the one the player starts as
    bool shown() const { return spawns || hero(); }                                       // somebody the player is or can meet: only what they have on gets into the character editor
    int cost() const { return unlock.kind == sm::Unlock::STUDS ? price : 0; }
};
// <id>.fbx and <id>.png sit next to it, and <id>.back.png if a torso has a picture of its own on the back.
enum Back { BACK_PLAIN, BACK_OWN, BACK_SAME }; inline const char* const kBackIds[] = {"plain", "own", "same"};
struct NewPart {
    std::string id, name = "New part", pool = "Hat"; float pos[3] = {}, rot[3] = {}, scale = 1;  // pictures: across, up and size, like on a character
    int back = BACK_PLAIN; float backPos[2] = {}, backScale = 1; bool behind = false; float base[3] = {1, 1, 1};
    std::vector<sm::Extra> extras;  // more models on it
    bool model = false, both = false;  // model: a head, a body, arms, hands, hips or legs with a shape of their own. both: it has the left and the right one; otherwise the left is a mirror image
    bool head() const { return model && pool == "Head Front"; }
    bool face = true; float facePos[2] = {}, faceScale = 1;  // on a head of its own: whether the face of the character that has it goes on, and where
    // behind: a chosen color shows where the picture doesn't reach or is see-through
};

// How often a character turns up. The number stored with it is only a name for one of these.
enum Common { RARE, SOMETIMES, OFTEN, VERY_OFTEN }; inline const char* const kCommon[] = {"Rare", "Sometimes", "Often", "Very often"}; inline constexpr float kCommonWeight[] = {.1f, .5f, 2, 5};
inline constexpr double kShare[] = {1 / 500., 1 / 150., 1 / 40., 1 / 10.};             // one in how many of the characters that appear in a biome
inline int howCommon(float weight) { return weight < .3f ? RARE : weight < 1 ? SOMETIMES : weight < 4 ? OFTEN : VERY_OFTEN; }
struct Spawn { std::string id; int common = 0; bool chosen = false; };                 // chosen: the player picked this biome
// When someone appears in a biome, the game picks from its list, and how likely each one is depends on how its weight compares with all
// the others together. Some are only there by day or by night, in water, or one at a time. This is the weight of the rest, or 0 when the
// biome has no characters of its own. The smaller of day and night counts, so nobody turns up more often than intended.
// The three small worlds a new game begins in have a life of their own: their quests need the few creatures that are there, a pig for one.
// "Every biome" leaves them alone.
inline bool firstWorld(const std::string& theme) { const std::string t = upper(theme); return t.compare(0, 5, "LWSM_") && t.find("STARTER") != t.npos; }
inline double usualWeight(const std::string& theme) {
    double day = 0, night = 0, weight = 1; bool in = false, special = false, mine = false; int when = 0;
    auto end = [&] { if (in && !special && !mine) { if (when != 2) day += weight; if (when != 1) night += weight; } in = false; };
    for (auto& l : lines(theme)) {
        const auto w = words(noComment(l)); if (w.empty()) continue;
        if (same(w[0], "AddCharacter")) { end(); in = true; weight = 1; special = false; when = 0; mine = w.size() > 1 && !upper(w[1]).compare(0, 5, "LWSM_"); }
        else if (!in) continue;
        else if (same(w[0], "EndCharacter") || w[0] == "}") end();
        else if (w.size() < 2) continue;
        else if (same(w[0], "Weight")) weight = std::clamp(atof(w[1].c_str()), 0., 1000.);
        else if (same(w[0], "Spawn_Time")) when = same(w[1], "Day") ? 1 : same(w[1], "Night") ? 2 : 0;
        else if (same(w[0], "Spawn_Hour_Begin") || same(w[0], "Spawn_Hour_End")) special = true;
        else if (same(w[0], "SetFlag")) special = special || same(w[1], "OnlyOne") || same(w[1], "WaterSpawn");
    }
    end(); return day > 0 && night > 0 ? std::min(day, night) : std::max(day, night);
}
// The lines for the player's own characters in a biome where the rest weigh `usual` together. However many there are, the rare and
// occasional ones are at most a tenth of everyone, and all of them at most half.
inline std::string spawnText(const std::vector<Spawn>& list, double usual) {
    double few = 0, many = 0; for (auto& s : list) (s.common <= SOMETIMES ? few : many) += kShare[s.common];
    const double less = few > .1 ? .1 / few : 1, lessMany = many > .4 ? .4 / many : 1, rest = 1 - few * less - many * lessMany; std::ostringstream o; o << std::fixed; o.precision(6);
    for (auto& s : list) {
        if (usual <= 0 && !s.chosen) continue;                                         // nobody lives there
        o << "\tAddCharacter = \"" << s.id << "\"\r\n\t\tWeight = " << (usual > 0 ? usual * kShare[s.common] * (s.common <= SOMETIMES ? less : lessMany) / rest : 1.) << "\r\n";
        if (s.common <= SOMETIMES || usual <= 0) o << "\t\tSetFlag = \"OnlyOne\"\r\n";   // no two at the same time
        o << "\tEndCharacter\r\n";
    }
    return o.str();
}

// Arms, hands and legs come in pairs from the lists for the right ones. A character whose left one is different has that under this name.
inline std::string leftOf(const std::string& pool) { return limbs::paired(pool) ? "Left" + pool.substr(5) : ""; }
inline std::string listOf(const std::string& pool) { return pool == "Left Arm" || pool == "Left Hand" || pool == "Left Leg" ? "Right" + pool.substr(4) : pool; }
// What a character has on, the left ones last, because they go over what comes with the right ones.
inline std::vector<std::pair<std::string, Choice>> inOrder(const std::map<std::string, Choice>& parts) { std::vector<std::pair<std::string, Choice>> v; for (int left = 0; left < 2; left++) for (auto& p : parts) if ((listOf(p.first) != p.first) == bool(left)) v.push_back(p); return v; }

inline std::string toText(const NewCharacter& c) {
    std::ostringstream o; o << "name=" << c.name << "\nmoves=" << c.moves << "\nweapon=" << c.weapon << "\nvoice=" << c.voice << "\nhealth=" << c.health << "\ndamage=" << c.damage << "\nmood=" << c.mood << "\nprice=" << c.price << "\nweight=" << c.weight << "\nspawns=" << c.spawns << "\n";
    for (int i = 0; i < 3; i++) if (!c.armor[i].empty()) o << "wears_" << sm::kSlotIds[i] << "=" << c.armor[i] << "\n";  // "<item>|<material>"
    o << (c.unlock.kind == sm::Unlock::FIND ? "unlock=find 1\n" : sm::unlockToText(c.unlock));
    for (size_t k = 0; k < sm::kKinds; k++) for (auto& i : c.maybe[k]) o << "maybe_" << sm::kChanceIds[k] << "=" << i << "\n";
    if (c.hearts) { o << "hearts=" << hearts::kIds[c.hearts] << "\nhit=" << c.hit << "\n"; for (auto& h : c.hurts) o << "hurts=" << h << "\n"; }
    for (auto& t : c.themes) o << "biome=" << t << "\n";
    for (auto& p : c.parts) { o << "part=" << p.first << "\t" << p.second.key; const Choice& h = p.second; if (h.recolor || h.moved()) { if (h.recolor) o << "\t" << h.color[0] << ' ' << h.color[1] << ' ' << h.color[2]; else o << "\t-"; } if (h.moved()) { o << "\t"; for (float x : h.pos) o << x << ' '; for (float x : h.rot) o << x << ' '; o << h.scale; } o << "\n"; }
    return o.str();
}
inline NewCharacter characterFromText(const std::string& id, const std::string& t) {
    NewCharacter c; c.id = id; bool said = false; auto num = [](const std::string& v, int lo, int hi) { return std::clamp(atoi(v.c_str()), lo, hi); };
    for (auto& l : lines(t)) {
        size_t e = l.find('='); if (e == l.npos) continue;
        std::string k = l.substr(0, e), v = l.substr(e + 1);
        if (k == "name") c.name = v; else if (k == "moves") c.moves = v; else if (k == "weapon") c.weapon = v; else if (k == "voice") c.voice = v;
        else if (k == "health") c.health = num(v, 1, 100); else if (k == "damage") c.damage = num(v, 0, 100); else if (k == "mood") c.mood = num(v, 0, 2); else if (k == "price") c.price = num(v, 0, 1000000);
        else if (k == "weight") c.weight = sm::finite(float(atof(v.c_str())), .01f, 5, .5f); else if (k == "wears_head") c.armor[0] = v; else if (k == "wears_torso") c.armor[1] = v; else if (k == "wears_legs") c.armor[2] = v; else if (k == "spawns") c.spawns = v == "1"; else if (k == "biome") c.themes.push_back(v);
        else if (k == "hearts") c.hearts = hearts::byId(v); else if (k == "hit") c.hit = num(v, 1, hearts::kMostDamage); else if (k == "hurts") { if (!v.empty() && c.hurts.size() < 1000) c.hurts.push_back(v); }
        else if (sm::unlockLine(c.unlock, k, v)) said = true;
        else if (!k.compare(0, 6, "maybe_")) { for (size_t i = 0; i < sm::kKinds; i++) if (k.substr(6) == sm::kChanceIds[i] && !v.empty() && c.maybe[i].size() < 200) c.maybe[i].push_back(v); }
        else if (k == "part") { size_t a = v.find('\t'); if (a == v.npos) continue; size_t b = v.find('\t', a + 1); Choice h; h.key = v.substr(a + 1, b == v.npos ? b : b - a - 1); if (b != v.npos) {
                size_t d = v.find('\t', b + 1); std::istringstream s(v.substr(b + 1, d == v.npos ? d : d - b - 1)); h.recolor = bool(s >> h.color[0] >> h.color[1] >> h.color[2]); if (!h.recolor) for (float& x : h.color) x = 1; for (float& x : h.color) x = sm::finite(x, 0, 1, 1);
                if (d != v.npos) { std::istringstream q(v.substr(d + 1)); for (float& x : h.pos) q >> x; for (float& x : h.rot) q >> x; q >> h.scale; for (float& x : h.pos) x = sm::finite(x, -20, 20, 0); for (float& x : h.rot) x = sm::finite(x, -360, 360, 0); h.scale = sm::finite(h.scale, .01f, 100, 1); }
            }
            c.parts[v.substr(0, a)] = h; }
    }
    if (!said) c.unlock.kind = c.price > 0 ? sm::Unlock::STUDS : sm::Unlock::FIND;  // from before there was more to choose from
    return c;
}
inline std::string toText(const NewPart& p) { std::ostringstream o; o << "name=" << p.name << "\npool=" << p.pool << "\nposition=" << p.pos[0] << ' ' << p.pos[1] << ' ' << p.pos[2] << "\nrotation=" << p.rot[0] << ' ' << p.rot[1] << ' ' << p.rot[2] << "\nscale=" << p.scale << "\n"; if (p.back) o << "back=" << kBackIds[p.back] << "\nback_position=" << p.backPos[0] << ' ' << p.backPos[1] << "\nback_scale=" << p.backScale << "\n"; if (p.behind) o << "behind=" << p.base[0] << ' ' << p.base[1] << ' ' << p.base[2] << "\n"; if (p.model) o << "model=" << (p.both ? "both" : "one") << "\n"; if (p.head()) o << "face=" << p.face << ' ' << p.facePos[0] << ' ' << p.facePos[1] << ' ' << p.faceScale << "\n"; return o.str() + sm::extrasToText(p.extras); }
inline NewPart partFromText(const std::string& id, const std::string& t) {
    NewPart p; p.id = id;
    for (auto& l : lines(t)) { size_t e = l.find('='); if (e == l.npos) continue; std::string k = l.substr(0, e), v = l.substr(e + 1); std::istringstream s(v); if (sm::extraLine(p.extras, k, v)) continue; if (k == "name") p.name = v; else if (k == "pool") p.pool = v; else if (k == "position") s >> p.pos[0] >> p.pos[1] >> p.pos[2]; else if (k == "rotation") s >> p.rot[0] >> p.rot[1] >> p.rot[2]; else if (k == "scale") s >> p.scale; else if (k == "back") { for (int i = 0; i < 3; i++) if (v == kBackIds[i]) p.back = i; } else if (k == "back_position") s >> p.backPos[0] >> p.backPos[1]; else if (k == "back_scale") s >> p.backScale; else if (k == "model") { p.model = true; p.both = v == "both"; } else if (k == "face") { s >> p.face >> p.facePos[0] >> p.facePos[1] >> p.faceScale; } else if (k == "behind") p.behind = bool(s >> p.base[0] >> p.base[1] >> p.base[2]); }
    for (float& x : p.backPos) x = sm::finite(x, -20, 20, 0);
    for (float& x : p.base) x = sm::finite(x, 0, 1, 1);
    for (float& x : p.facePos) x = sm::finite(x, -20, 20, 0);
    p.faceScale = sm::finite(p.faceScale, .05f, 20, 1);
    p.backScale = p.backScale > 0 ? sm::finite(p.backScale, .0001f, 1000, 1) : 1;
    for (float& x : p.pos) x = sm::finite(x, -20, 20, 0);
    for (float& x : p.rot) x = sm::finite(x, -360, 360, 0);
    sm::sanitize(p.extras); p.model = p.model && limbs::isPool(p.pool); p.both = p.both && limbs::paired(p.pool); p.scale = sm::finite(p.scale, .0001f, 1000, 1); return p;
}

// What the app hands over for each new model or picture. Meshes are in game units, relative to the locator they hang from.
inline bool isSheet(const tex::Image& im) { return im.w >= 1024 && im.w == im.h; }  // a face with all its expressions
inline constexpr int kPartIcon = 256, kIconsPerSide = 8;  // an icon in the game's character editor, and a sheet of them
struct IconSheet { std::vector<std::string> names; tex::Image im; };
// A sheet the way the game stores them: where each icon is, by the hash of its name, and then the picture. The numbers are in the other byte order.
inline Bytes iconSheet(const IconSheet& s) {
    Bytes o; auto put = [&](uint32_t v) { for (int i = 3; i >= 0; i--) o.push_back(uint8_t(v >> (8 * i))); }; auto real = [&](float f) { uint32_t v; memcpy(&v, &f, 4); put(v); }; auto text = [&](const char* t, size_t n) { o.insert(o.end(), t, t + n); }; auto name = [&](const char* t) { const size_t n = strlen(t) + 1; o.push_back(uint8_t(n >> 8)); o.push_back(uint8_t(n)); text(t, n); };
    put(0x4D); text(".CC4HSERHSER", 12); put(6); put(0); text("ROTV", 4); put(0); put(0x15); name("ProjectBlack_QA"); text("\0\0\0\0\0\x6b\x9c\xff", 8); name("alub_packer"); o.pop_back(); text("\0\x18\0\x01\0\x0e", 6);
    put(uint32_t(24 + 56 * s.names.size())); text(".CC4HSXTHSXT", 12); put(4); text("ROTV", 4); put(uint32_t(s.names.size()));
    for (size_t i = 0; i < s.names.size(); i++) {
        const uint32_t x = uint32_t(i) % kIconsPerSide * kPartIcon, y = uint32_t(i) / kIconsPerSide * kPartIcon; const float w = float(s.im.w), h = float(s.im.h), side = kPartIcon;
        real(float(x) / w); real(1 - (float(y) + side) / h); real((float(x) + side) / w); real(1 - float(y) / h); put(x); put(y); put(kPartIcon); put(kPartIcon); text("1TXD", 4); for (int k = 0; k < 4; k++) put(0);
        uint32_t hash = 0x811C9DC5; for (char c : upper(s.names[i])) hash = (hash * 0x1000193) ^ uint8_t(c); put(hash);
    }
    const Bytes dds = tex::encodeCutout(s.im); o.insert(o.end(), dds.begin(), dds.end()); return o;
}
// One of the game's capes on an item or part. It becomes a copy of the game's own, which hangs and moves like the original.
struct Cloth { std::string key; bool tinted = false, same = false, material = false; std::array<float, 3> tint{{1, 1, 1}}; float offset[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}; };
struct Built { std::vector<Cloth> capes; gsc::Mesh whole; NewPart part; gsc::Mesh mesh; tex::Image picture, back, icon, under; Bytes skin; int mark = 0; std::vector<std::string> wornBy; std::vector<std::pair<int, gsc::Mesh>> limbs; };  // whole: the mesh with its cape, for icons. skin: the picture as the game has it, if that was done before. back: only for a torso with something on its back. mark: recognised by the in-game mod. wornBy: characters that have it on, not in the lists. under: what a head looks like behind a face. limbs: the shape of a body, arms and so on, measured from the feet
// The game makes a record for everything the player can have, and crashes when there is no room for one. How many it has room for is in
// one of its settings files, and this raises it. (How many go into a saved game is in there too. That stays as it is: it decides how
// big those files are, the game takes files of another size for damaged, and the mod keeps its items out of them.)
inline void makeRoom(std::string& t, int more) {
    const std::string key = "NumOfCollectableInstancesInMemoryPool"; const int usual = 1300, spare = 1500; bool found = false;
    for (size_t at = 0; at < t.size();) {
        size_t end = std::min(t.find('\n', at), t.size()); const std::string l = t.substr(at, end - at); const auto w = words(noComment(l));
        if (w.size() > 1 && same(w[0], key) && w[1].find_first_not_of("0123456789") == w[1].npos) { const size_t from = l.find(w[1], l.find(w[0]) + w[0].size()); const std::string now = std::to_string(std::max(atoi(w[1].c_str()), usual) + more + spare); t.replace(at + from, w[1].size(), now); end = end + now.size() - w[1].size(); found = true; }
        at = end + 1;
    }
    if (!found) { if (!t.empty() && t.back() != '\n') t += "\r\n"; t += key + " " + std::to_string(usual + more + spare) + "\r\n"; }
}

// The mod's items in the game's list. Any of the places can become any weapon or piece of armor while the game runs. The models give
// them their shape, and the in-game mod draws those in the right material. Patterns are for what the game's own item isn't fit for.
// Weapons are the ones the player's own characters carry: complete items with a model in its material, which the game hands to them.
struct NewItems {
    struct Place { std::string type; int mark; }; struct Model { std::string file; int mark; gsc::Mesh mesh; }; struct Base { std::string file, def, name; int mark, piece; gsc::Mesh mesh; }; struct Pattern { std::string type; const GameItem* like; }; struct Weapon { std::string type, id, name; const GameItem* like; int mark; gsc::Mesh mesh; tex::Image picture; Bytes skin; };
    const GameItem* usual = nullptr; std::vector<Place> places; std::vector<Model> models; std::vector<Pattern> patterns; std::vector<Weapon> weapons;
    std::vector<Base> bases; std::vector<std::string> materials;  // armor as it is worn, and what it can be made of
};

inline constexpr int kFreePlace = 100;  // the first number for what a character has on that the game has no place of its own for
struct Spot { const char* pool; int locator, layer, id; const char* dir; };
inline const Spot* spotFor(const std::string& pool) {
    static const Spot s[] = {{"Hat", 3, 13, 0, "Hat"}, {"Hair", 6, 12, 1, "Hair"}, {"Torso_Attachment", 9, 16, 9, "Torso_Attachment"}, {"SkinnedBeard", 6, 35, 0x15, "Neck_Attachment"}, {"Cape", 9, 10, 9, "Cape"}, {"Hand", 0, 25, 0x15, "Items"},
        {"Worn Head", 3, 13, 0, "Survival"}, {"Worn Torso", 9, 16, 9, "Survival"}, {"Worn Right Leg", 30, 17, kFreePlace, "Survival"}, {"Worn Left Leg", 31, 17, kFreePlace + 1, "Survival"}};  // armor a character always has on
    for (auto& x : s) if (pool == x.pool) return &x;
    return nullptr;
}
inline const char* pictureDir(const std::string& pool) { return pool == "Body Front" ? "Body" : pool == "Head Front" ? "Head" : pool == "Right Arm" ? "Arm" : pool == "Right Hand" ? "Hand" : pool == "Hips" ? "Hip" : pool == "Right Leg" ? "Leg" : pool == "FaceTex" ? "FaceTex" : nullptr; }

struct Result { capes::List worn; std::string places; dat::Writer files; std::vector<std::string> notes; std::vector<std::string> added; int items = 0; std::string folder; };  // folder: where the game has the models of its items

// Shades of the part's main color become shades of the new one; printed details in other colors stay.
inline std::function<void(int*)> shadesOf(const tex::Image& im, const float* to) {
    std::map<int, int> count; for (size_t i = 0; i + 3 < im.px.size(); i += 16) if (im.px[i + 3] > 127) count[im.px[i] >> 4 << 8 | im.px[i + 1] >> 4 << 4 | im.px[i + 2] >> 4]++;
    int best = 0, n = -1; for (auto& c : count) if (c.second > n) { n = c.second; best = c.first; }
    std::array<float, 3> base{float((best >> 8 & 15) * 17), float((best >> 4 & 15) * 17), float((best & 15) * 17)}, want{to[0], to[1], to[2]}; float bl = std::max(8.f, (base[0] + base[1] + base[2]) / 3);
    return [=](int* c) {
        float l = float(c[0] + c[1] + c[2]) / 3, d = 0; for (size_t k = 0; k < 3; k++) { float e = float(c[k]) / std::max(l, 8.f) - base[k] / bl; d += e * e; }
        float grey = std::abs(l - bl) / 255, w = std::clamp(1.35f - d * 4 - std::max(0.f, grey - .35f) * 3, 0.f, 1.f), s = l / bl;
        for (size_t k = 0; k < 3; k++) { float t = s <= 1 ? want[k] * 255 * s : want[k] * 255 + (255 - want[k] * 255) * std::min(1.f, (s - 1) * bl / std::max(1.f, 255 - bl)); c[k] = int(float(c[k]) + (t - float(c[k])) * w + .5f); }
    };
}
inline void recolorTexture(Bytes& dds, const float want[3]) { tex::Image im; if (!tex::decode(dds, im)) throw Problem("one texture is in an unexpected format and kept its color"); tex::recolor(dds, shadesOf(im, want)); }
inline void recolorImage(tex::Image& im, const float want[3]) { auto f = shadesOf(im, want); for (size_t i = 0; i + 3 < im.px.size(); i += 4) { int c[3] = {im.px[i], im.px[i + 1], im.px[i + 2]}; f(c); for (size_t k = 0; k < 3; k++) im.px[i + k] = uint8_t(std::clamp(c[k], 0, 255)); } }
// Moves and resizes what is printed. A sheet of faces is n by n pictures, each moved within its own square.
inline tex::Image movePicture(const tex::Image& a, const Choice& ch, int n) {
    tex::Image o = a; const int cw = a.w / n, chh = a.h / n; if (cw < 1 || chh < 1) return o;
    const float s = 1 / std::max(.01f, ch.scale);
    for (int y = 0; y < chh * n; y++) for (int x = 0; x < cw * n; x++) {
        int cx = x / cw * cw, cy = y / chh * chh; float u = (float(x - cx) + .5f - float(cw) * (.5f + ch.pos[0])) * s + float(cw) * .5f - .5f, v = (float(y - cy) + .5f - float(chh) * (.5f - ch.pos[1])) * s + float(chh) * .5f - .5f; uint8_t* to = &o.px[(size_t(y) * size_t(a.w) + size_t(x)) * 4];
        bool out = n > 1 && (u < -.5f || v < -.5f || u > float(cw) - .5f || v > float(chh) - .5f); u = std::clamp(u, 0.f, float(cw - 1)); v = std::clamp(v, 0.f, float(chh - 1)); int x0 = int(u), y0 = int(v), x1 = std::min(x0 + 1, cw - 1), y1 = std::min(y0 + 1, chh - 1); float fx = u - float(x0), fy = v - float(y0);
        auto at = [&](int i, int j, size_t k) { return float(a.px[(size_t(cy + j) * size_t(a.w) + size_t(cx + i)) * 4 + k]); };
        for (size_t k = 0; k < 4; k++) to[k] = out && k == 3 ? 0 : uint8_t((at(x0, y0, k) * (1 - fx) + at(x1, y0, k) * fx) * (1 - fy) + (at(x0, y1, k) * (1 - fx) + at(x1, y1, k) * fx) * fy + .5f);
    }
    return o;
}
// Many faces are drawn on a solid skin-colored square, which the game doesn't show. This makes that square see-through.
inline void cutOutFace(tex::Image& im) {
    if (im.px.size() < 64) return;
    size_t clear = 0, all = im.px.size() / 4; std::map<int, size_t> count; for (size_t i = 0; i < im.px.size(); i += 4) { clear += im.px[i + 3] < 128; count[im.px[i] >> 3 << 10 | im.px[i + 1] >> 3 << 5 | im.px[i + 2] >> 3]++; }
    if (clear * 50 > all) return;  // see-through already
    int best = 0; size_t n = 0; for (auto& c : count) if (c.second > n) { n = c.second; best = c.first; }
    if (n * 4 < all) return;       // a painted face without a plain background
    double sum[3] = {}; size_t k = 0; for (size_t i = 0; i < im.px.size(); i += 4) if ((im.px[i] >> 3 << 10 | im.px[i + 1] >> 3 << 5 | im.px[i + 2] >> 3) == best) { for (size_t c = 0; c < 3; c++) sum[c] += im.px[i + c]; k++; }
    float bg[3]; for (int c = 0; c < 3; c++) bg[c] = float(sum[c] / double(k));
    auto smooth = [](float a, float b, float x) { x = std::clamp((x - a) / (b - a), 0.f, 1.f); return x * x * (3 - 2 * x); };
    const int w = im.w, h = im.h; std::vector<uint8_t> edge(all);  // pixels within two pixels of the background
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { const uint8_t* p = &im.px[(size_t(y) * size_t(w) + size_t(x)) * 4]; bool plain = true; for (int c = 0; c < 3; c++) plain = plain && std::fabs(float(p[c]) - bg[c]) < 12; if (plain) for (int v = std::max(0, y - 2); v <= std::min(h - 1, y + 2); v++) memset(&edge[size_t(v) * size_t(w) + size_t(std::max(0, x - 2))], 1, size_t(std::min(w - 1, x + 2) - std::max(0, x - 2) + 1)); }
    for (size_t i = 0; i < im.px.size(); i += 4) {
        float apart = 0, least = 0; for (size_t c = 0; c < 3; c++) { float v = im.px[i + c], d = std::fabs(v - bg[c]); apart = std::max(apart, d); least = std::max(least, v > bg[c] ? d / std::max(48.f, 255 - bg[c]) : d / std::max(48.f, bg[c])); }
        float a = edge[i / 4] ? std::min(1.f, least) * smooth(10, 24, apart) : 1;  // edges are taken apart into line and skin
        if (a > .02f) for (size_t c = 0; c < 3; c++) im.px[i + c] = uint8_t(std::clamp((float(im.px[i + c]) - bg[c] * (1 - a)) / a, 0.f, 255.f) + .5f);
        im.px[i + 3] = uint8_t(a * 255 + .5f);
    }
}
// Lines are drawn in black, which has no lighter and darker shades to go by: they simply take the new color.
inline void recolorFaceLines(tex::Image& im, const float want[3]) { recolorImage(im, want); for (size_t i = 0; i + 3 < im.px.size(); i += 4) { float l = float(im.px[i] + im.px[i + 1] + im.px[i + 2]) / 3, w = std::clamp(1.5f - l / 40, 0.f, 1.f); for (size_t k = 0; k < 3; k++) im.px[i + k] = uint8_t(float(im.px[i + k]) + (want[k] * 255 - float(im.px[i + k])) * w); } }

// A part's own picture as it ends up on the body: placed, sized, and with its background filled in.
struct PrintSize { int w, h; };
inline PrintSize printSize(const std::string& pool) { return pool == "Hips" ? PrintSize{256, 128} : PrintSize{512, 512}; }
inline tex::Image printed(const NewPart& p, const tex::Image& im, bool back = false) {
    if (im.w < 1) return {};
    const float *pos = back ? p.backPos : p.pos, scale = back ? p.backScale : p.scale; Choice c; c.pos[0] = pos[0]; c.pos[1] = pos[1]; c.scale = std::clamp(scale, .01f, 100.f);
    if (p.pool == "FaceTex") {  // see-through, so nothing to fill
        if (isSheet(im)) { tex::Image o = im; cutOutFace(o); return c.moved() ? movePicture(o, c, 4) : o; }
        int side = std::max(im.w, im.h); tex::Image o; o.w = o.h = side; o.px.assign(size_t(side) * size_t(side) * 4, 0); int x0 = (side - im.w) / 2, y0 = (side - im.h) / 2; for (int y = 0; y < im.h; y++) memcpy(&o.px[(size_t(y0 + y) * size_t(side) + size_t(x0)) * 4], &im.px[size_t(y) * size_t(im.w) * 4], size_t(im.w) * 4);
        cutOutFace(o); if (!c.moved()) return o;
        tex::Image wide; wide.w = wide.h = side * 2; wide.px.assign(size_t(side) * size_t(side) * 16, 0); for (int y = 0; y < side; y++) memcpy(&wide.px[(size_t(y) * size_t(side) * 2) * 4], &o.px[size_t(y) * size_t(side) * 4], size_t(side) * 4);
        wide = movePicture(wide, c, 2); for (int y = 0; y < side; y++) memcpy(&o.px[size_t(y) * size_t(side) * 4], &wide.px[(size_t(y) * size_t(side) * 2) * 4], size_t(side) * 4); return o;
    }
    const PrintSize s = printSize(p.pool); bool clear = false; for (size_t i = 3; i < im.px.size() && !clear; i += 4) clear = im.px[i] < 250;
    // Pictures of another shape keep their proportions.
    float ratio = float(im.w) / float(im.h) * float(s.h) / float(s.w), fw = 1, fh = 1; if (ratio > 1.1f) fh = 1 / ratio; else if (ratio < .9f) fw = ratio;
    const int w = std::clamp(int(std::lround(float(s.w) * fw * c.scale)), 1, 4096), h = std::clamp(int(std::lround(float(s.h) * fh * c.scale)), 1, 4096); tex::Image a = im; if (clear) for (size_t i = 0; i + 3 < a.px.size(); i += 4) for (size_t k = 0; k < 3; k++) a.px[i + k] = uint8_t(a.px[i + k] * a.px[i + 3] / 255);  // so edges don't pick up the hidden color
    a = tex::resize(a, w, h); const bool plain = p.behind || clear || fw < 1 || fh < 1; tex::Image o; o.w = s.w; o.h = s.h; o.px.resize(size_t(s.w) * size_t(s.h) * 4);
    const float x0 = float(s.w) * (.5f + pos[0]) - float(w) / 2, y0 = float(s.h) * (.5f - pos[1]) - float(h) / 2;
    for (int y = 0; y < s.h; y++) for (int x = 0; x < s.w; x++) {
        float u = float(x) - x0, v = float(y) - y0; auto edge = [](float t, int n) { return std::clamp(std::min(t + 1, float(n) - t), 0.f, 1.f); }; float in = plain ? edge(u, w) * edge(v, h) : 1; u = std::clamp(u, 0.f, float(w - 1)); v = std::clamp(v, 0.f, float(h - 1));
        int i = int(u), j = int(v), i1 = std::min(i + 1, w - 1), j1 = std::min(j + 1, h - 1); float fx = u - float(i), fy = v - float(j); auto at = [&](int X, int Y, size_t k) { return float(a.px[(size_t(Y) * size_t(w) + size_t(X)) * 4 + k]); }; auto mix = [&](size_t k) { return (at(i, j, k) * (1 - fx) + at(i1, j, k) * fx) * (1 - fy) + (at(i, j1, k) * (1 - fx) + at(i1, j1, k) * fx) * fy; };
        uint8_t* q = &o.px[(size_t(y) * size_t(s.w) + size_t(x)) * 4]; float al = clear ? mix(3) / 255 : 1; for (size_t k = 0; k < 3; k++) q[k] = uint8_t(std::clamp(mix(k) * in + p.base[k] * 255 * (1 - al * in), 0.f, 255.f) + .5f); q[3] = 255;
    }
    return o;
}
// The color of a back that has no picture of its own: the one the front has most of where the two meet. The corners of the picture
// don't count, because the body is narrower than the picture there. seam: the places on the picture that lie along that edge.
inline cd::Color plainBack(const tex::Image& im, const Seam& seam) {
    if (im.w < 1 || im.h < 1) return {1, 1, 1};
    std::map<int, std::array<double, 4>> found; auto see = [&](float u, float v) { u -= std::floor(u); v -= std::floor(v); const uint8_t* p = &im.px[(size_t(std::min(im.h - 1, int(v * float(im.h)))) * size_t(im.w) + size_t(std::min(im.w - 1, int(u * float(im.w))))) * 4]; auto& f = found[p[0] >> 5 << 6 | p[1] >> 5 << 3 | p[2] >> 5]; for (size_t k = 0; k < 3; k++) f[k] += p[k]; f[3]++; };
    for (auto& s : seam) see(s.first, s.second);
    if (seam.empty()) for (int i = 0; i < 40; i++) for (float in : {.1f, .13f, .16f}) { const float v = .1f + .75f * float(i) / 39; see(in, v); see(1 - in, v); }
    const std::array<double, 4>* best = nullptr; for (auto& f : found) if (!best || f.second[3] > (*best)[3]) best = &f.second;
    auto k = [&](size_t i) { return float((*best)[i] / (*best)[3] / 255); }; return {k(0), k(1), k(2)};
}

// A face on a certain head. The game shows all of a face's picture and nothing through it, so the head has to be in the picture as well.
inline void putOnHead(tex::Image& im, const tex::Image& head) {  // head: the part of it that is behind a face, or nothing if that isn't known
    const int w = im.w / 4, h = im.h / 4; if (w < 1 || h < 1) return;
    const tex::Image b = head.w ? tex::resize(head, w, h) : tex::Image(); static constexpr uint8_t kUsual[3] = {250, 200, 10};
    for (int y = 0; y < im.h; y++) for (int x = 0; x < im.w; x++) { uint8_t* p = &im.px[(size_t(y) * size_t(im.w) + size_t(x)) * 4]; const uint8_t* q = b.w ? &b.px[(size_t(y % h) * size_t(w) + size_t(x % w)) * 4] : kUsual; for (size_t k = 0; k < 3; k++) p[k] = uint8_t((p[k] * p[3] + q[k] * (255 - p[3]) + 127) / 255); p[3] = 255; }
}
// The picture with a character's own color and placement.
inline void change(tex::Image& im, const Choice& ch, bool face, bool sheet = true) { if (face) { cutOutFace(im); if (ch.recolor) recolorFaceLines(im, ch.color); if (!ch.moved()) return; if (sheet) { im = movePicture(im, ch, 4); return; } NewPart p; p.pool = "FaceTex"; p.pos[0] = ch.pos[0]; p.pos[1] = ch.pos[1]; p.scale = ch.scale; im = printed(p, im); return; } if (ch.recolor) recolorImage(im, ch.color); if (ch.moved()) im = movePicture(im, ch, face ? 4 : 1); }

// Any simple one-piece item model of the game works as the starting point for new models.
struct Template {
    std::string path, object; std::vector<gsc::Stream> streams; bool flip = false;  // flip: which way round the game expects triangles
    void orient(gsc::Mesh& m) const {
        for (size_t i = 0; i + 2 < m.idx.size(); i += 3) if (facing(m, i) * (flip ? -1 : 1) < 0) std::swap(m.idx[i + 1], m.idx[i + 2]);
    }
    static float facing(const gsc::Mesh& m, size_t i) {  // does the winding agree with the normals?
        const gsc::Vert &a = m.verts[m.idx[i]], &b = m.verts[m.idx[i + 1]], &c = m.verts[m.idx[i + 2]]; float u[3] = {b.p.x - a.p.x, b.p.y - a.p.y, b.p.z - a.p.z}, v[3] = {c.p.x - a.p.x, c.p.y - a.p.y, c.p.z - a.p.z};
        return (u[1] * v[2] - u[2] * v[1]) * (a.n.x + b.n.x + c.n.x) + (u[2] * v[0] - u[0] * v[2]) * (a.n.y + b.n.y + c.n.y) + (u[0] * v[1] - u[1] * v[0]) * (a.n.z + b.n.z + c.n.z);
    }
};
inline Template findTemplate(const Files& f) {
    std::vector<std::string> tryThese = {"CHARS\\MISC\\ITEMS\\COOKIE_DX11.GSC"};
    for (auto& n : f.names) if (!n.compare(0, 17, "CHARS\\MISC\\ITEMS\\") && ends(n, "_DX11.GSC")) tryThese.push_back(n);
    for (auto& n : tryThese) try {
        if (!f.has(n)) continue;
        Template t; t.path = n.substr(0, n.size() - 4); gsc::Model m(f.read(n)); if (m.partCount() != 1 || m.streams.size() > 2) continue;
        gsc::Textures(f.read(t.path + ".NXG_TEXTURES")).main(); f.read(t.path + ".PC_SHADERS"); t.object = m.objectName(); t.streams = m.streams;
        gsc::Mesh g = m.firstMesh(); float sum = 0; for (size_t i = 0; i + 2 < g.idx.size(); i += 3) { float x = Template::facing(g, i); sum += x > 0 ? 1.f : x < 0 ? -1.f : 0.f; } t.flip = sum < 0; return t;
    } catch (std::exception&) {}
    throw Problem("None of the game's item models could be used as a starting point for new models.");
}

// The picture of a model, the way the game has it.
inline Bytes skinOf(tex::Image im) { if (im.w < 1) { im.w = im.h = 8; im.px.assign(256, 200); } int side = 64; while (side < 1024 && side < std::max(im.w, im.h)) side *= 2; return tex::encodeDds(tex::resize(im, side, side), false); }

class Builder {
public:
    std::set<std::string> ownItems;                                                    // the player's own weapons and armor
    std::map<std::string, tex::Image> heads, faceIcons;                                // by character: what their head looks like behind their face, and the two together
private:
    const Files& f_; const Catalog& c_; Result r_; std::map<std::string, std::string> text_; std::vector<Built> built_; NewItems items_;
    std::string newXml_, collect_, spawns_, csv_, abilities_; std::vector<cd::Entry> minifigs_, faces_; std::map<std::string, std::vector<cd::Entry>> copies_;
    struct Link { std::vector<int> who; bool open = false; }; std::map<std::string, std::map<size_t, Link>> linked_;  // xml file -> where the entry of a part ends -> who has it on besides, and whether it is the player's from the start
    std::string faceFrom_; std::map<std::string, std::vector<int>> faceOwners_; std::map<std::string, tex::Image> sheets_;  // one of the game's faces to start from, who shares each of the player's own, and those without a head behind them
    std::map<std::string, std::string> fresh_;                          // pool -> new <resource> elements
    std::map<std::string, std::vector<Spawn>> spawnIn_; std::vector<std::string> themes_;
    std::optional<Template> base_; std::string object_; int serial_ = 0;
    const std::string kDir = "CHARS\\MINIFIG\\LWSM\\";
    static constexpr const char* kSuper = "Chars\\Super_Character\\"; static constexpr const char* kTex = "Chars\\Super_Character_Texture\\";

    // Icons go on sheets of their own. The in-game mod tells the game which sheet a name is on.
    std::vector<IconSheet> icons_;
    std::string iconName(const std::string& name, const tex::Image& im) {
        if (im.w != kPartIcon || im.h != kPartIcon) return "";
        if (icons_.empty() || icons_.back().names.size() == size_t(kIconsPerSide * kIconsPerSide)) { IconSheet s; s.im.w = s.im.h = kPartIcon * kIconsPerSide; s.im.px.assign(size_t(s.im.w) * size_t(s.im.h) * 4, 0); icons_.push_back(std::move(s)); }
        IconSheet& s = icons_.back(); const size_t i = s.names.size(), x = i % kIconsPerSide * kPartIcon, y = i / kIconsPerSide * kPartIcon; for (size_t l = 0; l < size_t(kPartIcon); l++) memcpy(&s.im.px[((y + l) * size_t(s.im.w) + x) * 4], &im.px[l * kPartIcon * 4], kPartIcon * 4);
        s.names.push_back(name); r_.places += "icon " + std::to_string(icons_.size() - 1) + " " + name + "\n"; return name;
    }
    // Armor in the character editor. Every piece has an entry for each material, and the in-game mod keeps those shut that the player never
    // had. There is one model for all of a piece's materials and one icon for everything: what makes them different is filled in when the
    // game reads them (copies.h, outfits.h). Those that one of the player's characters wears belong to that character as well.
    static std::string rowId(const std::string& def, const std::string& material, int piece) { return sm::heldId(def + "|" + material) + "_" + models::kPieceIds[piece]; }
    std::set<std::string> rows_;
    void addBases() {
        if (items_.bases.empty()) return;
        r_.places += "object " + object_ + "\n"; const Bytes empty = emptySkin();
        for (auto& b : items_.bases) {
            addCopied(kSuper + b.file, b.mark, b.mesh, empty); const char *worn = b.piece == models::HEAD ? "Worn Head" : "Worn Torso", *pool = b.piece == models::HEAD ? "Hat" : "Torso_Attachment"; if (b.piece != models::HEAD && b.piece != models::TORSO) continue;
            for (auto& m : items_.materials) { const std::string id = rowId(b.def, m, b.piece); if (rows_.insert(id).second) fresh_[pool] += resource("Survival\\LWSM_" + id, spotFor(worn), object_, nullptr, "LWSM_row." + id, {}, {}, false); }
        }
        IconSheet one; one.names = {"LWSM_ROW"}; one.im.w = one.im.h = kPartIcon; one.im.px.assign(size_t(kPartIcon) * kPartIcon * 4, 0); const Bytes sheet = iconSheet(one); r_.places += "row " + std::to_string(sheet.size() - tex::encodeCutout(one.im).size()) + "\n"; r_.files.add("ICONS\\LWSM\\ROW_DX11.TSH", sheet);
    }
    static Bytes emptySkin() { tex::Image grey; grey.w = grey.h = models::kSkin; grey.px.assign(size_t(grey.w) * size_t(grey.h) * 4, 190); for (size_t k = 3; k < grey.px.size(); k += 4) grey.px[k] = 255; return tex::encodeDds(grey, false); }
    // A model that the in-game mod makes others of, and where in its files the bytes are that differ.
    void addCopied(const std::string& base, int mark, const gsc::Mesh& mesh, Bytes empty) {
        tex::stamp(empty, mark); auto [own, textures] = addModel(base, mesh, empty);
        auto where = [&](const char* what, const Bytes& in, const uint8_t* bytes) { std::string l; for (auto it = in.begin(); (it = std::search(it, in.end(), bytes, bytes + 16)) != in.end(); it += 16) l += " " + std::to_string(it - in.begin()); if (!l.empty()) r_.places += "bytes " + std::to_string(mark) + " " + what + l + "\n"; };
        where("id", r_.files.files().at(dat::norm(base + "_DX11.GSC")), own.data()); where("texture", textures, own.data()); where("mark", textures, &empty[128]);
    }
    void addIcons() { for (size_t i = 0; i < icons_.size(); i++) r_.files.add("ICONS\\LWSM\\PARTS" + std::to_string(i) + "_DX11.TSH", iconSheet(icons_[i])); }

    void addBiomes() {
        biome::Placing to; to.edit = [&](const std::string& f) { return f_.has(f) ? &edit(f, "") : nullptr; }; to.add = [&](const std::string& f, const std::string& t) { text_[f] = t; }; to.note = [&](const std::string& n) { note(n); };
        biome::place(biomes, to);
        for (auto& b : biomes) {
            themes_.push_back(b.themeName()); const std::string nm = clean(b.name); csv_ += "\"" + upper(b.themeName()) + "\",\"All\",\"Game\""; for (int i = 0; i < 24; i++) csv_ += ",\"" + nm + "\""; csv_ += "\r\n";
            if (auto it = biomeIcons.find(b.id); it != biomeIcons.end() && it->second.w) r_.files.add("ICONS\\THEMEICONS\\THEMEICON_" + upper(b.type()) + "_DX11.TEX", tex::encodeDds(it->second, false));
        }
    }
    std::string& edit(const std::string& path, const std::string& empty) { auto it = text_.find(path); if (it != text_.end()) return it->second; return text_[path] = f_.has(path) ? f_.readText(path) : empty; }
    void note(const std::string& s) { if (std::find(r_.notes.begin(), r_.notes.end(), s) == r_.notes.end()) r_.notes.push_back(s); }

    std::pair<Bytes, Bytes> addModel(const std::string& base, const gsc::Mesh& mesh, const Bytes& dds) {
        gsc::Model m(f_.read(base_->path + ".GSC")); gsc::Textures t(f_.read(base_->path + ".NXG_TEXTURES")); gsc::Mesh turned = mesh; base_->orient(turned); Bytes g = m.withMesh(turned);
        uint8_t id[16]; uint64_t h = 0xcbf29ce484222325ull; for (char c : base) h = (h ^ uint8_t(c)) * 0x100000001b3ull;
        for (int i = 0; i < 16; i++) { if (i == 8) h = (h ^ 0x4c57534d) * 0x100000001b3ull; id[i] = uint8_t(h >> (8 * (i % 8))); }
        id[2] = 0;  // 1 in what the in-game mod makes of it (copies.h)
        Bytes x = t.withTexture(dds, id, g);
        r_.files.add(base + "_DX11.GSC", g); r_.files.add(base + "_DX11.NXG_TEXTURES", x); r_.files.add(base + "_DX11.PC_SHADERS", f_.read(base_->path + ".PC_SHADERS")); return {Bytes(id, id + 16), x};
    }
    static std::string resource(const std::string& path, const Spot* s, const std::string& special, const Tinted* tint, const std::string& icon, const std::vector<Tinted>& links, const std::vector<int>& owners, bool open) {
        std::string o = "    <resource"; auto a = [&](const char* k, const std::string& v) { o += std::string(" ") + k + "=\"" + v + "\""; };
        if (!path.empty()) a("path", path);
        if (s) { a("locator_id", std::to_string(s->locator)); a("layer_id", std::to_string(s->layer)); }
        if (tint && tint->tinted) a("tint", std::to_string(tint->tint));
        if (!special.empty()) a("special_name", special);
        a("icon_path", icon); a("unlocked_by_default", open ? "true" : "false"); o += ">\r\n";
        for (auto& l : links) { o += "        <linked_resource"; if (!l.path.empty()) o += " path=\"" + l.path + "\""; if (l.tinted) o += " tint=\"" + std::to_string(l.tint) + "\""; o += " />\r\n"; }
        for (int h : owners) o += "        <character name=\"" + std::to_string(h) + "\" />\r\n";
        return o + "    </resource>\r\n";
    }
    static size_t linkCount(const std::string& pool) { return pool == "Right Arm" || pool == "Right Hand" ? 3 : pool == "Hips" ? 1 : pool == "Extra 11" ? 2 : 5; }
    // The game goes through all of a part's lines and gives each material the color of the last one that is about it, white if that has
    // none. For the parts with two materials (front and back, right and left) they are: front, back, front again, back again.
    static void pairUp(const std::string& pool, const Tinted& main, std::vector<Tinted>& links) {
        const size_t n = linkCount(pool), again = n == 1 ? 0 : 1; auto follow = [](Tinted& l, const Tinted& of) { if (of.tinted && !l.tinted && l.path.empty()) { l.tinted = true; l.tint = of.tint; } };
        if (n == 2) return;
        if (links.size() < n) links.resize(n);
        follow(links[again], main); if (n > 2) follow(links[2], links[0]);
    }

    struct Use { std::vector<cd::Texture> tex; std::vector<cd::Material> mat; std::vector<cd::Attachment> att; };
    std::map<std::string, std::unique_ptr<cd::File>> cds_;
    const cd::File* definition(const Character& ch) {
        auto it = cds_.find(ch.id); if (it != cds_.end()) return it->second.get();
        std::unique_ptr<cd::File> x; try { x = std::make_unique<cd::File>(f_.read(ch.dir + ch.id + ".CD")); } catch (std::exception& e) { note(ch.id + ": " + e.what()); }
        return (cds_[ch.id] = std::move(x)).get();
    }
    static cd::Material solid(int material, cd::Color c) { cd::Material m; m.material = material; m.tint[0] = c; return m; }

    // How a part is written into a character file: copied from a character that wears it, or worked out from the list.
    Use useOf(const Part& p) {
        Use u; const Pool& pool = c_.pools[size_t(p.pool)]; auto mine = [&](int m) { return std::find(pool.materials.begin(), pool.materials.end(), m) != pool.materials.end(); };
        for (int h : p.owners) {
            auto it = c_.byHash.find(h); if (it == c_.byHash.end()) continue;
            const cd::File* d = definition(c_.chars[size_t(it->second)]); if (!d) continue;
            try {
                if (pool.body) {
                    if (auto* l = d->list("Texture")) for (auto& r : *l) { auto t = cd::readTexture(r); if (mine(t.material)) u.tex.push_back(t); }
                    if (auto* l = d->list("Material")) for (auto& r : *l) { auto m = cd::readMaterial(r); if (mine(m.material)) u.mat.push_back(m); }
                } else if (auto* l = d->list("Attachment")) for (auto& r : *l) { auto a = cd::readAttachment(r); if (same(stem(a.file), stem(p.main.path)) && (p.locator < 0 || a.locator == p.locator)) { u.att.push_back(a); break; } }
                    else if (auto* k = d->list("Texture")) for (auto& r : *k) { auto t = cd::readTexture(r); if (!p.main.path.empty() && same(stem(t.path), stem(p.main.path))) u.tex.push_back(t); }
            } catch (std::exception& e) { note(p.name + ": " + e.what()); u = {}; continue; }
            if (!u.tex.empty() || !u.mat.empty() || !u.att.empty()) return u;
        }
        if (pool.body && !pool.materials.empty()) {
            int m0 = pool.materials[0], m1 = pool.materials.back(); std::vector<std::pair<int, int>> spots = pool.materials.size() == 1 ? std::vector<std::pair<int, int>>{{m0, 4}} : std::vector<std::pair<int, int>>{{m1, 0}, {m0, 4}, {m1, 4}};
            auto put = [&](const Tinted& t, int m, int slot) { if (!t.path.empty()) u.tex.push_back({m, slot, kTex + t.path}); if (t.tinted && slot == 0) u.mat.push_back(solid(m, cd::fromTint(t.tint))); };
            put(p.main, m0, 0); for (size_t i = 0; i < p.linked.size() && i < spots.size(); i++) put(p.linked[i], spots[i].first, spots[i].second);
        } else if (p.locator >= 0 && !p.main.path.empty()) {
            cd::Attachment a; bool scene = p.main.path.find('\\') != std::string::npos; a.type = scene ? 0 : 4; a.file = scene ? kSuper + p.main.path : p.main.path; a.object = p.special; a.locator = p.locator; a.layer = std::max(0, p.layer);
            const std::string& n = pool.name; a.id = n.find("Hat") != n.npos ? 0 : n == "Hair" ? 1 : n == "FaceTex" || n == "Face" ? 0x12 : p.locator == 9 ? 9 : n.find("kirt") != n.npos ? 0x16 : 0x15;
            if (p.main.tinted) a.tint = cd::fromTint(p.main.tint);
            u.att.push_back(a);
        }
        return u;
    }
    // Hats, hairs and capes that move are small characters of their own. The game gives those the color in their own file, whatever the
    // character that wears them says, so another color takes a copy of that file. All the rest of it stays: the model, the bones, the cloth.
    std::map<std::string, std::string> small_, listed_; std::map<std::string, cd::Entry> entry_;  // by name: the file of a small character, the list it is in and how
    const std::string& smallFile(const std::string& name) {
        if (small_.empty()) for (auto& n : f_.names) if (ends(n, ".CD")) { std::string& at = small_[upper(stem(n))]; if (at.empty() || (at.find("SUPER_CHARACTER\\") == at.npos && n.find("SUPER_CHARACTER\\") != n.npos)) at = n; }
        auto it = small_.find(upper(stem(name + ".CD"))); if (it == small_.end()) throw Problem("the game has no file for " + name); return it->second;
    }
    std::string copyOf(const std::string& name, const std::array<float, 3>& tint) {
        const std::string from = smallFile(name); uint32_t h = 0x811C9DC5; auto mix = [&](const void* p, size_t n) { for (size_t i = 0; i < n; i++) h = (h ^ ((const uint8_t*)p)[i]) * 0x1000193; }; mix(from.data(), from.size()); mix(tint.data(), 12);
        char tag[16]; snprintf(tag, sizeof tag, "%08X", h); const std::string to = "LWSM_" + upper(stem(from)) + "_" + tag, file = folder(from) + to + ".CD"; if (r_.files.files().count(dat::norm(file))) return to;
        if (listed_.empty()) for (auto& n : f_.names) if (ends(n, ".CPJ")) try { cd::File x(f_.read(n)); if (auto* l = x.list("Char Def Files")) for (auto& r : *l) { cd::Entry e = cd::readEntry(r); const std::string k = upper(e.name); if (listed_.emplace(k, n).second) entry_[k] = e; } } catch (std::exception&) {}
        cd::File x(f_.read(from)); cd::setTint(x.fields, tint.data()); if (auto* l = x.list("Material")) for (auto& r : *l) { cd::Reader q{r.body}; q.i(); q.i(); q.s(); q.s(); cd::Bytes c; for (float t : tint) cd::putF(c, t); if (q.p + 12 <= r.body.size()) std::copy(c.begin(), c.end(), r.body.begin() + long(q.p)); }
        cd::Entry e; const std::string k = upper(stem(from)); auto at = listed_.find(k); if (at != listed_.end()) e = entry_[k]; else { e.path = folder(from); for (char& c : e.path) c = char(tolower(uint8_t(c))); } e.name = to;
        r_.files.add(file, x.build()); copies_[at != listed_.end() ? at->second : "CHARS\\BADGER_FACETEX.CPJ"].push_back(e); return to;
    }
    // How a cape is written into a character file.
    cd::Attachment capeOf(const Cloth& c) {
        const Part* p = c_.part(c.key); if (!p) throw Problem("the game no longer has the cape it uses"); Use u = useOf(*p); if (u.att.empty() || u.att[0].type != 4) throw Problem(p->name + " isn't a cape that moves");
        cd::Attachment a = u.att[0]; moveBy(a, c.offset); if (c.tinted) a.file = copyOf(a.file, c.tint); a.object.clear(); return a;
    }
    static void moveBy(cd::Attachment& a, const float* by) { float m[16]; std::copy_n(a.offset, 16, m); for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) { float x = 0; for (int k = 0; k < 4; k++) x += m[i * 4 + k] * by[k * 4 + j]; a.offset[i * 4 + j] = x; } }
    static bool seeThrough(const tex::Image& im) { for (size_t i = 3; i < im.px.size(); i += 4) if (im.px[i] < 250) return true; return false; }
    // Every face is a small character of its own whose picture is a sheet of 4 x 4 expressions. from: the face to start from.
    void addFace(const std::string& from, const std::string& name, const tex::Image& sheet) { r_.files.add(std::string(kTex) + "FaceTex\\" + name + "_DX11.TEX", tex::encodeDds(sheet, true)); addFace(from, name, name); }
    void addFace(const std::string& from, const std::string& name, const std::string& picture) {
        cd::File x(f_.read(from)); auto* l = x.list("Texture"); if (!l || l->empty()) throw Problem("Faces in this game version have an unexpected layout.");
        cd::Texture t = cd::readTexture((*l)[0]); l->clear(); t.slot = 0; t.path = std::string(kTex) + "FaceTex\\" + picture; l->push_back(cd::make(t));
        r_.files.add("CHARS\\SUPER_CHARACTER\\FACETEX\\FACETEX_" + upper(name) + ".CD", x.build()); faces_.push_back({"chars\\SUPER_CHARACTER\\facetex\\", "FaceTex_" + name});
    }
    const tex::Image& headBehind(const std::string& who) const { static const tex::Image none; auto it = heads.find(who); return it == heads.end() ? none : it->second; }
    std::string faceIcon(const std::string& who, const std::string& usual) { auto it = faceIcons.find(who); const std::string n = it == faceIcons.end() ? "" : iconName("LWSM_part.face_" + who, it->second); return n.empty() ? usual : n; }
    // Whenever a face is put on someone in the character editor, the game puts on the head of the first character that the face belongs to as
    // well. So a face is only shared by characters that have the very same head. Everyone else has it as a face of their own, with their head
    // in the picture.
    static std::string headOf(const NewCharacter& n) {
        auto h = n.parts.find("Head Front"); if (h == n.parts.end() || h->second.key.empty()) return ""; const Choice& c = h->second; std::ostringstream o; o << c.key;
        if (c.recolor) for (float v : c.color) o << ' ' << v; if (c.moved()) { o << " at " << c.scale; for (int i = 0; i < 3; i++) o << ' ' << c.pos[i] << ' ' << c.rot[i]; } return o.str();
    }
    bool needsOwnFace(const Part& p, const NewCharacter& n) const {
        if (c_.pools[size_t(p.pool)].name != "FaceTex") return false;
        auto h = n.parts.find("Head Front"); const Part* q = h == n.parts.end() || h->second.recolor || h->second.moved() ? nullptr : c_.part(h->second.key); if (!q || p.owners.empty()) return true;
        return std::any_of(p.owners.begin(), p.owners.end(), [&](int o) { return std::find(q->owners.begin(), q->owners.end(), o) == q->owners.end(); });
    }
    std::string recolorFace(const Part& p, const Choice& ch, Use& u, const std::string& name, int hash) {
        Spot s{"", p.locator >= 0 ? p.locator : 11, p.layer >= 0 ? p.layer : 5, 0, ""}; std::string from = "CHARS\\SUPER_CHARACTER\\FACETEX\\" + upper(stem(p.main.path)) + ".CD", up = "LWSM_" + name + "_" + std::to_string(++serial_); const std::string icon = faceIcon(name, p.icon);
        try {
            cd::File x(f_.read(from)); auto* l = x.list("Texture"); if (!l || l->empty()) throw Problem("this face has an unexpected layout"); tex::Image im; if (!tex::decode(f_.read(cd::readTexture((*l)[0]).path + "_DX11.TEX"), im)) throw Problem("this face's picture is in an unexpected format");
            change(im, ch, true); putOnHead(im, headBehind(name)); addFace(from, up, im);
        } catch (std::exception& e) { note(p.name + ": " + e.what()); return resource(p.main.path, &s, p.special, p.main.tinted ? &p.main : nullptr, p.icon, p.linked, {hash}, false); }
        for (auto& a : u.att) a.file = "FaceTex_" + up;
        return resource("FaceTex_" + up, &s, "", nullptr, icon, {}, {hash}, false);
    }
    // Applies a new color and placement, and returns the customizer entry for the changed part. now: for a part of the body, what it consists of
    struct Lines { Tinted main; std::vector<Tinted> links; };
    std::string recolor(const Part& p, const Choice& ch, Use& u, const std::string& name, int hash, Lines* now = nullptr) {
        if (c_.pools[size_t(p.pool)].name == "FaceTex") return recolorFace(p, ch, u, name, hash);
        const Pool& pool = c_.pools[size_t(p.pool)]; cd::Color c{ch.color[0], ch.color[1], ch.color[2]}; Tinted t; t.tinted = true; t.tint = cd::toTint(c); std::vector<Tinted> links = p.linked; Spot s{"", p.locator, p.layer, 0, ""};
        if (!pool.body) { std::string path = p.main.path; for (auto& a : u.att) { if (ch.recolor) { a.tint = c; if (a.type == 4) try { const std::string was = a.file; a.file = copyOf(was, {c.r, c.g, c.b}); if (same(stem(path), stem(was))) path = a.file; } catch (std::exception& e) { note(p.name + " keeps its color: " + e.what()); } } if (ch.moved()) moveBy(a, ch.offset); } if (!ch.recolor) t = p.main; return resource(path, p.locator >= 0 ? &s : nullptr, p.special, &t, p.icon, links, {hash}, false); }
        std::map<std::string, std::string> done; Tinted main = p.main;
        auto shortPath = [&](const std::string& full) { std::string k = kTex; return same(full.substr(0, k.size()), k) ? full.substr(k.size()) : full; };
        for (auto& x : u.tex) if (x.slot == 0) {
            auto it = done.find(upper(x.path));
            if (it == done.end()) {
                std::string sub = shortPath(x.path); sub = folder(sub); if (sub.empty() || sub.find(':') != sub.npos) sub = "Body\\";
                std::string to = sub + "LWSM_" + name + "_" + std::to_string(++serial_);
                try { Bytes d = f_.read(x.path + "_DX11.TEX"); if (ch.recolor) recolorTexture(d, ch.color); if (ch.moved()) { tex::Image im; if (!tex::decode(d, im)) throw Problem("one picture is in an unexpected format and stayed where it was"); im = movePicture(im, ch, 1); d = tex::encodeDds(im, seeThrough(im)); } r_.files.add(kTex + to + "_DX11.TEX", d); } catch (std::exception& e) { note(p.name + ": " + e.what()); to = shortPath(x.path); }
                it = done.emplace(upper(x.path), to).first;
            }
            auto swap = [&](Tinted& q) { if (!q.path.empty() && same(q.path, shortPath(x.path))) q.path = it->second; };
            swap(main); for (auto& l : links) swap(l);
            x.path = kTex + it->second;
        }
        if (now) *now = {main, links};
        if (!ch.recolor) return resource(main.path, nullptr, p.special, main.tinted ? &main : nullptr, p.icon, links, {hash}, false);
        std::set<int> texd; for (auto& x : u.tex) if (x.slot == 0) texd.insert(x.material);
        u.mat.erase(std::remove_if(u.mat.begin(), u.mat.end(), [&](const cd::Material& m) { return !texd.count(m.material); }), u.mat.end());
        for (int m : pool.materials) if (!texd.count(m)) u.mat.push_back(solid(m, c));
        if (main.tinted || main.path.empty()) { main.tinted = true; main.tint = t.tint; }
        for (auto& l : links) if (l.tinted) l.tint = t.tint;
        const size_t n = linkCount(pool.name); if (links.size() < n) links.resize(n);
        if (n > 1 && links[0].path.empty()) { links[0].tinted = true; links[0].tint = t.tint; }
        pairUp(pool.name, main, links); if (now) *now = {main, links};
        return resource(main.path, nullptr, p.special, &main, p.icon, links, {hash}, false);
    }
    static bool torso(const Built& b) { return b.part.pool == "Body Front"; }
    std::string pathOf(const Built& b) const { const Spot* s = spotFor(b.part.pool); return s ? std::string(s->dir) + "\\LWSM_" + b.part.id : b.part.pool == "FaceTex" ? "FaceTex_LWSM_" + b.part.id : std::string(pictureDir(b.part.pool)) + "\\LWSM_" + b.part.id; }

    static Bytes picture(const Bytes& skin, const tex::Image& im, int mark) { Bytes o = skin.empty() ? skinOf(im) : skin; if (mark) tex::stamp(o, mark); return o; }
    void addPart(const Built& b, const std::vector<int>& owners, bool open, const std::string& first = "") {  // first: who of them. nobody has it: the models and pictures are there, but nothing in the character editor
        const std::string up = "LWSM_" + b.part.id, icon = owners.empty() || !b.part.pool.compare(0, 5, "Worn ") ? "" : iconName("LWSM_part." + b.part.id, b.icon);
        if (spotFor(b.part.pool)) {
            addModel(kSuper + pathOf(b), b.mesh, picture(b.skin, b.picture, b.mark));
            // Armor is among the hats and back items. Weapons and leggings have no list of their own in the game's character editor.
            const std::string pool = b.part.pool == "Worn Head" ? "Hat" : b.part.pool == "Worn Torso" ? "Torso_Attachment" : b.part.pool; if (pool == "Hand" || !pool.compare(0, 5, "Worn ") || owners.empty()) return;
            if (pool != b.part.pool) { rows_.insert(b.part.id); fresh_[pool] += resource(pathOf(b), spotFor(b.part.pool), object_, nullptr, "LWSM_row." + b.part.id, {}, owners, open); return; }
            fresh_[pool] += resource(pathOf(b), spotFor(pool), object_, nullptr, icon, {}, owners, open); return;
        }
        if (b.part.model) {  // the in-game mod shows its shape, and knows it by the mark on the picture
            if (!b.mark) throw Problem(b.part.name + " has no shape.");
            const std::string p = pathOf(b); r_.files.add(kTex + p + "_DX11.TEX", picture(b.skin, b.picture, b.mark));
            const Lines l = linesOf(b); if (!owners.empty()) fresh_[b.part.pool] += resource(p, nullptr, "", nullptr, icon, l.links, owners, open); return;
        }
        const char* d = pictureDir(b.part.pool); if (!d || b.picture.w < 1) throw Problem(b.part.name + " needs a picture.");
        if (b.part.pool == "FaceTex") {  // a small character of its own whose texture is a sheet of 4 x 4 expressions
            std::string from; for (auto& p : c_.parts) if (c_.pools[size_t(p.pool)].name == "FaceTex" && !p.main.path.empty() && p.main.path.find('\\') == std::string::npos) { std::string n = "CHARS\\SUPER_CHARACTER\\FACETEX\\" + upper(p.main.path) + ".CD"; if (f_.has(n)) { from = n; break; } }
            if (from.empty()) throw Problem("No face in the game files could be used as a starting point.");
            bool sheet = b.picture.w >= 1024 && b.picture.w == b.picture.h; tex::Image out;
            if (sheet) out = tex::resize(b.picture, 1024, 1024);
            else { tex::Image one = tex::resize(b.picture, 256, 256); out.w = out.h = 1024; out.px.resize(1024 * 1024 * 4); for (int y = 0; y < 1024; y++) for (int q = 0; q < 4; q++) memcpy(&out.px[size_t(y * 1024 + q * 256) * 4], &one.px[size_t(y % 256) * 1024], 1024); }
            cutOutFace(out); sheets_[b.part.id] = out; putOnHead(out, headBehind(first)); addFace(from, up, out); faceFrom_ = from; faceOwners_[b.part.id] = owners; Spot s{"", 11, 5, 0, ""};
            if (!owners.empty()) fresh_["FaceTex"] += resource("FaceTex_" + up, &s, "", nullptr, faceIcon(first, icon), {}, owners, open); return;
        }
        const PrintSize s = printSize(b.part.pool); std::string p = pathOf(b); auto save = [&](const std::string& to, const tex::Image& im) { r_.files.add(kTex + to + "_DX11.TEX", tex::encodeDds(tex::resize(im, s.w, s.h), false)); }; save(p, b.picture);
        std::vector<Tinted> l(linkCount(b.part.pool)); if (torso(b)) { save(l[0].path = p + "_back", backOf(b)); } else if (b.part.pool != "Hips") l[0].path = p;  // the first one linked is the back of a torso, or the left arm or leg
        if (!owners.empty()) fresh_[b.part.pool] += resource(p, nullptr, "", nullptr, icon, l, owners, open);
    }
    static Lines linesOf(const Built& b, const std::string& path) { Lines l; l.main.path = path; l.links.resize(linkCount(b.part.pool)); if (b.part.pool != "Hips") l.links[0].path = path + (torso(b) && !b.part.model ? "_back" : ""); return l; }
    Lines linesOf(const Built& b) const { return linesOf(b, pathOf(b)); }
    // The back of a torso is always a picture, just like the front. One without anything on it has the color around the print.
    tex::Image backOf(const Built& b) const {
        if (b.back.w) return b.back;
        const cd::Color c = plainBack(b.picture, c_.seam); tex::Image im; im.w = im.h = 64; for (int i = 0; i < 64 * 64; i++) for (float v : {c.r, c.g, c.b, 1.f}) im.px.push_back(uint8_t(std::lround(std::clamp(v, 0.f, 1.f) * 255)));
        return im;
    }
    Use useOf(const Built& b) {
        Use u;
        if (const Spot* s = spotFor(b.part.pool)) { cd::Attachment a; a.id = s->id; a.type = 0; a.locator = s->locator; a.layer = s->layer; a.file = kSuper + pathOf(b); a.object = object_; u.att.push_back(a); return u; }
        if (b.part.pool == "FaceTex") { cd::Attachment a; a.id = 0x12; a.type = 4; a.locator = 11; a.layer = 5; a.file = pathOf(b); u.att.push_back(a); return u; }
        for (auto& p : c_.pools) if (p.name == b.part.pool) for (int m : p.materials) u.tex.push_back({m, 0, kTex + pathOf(b) + (torso(b) && !b.part.model && m != p.materials[0] ? "_back" : "")});
        return u;
    }
    // Where the game's own items have their models. Paths in the list of items start there.
    std::string itemFolder() const {
        std::string best; int most = 0; for (auto& d : c_.items.folders) { if (d.find("ADDITIONALCONTENT") != d.npos) continue; int n = 0; for (auto it = f_.names.lower_bound(d); it != f_.names.end() && !it->compare(0, d.size(), d) && n < 5000; ++it) n += ends(*it, "_DX11.GSC"); if (n > most) { most = n; best = d; } }
        return best;
    }
    void addItems() {
        const std::string dir = itemFolder(); if (c_.items.main.empty() || dir.empty()) { note("The game's list of items has an unexpected layout, so weapons and armor can't be added to the backpack."); return; }
        std::string add = "\r\n\r\n// Survival Forge\r\n";
        tex::Image clear; clear.w = clear.h = models::kPicture; clear.px.assign(size_t(clear.w) * size_t(clear.h) * 4, 0);
        const Bytes empty = emptySkin();  // the in-game mod puts the item's own picture here while the game reads it (copies.h)
        for (auto& m : items_.models) addCopied(dir + upper(m.file), m.mark, m.mesh, empty);
        for (auto& p : items_.patterns) add += c_.items.variant(*p.like, p.type, items_.models[0].file, object_, "Survival Mode", "", 0);
        for (auto& w : items_.weapons) { const std::string file = "LWSM\\M" + std::to_string(w.mark); addModel(dir + upper(file), w.mesh, picture(w.skin, w.picture, w.mark)); add += c_.items.variant(*w.like, w.type, file, object_, clean(w.name), "", 0); }
        // The places share one empty picture. The in-game mod puts that of the item in while the game reads it (copies.h).
        if (!items_.places.empty()) r_.files.add("ICONS\\LWSM\\I_DX11.TEX", tex::encodeDds(clear, true));
        for (auto& p : items_.places) add += c_.items.variant(*items_.usual, p.type, items_.models[0].file, object_, "Survival Mode", "LWSM\\I", 0);
        edit(c_.items.main, "") += add; r_.items = int(items_.places.size()); r_.folder = dir;
        std::string path = "COLLECTABLES\\COLLECTABLES.CFG"; for (auto& n : f_.names) if (ends(n, "\\COLLECTABLES.CFG") && n.find("ADDITIONALCONTENT") == n.npos) { path = n; break; }
        makeRoom(edit(path, ""), int(items_.places.size() + items_.patterns.size() + items_.weapons.size()));
    }
    void own(const Part& p, int hash) { if (std::find(p.owners.begin(), p.owners.end(), hash) == p.owners.end()) linked_[p.xml][p.end].who.push_back(hash); }
    // The Survivor is there from the start, and so is what they have on: nothing has to be unlocked for that.
    static bool open(std::string& t, size_t from = 0, size_t to = std::string::npos) { const std::string no = "unlocked_by_default=\"false\""; const size_t at = t.find(no, from); if (at == t.npos || at >= to) return false; t.replace(at, no.size(), "unlocked_by_default=\"true\""); return true; }
    static std::string clean(std::string s) { for (char& c : s) if (c == '"' || uint8_t(c) < 32) c = '\''; return s; }

public:
    Builder(const Files& f, const Catalog& c, std::vector<Built> parts, NewItems items) : f_(f), c_(c), built_(std::move(parts)), items_(std::move(items)) {}

    void addCharacter(const NewCharacter& n) {
        const std::string id = "LWSM_" + n.id; const int hash = cd::nameHash(id); if (c_.byHash.count(hash)) throw Problem(n.name + ": please pick a different name.");
        std::vector<std::pair<const Part*, Choice>> picks; std::vector<const Built*> mine; const Character* base = nullptr;
        std::map<std::string, Choice> parts = n.parts; std::vector<std::string> uneven;  // pairs with two different ones
        for (const char* pool : {"Right Arm", "Right Hand", "Right Leg"}) if (auto l = parts.find(leftOf(pool)), r = parts.find(pool); l != parts.end()) { if (!l->second.key.empty() && r != parts.end() && !r->second.key.empty() && (!whole(r->second) && !whole(l->second))) uneven.push_back(pool); else if (r == parts.end() || r->second.key.empty()) parts[pool] = l->second; parts.erase(leftOf(pool)); }
        for (auto& pool : uneven) parts.erase(pool);
        for (auto& p : parts) {
            if (p.second.key.empty()) continue;
            if (!p.second.key.compare(0, 5, "lwsm:")) { for (auto& b : built_) if ("lwsm:" + b.part.id == p.second.key) mine.push_back(&b); continue; }
            const Part* q = c_.part(p.second.key); if (!q) { note(n.name + ": the game files no longer contain one of its parts (" + p.first + ")."); continue; }
            picks.push_back({q, p.second});
            // Some parts (a skeleton's ribs, long skirts) are switches inside the character file, so start from their owner.
            const std::string& pn = c_.pools[size_t(q->pool)].name; bool shape = (q->main.path.empty() && !q->main.tinted && (pn == "Body Front" || pn == "Right Leg" || pn == "Hips")) || pn.find("kirt") != pn.npos || pn.find("Swap") != pn.npos || pn.find("Anims") != pn.npos;
            if (shape && !base && q->owners.size() < 12) for (int h : q->owners) if (auto it = c_.byHash.find(h); it != c_.byHash.end()) if (auto* d = definition(c_.chars[size_t(it->second)]); d && usable(*d)) { base = &c_.chars[size_t(it->second)]; break; }
        }
        for (const char* k : {"Explorer_M", "Builder_60076_A", "Police_M", "Cowboy", "1950s_Mechanic", "Astronaut"}) if (!base) if (auto* q = c_.find(k)) if (auto* d = definition(*q); d && usable(*d)) base = q;
        for (auto& q : c_.chars) if (!base) if (auto* d = definition(q); d && usable(*d)) base = &q;
        if (!base) throw Problem("No character in the game files could be used as a starting point.");
        cd::File d = *definition(*base); const cd::Rec like = d.list("Attachment")->front();
        d.list("Texture")->clear(); d.list("Material")->clear(); d.list("Attachment")->clear(); if (auto* k = d.list("Krawly Texture")) k->clear();
        auto put = [&](const Use& u) { for (auto& t : u.tex) d.list("Texture")->push_back(cd::make(t)); for (auto& m : u.mat) d.list("Material")->push_back(cd::make(m)); for (auto& a : u.att) d.list("Attachment")->push_back(cd::make(a, like)); };
        for (auto& p : picks) { Use u = useOf(*p.first); if (p.second.recolor || p.second.moved() || needsOwnFace(*p.first, n)) { std::string entry = recolor(*p.first, p.second, u, n.id, hash); if (n.hero()) open(entry); if (n.shown()) fresh_[c_.pools[size_t(p.first->pool)].name] += entry; } else if (n.shown()) { own(*p.first, hash); if (n.hero()) linked_[p.first->xml][p.first->end].open = true; } put(u); }
        for (auto* b : mine) {
            Use u = useOf(*b); if (b->part.pool == "FaceTex" && n.shown() && !faceFrom_.empty()) if (auto o = faceOwners_.find(b->part.id); o != faceOwners_.end() && std::find(o->second.begin(), o->second.end(), hash) == o->second.end()) {
                const std::string up = "LWSM_" + b->part.id + "_" + n.id + "_" + std::to_string(++serial_), icon = "LWSM_part." + b->part.id; { tex::Image im = sheets_[b->part.id]; putOnHead(im, headBehind(n.id)); addFace(faceFrom_, up, im); } for (auto& a : u.att) a.file = "FaceTex_" + up;
                Spot s{"", 11, 5, 0, ""}; const bool has = std::any_of(icons_.begin(), icons_.end(), [&](auto& i) { return std::find(i.names.begin(), i.names.end(), icon) != i.names.end(); }); fresh_["FaceTex"] += resource("FaceTex_" + up, &s, "", nullptr, faceIcon(n.id, has ? icon : ""), {}, {hash}, n.hero()); put(u); continue;
            }
            put(u); if (!n.shown()) continue; std::string& x = fresh_[b->part.pool]; size_t at = x.find("\"" + pathOf(*b) + "\""), e = at == x.npos ? at : x.find("    </resource>", at); if (e != x.npos && x.substr(at, e - at).find("\"" + std::to_string(hash) + "\"") == x.npos) x.insert(e, "        <character name=\"" + std::to_string(hash) + "\" />\r\n"); }
        for (auto& pool : uneven) {
            const Pool* q = nullptr; for (auto& x : c_.pools) if (x.name == pool) q = &x; if (!q || q->materials.size() < 2) { note(n.name + ": the left and the right one have to be the same in this version of the game."); continue; }
            Use u[2]; Lines l[2]; std::string icon; bool have[2] = {};
            for (int left = 0; left < 2; left++) {
                const Choice& ch = n.parts.at(left ? leftOf(pool) : pool); if (!ch.key.compare(0, 5, "lwsm:")) { for (auto& b : built_) if ("lwsm:" + b.part.id == ch.key) { u[left] = useOf(b); l[left] = linesOf(b); have[left] = true; if (!left) for (auto& i : icons_) if (std::find(i.names.begin(), i.names.end(), "LWSM_part." + b.part.id) != i.names.end()) icon = "LWSM_part." + b.part.id; } continue; }
                const Part* p = c_.part(ch.key); if (!p) { note(n.name + ": the game files no longer contain one of its parts (" + pool + ")."); continue; }
                u[left] = useOf(*p); l[left] = {p->main, p->linked}; have[left] = true; if (!left) icon = p->icon; if (ch.recolor || ch.moved()) recolor(*p, ch, u[left], n.id, hash, &l[left]);
            }
            if (!have[0] && !have[1]) continue;
            for (int k = 0; k < 2; k++) if (!have[k]) { u[k] = u[!k]; l[k] = l[!k]; }
            // The first material is the right one, the last the left one. In the list the main line is about the right one and the first linked line about the left one.
            Use both; for (int left = 0; left < 2; left++) {
                const int m = left ? q->materials.back() : q->materials[0]; int from = m; auto has = [&](int k) { for (auto& t : u[left].tex) if (t.material == k) return true; for (auto& t : u[left].mat) if (t.material == k) return true; return false; }; if (!has(from)) from = left ? q->materials[0] : q->materials.back();  // the list may only say what one of them looks like
                for (auto t : u[left].tex) if (t.material == from) { t.material = m; both.tex.push_back(t); }
                for (auto t : u[left].mat) if (t.material == from) { t.material = m; both.mat.push_back(t); }
            }
            const size_t k = linkCount(pool); for (auto& x : l) { pairUp(pool, x.main, x.links); if (x.links.size() < k) x.links.resize(k); } Tinted leftOne = l[1].links[0]; if (leftOne.path.empty() && !leftOne.tinted) leftOne = l[1].main; std::vector<Tinted> links = l[0].links; links[0] = leftOne; if (k > 2) links[2] = l[1].links[2];
            put(both); if (n.shown()) fresh_[pool] += resource(l[0].main.path, nullptr, "", l[0].main.tinted ? &l[0].main : nullptr, icon, links, {hash}, n.hero());
        }
        // Armor goes over the head and the back: what is there already would stick through it.
        std::vector<const Built*> worn; for (auto& b : built_) if (std::find(b.wornBy.begin(), b.wornBy.end(), n.id) != b.wornBy.end()) worn.push_back(&b);
        for (auto* b : worn) { const bool head = b->part.pool == "Worn Head"; if (head || b->part.pool == "Worn Torso") { auto* l = d.list("Attachment"); l->erase(std::remove_if(l->begin(), l->end(), [&](const cd::Rec& r) { auto a = cd::readAttachment(r); return head ? a.id == 0 || a.id == 1 || a.locator == 3 : a.id == 9 || a.locator == 9 || (a.locator == 6 && a.layer == 35); }), l->end()); } }
        for (auto* b : worn) put(useOf(*b));
        // A cape comes along with armor, or with a part unless the character has a cape already. There is one place for a cape on a character.
        {
            auto* l = d.list("Attachment"); auto isCape = [](const cd::Rec& r) { const auto a = cd::readAttachment(r); return a.type == 4 && a.locator == 9 && a.layer == 10; }; const Built* from = nullptr; bool armor = false;
            for (auto* b : worn) { armor = armor || b->part.pool == "Worn Torso"; if (!b->capes.empty()) from = b; } if (!from && !armor && std::none_of(l->begin(), l->end(), isCape)) for (auto* b : mine) if (!b->capes.empty()) from = b;
            if (from) try {
                cd::Attachment a = capeOf(from->capes[0]); r_.worn.tagged = r_.worn.tagged || from->capes[0].material; std::set<int> used; for (auto& r : *l) used.insert(cd::readAttachment(r).id);
                for (int id : {9, 21, 22, 20, 19, 17, 16, 15, 14, 13, 12, 11, 10}) if (!used.count(id)) { a.id = id; break; }  // two things in one place would push each other out
                l->push_back(cd::make(a, like));
            } catch (std::exception& e) { note(n.name + "'s cape: " + e.what()); }
        }
        // The game puts what is on a character into numbered places, one after the other, and most places only hold one thing: whatever goes
        // into one takes out what was there. So everything gets a place of its own, or of two boots only the last one stays. The game has a
        // few dozen, and whatever has a number beyond those is just left where it is.
        { std::set<int> used; int next = kFreePlace; for (auto& r : *d.list("Attachment")) if (int id = cd::readAttachment(r).id; !used.insert(id).second) { while (!used.insert(next).second) next++; cd::moveTo(r, next); } }
        // The layers of what the starting character doesn't wear are off in its file: armor, capes, mostly hats. A hat may leave the hair under it off.
        // If the setting can't be found here, the in-game mod switches them on.
        { uint64_t on = 0; for (auto& r : *d.list("Attachment")) if (const int l = cd::readAttachment(r).layer; l >= 0 && l < 64) on |= 1ull << l; if (on >> 13 & 1) on &= ~(1ull << 12); try { if (on) cd::showLayers(d.fields, on); } catch (std::exception&) {} }
        if (const Character* mv = c_.find(n.moves); mv && mv != base) if (auto* m = definition(*mv)) if (auto* from = m->list("Animation Sets"); from && !from->empty()) {
            auto* to = d.list("Animation Sets"); to->clear();
            for (auto& r : *from) { cd::Rec q{"Character Anim Set Reference", {}}; cd::Reader x{r.body}; std::string s = x.s(); cd::put(q.body, 0); cd::putS(q.body, s); q.body.push_back(x.c()); q.body.push_back(x.c()); to->push_back(q); }
        }
        r_.files.add(kDir + upper(id) + ".CD", d.build()); minifigs_.push_back({"chars\\MINIFIG\\LWSM\\", id});

        // Behaviour.
        const std::string tag = "lwsm_name_" + n.id; const Character *w = c_.find(n.weapon), *v = c_.find(n.voice); if (!v) v = base;
        const std::string icon = portraits.count(n.id) ? iconName("LWSM_" + n.id, portraits[n.id]) : "";
        std::string t = "txt_file \"Chars\\TemplateCharacters\\MinifigTemplate_standard\"\r\n\r\nname_override_tag " + tag + "\r\nicon_override \"" + (icon.empty() ? "GenericMinifig" : icon) + "\"\r\n\r\nhit_points " + std::to_string(n.health) + "\r\ncombat_damage_points " + std::to_string(n.damage) + "\r\n\r\n";
        if (n.mood == HOSTILE || n.mood == FIGHTS_BACK) {
            t += "Ability \"LWSM_" + n.id + "_Fight\"\r\n";
            abilities_ += "ability_start \"LWSM_" + n.id + "_Fight\"\r\n" + (n.mood == HOSTILE ? "\tsubability \"AggressiveBehaviour\"\r\n" : "") + "\tsubability \"SolidarityBehaviour\"\r\n\tsubability \"FightReaction\"\r\n";
            if (n.mood == HOSTILE) { abilities_ += "\tsubability_start \"PreferredOpponents\"\r\n"; for (auto& who : playerCharacters()) abilities_ += "\t\tAddOpponentType = \"" + who + "\", WatchRange = 8, AttackRange = 2\r\n"; abilities_ += "\tsubability_end\r\n"; }
            abilities_ += "\tsubability_start \"DropLootAbility\"\r\n\t\tmin_coins_to_drop = 100\r\n\t\tmax_coins_to_drop = 300\r\n\tsubability_end\r\nability_end\r\n\r\n";
        } else t += "Ability \"FriendlyInteractions\"\r\nAbility \"CiviInteraction\"\r\nAbility \"BboredInteraction\"\r\n";
        t += "Ability \"GenericAmbientCharacter\"\r\n";
        if (n.hearts && !n.hero()) {
            const auto& look = hearts::kLooks[n.hearts]; const std::string icon = "Icons\\HUD\\"; t += "Ability \"LWSM_" + n.id + "_Hearts\"\r\n"; int missing = 0;
            const std::string rules = hearts::rules(n.hurts, n.hit, c_.hearts, c_.items, [&](const std::string& i) { return ownItems.count(i) != 0; }, missing);
            if (rules.empty() && !n.hurts.empty()) note(n.name + ": nothing that can hurt them exists any more, so everything does.");
            abilities_ += "ability_start \"LWSM_" + n.id + "_Hearts\"\r\n\tsubability_start \"OverheadHealth\"\r\n\t\tFullHeartTexture = \"" + icon + look.full + ".TEX\"\r\n\t\tHalfHeartTexture = \"" + icon + look.half + ".TEX\"\r\n\t\tTransHeartTexture = \"" + icon + look.empty + ".TEX\"\r\n\tsubability_end\r\n";
            if (!rules.empty()) abilities_ += "\tsubability_start \"ItemControlledDamageModifier\"\r\n\t\tDefaultDamage = 0\r\n" + rules + "\tsubability_end\r\n";
            abilities_ += "ability_end\r\n\r\n";
        }
        // Only characters with an inventory get items at all, and they use them in a fight when they know how to.
        std::string mine_; if (!n.weapon.compare(0, 5, "item:")) for (auto& x : items_.weapons) if (x.id == n.weapon.substr(5)) mine_ = x.type;
        if ((w && !w->items.empty()) || !n.weapon.compare(0, 5, "game:") || !mine_.empty() || !n.maybe[sm::WEAPON].empty()) t += "Ability \"HasInventory\"\r\nAbility \"CanUseMeleeWeapons\"\r\nAbility \"CanShoot\"\r\n";
        if (!mine_.empty()) t += "\r\nclear_default_items\r\ndefault_item " + mine_ + " always_got held\r\n";
        else if (w && !w->items.empty()) t += "\r\nclear_default_items\r\n" + w->items;
        else if (!n.weapon.compare(0, 5, "game:")) { std::string i = n.weapon.substr(5); t += "\r\nclear_default_items\r\ndefault_item " + (i.find(' ') == i.npos ? i : "\"" + i + "\"") + " always_got held\r\n"; if (!c_.items.find(i)) note(n.name + ": the game no longer has the item " + i + "."); }
        t += "\r\n" + v->voice; r_.files.add(kDir + upper(id) + ".TXT", t);

        std::string nm = clean(n.name); csv_ += "\"" + tag + "\",\"All\",\"Char\""; for (int i = 0; i < 24; i++) csv_ += ",\"" + nm + "\""; csv_ += "\r\n";
        collect_ += "collect \"" + id + "\" " + (n.id == "survivor" ? "UnlockedByDefault no_progress" : n.cost() <= 0 ? "locked no_progress" : "locked buy_in_shop " + std::to_string(n.cost()) + " no_progress") + " owning_set_path \"icons/hud/logo_minifigures.tex\" customiser_parts\r\n";
        if (n.spawns) for (auto& th : themes_) if (n.themes.empty() ? th != "Empty" && th != "Developer" && !firstWorld(th) : std::find(n.themes.begin(), n.themes.end(), th) != n.themes.end()) spawnIn_[th].push_back({id, howCommon(n.weight), !n.themes.empty()});
        r_.added.push_back(id);
    }
    bool whole(const Choice& c) const { const Part* p = c_.part(c.key); return p && p->both(); }
    static bool usable(const cd::File& d) { return d.list("Material") && d.list("Texture") && d.list("Attachment") && !d.list("Attachment")->empty() && d.list("Animation Sets"); }
    static bool hasSpot(cd::File& d, int locator) { for (auto& r : *d.list("Attachment")) if (cd::readAttachment(r).locator == locator) return true; return false; }
    std::vector<std::string> playerCharacters() const { std::vector<std::string> v; for (int i = 1; i <= 20; i++) v.push_back((i < 10 ? "Custom_0" : "Custom_") + std::to_string(i)); v.push_back("LWSM_survivor"); v.push_back("Astronaut"); v.push_back("IntergalacticGirl"); return v; }

    Result build(const std::vector<NewCharacter>& people) {
        // A new part belongs to the characters that have it and that the player can meet, and is locked until one of them is unlocked. What
        // the Survivor has on is the player's from the start. A part that nobody has isn't in the character editor at all.
        auto add = [&](const Built& b) {
            std::vector<int> who; bool open = false, face = b.part.pool == "FaceTex"; std::string head, first; for (auto& p : people) { if (!p.shown()) continue; bool has = (!p.hero() && std::find(b.wornBy.begin(), b.wornBy.end(), p.id) != b.wornBy.end()); for (auto& c : p.parts) has = has || c.second.key == "lwsm:" + b.part.id; if (has && face) { if (who.empty()) head = headOf(p), first = p.id; else if (headOf(p) != head) continue; } if (has) who.push_back(cd::nameHash("LWSM_" + p.id)); open = open || (has && p.hero()); }
            addPart(b, who, open, first);
        };
        themes_ = c_.themes; addBiomes();
        if (!built_.empty() || !items_.places.empty() || !items_.weapons.empty() || !items_.bases.empty()) { base_ = findTemplate(f_); object_ = base_->object; }
        for (auto it = built_.begin(); it != built_.end();) try { add(*it); ++it; } catch (std::exception& e) { note(it->part.name + ": " + e.what()); it = built_.erase(it); }
        try { addBases(); } catch (std::exception& e) { note(std::string("Armor can't be put on characters: ") + e.what()); }
        if ((!items_.places.empty() && !items_.models.empty()) || !items_.weapons.empty()) addItems();
        for (auto& p : people) try { addCharacter(p); } catch (std::exception& e) { note(p.name + ": " + e.what()); }

        for (auto& x : linked_) {  // existing parts learn about the characters that use them
            std::string& t = edit(x.first, ""); for (auto it = x.second.rbegin(); it != x.second.rend(); ++it) { std::string add; for (int h : it->second.who) add += "    <character name=\"" + std::to_string(h) + "\" />\r\n    "; size_t at = it->first - 11; if (t.compare(at, 11, "</resource>")) { note("The customizer list has an unexpected layout."); continue; } t.insert(at, add); if (it->second.open) if (const size_t from = t.rfind("<resource ", at); from != t.npos) open(t, from, t.find('>', from)); }
        }
        std::string& xml = edit(Catalog::kMainXml, "");
        for (auto& p : fresh_) { size_t at = xml.find("<resource_pool name=\"" + p.first + "\">"), e = at == xml.npos ? at : xml.find("</resource_pool>", at); if (e == xml.npos) xml += "\r\n<resource_pool name=\"" + p.first + "\">\r\n" + p.second + "</resource_pool>\r\n"; else xml.insert(e, p.second); }
        if (!collect_.empty()) { edit("CHARS\\COLLECTION.TXT", "") += "\r\n\r\n// Survival Forge\r\n" + collect_; }
        if (!csv_.empty()) { std::string& t = edit("STUFF\\TEXT\\PATCH.CSV", "\xEF\xBB\xBF\"LABEL\",\"PLATFORM\",\"TYPE\",\"ENGLISH\",\"AMERICAN\",\"FRENCH\",\"GERMAN\",\"SPANISH\",\"ITALIAN\",\"DANISH\",\"JAPANESE\",\"RUSSIAN\",\"HUNGARIAN\",\"CZECH\",\"POLISH\",\"FRENCH CANADIAN\",\"SWEDISH\",\"NORWEGIAN\",\"BR PORTUGUESE\",\"DUTCH\",\"PORTUGUESE\",\"KOREAN\",\"CHINESE SIMPLIFIED\",\"MEXICAN\",\"CHINESE TRADITIONAL\",\"TURKISH\",\"ARABIC\"\r\n"); if (!t.empty() && t.back() != '\n') t += "\r\n"; t += csv_; }
        if (!abilities_.empty()) { r_.files.add("ABILITIES\\LWSM_CHARACTERS.TXT", abilities_); edit("ABILITIES\\ABILITIES.TXT", "") += "\r\ntxt_file \"abilities/lwsm_characters.txt\"\r\n"; }
        for (auto& s : spawnIn_) {
            std::string& t = edit("STUFF\\TERRAFORM\\THEMES\\" + upper(s.first) + ".TXT", ""); size_t at = std::string::npos, p = 0;
            for (auto& l : lines(t)) { size_t next = std::min(t.find('\n', p), t.size() - 1) + 1; if (at == t.npos && same(noComment(l), "Characters")) at = next; else if (at == p && noComment(l) == "{") { at = next; std::string add = spawnText(s.second, usualWeight(t)); t.insert(at, add); at = 0; break; } else if (at == p && noComment(l).empty()) at = next; p = next; }
            if (at != 0 && std::any_of(s.second.begin(), s.second.end(), [](auto& x) { return x.chosen; })) note("New characters can't be placed in " + pretty(s.first) + ": its file has an unexpected layout.");
        }
        for (auto& x : capes) try { const cd::Attachment a = capeOf(x.second); capes::Cape k; k.owner = x.first; k.file = a.file; k.locator = a.locator; k.layer = a.layer; k.same = x.second.same; std::copy_n(a.offset, 16, k.offset); r_.worn.all.push_back(k); } catch (std::exception& e) { note("A cape: " + std::string(e.what()) + "."); }
        if (!minifigs_.empty()) list("CHARS\\BADGER_MINIFIG.CPJ", minifigs_);
        for (auto& e : faces_) copies_["CHARS\\BADGER_FACETEX.CPJ"].push_back(e);
        for (auto& l : copies_) list(l.first.c_str(), l.second);
        for (auto& t : text_) if (!f_.has(t.first) || f_.readText(t.first) != t.second) r_.files.add(t.first, t.second);
        addIcons(); return std::move(r_);
    }
    std::vector<std::pair<std::string, Cloth>> capes;                    // what the in-game mod puts on the player, by what it belongs to
    std::vector<biome::NewBiome> biomes; std::map<std::string, tex::Image> biomeIcons;
    std::map<std::string, tex::Image> portraits;                         // the icons of the characters
    void list(const char* path, const std::vector<cd::Entry>& add) { cd::File x(f_.read(path)); auto* l = x.list("Char Def Files"); if (!l) throw Problem("The game's character list has an unexpected layout."); for (auto& e : add) l->push_back(cd::make(e, "CharDef File")); r_.files.add(path, x.build()); }
};
}  // namespace content
