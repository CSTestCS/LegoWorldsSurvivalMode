// The game's own items (weapons, tools and everything else a character can carry), read from its Items.txt files, and
// where the game keeps the model of an item or a character part. Included by content.h, after Files.
#pragma once

namespace content {
struct GameItem {
    enum Kind { WEAPON, TOOL, WORN, OTHER };
    std::string id, label, scene, object, reference; int price = 0, damage = 0, blast = 0; std::set<std::string> flags;
    std::vector<std::string> block;  // its lines in the game's file, for making variants
    std::string package;             // where the extra content it belongs to is, or empty
    int kind = OTHER;
    bool gear() const { return kind == WEAPON || kind == TOOL; }
};
inline const char* const kItemKinds[] = {"weapon", "tool", "worn", "item"};

// Splits a line of the game's text files: words, and "quoted words" that may hold spaces.
inline std::vector<std::string> words(const std::string& l) {
    std::vector<std::string> v; for (size_t i = 0; i < l.size();) { if (isspace(uint8_t(l[i])) || l[i] == '=' || l[i] == ',') { i++; continue; } if (l[i] == '"') { size_t e = l.find('"', i + 1); if (e == l.npos) e = l.size(); v.push_back(l.substr(i + 1, e - i - 1)); i = e + 1; continue; } size_t e = i; while (e < l.size() && !isspace(uint8_t(l[e])) && l[e] != '"' && l[e] != '=' && l[e] != ',') e++; v.push_back(l.substr(i, e - i)); i = e; }
    return v;
}
inline std::string slashes(std::string p) { for (char& c : p) if (c == '/') c = '\\'; if (!p.compare(0, 3, "..\\")) p.erase(0, 3); return upper(p); }

struct GameItems {
    std::vector<GameItem> all; std::vector<std::string> folders; std::string main; int listed = 0;  // main: the file that lists the rest. listed: how many items that has, the extra content's not counted
    const GameItem* find(const std::string& id) const { for (auto& i : all) if (same(i.id, id)) return &i; return nullptr; }

    std::vector<const GameItem*> basis(const GameItem& like) const { std::vector<const GameItem*> from{&like}; while (from.size() < 8 && !from.back()->reference.empty()) { const GameItem* b = find(from.back()->reference); if (!b || std::find(from.begin(), from.end(), b) != from.end()) break; from.push_back(b); } return from; }
    // Whether the game lets the player have one, without rules of its own about when.
    bool collectable(const GameItem& i) const {
        bool can = false; for (auto* b : basis(i)) for (auto& raw : b->block) { const std::string l = upper(noComment(raw)); can = can || l.find("ITEMCANBECOLLECTED") != l.npos; for (const char* x : {"ITEMDEFAULTCOLLECTED", "GOLDBRICKSUNLOCKITEM", "DONT_SHOW_ITEM_INVENTORY", "ENTITLEMENTID", "FIRST_PERSON_ITEM_TYPE"}) if (l.find(x) != l.npos) return false; }
        return can;
    }

    bool says(const GameItem& i, std::initializer_list<const char*> any) const { for (auto* b : basis(i)) for (auto& raw : b->block) { const std::string l = upper(noComment(raw)); for (const char* x : any) if (l.find(x) != l.npos) return true; } return false; }
    // Whether it fires something, by the game's own word for it or by what it builds on.
    bool shoots(const GameItem& i) const {
        for (auto* b : basis(i)) { for (const char* k : {"ACTUALGUN", "BOLT_TYPE", "BOLTTYPE", "BOLT_TYPE2", "BOLTTYPE2", "SPECIAL_BOLT_TYPE"}) if (b->flags.count(k)) return true; const std::string n = upper(b->id); for (const char* k : {"REFGUN", "REFPISTOL", "REFRIFLE", "REFBOW", "REFCROSSBOW", "ZOOKA", "LAUNCHER", "CANNON", "BLASTER", "PISTOL", "RIFLE"}) if (n.find(k) != n.npos) return true; }
        return false;
    }
    // How much of the player's health it gives back when it is eaten, in percent. A gun that is named after a carrot isn't one.
    // Names of things are a poor guide, so without the game calling it food, all of the name has to sound like it.
    int food(const GameItem& i) const { if (shoots(i)) return 0; bool said = false; for (auto* b : basis(i)) said = said || upper(b->id).find("FOOD") != std::string::npos; return std::max(sm::foodValue(i.id, !said), sm::foodValue(i.label, !said)); }
    // Things that turn into something else when they are used, like the eggs of dragons.
    static bool hatches(const GameItem& i) { const std::string n = upper(i.id); for (size_t p = 0; (p = n.find("EGG", p)) != n.npos; p += 3) if ((!p || !isalpha(uint8_t(i.id[p - 1])) || isupper(uint8_t(i.id[p]))) && (p + 3 >= n.size() || !islower(uint8_t(i.id[p + 3])))) return true; return false; }
    // Whether the player has a number of them, and one less with each that is used: what is thrown, blows up or is drunk. The game's word for
    // that isn't enough, because it is also on things that never get fewer, like a pickaxe.
    bool counted(const GameItem& i) const {
        if (!says(i, {"ITEMCANBECOLLECTED_CONSUMABLE"})) return false;
        if (i.blast > 0 && !shoots(i)) return true;
        for (auto* b : basis(i)) if (upper(b->id).find("THROW") != std::string::npos && !shoots(i)) return true;
        const std::string n = upper(i.id + " " + i.label); for (const char* k : {"BOMB", "DYNAMITE", "GRENADE", "EXPLOSIVE", "TNT", "FIREWORK", "FIRECRACKER", "POTION", "SNOWBALL", "BALLOON", "FLARE", "LANDMINE"}) if (n.find(k) != n.npos) return !shoots(i);
        return false;
    }
    // What the others only build on, or stand for something else.
    static bool basic(const GameItem& i) { const std::string& n = i.id; if (n.size() > 3 && !upper(n).compare(0, 3, "REF") && isupper(uint8_t(n[3])) && !isupper(uint8_t(n[1]))) return true; return !upper(n).compare(0, 7, "GENERIC") || !upper(n).compare(0, 5, "LWSM_") || upper(n).find("_ANIMS") != n.npos || !upper(n).compare(0, 11, "FIRSTPERSON"); }
    // What the player keeps once they have it: every weapon, tool and piece of armor, and everything else they can hold. Not what they have a
    // number of, like bombs and food, nor the game's own tools, nor how things look while the player sees through the character's eyes.
    bool lasting(const GameItem& i) const {
        if (sm::gamesTool(i.id) || basic(i) || counted(i) || food(i) || hatches(i)) return false;
        return i.gear() || (says(i, {"ITEMCANBECOLLECTED", "ITEMDEFAULTCOLLECTED", "GOLDBRICKSUNLOCKITEM"}) && !says(i, {"DONT_SHOW_ITEM_INVENTORY"}));
    }

    // What else a character can hold. The game never gives it to the player, but it can be made. Not what the others only build on.
    bool makeable(const GameItem& i) const {
        if (lasting(i) || i.kind == GameItem::WORN || i.block.empty() || sm::gamesTool(i.id) || basic(i) || counted(i) || food(i) || hatches(i)) return false;
        return true;
    }

    // A new item that is used exactly like an existing one: its lines, with what it builds on written out, and its own name, model
    // and picture. Only the mod's own chest loot hands it out.
    std::string variant(const GameItem& like, const std::string& type, const std::string& scene, const std::string& object, const std::string& label, const std::string& icon, int price) const {
        const auto from = basis(like);
        std::string o = "item_type " + type + "\r\n{\r\n";
        for (size_t i = from.size(); i--;) { int level = 0; for (size_t k = 1; k < from[i]->block.size(); k++) {
            const std::string l = noComment(from[i]->block[k]); if (l.empty()) continue;
            if (l == "{" && !level) { level++; continue; } if (l == "}" && level == 1) break;
            for (char c : l) level += c == '{' ? 1 : c == '}' ? -1 : 0;
            const auto w = words(l); const std::string key = w.empty() ? "" : upper(w[0]), all = upper(l); bool mine = key.empty(); for (const char* x : {"REFERENCE", "OBJ", "SCN", "SCN_PATH", "TXT_FILE", "NAME", "ICON", "ALIAS", "PRICE", "ENTITLEMENTID", "FIRST_PERSON_ITEM_TYPE"}) mine = mine || key == x;
            for (const char* x : {"ITEMCANBECOLLECTED", "ITEMDEFAULTCOLLECTED", "GOLDBRICKSUNLOCKITEM", "DONT_SHOW_ITEM_INVENTORY", "DONTCOLLECTITEMFROMCHESTS"}) mine = mine || all.find(x) != all.npos;
            if (!mine) o += "\t" + l + "\r\n";
        } }
        return o + "\tobj " + object + "\r\n\tscn \"" + scene + "\"\r\n\tname \"" + label + "\"\r\n\tprice " + std::to_string(price) + "\r\n" + (icon.empty() ? "" : "\ticon \"" + icon + "\"\r\n") + "\tItemAbility Always \"ItemCanBeCollected\"\r\n\tItemAbility Always \"DontCollectItemFromChests\"\r\n}\r\n";
    }

    static int kindOf(const GameItem& i) {
        const std::string n = "_" + upper(i.id) + "_" + upper(i.object) + "_" + upper(i.label) + "_"; auto any = [&](std::initializer_list<const char*> l) { for (const char* k : l) if (n.find(k) != n.npos) return true; return false; };
        auto flag = [&](std::initializer_list<const char*> l) { for (const char* k : l) if (i.flags.count(k)) return true; return false; };
        if (flag({"GLOVES", "SPECS", "SHOES", "ARMOUR"})) return GameItem::WORN;
        if (any({"SHOVEL", "SPADE", "PICKAXE", "PICK_AXE", "PICK AXE", "JACKHAMMER", "JACK_HAMMER", "PNEUMATIC", "DRILL", "DETECTOR", "FISHING", "WRENCH", "SPANNER", "SCREWDRIVER", "BROOM", "TORCH", "LANTERN", "WATERING", "GRAPPL", "TELESCOPE", "BINOCULAR", "CHAINSAW", "SCREW_DRIVER", "GLIDER", "PARACHUTE", "JETPACK"}) || flag({"TORCH", "PADDLE", "SONAR"})) return GameItem::TOOL;
        if (i.damage > 0 || i.blast > 0 || flag({"SWORD", "SPEAR", "SHARP", "BLUNT", "HAMMER", "ACTUALGUN", "LIGHTSABRE", "BOLT_TYPE", "BOLTTYPE", "MAX_AMMO"})) return GameItem::WEAPON;
        if (any({"SWORD", "_AXE", "AXE_", "GUN", "_BOW", "PISTOL", "RIFLE", "CANNON", "ZOOKA", "LASER", "BLASTER", "_CLUB", "_MACE", "STAFF", "WAND", "DAGGER", "KNIFE", "BOMB", "DYNAMITE", "GRENADE", "WHIP", "CROSSBOW", "TRIDENT", "SCYTHE", "SABRE", "SPEAR", "HAMMER", "KATANA", "HALBERD", "LANCE", "TORPEDO", "ROCKET", "LAUNCHER", "SCIMITAR", "CUTLASS", "NUNCHUCK", "SHURIKEN"})) return GameItem::WEAPON;
        return GameItem::OTHER;
    }
    void read(const Files& f, const std::string& file, const std::string& package, std::set<std::string>& done, int depth) {
        if (depth > 8 || !done.insert(file).second) return;
        std::string t = f.readText(file); GameItem now; bool named = false; int level = 0;
        for (auto& raw : lines(t)) {
            std::string l = noComment(raw); if (l.empty()) continue;
            if (named) now.block.push_back(raw);
            for (char c : l) if (c == '{') level++; else if (c == '}') { if (--level <= 0) { level = 0; if (named) { all.push_back(now); now = {}; named = false; } } }
            auto w = words(l); if (w.empty()) continue;
            std::string k = upper(w[0]); auto text = [&] { return w.size() > 1 ? w[1] : std::string(); };
            if (k == "ITEM_TYPE") { now = {}; now.id = text(); now.package = package; named = !now.id.empty(); level = l.find('{') != l.npos ? 1 : 0; now.block = {raw}; continue; }
            if (k == "TXT_FILE" && !named) { std::string p = slashes(text()); for (auto& at : {package + p, p}) if (f.has(at)) { read(f, at, package, done, depth + 1); break; } continue; }
            if (k == "SCN_PATH") { std::string p = slashes(text()); if (!p.empty() && p.back() != '\\') p += '\\'; for (auto& at : {package + p, p}) if (std::find(folders.begin(), folders.end(), at) == folders.end()) folders.push_back(at); continue; }
            if (!named || k[0] == '{' || k[0] == '}') continue;
            auto number = [&] { return w.size() > 1 ? std::clamp(int(std::strtod(w[1].c_str(), nullptr) + .5), 0, 1000000) : 0; };
            if (k == "OBJ") now.object = text(); else if (k == "SCN") now.scene = text(); else if (k == "NAME") now.label = text(); else if (k == "PRICE") now.price = number(); else if (k == "DAMAGE") now.damage = number(); else if (k == "EXPLOSION_DAMAGE") now.blast = number(); else if (k == "REFERENCE") now.reference = text();
            now.flags.insert(k);
        }
    }
    void load(const Files& f, const std::map<std::string, std::string>& texts, std::vector<std::string>& notes) {
        std::vector<std::string> roots; if (f.has("CHARS\\ITEMS.TXT")) roots.push_back(main = "CHARS\\ITEMS.TXT");
        for (auto& n : f.names) if (ends(n, "\\CHARS\\ITEMS.TXT")) roots.push_back(n);
        std::set<std::string> done; for (auto& r : roots) try { read(f, r, r.substr(0, r.size() - 15), done, 0); } catch (std::exception& e) { notes.push_back(e.what()); }
        for (auto& i : all) listed += i.package.empty();
        // The game keeps the first item of a name. An item can build on another one.
        std::map<std::string, size_t> at; std::vector<GameItem> once; for (auto& i : all) if (at.emplace(upper(i.id), once.size()).second) once.push_back(i); all = std::move(once);
        for (auto& i : all) { std::string from = i.reference; for (int k = 0; k < 8 && !from.empty(); k++) { auto p = at.find(upper(from)); if (p == at.end() || &all[p->second] == &i) break; const GameItem& b = all[p->second]; if (i.object.empty()) i.object = b.object; if (i.scene.empty()) i.scene = b.scene; if (i.label.empty()) i.label = b.label; if (!i.price) i.price = b.price; if (!i.damage) i.damage = b.damage; if (!i.blast) i.blast = b.blast; i.flags.insert(b.flags.begin(), b.flags.end()); from = b.reference; } }
        std::map<std::string, int> uses; for (auto& i : all) { auto t = texts.find(upper(i.label)); i.label = t != texts.end() ? t->second : ""; if (i.label.empty()) i.label = nice(i.id); i.kind = kindOf(i); uses[upper(i.label)]++; }
        for (auto& i : all) if (uses[upper(i.label)] > 1 && !same(i.label, nice(i.id))) i.label += " (" + nice(i.id) + ")";
        std::stable_sort(all.begin(), all.end(), [](const GameItem& a, const GameItem& b) { return a.kind != b.kind ? a.kind < b.kind : upper(a.label) < upper(b.label); });
    }
    // SOME_NAME and SomeName both become "Some Name".
    static std::string nice(const std::string& s) {
        std::string o; bool lower = std::any_of(s.begin(), s.end(), [](char c) { return islower(uint8_t(c)); });
        for (size_t i = 0; i < s.size(); i++) { char c = s[i]; bool start = o.empty() || o.back() == ' '; if (c == '_' || c == ' ') { if (!start) o += ' '; continue; } if (lower && i && isupper(uint8_t(c)) && islower(uint8_t(s[i - 1]))) { o += ' '; start = true; } o += start ? char(toupper(uint8_t(c))) : lower ? c : char(tolower(uint8_t(c))); }
        return trim(o);
    }
};

// --- Finding models -----------------------------------------------------------------------------------------------------------
struct ModelFile { std::string file, object, picture; bool tinted = false; cd::Color tint; };  // file: with .GSC or .GHG. picture: a .TEX to use instead of the model's own
class ModelFinder {
    const Files& f_; std::map<std::string, std::vector<std::string>> byName_;  // "HAT_X_DX11.GSC" -> where it is
public:
    explicit ModelFinder(const Files& f) : f_(f) { for (auto& n : f.names) if (ends(n, ".GSC") || ends(n, ".GHG") || ends(n, ".CD")) byName_[n.substr(n.rfind('\\') + 1)].push_back(n); }
    std::string named(const std::string& file) const { auto it = byName_.find(file); if (it == byName_.end()) return ""; for (auto& n : it->second) if (n.find("SUPER_CHARACTER\\") != n.npos) return n; return it->second[0]; }
    std::string model(const std::string& base) const { for (const char* e : {"_DX11.GSC", "_DX11.GHG", ".GSC", ".GHG"}) if (f_.has(base + e)) return base + e; return ""; }

    // Many hats, hairs, skirts and capes are small characters of their own: a .CD that names a model, an object in it and a picture.
    ModelFile fromCharacter(const std::string& path, int depth = 0) const {
        cd::File x(f_.read(path)); ModelFile m; std::vector<std::string> s; const Bytes& b = x.fields; size_t after = 0;
        for (size_t p = 0; p + 5 < b.size();) { uint32_t n = cd::le(b, p); bool ok = n > 1 && n < 260 && p + 4 + n <= b.size() && !b[p + 3 + n]; for (uint32_t k = 0; ok && k + 1 < n; k++) ok = b[p + 4 + k] >= 32 && b[p + 4 + k] < 127; if (ok) { s.emplace_back(b.begin() + long(p + 4), b.begin() + long(p + 3 + n)); p += 4 + n; if (!after && same(s.back(), "idle")) after = p; } else p++; }
        if (after && after + 19 <= b.size()) { cd::Color c; float* q[] = {&c.r, &c.g, &c.b}; bool ok = true; for (size_t k = 0; k < 3; k++) { uint32_t v = cd::le(b, after + 7 + k * 4); memcpy(q[k], &v, 4); ok = ok && *q[k] >= 0 && *q[k] <= 1; } if (ok && (c.r < 1 || c.g < 1 || c.b < 1)) { m.tinted = true; m.tint = c; } }  // its own color comes seven bytes after the name of its idle animation
        for (size_t i = 0; i < s.size() && m.file.empty(); i++) if (s[i].find_first_of("\\/") != s[i].npos) { m.file = model(slashes(s[i])); if (m.file.empty()) m.file = named(stem(slashes(s[i])) + "_DX11.GSC"); if (m.file.empty()) m.file = named(stem(slashes(s[i])) + "_DX11.GHG"); if (!m.file.empty() && i + 1 < s.size() && s[i + 1].find_first_of("\\/") == s[i + 1].npos) m.object = s[i + 1]; }
        if (m.file.empty()) m.file = model(path.substr(0, path.size() - 3));
        for (auto& n : s) if (m.file.empty()) m.file = model(folder(path) + upper(n));
        if (auto* l = x.list("Texture")) for (auto& r : *l) { auto t = cd::readTexture(r); if (t.slot == 0 && !t.path.empty()) { m.picture = slashes(t.path) + "_DX11.TEX"; if (f_.has(m.picture)) break; m.picture.clear(); } }
        if (auto* l = x.list("Material"); !m.tinted && l && !l->empty()) { m.tinted = true; m.tint = cd::readMaterial((*l)[0]).tint[0]; }
        if (m.file.empty() && depth < 3) if (auto* l = x.list("Attachment")) for (auto& r : *l) { auto a = cd::readAttachment(r); if (a.file.empty()) continue; try { ModelFile in = part(a.file, a.object, depth + 1); if (in.picture.empty()) in.picture = m.picture; return in; } catch (std::exception&) {} }
        if (m.file.empty()) {  // it shares the shape of its kind, like all plain capes do: the model in its folder with the most similar name
            std::string dir = folder(path), me = stem(path); size_t best = 0; for (auto& n : f_.names) if (!n.compare(0, dir.size(), dir) && n.find('\\', dir.size()) == n.npos && (ends(n, "_DX11.GHG") || ends(n, "_DX11.GSC"))) { std::string o = stem(n); size_t k = 0; while (k < o.size() && k < me.size() && o[k] == me[k]) k++; if (k * 100 - std::min<size_t>(o.size(), 99) > best && k > 2) { best = k * 100 - std::min<size_t>(o.size(), 99); m.file = n; } }
        }
        if (m.file.empty()) throw Problem("no model was found for " + stem(path));
        return m;
    }
    // path as the customizer or a character file writes it: a model below Super_Character, or the name of a small character.
    ModelFile part(const std::string& path, const std::string& object, int depth = 0) const {
        std::string p = slashes(path); ModelFile m; m.object = object;
        for (auto& at : {"CHARS\\SUPER_CHARACTER\\" + p, p}) { m.file = model(at); if (!m.file.empty()) return m; if (f_.has(at + ".CD")) return fromCharacter(at + ".CD", depth); }
        std::string n = stem(p), c = named(n + ".CD"); if (!c.empty()) return fromCharacter(c, depth);
        for (const char* e : {"_DX11.GSC", "_DX11.GHG"}) if (std::string x = named(n + e); !x.empty()) { m.file = x; return m; }
        throw Problem("no model was found for " + stem(p));
    }
    ModelFile item(const GameItem& i, const std::vector<std::string>& folders) const {
        ModelFile m; m.object = i.object; std::string s = slashes(i.scene); if (s.empty()) s = upper(i.object); else if (s.back() == '\\') s += upper(i.object); if (ends(s, ".GSC")) s.resize(s.size() - 4);
        for (auto& d : folders) if (m.file = model(d + s); !m.file.empty()) return m;
        for (auto& d : {std::string("CHARS\\MISC\\ITEMS\\"), std::string()}) if (m.file = model(d + s); !m.file.empty()) return m;
        for (auto& n : {stem(s + ".x"), upper(i.object)}) for (const char* e : {"_DX11.GSC", "_DX11.GHG"}) if (m.file = named(n + e); !m.file.empty()) return m;
        throw Problem("no model was found for " + i.label);
    }
};
}  // namespace content
