// The player's armor as models that the game itself puts on characters: in its character editor, and on characters that come with armor
// now and then. Part of native.cpp.
//
// Forge stores one model for each piece of armor, and the game's list of parts has an entry for it in every material: "Survival\LWSM_<item in a
// material>_<piece>". When the game looks for such a file it gets the stored one, and while it reads it the few bytes that make a model
// its own are filled in, the way copies.h does it for the backpack. The icons work the same way: one empty one is stored.
#pragma once

namespace outfits {
struct Row { std::string def; int material = 0, piece = 0, base = 0, mark = 0; };        // base: the stored model. 0: this one has a file of its own
static std::mutex g_m; static std::map<std::string, Row> g_rows; static std::map<int, const Row*> g_marks; static std::map<int, sm::Shape> g_bases; static std::vector<std::string> g_ids; static std::set<std::string> g_own;
static std::string g_object;                                                             // what the models are called in their files
static int g_next = 0x8000; static bool g_made; static size_t g_picture;                 // the numbers below are those of what is in the backpack. picture: where it starts in the file of an empty icon
static std::string upper(std::string s) { for (char& c : s) c = char(toupper(uint8_t(c))); return s; }
static std::string rowId(const std::string& def, int material, int piece) { return sm::heldId(def + "|" + sm::gMaterials[size_t(material)].id) + "_" + models::kPieceIds[piece]; }
static void load(const sm::Standins& in) {
    for (auto& b : in.bases) g_bases[b.number] = b;
    for (auto& l : in.looks) if (l.second.piece != models::HAND) g_own.insert(l.second.def + "|" + std::to_string(l.second.material) + "|" + std::to_string(l.second.piece));
    g_object = in.object; g_picture = size_t(in.row);
}
static void make() {  // g_m held. As soon as the first one is asked for, because the materials are known by then
    if (g_made) return;
    g_made = true;
    for (auto& b : g_bases) for (int m = 0; m < sm::materialCount(); m++) { Row r{b.second.def, m, b.second.piece, b.first, 0}; if (g_own.count(r.def + "|" + std::to_string(m) + "|" + std::to_string(r.piece))) r.base = 0; g_rows[upper(rowId(r.def, m, r.piece))] = r; }
    if (!g_rows.empty()) logLine("%zu pieces of armor can be worn in any of %d materials", g_bases.size(), sm::materialCount());
}
static Row* row(const std::string& id) { make(); auto it = g_rows.find(upper(id)); return it == g_rows.end() ? nullptr : &it->second; }  // g_m held
static bool find(const std::string& id, Row& r) { std::lock_guard<std::mutex> l(g_m); Row* x = row(id); if (x) r = *x; return x; }
static int marked(Row& r) {  // g_m held. The number its texture has, so that it can be told apart from all others when it is drawn
    if (!r.mark && g_next < 0x10000) { r.mark = g_next++; g_marks[r.mark] = &r; if (r.base) scene::addLook(r.mark, {r.material, r.piece, r.def}); }
    return r.mark;
}
static bool byMark(int mark, Row& r) { std::lock_guard<std::mutex> l(g_m); auto it = g_marks.find(mark); if (it == g_marks.end()) return false; r = *it->second; return true; }

// What a path is about. stored: the file it really is.
struct Asked { Row row; copies::Name name; std::string stored; };
static bool parse(const char* path, Asked& a) {
    if (!path) return false;
    const char* at = nullptr; for (const char* p = path; *p; p++) if (*p == '\\' || *p == '/') at = p; if (!at || (at[1] | 32) != 'l') return false;
    const std::string file = upper(at + 1); if (file.compare(0, 5, "LWSM_")) return false;
    const size_t end = file.rfind("_DX11."); if (end == file.npos) return false;
    std::lock_guard<std::mutex> l(g_m); Row* r = row(file.substr(5, end - 5)); if (!r || !r->base || !marked(*r)) return false;
    a.row = *r; a.name.model = r->base; a.name.copy = r->mark; a.name.scene = file.compare(end, file.npos, "_DX11.GSC") == 0; a.name.textures = file.compare(end, file.npos, "_DX11.NXG_TEXTURES") == 0;
    a.stored = std::string(path, size_t(at - path)) + *at + "LWSM" + *at + "M" + std::to_string(r->base) + (at + 1 + end); return true;
}
// "icons\LWSM\R<number>.tsh"
static std::string sheet(const char* name) {
    static const char kIcon[] = "LWSM_ROW."; const std::string n = upper(name); if (n.compare(0, 9, kIcon)) return "";
    std::lock_guard<std::mutex> l(g_m); Row* r = row(n.substr(9)); return r && marked(*r) ? "icons\\LWSM\\R" + std::to_string(r->mark) + ".tsh" : "";
}
static bool parseSheet(const char* path, Asked& a) {
    if (!path) return false;
    const char* at = nullptr; for (const char* p = path; *p; p++) if (*p == '\\' || *p == '/') at = p; if (!at || at - path < 5 || (at[1] | 32) != 'r' || at[2] < '0' || at[2] > '9') return false;
    std::string folder = upper(std::string(at - 4, 4)); if (folder != "LWSM") return false;
    const char* end = at + 2; while (*end >= '0' && *end <= '9') end++; if (*end != '_' && *end != '.') return false;
    a.name.copy = atoi(at + 2); if (!byMark(a.name.copy, a.row)) return false; a.stored = std::string(path, size_t(at + 1 - path)) + "ROW" + end; return true;
}
// The item in its material, on a sheet of icons with only that. from, n: what was read of the file.
static void icon(const Row& r, int mark, size_t from, uint8_t* to, size_t n) {
    static std::mutex m; static std::map<int, tex::Bytes> all; std::lock_guard<std::mutex> l(m); auto it = all.find(mark);
    if (it == all.end()) { sm::ItemDef d; { std::lock_guard<std::mutex> g(g_lock); const sm::ItemDef* x = g_game.def(r.def); if (!x) return; d = *x; } if (all.size() > 200) all.clear(); it = all.emplace(mark, scene::iconFile(d, r.material)).first; }
    const tex::Bytes& b = it->second; if (!g_picture || b.empty()) return;
    const size_t at = std::max(from, g_picture), end = std::min(from + n, g_picture + b.size()); if (at < end) memcpy(to + (at - from), &b[at - g_picture], end - at);
}
}  // namespace outfits
