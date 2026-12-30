// The game's file formats, tried on a tiny made-up "game": no real game data is needed or included.
#define STB_IMAGE_IMPLEMENTATION
#include <random>
#include "../src/copies.h"
#include "../src/studio.h"
using namespace content;
static int failed = 0;
#define CHECK(x) do { if (!(x)) { failed++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

struct Out { Bytes b; Out& be(uint32_t v, int n = 4) { while (n--) b.push_back(uint8_t(v >> (8 * n))); return *this; } Out& f(float x) { uint32_t v; memcpy(&v, &x, 4); return be(v); } Out& t(const char* s, size_t n) { b.insert(b.end(), s, s + n); return *this; } Out& zero(size_t n) { b.resize(b.size() + n); return *this; } };
static Bytes block(const char* name, const Bytes& body) { Bytes o; cd::put(o, uint32_t(8 + strlen(name) + 1 + body.size())); cd::putS(o, name); o.insert(o.end(), body.begin(), body.end()); return o; }
static void add(Bytes& o, const Bytes& x) { o.insert(o.end(), x.begin(), x.end()); }
static Bytes str(const std::string& s) { Bytes o; cd::putS(o, s); return o; }
static Bytes definition(const std::vector<std::string>& comps) {  // an empty character file or character list
    const std::vector<std::string> classes = {"Root", "Character Texture", "Character Material", "Character Attachment", "Character Anim Set Reference", "CharDef File"}; Bytes o, v; cd::put(v, 0x30); add(o, block("StreamInfo", v)); add(o, block("TypeList", v));
    Bytes l; cd::put(l, uint32_t(classes.size())); for (auto& c : classes) { Bytes x = str(c); if (c == "Root") { Bytes k; cd::put(k, uint32_t(comps.size())); for (auto& n : comps) add(k, block("Comp", str(n))); add(x, block("Components", k)); } add(l, block("Class", x)); }
    add(o, block("ClassList", l)); cd::put(o, 7); Bytes r; cd::put(r, 0); r.push_back(42); for (size_t i = 0; i < comps.size(); i++) { Bytes n; cd::put(n, 0); add(r, block("OLST", n)); }
    Bytes b; cd::put(b, 1); b.push_back(0); b.push_back(0); add(b, block("MOBJ", r)); add(o, block("OLST", b)); return o;
}
static const std::vector<std::string> kLists = {"Animation Sets", "Texture", "Krawly Texture", "Material", "Attachment"};
static cd::Rec attachment(const cd::Attachment& a) { cd::Attachment none; Bytes b; cd::Rec like{"Character Attachment", {}}; Bytes& q = like.body; for (int i = 0; i < 4; i++) cd::put(q, 0); q.push_back(0); for (int i = 0; i < 20; i++) cd::put(q, 0); q.push_back(1); cd::putS(q, ""); q.push_back(0); cd::putS(q, ""); for (int i = 0; i < 31; i++) q.push_back(uint8_t(i)); return cd::make(a, like); }
// The settings of a character, as in the game's files: points in space take 12 or 16 bytes, and hats, armor and capes are off.
static Bytes settings(size_t point) {
    Bytes f(5); for (int i = 0; i < 7; i++) cd::putS(f, i ? "" : "model"); f.push_back(1); f.push_back(0); cd::putS(f, "cam"); for (float v : {1.f, 1.f, 1.f, 0.f, 0.f, 0.f, 0.f, 1.f}) cd::putF(f, v); cd::putS(f, "joint"); f.push_back(0);
    for (size_t i = 0; i < 2 * point / 4; i++) cd::putF(f, i % 4 == 3 ? 0.f : 1.5f); for (float v : {0.f, 0.f, 0.f, .5f, 1.f}) cd::putF(f, v); cd::put(f, 6); cd::put(f, 0); cd::putF(f, .2f); for (int i = 0; i < 64; i++) cd::putF(f, i < 60 ? 1.f : 0.f); cd::put(f, 1); cd::put(f, 1 | 1 << 5 | 1 << 12); cd::put(f, 0);
    for (int i = 0; i < 6; i++) cd::put(f, 0); return f;
}
static uint64_t layersOf(const cd::File& d) { const size_t p = cd::layersAt(d.fields); uint64_t m = 0; for (size_t i = 0; i < 8; i++) m |= uint64_t(d.fields[p + i]) << (8 * i); return m; }
static Bytes person(const std::string& look, cd::Color skin) {
    cd::File d(definition(kLists)); cd::Rec an{"Character Anim Set Reference", {}}; cd::put(an.body, 0); cd::putS(an.body, "Anims_" + look); an.body.push_back(0); an.body.push_back(0); d.list("Animation Sets")->push_back(an);
    d.list("Texture")->push_back(cd::make(cd::Texture{3, 0, "Chars\\Super_Character_Texture\\Body\\" + look})); cd::Material m; m.material = 1; m.tint[0] = skin; d.list("Material")->push_back(cd::make(m));
    cd::Attachment h; h.type = 0; h.locator = 3; h.layer = 13; h.file = "Chars\\Super_Character\\Hat\\Cap"; h.object = "cap"; d.list("Attachment")->push_back(attachment(h)); d.fields = settings(look == "Pirate" ? 16 : 12); return d.build();
}
static const uint8_t kId[16] = {9, 8, 7, 6, 5, 4, 3, 2, 1, 2, 3, 4, 5, 6, 7, 8};
static Bytes model() {  // one triangle, facing its normals. Like the game's files it says how long it is, and has 128 more bytes after that.
    Out o; o.be(8).t(".CC4HSER", 8).be(0).be(1).t("\0\0\0\1LBTN\0\0\0\0default_string\0thing\0", 33); o.b.insert(o.b.end(), kId, kId + 16); o.t("HSEM", 4).be(0xaf).be(1).be(0).be(2);
    const float p[3][3] = {{0, 0, 0}, {.1f, 0, 0}, {0, .1f, 0}};
    o.be(1).be(0x100).be(3).t("DXTV", 4).be(0xa9).be(1).t("\0\6\0", 3).zero(6); for (auto& v : p) for (int k = 0; k < 4; k++) { uint16_t h = gsc::toHalf(k < 3 ? v[k] : 1); o.b.push_back(uint8_t(h)); o.b.push_back(uint8_t(h >> 8)); } o.zero(4);
    o.be(1).be(0x100).be(3).t("DXTV", 4).be(0xa9).be(3).t("\1\10\0\2\11\4\5\5\10", 9).zero(6); for (int i = 0; i < 3; i++) o.t("\200\200\377\377\377\377\377\377\0\0\0\0", 12); o.zero(4);
    o.be(0).be(1).be(0x100).be(3).be(2).t("\0\0\1\0\2\0", 6); size_t t = o.b.size(); o.zero(70); auto put = [&](size_t at, uint32_t v) { for (int i = 0; i < 4; i++) o.b[t + at + size_t(i)] = uint8_t(v >> (24 - 8 * i)); }; put(4, 3); put(14, 3); auto vec = [&](size_t at, float x, float y, float z, float w) { Out v; v.f(x).f(y).f(z).f(w); std::copy(v.b.begin(), v.b.end(), o.b.begin() + long(at)); }; vec(t + 34, .05f, .05f, 0, 1); vec(t + 50, .05f, .05f, .01f, 0);
    o.t("ROTV", 4).be(1).f(.05f).f(.05f).f(0).f(600).t("ROTV", 4).be(1).f(.05f).f(.05f).f(.01f).f(std::sqrt(.0051f)); uint32_t size = uint32_t(o.b.size() - 16); for (int i = 0; i < 4; i++) o.b[12 + size_t(i)] = uint8_t(size >> (24 - 8 * i)); return o.zero(128).b;
}
// Reads a model the way the game does: from start to end, one mesh field after the other, and never past the size the file states.
static bool gameReads(const Bytes& d, size_t rest) {  // rest: what follows the mesh in the file the model was made from
    auto u = [&](size_t p) { return p + 4 > d.size() ? 0xffffffffu : uint32_t(d[p]) << 24 | uint32_t(d[p + 1]) << 16 | uint32_t(d[p + 2]) << 8 | d[p + 3]; };
    size_t head = size_t(u(0)) + 4, end = head + 4 + u(head); if (end + 128 != d.size()) return false;
    const char tag[] = "HSEM"; size_t p = size_t(std::search(d.begin(), d.end(), tag, tag + 4) - d.begin()) + 4; if (u(p) != 0xaf) return false; uint32_t n = u(p + 4); p += 8;
    while (n--) {
        if (u(p) >= 0x40000000) return false; uint32_t buffers = u(p + 4), verts = 0; p += 8;
        while (buffers--) {
            if (u(p) != 1) return false; verts = u(p + 8); if (memcmp(&d[p + 12], "DXTV", 4)) return false; uint32_t c = u(p + 20), stride = 0; p += 24;
            for (; c--; p += 3) { int t = d[p + 1]; stride += t <= 4 ? uint32_t(t) * 4 : t == 6 ? 8 : 4; }
            p += 6 + size_t(stride) * verts + 4; if (p > end) return false;
        }
        if (u(p) || u(p + 4) != 1 || u(p + 16) != 2) return false; uint32_t count = u(p + 12); p += 20; for (uint32_t i = 0; i < count; i++) if (p + i * 2 + 2 > end || uint32_t(d[p + i * 2] | d[p + i * 2 + 1] << 8) >= verts) return false;
        p += size_t(count) * 2; if (p + 70 > end || u(p) || u(p + 4) != count || u(p + 14) != verts || u(p + 22) || u(p + 26)) return false; p += 70;  // the last two: bones and shapes, none
    }
    return p + rest == end;
}
static tex::Image flat(int s, uint8_t r, uint8_t g, uint8_t b) { tex::Image i; i.w = i.h = s; for (int k = 0; k < s * s; k++) i.px.insert(i.px.end(), {r, g, b, 255}); return i; }
static Bytes textures(const tex::Image& im) { Out o; o.t("\0\0\0\0.CC4TSXTROTV", 16).be(1); o.b.insert(o.b.end(), kId, kId + 16); o.zero(3).be(5, 2).t("thing", 5).zero(9); add(o.b, tex::encodeDds(im, false)); return o.zero(4).b; }

// A body file with the smallest possible pieces: one square per part, the way the game lays them out.
static Bytes bodyFile() {
    Bytes o = bytes("junk"); auto be = [&](uint32_t v) { for (int k = 24; k >= 0; k -= 8) o.push_back(uint8_t(v >> k)); }; auto zeros = [&](size_t n) { o.insert(o.end(), n, 0); }; const std::vector<std::string> bones = {"Character", "Hips", "Spine2", "Head", "LeftArm", "RightArm", "LeftHand", "RightHand", "LeftUpLeg", "RightUpLeg"};
    be(uint32_t(bones.size())); for (auto& b : bones) { o.push_back(0); o.push_back(uint8_t(b.size() + 1)); add(o, bytes(b)); o.push_back(0); zeros(76); o.push_back(&b == &bones[0] ? 255 : 0); o.push_back(0); }
    { const float at[][3] = {{0, .16f, 0}, {0, .11f, 0}, {0, .24f, 0}, {0, .3f, 0}, {.06f, .26f, 0}, {-.06f, .26f, 0}, {.1f, .18f, 0}, {-.1f, .18f, 0}, {.04f, .11f, 0}, {-.04f, .11f, 0}}; for (int inverse = 0; inverse < 2; inverse++) { add(o, bytes("ROTV")); be(uint32_t(bones.size())); for (auto& a : at) for (int k = 0; k < 16; k++) { float f = k % 5 ? 0.f : 1.f; if (k > 11 && k < 15) f = inverse ? -a[k - 12] : a[k - 12]; uint32_t v; memcpy(&v, &f, 4); be(v); } } }
    struct P { int bone; float x, y, z; }; const std::vector<P> parts = {{3, 0, .35f, .03f}, {3, 0, .35f, -.03f}, {2, 0, .2f, .03f}, {2, 0, .2f, -.03f}, {4, .1f, .2f, 0}, {5, -.1f, .2f, 0}, {6, .1f, .15f, 0}, {7, -.1f, .15f, 0}, {0, 0, 0, 0}, {8, .04f, .05f, 0}, {9, -.04f, .05f, 0}, {8, .04f, .05f, 0}, {3, 9, 9, 9}};
    add(o, bytes("HSEM")); be(0xafu); be(uint32_t(parts.size())); bool first = true;
    for (size_t n = 0; n < parts.size(); n++) {
        be(0u); be(1u);
        if (first) {
            zeros(8); be(uint32_t(parts.size() * 4)); add(o, bytes("DXTV")); be(0xa9u); be(6u); for (int a : {0, 6, 0, 1, 8, 8, 5, 5, 12, 7, 5, 16, 9, 7, 20, 10, 8, 24}) o.push_back(uint8_t(a));
            zeros(6); for (auto& p : parts) for (int i = 0; i < 4; i++) { for (float f : {p.x + .01f * float(i & 1), p.y + .01f * float(i >> 1), p.z, 1.f}) { uint16_t h = gsc::toHalf(f); o.push_back(uint8_t(h)); o.push_back(uint8_t(h >> 8)); } for (int b : {128, 128, 255, 0}) o.push_back(uint8_t(b)); for (float f : {float(i & 1), float(i >> 1), 0.f, 0.f}) { uint16_t h = gsc::toHalf(f); o.push_back(uint8_t(h)); o.push_back(uint8_t(h >> 8)); } for (int b : {0, 0, 0, 0, 255, 0, 0, 0}) o.push_back(uint8_t(b)); }
        } else { be(0xC0000005u); zeros(4); }
        zeros(8); if (first) { zeros(8); be(6u); zeros(4); for (int i : {0, 1, 2, 2, 1, 3}) { o.push_back(uint8_t(i)); o.push_back(0); } } else { be(0xC0000006u); zeros(4); }
        first = false; size_t tail = o.size(), nb = parts[n].bone ? 2 : 0; be(0u); be(n % 2 ? 6u : 3u); be(uint32_t(n * 4)); zeros(2); be(4u); zeros(4); be(uint32_t(nb)); if (nb) { o.push_back(uint8_t(parts[n].bone)); o.push_back(255); } zeros(tail + 70 + nb - o.size());
    }
    zeros(100); return o;
}
// A cape as the game has it: a small character with nothing but settings, which say what moves it and what color it is.
static Bytes capeFile(float r, float g, float b, const std::string& skeleton = "CAPE") {
    cd::File x(definition({"Animation Sets", "Layer Special"})); Bytes f; cd::put(f, 0); f.push_back(0); for (const std::string& n : {std::string(), std::string(), std::string(), std::string(), std::string(), skeleton, std::string("idle")}) cd::putS(f, n);
    f.push_back(1); f.push_back(0); cd::putS(f, ""); for (float v : {r, g, b, 1.f}) cd::putF(f, v); for (int i = 0; i < 40; i++) f.push_back(uint8_t(i * 7)); x.fields = f; return x.build();
}
static void writeGame(const fs::path& dir) {
    dat::Writer w; auto res = [](const char* path, const char* more, const char* owner) { return std::string("    <resource path=\"") + path + "\" " + more + " icon_path=\"\" unlocked_by_default=\"false\">\r\n        <character name=\"" + std::to_string(cd::nameHash(owner)) + "\" />\r\n    </resource>\r\n"; };
    for (const char* n : {"Cowboy", "Pirate"}) { std::string c = std::string("chars\\minifig\\") + n + "\\" + n; w.add(c + ".cd", person(n, {.9f, .7f, .2f})); w.add(c + ".txt", std::string("txt_file \"x\"\r\nname_override_tag tag_") + n + "\r\nAbility \"JetpackFlight\"\r\nSFX_Hurt ouch\r\n"); w.add(std::string("chars\\super_character_texture\\body\\") + n + "_dx11.tex", tex::encodeDds(flat(64, 40, 60, 200), false)); }
    w.add("chars\\minifig\\custom\\custom_01.cd", person("Cowboy", {1, 1, 1})); w.add("chars\\minifig\\custom\\custom_01.txt", std::string("Ability \"Walks\"\r\nAbility \"JetpackFlight\"\r\n"));
    w.add("chars\\templatecharacters\\minifigtemplate_standard.txt", std::string("Ability \"JetpackFlight\" // up\r\nAbility \"Walks\"\r\n")); w.add("abilities\\characters\\flying.txt", std::string("ability_start \"JetpackFlight\"\r\nability_end\r\n")); w.add("abilities\\abilities.txt", std::string("txt_file \"abilities/characters/flying.txt\"\r\n"));
    w.add(Catalog::kMainXml, "<resource_pool name=\"Body Front\">\r\n" + res("Body\\Cowboy", "", "Cowboy") + res("Body\\Pirate", "", "Pirate") + "</resource_pool>\r\n<resource_pool name=\"Hat\">\r\n" + res("Hat\\Cap", "locator_id=\"3\" layer_id=\"13\" special_name=\"cap\"", "Pirate") + "</resource_pool>\r\n<resource_pool name=\"Right Arm\">\r\n    <resource path=\"Arm\\Cowboy\" icon_path=\"\" unlocked_by_default=\"false\">\r\n        <linked_resource path=\"Arm\\Cowboy_L\" />\r\n        <character name=\"" + std::to_string(cd::nameHash("Cowboy")) + "\" />\r\n    </resource>\r\n    <resource path=\"\" tint=\"-16776961\" icon_path=\"\" unlocked_by_default=\"false\">\r\n        <character name=\"" + std::to_string(cd::nameHash("Pirate")) + "\" />\r\n    </resource>\r\n</resource_pool>\r\n");
    for (const char* n : {"cowboy", "cowboy_l"}) w.add(std::string("chars\\super_character_texture\\arm\\") + n + "_dx11.tex", tex::encodeDds(flat(64, 20, strlen(n) > 6 ? 200 : 90, 60), false));
    w.add("chars\\badger_minifig.cpj", definition({"Char Def Files"})); w.add("chars\\badger_facetex.cpj", definition({"Char Def Files"})); w.add("chars\\collection.txt", std::string("collect \"Cowboy\" locked\r\n"));
    w.add("stuff\\text\\text.csv", std::string("\"ITEM_SWORD\",\"All\",\"Game\",\"Knight's Sword\",\"x\"\r\n\"TAG_COWBOY\",\"All\",\"Char\",\"Rancher\"\r\n\"CELLTYPE_MATERIAL_DirtyRust\",\"All\",\"Game\",\"Dirty Old Rust\",\"x\"\r\n\"CELLTYPE_MATERIAL_BlueSand\",\"All\",\"Game\",\"Blue Sand\",\"x\"\r\n\"CELLTYPE_MATERIAL_OCTAVE1_C\",\"All\",\"Game\",\"Note C\",\"x\"\r\n\"CELLTYPE_COLOUR_AIR\",\"All\",\"Game\",\"Air\",\"x\"\r\n\"CELLTYPE_COLOUR_LEGOBRICK_SOLID_Black\",\"All\",\"Game\",\"Very Black\",\"x\"\r\n"));
    w.add("chars\\super_character\\super_minifig\\super_minifig_dx11.ghg", bodyFile()); w.add("stuff\\terraform\\biomes\\rusty.txt", std::string("Surface = #DirtyRust // #Lava\r\nBelow \"BlueSand\"\r\nName Sand\r\n")); w.add("stuff\\celltypes.txt", std::string("CellType BlueSand\r\n{\r\n\tcolour 20 40 200\r\n}\r\nCellType Lava\r\n{\r\n\tcolour 0 0 1\r\n}\r\n"));
    { int k = 0; for (const char* m : {"grass", "sand", "mud", "stone", "lava", "ice", "snow", "bluesand", "dirtyrust"}) { uint8_t g = uint8_t(30 + 3 * k++); w.add(std::string("gui\\paint_") + m + "_dx11.tex", tex::encodeDds(!strcmp(m, "grass") ? flat(64, 90, 160, 50) : flat(64, g, g, g), false)); } } w.add("gui\\box_brick_dx11.tex", tex::encodeDds(flat(64, 200, 10, 10), false)); w.add("stuff\\terraform\\themes\\index.txt", std::string("Desert.txt\r\nPirateStarterTheme.txt 100000 NotInCustom\r\n")); w.add("stuff\\terraform\\themes\\piratestartertheme.txt", std::string("Characters\r\n{\r\n\tAddCharacter = \"Pig\"\r\n\tEndCharacter\r\n}\r\n")); w.add("stuff\\terraform\\themes\\desert.txt", std::string("Name x\r\nCharacters\r\n{\r\n\tAddCharacter = \"Cowboy\"\r\n\t\tWeight = 3\r\n\tEndCharacter\r\n\tAddCharacter = \"Pirate\" // no weight is 1\r\n\tEndCharacter\r\n}\r\n"));
    w.add("chars\\super_character\\hat\\cap_dx11.gsc", model()); w.add("chars\\super_character\\hat\\cap_dx11.nxg_textures", textures(flat(16, 9, 90, 9))); w.add("chars\\misc\\items\\cookie_dx11.gsc", model()); w.add("chars\\misc\\items\\cookie_dx11.nxg_textures", textures(flat(16, 9, 9, 9))); w.add("chars\\misc\\items\\cookie_dx11.pc_shaders", std::string("shaders"));
    w.add("collectables\\collectables.cfg", std::string("; NumOfCollectableInstancesInMemoryPool 7\r\nNumOfCollectableInstancesInMemoryPool\t1400\t; most\r\nNumOfCollectableInstancesInSavePool BASE 1000\r\nNumOfCollectableInstancesInSavePool DLC 50\r\n"));
    w.add("chars\\items.txt", std::string("scn_path \"../chars/misc/items/\"\r\ntxt_file \"chars/weapons.txt\" // more\r\nitem_type Cookie\r\n{\r\n\tobj cookie\r\n\tname ITEM_COOKIE\r\n}\r\n"));
    w.add("chars\\weapons.txt", std::string("ITEM_TYPE SWORD_KNIGHT\r\n{\r\n\tobj Sword\r\n\tscn Sword_Knight\r\n\tdamage 4\r\n\tsword\r\n\tname ITEM_SWORD\r\n\tprice 500\r\n}\r\nitem_type SWORD_GOLD\r\n{\r\n\treference SWORD_KNIGHT\r\n\tprice 900\r\n}\r\nitem_type PickaxeA\r\n{\r\n\tobj Pick\r\n\tscn Tools\\\r\n}\r\nitem_type RAYGUN\r\n{\r\n\tobj nowhere\r\n\tactualgun\r\n}\r\nitem_type SWORD_KNIGHT\r\n{\r\n\tdamage 9\r\n}\r\n"));
    for (const char* m : {"sword_knight", "tools\\pick"}) { w.add(std::string("chars\\misc\\items\\") + m + "_dx11.gsc", model()); w.add(std::string("chars\\misc\\items\\") + m + "_dx11.nxg_textures", textures(flat(16, 200, 100, 9))); }
    w.add("chars\\misc\\items\\discoverybrick_dx11.gsc", model());
    {   // worlds and what they grow from
        const std::string t = "stuff\\terraform\\"; std::string land = biome::kPlainLand; w.add(t + "biomes\\definitions\\plains.txt", land + "DefaultTheme \"Desert\" 1.0\r\nIconFileName \"ThemeIcon_Plains\"\r\n");
        w.add(t + "biomes\\groups\\index.txt", std::string("BiomeGroup SingleBiome_Plains 1.0 Tier1SingleBiomeGroup")); w.add(t + "biomes\\groups\\allbiomes.txt", std::string("Version 0\r\nAddBiome\r\n{\r\n\tType = \"Plains\"\r\n}\r\n")); w.add(t + "biomes\\groups\\genericandsignaturebiomes.txt", std::string("Version 0\r\n"));
        w.add(t + "biomes\\galaxymapbiomecolours.txt", std::string("Version 0\r\nBiome\r\n{\r\n\tName = \"Plains\"\r\n\tColour = < 51, 102, 204 >\r\n\tWaterColour = < 15, 130, 225 >\r\n}\r\n"));
        w.add(t + "worldtypes.txt", std::string("Version 0\r\nWorldType \"small\" // one\r\n{\r\n\tShortName = \"F\"\r\n\tSize = 50\r\n\tBiomeGroup = \"Tier3SingleBiomeGroup\"\r\n}\r\nWorldType \"race\"\r\n{\r\n\tShortName = \"U\"\r\n}\r\n"));
    }
    w.add("chars\\super_character_texture\\lego_colours\\solid_brightteal_dx11.tex", tex::encodeDds(flat(16, 0, 170, 170), false));
    w.add("icons\\hud\\icon brickbybrick_dx11.tex", tex::encodeDds(flat(64, 1, 200, 3), true));
    Bytes d = w.build("x"); std::fill(d.begin() + 8, d.begin() + 12, 0); sm::writeFile(dir / "GAME0.DAT", text(d));
    // Extra content, which has its own folders inside its own file.
    dat::Writer x; const std::string at = "additionalcontent\\classicspace\\"; x.add(at + "chars\\minifig\\spaceman\\spaceman.cd", person("Spaceman", {.9f, .1f, .1f})); x.add(at + "chars\\minifig\\spaceman\\spaceman.txt", std::string("name_override_tag tag_spaceman\r\nSFX_Hurt ouch\r\n")); x.add(at + "chars\\super_character_texture\\body\\spaceman_dx11.tex", tex::encodeDds(flat(64, 200, 0, 0), false));
    x.add(at + Catalog::kMainXml, "<resource_pool name=\"Hat\">\r\n" + res("Hat\\SpaceHelmet", "locator_id=\"3\" layer_id=\"13\" special_name=\"spacehelmet\"", "Spaceman") + "</resource_pool>\r\n"); x.add(at + "chars\\super_character\\hat\\spacehelmet_dx11.gsc", model()); x.add(at + "chars\\super_character\\hat\\spacehelmet_dx11.nxg_textures", textures(flat(16, 200, 9, 9)));
    x.add(at + "stuff\\text\\text.csv", std::string("\"TAG_SPACEMAN\",\"All\",\"Char\",\"Classic Spaceman\"\r\n\"ITEM_LANCE\",\"All\",\"Game\",\"Power Lance\"\r\n")); x.add(at + "chars\\items.txt", std::string("scn_path \"../chars/misc/items/\"\r\nitem_type SPACE_LANCE\r\n{\r\n\tobj Lance\r\n\tscn Space_Lance\r\n\tdamage 6\r\n\tsword\r\n\tname ITEM_LANCE\r\n}\r\n")); x.add(at + "chars\\misc\\items\\space_lance_dx11.gsc", model()); x.add(at + "chars\\misc\\items\\space_lance_dx11.nxg_textures", textures(flat(16, 9, 9, 200)));
    d = x.build("x"); std::fill(d.begin() + 8, d.begin() + 12, 0); sm::writeFile(dir / "DLC4.DAT", text(d));
}

// Capes on armor, on parts and on characters are the game's own capes: copies that only differ in color, next to the model.
static void capesTest() {
    const fs::path dir = fs::temp_directory_path() / ("lwsm_capes_test_" + std::to_string(std::random_device{}())), mod = dir / "SurvivalMode"; for (const char* n : {"characters", "parts", "items"}) fs::create_directories(mod / n); writeGame(dir); auto quiet = [](const std::string&) {};
    try {
        {
            dat::Writer w; Files f; f.open(dir); std::string x = f.readText(Catalog::kMainXml) + "<resource_pool name=\"Cape\">\r\n"; const std::string owner = "        <character name=\"" + std::to_string(cd::nameHash("Pirate")) + "\" />\r\n    </resource>\r\n";
            for (const char* n : {"CAPE_BROWN", "CAPE_RED"}) x += std::string("    <resource path=\"") + n + "\" locator_id=\"9\" layer_id=\"10\" icon_path=\"\" unlocked_by_default=\"false\">\r\n" + owner; w.add(Catalog::kMainXml, x + "</resource_pool>\r\n");
            const std::string at = "chars\\super_character\\cape\\"; w.add(at + "cape_dx11.ghg", model()); w.add(at + "cape_brown.cd", capeFile(.3725f, .1922f, .0353f)); w.add(at + "cape_red.cd", capeFile(.8f, .1f, .1f));
            cd::File l(definition({"Char Def Files"})); for (const char* n : {"CAPE_BROWN", "CAPE_RED"}) l.list("Char Def Files")->push_back(cd::make(cd::Entry{"chars\\SUPER_CHARACTER\\cape\\", n}, "CharDef File")); w.add("chars\\badger_capes.cpj", l.build());
            Bytes b = w.build("x"); std::fill(b.begin() + 8, b.begin() + 12, 0); sm::writeFile(dir / "PATCH.DAT", text(b));
        }
        auto w = studio::openWorld(dir, quiet); const Catalog& c = w->catalog; std::string brown, red; for (auto& p : c.parts) { if (p.main.path == "CAPE_BROWN") brown = p.key; if (p.main.path == "CAPE_RED") red = p.key; } CHECK(!brown.empty() && !red.empty() && studio::isCloth(c, "part:" + brown) && !studio::isCloth(c, "part:" + c.outfit("PIRATE").at("Hat")) && !studio::isCloth(c, ""));
        const std::string tri = "v -1 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nvt 1 0\nvt 0 1\nf 1/1 2/2 3/3\n"; sm::Extra cape; cape.model = "part:" + brown; auto item = [&](const char* id, bool mesh, int look) { sm::ItemDef d; d.id = std::string("custom_") + id; d.name = id; d.custom = true; d.slot = sm::TORSO; d.pos[0] = 2; cape.look = look; cape.material = "Lava"; cape.color[0] = .25f; cape.color[1] = .5f; cape.color[2] = .75f; d.extras = {cape}; sm::writeFile(mod / "items" / (std::string(id) + ".txt"), sm::itemToText(d)); if (mesh) sm::writeFile(mod / "items" / (std::string(id) + ".fbx"), tri); return d; };
        const sm::ItemDef vest = item("vest", true, sm::Extra::SAME), cloak = item("cloak", false, sm::Extra::COLOR); item("robe", true, sm::Extra::MATERIAL); item("plain", true, sm::Extra::OWN);
        {   // the app shows the cape, the game gets the armor without it
            const auto shown = studio::itemShape(w.get(), mod / "items", vest), worn = studio::itemShape(w.get(), mod / "items", vest, true); CHECK(shown.mesh.size() == 6 && worn.mesh.size() == 3 && shown.pictures.size() == 2 && worn.pictures.size() == 2 && shown.mesh[0].u == worn.mesh[0].u);
            const auto only = studio::itemShape(w.get(), mod / "items", cloak, true); studio::Vec lo, hi; studio::bounds(only.mesh, lo, hi); CHECK(!only.mesh.empty() && studio::dot(hi - lo, hi - lo) < 1e-3f);
        }
        {   // it goes where the preview has it
            sm::Extra e = cape; e.pos[0] = .3f; e.pos[1] = -.5f; e.rot[1] = 30; e.scale = 1.5f; const studio::Vec anchor = studio::fitFor(sm::TORSO).anchor; const auto all = studio::clothOf(*w, {e}, anchor, studio::scaleBy(1), -1); CHECK(all.size() == 1); studio::Mat o; for (int i = 0; i < 16; i++) o.m[i / 4][i % 4] = all[0].offset[i];
            const studio::Vec g{.02f, -.03f, .05f}, l = studio::locator(9), a = studio::apply(studio::extraPlace(e, anchor, studio::scaleBy(1)), studio::onMannequin(g + l) - anchor), b = studio::onMannequin(studio::apply(o, g) + l), d = a - b; CHECK(studio::dot(d, d) < 1e-6f);
        }
        { NewPart q; q.id = "pack"; q.name = "Pack"; q.pool = "Torso_Attachment"; cape.look = sm::Extra::COLOR; q.extras = {cape}; sm::writeFile(mod / "parts" / "pack.txt", toText(q)); sm::writeFile(mod / "parts" / "pack.fbx", tri); }
        auto person = [&](const char* id, auto&& f) { NewCharacter n; n.id = n.name = id; f(n); sm::writeFile(mod / "characters" / (std::string(id) + ".txt"), toText(n)); };
        person("knight", [&](NewCharacter& n) { n.armor[sm::TORSO] = "custom_vest|Lava"; n.armor[sm::LEGS] = ""; n.parts["Cape"].key = red; }); person("hiker", [&](NewCharacter& n) { n.parts["Torso_Attachment"].key = "lwsm:pack"; });
        person("both", [&](NewCharacter& n) { n.parts["Torso_Attachment"].key = "lwsm:pack"; auto& k = n.parts["Cape"]; k.key = red; k.recolor = true; k.color[0] = 0; k.color[1] = 1; k.color[2] = 0; }); person("own", [&](NewCharacter& n) { n.armor[sm::TORSO] = "custom_plain|Lava"; });
        const auto rep = studio::rebuild(dir, *w, quiet); for (auto& n : rep.notes) printf("  note: %s\n", n.c_str()); CHECK(rep.notes.empty()); dat::Archive p((dir / rep.file).string(), true); const std::string at = "chars\\super_character\\cape\\";
        auto capesOf = [&](const char* id, std::set<int>* ids = nullptr) { cd::File f(p.read(std::string("chars\\minifig\\lwsm\\lwsm_") + id + ".cd")); std::vector<cd::Attachment> v; for (auto& r : *f.list("Attachment")) { auto a = cd::readAttachment(r); if (ids && a.locator == 9) CHECK(ids->insert(a.id).second); if (a.type == 4 && a.layer == 10) v.push_back(a); } return v; };
        auto tint = [&](const std::string& file) { cd::File x(p.read(at + file + ".cd")); const size_t t = cd::tintAt(x.fields); std::array<float, 3> r; memcpy(r.data(), &x.fields[t], 12); return r; };
        const capes::Tags tags(w->materials); const int lava = sm::findMaterial(w->materials, "Lava"); std::set<int> ids; auto k = capesOf("knight", &ids); CHECK(k.size() == 1 && k[0].locator == 9 && k[0].id != 9 && ids.count(9) && tags.find(tint(k[0].file).data()) == lava);  // the armor's own instead of the red one
        {   // a copy is the same file but for its color, in the list the original is in
            cd::File was(capeFile(.3725f, .1922f, .0353f)), is(p.read(at + k[0].file + ".cd")); CHECK(was.fields.size() == is.fields.size() && was.comps() == is.comps()); const size_t t = cd::tintAt(was.fields); int other = 0; for (size_t i = 0; i < was.fields.size(); i++) if (i < t || i >= t + 12) other += was.fields[i] != is.fields[i]; CHECK(!other);
            cd::File l(p.read("chars\\badger_capes.cpj")); std::set<std::string> have; for (auto& r : *l.list("Char Def Files")) { auto e = cd::readEntry(r); CHECK(e.path == "chars\\SUPER_CHARACTER\\cape\\" && have.insert(e.name).second); } CHECK(have.count("CAPE_BROWN") && have.count("CAPE_RED") && have.count(k[0].file) && !p.has("chars\\badger_facetex.cpj")); for (auto& n : have) CHECK(!n.compare(0, 5, "CAPE_") || p.has(at + n + ".cd"));
        }
        ids.clear(); auto h = capesOf("hiker", &ids); CHECK(h.size() == 1 && std::fabs(tint(h[0].file)[1] - .5f) < 1e-6f && ids.size() == 2); auto b = capesOf("both"); CHECK(b.size() == 1 && tint(b[0].file) == (std::array<float, 3>{0, 1, 0})); auto o = capesOf("own"); CHECK(o.size() == 1 && upper(o[0].file) == "CAPE_BROWN");  // a chosen cape comes before that of a part, and one in its own colors is the original
        CHECK(text(p.read(Catalog::kMainXml)).find("path=\"" + b[0].file + "\"") != std::string::npos);
        const auto l = capes::fromText(sm::readFile(mod / "capes.txt")); auto of = [&](const char* n) { auto* q = l.of(n); CHECK(q); return q ? *q : capes::Cape(); }; CHECK(l.tagged && l.all.size() == 5 && of("item:custom_vest").same && !of("item:custom_robe").same && tags.find(tint(of("item:custom_robe").file).data()) == lava && tags.find(tint(of("item:custom_vest").file).data()) >= 0 && of("part:pack").file == h[0].file && upper(of("item:custom_plain").file) == "CAPE_BROWN" && std::fabs(tint(of("item:custom_cloak").file)[2] - .75f) < 1e-6f);
        // Lying around, and in the pictures, the cape is part of it.
        gsc::Mesh low; CHECK(studio::lowFromFile(sm::readFile(mod / "models" / "custom_vest.low"), low) && low.idx.size() == 6); models::Mesh m; CHECK(models::fromFile(sm::readFile(mod / "models" / "custom_vest.chest.mesh"), m) && m.idx.size() == 3); const std::string where = sm::readFile(mod / "models" / "custom_vest.icon.map"); CHECK(std::count(where.begin(), where.end(), 1) > 50);
        const auto again = studio::rebuild(dir, *w, quiet); CHECK(capes::toText(capes::fromText(sm::readFile(mod / "capes.txt"))) == capes::toText(l) && again.notes.empty());  // the same names each time
        for (const char* n : {"vest", "cloak", "robe", "plain"}) fs::remove(mod / "items" / (std::string(n) + ".txt")); fs::remove(mod / "parts" / "pack.txt"); for (const char* n : {"knight", "hiker", "both", "own"}) fs::remove(mod / "characters" / (std::string(n) + ".txt")); studio::rebuild(dir, *w, quiet); CHECK(!fs::exists(mod / "capes.txt"));
    } catch (std::exception& e) { CHECK(!"no exception"); printf("  %s\n", e.what()); }
    std::error_code ec; fs::remove_all(dir, ec);
}
int main(int argc, char** argv) {
    if (argc > 1) { fs::create_directories(argv[1]); writeGame(argv[1]); return 0; }  // only the made-up game, to look at the app with
    {   // compression
        const std::string want = "survival survival survival";
        auto chunk = [](const char* k, uint32_t a, uint32_t b, const Bytes& z) { Bytes o(k, k + 4); cd::put(o, a); cd::put(o, b); add(o, z); return o; };
        const Bytes fixedBlock = {43,46,45,42,203,44,75,204,81,40,70,103,0,0}, dynamic = {69,146,75,146,195,48,8,68,247,57,133,143,144,200,82,156,248,54,136,239,84,165,230,254,203,129,24,52,59,176,48,253,104,248,252,252,242,118,63,183,219,39,130,199,185,225,21,181,115,155,124,133,187,135,102,87,220,207,205,148,230,149,12,79,64,21,174,236,233,25,211,148,76,143,115,3,0,165,122,126,157,27,153,145,16,101,171,247,18,117,249,148,122,56,0,104,198,129,128,245,16,16,162,148,153,99,48,91,181,126,4,8,169,162,100,238,40,50,109,162,214,135,35,72,13,88,49,199,123,188,150,186,115,100,219,230,32,80,177,147,80,253,223,28,69,140,83,174,57,139,226,26,172,133,39,66,106,85,236,52,42,32,182,90,57,14,226,100,152,179,126,57,74,189,57,71,250,209,28,4,202,114,39,33,78,155,247,216,138,172,172,69,55,46,99,118,135,97,19,179,122,238,209,69,221,170,42,24,177,73,167,165,50,118,127,150,250,126,172,125,239,14,2,21,191,191,91,206,141,223,195,220,250,183,59,139,40,112,86,118,135,33,224,89,167,210,131,6,149,17,114,210,222,99,237,232,119,32,9,216,71,169,247,231,114,190,59,200,18,12,75,102,233,189,99,60,72,107,135,179,40,3,102,229,8,24,252,31,117,196,197,168,24,149,207,35,174,6,17,137,165,74,122,169,15,231,168,182,113,47,21,31,95,187,50,9,20,156,245,20,11,210,169,120,251,3}; std::string longText = "line 0: \n"
            "line 1: c\n"
            "line 2: be\n"
            "line 3: bhh\n"
            "line 4: hgdb\n"
            "line 5: hagga\n"
            "line 6: hedbfa\n"
            "line 7: aaagdga\n"
            "line 8: dhhdfddh\n"
            "line 9: \n"
            "line 10: e\n"
            "line 11: ag\n"
            "line 12: bce\n"
            "line 13: bfgd\n"
            "line 14: eehga\n"
            "line 15: hdggcf\n"
            "line 16: fbhbcgf\n"
            "line 17: hahaegcc\n"
            "line 18: \n"
            "line 19: d\n"
            "line 20: ad\n"
            "line 21: dgf\n"
            "line 22: fhea\n"
            "line 23: gcdga\n"
            "line 24: hfdghf\n"
            "line 25: gfafhad\n"
            "line 26: ccbeabba\n"
            "line 27: \n"
            "line 28: h\n"
            "line 29: ae\n"
            "line 30: deb\n"
            "line 31: cfeb\n"
            "line 32: ccece\n"
            "line 33: ehfhhb\n"
            "line 34: aegfgde\n"
            "line 35: bedgadag\n"
            "line 36: \n"
            "line 37: c\n"
            "line 38: ac\n"
            "line 39: hgd\n"
            "line 40: hdag\n"
            "line 41: fgaec\n"
            "line 42: daebbe\n"
            "line 43: ecgecaa\n"
            "line 44: dhcagdfb\n"
            "line 45: \n"
            "line 46: d\n"
            "line 47: gd\n"
            "line 48: hbg\n"
            "line 49: ehaf\n"
            "line 50: geacd\n"
            "line 51: fcfgde\n"
            "line 52: bgfhdba\n"
            "line 53: bcccdefe\n"
            "line 54: \n"
            "line 55: f\n"
            "line 56: ff\n"
            "line 57: bed\n"
            "line 58: hcbf\n"
            "line 59: agbgc\n";
        CHECK(text(dat::unpack(chunk("DFLT", uint32_t(fixedBlock.size()), 26, fixedBlock))) == want);
        CHECK(text(dat::unpack(chunk("DFLT", uint32_t(dynamic.size()), uint32_t(longText.size()), dynamic))) == longText);
        Bytes other = dynamic; other[0] &= uint8_t(~6); CHECK(text(dat::unpack(chunk("DFLT", uint32_t(other.size()), uint32_t(longText.size()), other))) == longText);  // block numbers the other way round
        Bytes z = bytes(want); uint8_t key[4] = {26, 0, 0, 0}; dat::detail::rc4(key, 4, z.data(), z.size()); CHECK(text(dat::unpack(chunk("ZIPX", 26, 26, z))) == want);
        bool threw = false; Bytes bad(dynamic.begin(), dynamic.begin() + 100); try { dat::unpack(chunk("DFLT", 100, uint32_t(longText.size()), bad)); } catch (std::exception&) { threw = true; } CHECK(threw);
    }
    {   // pictures
        tex::Image im = flat(64, 200, 30, 40), back; for (int i = 0; i < 64 * 20; i++) { im.px[size_t(i) * 4] = im.px[size_t(i) * 4 + 1] = im.px[size_t(i) * 4 + 2] = 10; }
        Bytes d = tex::encodeDds(im, false); CHECK(tex::decode(d, back) && std::abs(back.px[64 * 60 * 4] - 200) < 9 && back.px[0] < 20);
        const float green[3] = {.1f, .8f, .2f}; recolorTexture(d, green); CHECK(tex::decode(d, back)); const uint8_t* p = &back.px[64 * 60 * 4]; CHECK(p[1] > 180 && p[0] < 50); CHECK(back.px[1] < 40);  // the print stays dark
        for (auto& m : sm::gMaterials) { tex::Image a = models::skin(nullptr, m, 1); double sum[3] = {}; for (size_t i = 0; i < a.px.size(); i++) if (i % 4 < 3) sum[i % 4] += a.px[i]; const float c[3] = {float(sum[0] / 4177920), float(sum[1] / 4177920), float(sum[2] / 4177920)}; CHECK(a.px.size() == 128 * 128 * 4 && studio::colorsApart(c, m.rgb) < 60); }  // it still looks like the material
    }
    {   // shapes
        for (int slot : {sm::HEAD, sm::TORSO, sm::LEGS, sm::WEAPON}) for (auto& h : studio::hangs(slot)) { sm::ItemDef d; d.slot = slot; studio::Mesh tube; studio::cylinder(tube, {0, 0, 0}, .4f, .5f); gsc::Mesh g = studio::pieceMesh(tube, d, h); CHECK(slot == sm::WEAPON || studio::simpleShape(d).empty()); CHECK(g.idx.size() > 30); models::Mesh m = models::pack(g, gsc::Model(model()).streams), back; CHECK(models::fromFile(models::toFile(m), back) && back.idx == m.idx); gsc::Mesh low; CHECK(studio::lowFromFile(studio::lowToFile(g), low) && low.idx == g.idx && !studio::lowFromFile(studio::lowToFile(g).substr(1), low)); }
        for (int k : {1, 7, 980, 32767}) { uint8_t id[16]; models::mark(k, id); CHECK(models::findMark(id) == k); }
        studio::Mesh ball; for (int i = 0; i < 300; i++) studio::cylinder(ball, {0, i * .01f, 0}, 1 + i * .001f, .01f); gsc::Mesh g = studio::toGame(ball, studio::scaleBy(1), {}, 5000); CHECK(g.verts.size() <= 5000 && g.idx.size() > 3000);
        std::string junk = models::toFile(models::Mesh()); models::Mesh none; CHECK(!models::fromFile(junk, none) && !models::fromFile("LWSMMESH", none));
    }
    fs::path dir = fs::temp_directory_path() / ("lwsm_content_test_" + std::to_string(std::random_device{}())); fs::create_directories(dir / "SurvivalMode" / "characters"); fs::create_directories(dir / "SurvivalMode" / "parts"); writeGame(dir);
    sm::writeFile(dir / "PATCH.DAT", [] { dat::Writer w; w.add("chars\\collection.txt", std::string("collect \"SomeoneElse\"\r\n")); Bytes b = w.build("x"); std::fill(b.begin() + 8, b.begin() + 12, 0); return text(b); }());  // another mod
    const std::string theirs = sm::readFile(dir / "PATCH.DAT"); auto quiet = [](const std::string&) {};
    try {
        auto w = studio::openWorld(dir, quiet); const Catalog& c = w->catalog; CHECK(c.chars.size() == 4 && c.parts.size() == 6 && c.themes.size() == 2); CHECK(c.find("cowboy") && c.find("cowboy")->label == "Rancher");
        {   // what the DLC brings
            CHECK(c.find("spaceman") && c.find("spaceman")->label == "Classic Spaceman" && c.outfit("Spaceman").count("Hat")); std::string helmet; for (auto& p : c.parts) if (p.main.path.find("SpaceHelmet") != std::string::npos) helmet = p.key; studio::Mesh m; tex::Image sheet; studio::gameShape(w->files, c, *w->finder, "part:" + helmet, studio::fitFor(sm::HEAD).anchor, m, sheet); CHECK(m.size() == 3 && sheet.px[0] > 180);
            auto* lance = c.items.find("SPACE_LANCE"); CHECK(lance && lance->label.find("Power Lance") == 0 && !lance->package.empty()); studio::gameShape(w->files, c, *w->finder, "item:SPACE_LANCE", studio::fitFor(sm::WEAPON).anchor, m, sheet); CHECK(m.size() == 3 && sheet.px[2] > 180);
        }
        CHECK(w->notes.empty()); std::map<std::string, int> pieces; for (auto& p : w->body) pieces[p.pool]++; CHECK(w->body.size() == 11 && pieces["Head Back"] == 1 && pieces["Body Back"] == 1 && pieces["Head Front"] == 1 && pieces["Hips"] == 1 && pieces["Left Arm"] == 1); for (auto& p : w->body) if (!strcmp(p.pool, "Hips")) CHECK(std::fabs(p.mesh.verts[0].p.y - .1131f) < .001f);
        { Bytes broken = bodyFile(); for (size_t cut = 0; cut + 100 < broken.size(); cut += 41) { bool threw = false; try { body::read(Bytes(broken.begin(), broken.begin() + long(cut))); } catch (std::exception&) { threw = true; } CHECK(threw); } for (size_t i = 0; i < broken.size(); i += 7) { Bytes x = broken; x[i] ^= 0x5F; try { body::read(x); } catch (std::exception&) {} } }  // damaged files are refused, not crashed on
        { auto mat = [&](const char* id) { return w->materials.at(size_t(sm::findMaterial(w->materials, id))); }; CHECK(w->materials.size() == 161 && mat("DirtyRust").name == "Dirty Old Rust" && mat("BlueSand").name == "Blue Sand" && mat("BlueSand").look == sm::SANDY && mat("LegoBrick_Solid_Black").name == "Very Black" && mat("Music").name == "Music Brick");
          CHECK(w->biomes.size() == 2 && w->biomes[1] == "RUSTY" && mat("DirtyRust").biomes.size() == 1 && mat("BlueSand").biomes.size() == 1 && mat("Lava").biomes.empty() && mat("Sand").biomes.size() == 1); CHECK(mat("Lava").rgb[0] == 1 && std::fabs(mat("Grass").rgb[1] - 160 / 255.f) < .03f); CHECK(w->materialPictures.size() == 9); }
        {   // the game's own items
            auto it = [&](const char* id) { auto* i = c.items.find(id); CHECK(i); return i ? *i : GameItem(); }; CHECK(c.items.all.size() == 6); GameItem gold = it("sword_gold"); CHECK(gold.damage == 4 && gold.price == 900 && gold.kind == GameItem::WEAPON && gold.object == "Sword" && gold.label == "Knight's Sword (Sword Gold)"); CHECK(it("PickaxeA").kind == GameItem::TOOL && it("PickaxeA").label == "Pickaxe A" && it("cookie").kind == GameItem::OTHER && it("RAYGUN").kind == GameItem::WEAPON);
            CHECK(w->gear.size() == 4 && w->gearWithout == 1); auto items = studio::allItems(dir, w.get()); CHECK(sm::starterWeapon(items) == "game_sword_knight"); for (auto& d : items) { CHECK(d.slot > sm::WEAPON || d.game); if (d.id == "game_pickaxea") CHECK(d.dig == 60 && d.slot == sm::WEAPON); }
            auto back = sm::gearFromText(sm::gearToText(w->gear)); CHECK(back.size() == 4 && back[1].name == w->gear[1].name && back[1].power == w->gear[1].power && back[0].game && !back[0].custom);
            studio::Mesh m; tex::Image sheet; studio::gearShape(*w, "game_sword_gold", m, sheet); CHECK(m.size() == 3 && sheet.w >= 16 && std::abs(sheet.px[0] - 200) < 9 && std::abs(sheet.px[1] - 100) < 9); tex::Image icon = studio::drawIcon(m, sheet, 64); size_t inked = 0; for (size_t i = 3; i < icon.px.size(); i += 4) inked += icon.px[i] > 0; CHECK(icon.w == 64 && inked > 300);
            CHECK(w->colors.size() == 1 && w->colors[0].name == "Brightteal" && std::fabs(w->colors[0].rgb[1] - 170 / 255.f) < .03f);
        }
        {   // what the body's bones say
            const auto& s = w->rig.skeleton; CHECK(w->rig.ok() && s.bones.size() == 10 && s.bones[0].parent == -1 && s.bones[2].parent == 0 && s.find("Head") == 3 && std::fabs(s.bones[4].pos.x - .06) < 1e-6 && s.draws.size() == 12 && s.draws[0].count == 3 && s.draws[0].bones.size() == 1);
            for (auto& p : w->body) if (!strcmp(p.pool, "Left Arm")) CHECK(p.weights.size() == p.mesh.verts.size() && p.weights[0].bone[0] == 4 && p.weights[0].w[0] == 1);
        }
        {   // a model from the game as armor or as a weapon sits exactly where the game has it
            studio::Mesh m; tex::Image sheet; studio::gameShape(w->files, w->catalog, *w->finder, "item:SWORD_KNIGHT", studio::fitFor(sm::WEAPON).anchor, m, sheet); CHECK(m.size() == 3 && sheet.w); sm::ItemDef d; d.slot = sm::WEAPON; auto g = studio::pieceMesh(m, d, studio::hangs(sm::WEAPON)[0]); float far_ = 0; for (auto& v : g.verts) far_ = std::max({far_, v.p.x, v.p.y}); CHECK(std::fabs(far_ - .1f) < 1e-4f);
            std::string cap; for (auto& p : c.parts) if (c.pools[size_t(p.pool)].name == "Hat") cap = p.key; CHECK(!cap.empty()); studio::gameShape(w->files, w->catalog, *w->finder, "part:" + cap, studio::fitFor(sm::HEAD).anchor, m, sheet); d.slot = sm::HEAD; CHECK(m.size() == 3); g = studio::pieceMesh(m, d, studio::hangs(sm::HEAD)[0]); float lo = 9; for (auto& v : g.verts) lo = std::min({lo, std::fabs(v.p.x) + std::fabs(v.p.y) + std::fabs(v.p.z)}); CHECK(lo < 1e-4f);
            for (const char* bad : {"part:nothing", "item:nothing", "", "part:"}) { bool threw = false; try { studio::gameShape(w->files, w->catalog, *w->finder, bad, studio::fitFor(sm::HEAD).anchor, m, sheet); } catch (std::exception&) { threw = true; } CHECK(threw); }
        }
        {   // several pictures and painted corners end up in one picture
            studio::GameModel g; for (int b = 0; b < 2; b++) { studio::Bit x; x.picture = b ? flat(32, 10, 200, 10) : flat(32, 200, 10, 10); for (int k = 0; k < 6; k++) { studio::Vertex v; v.p = {float(k % 3), float(b), float(k)}; v.u = 1.2f + .3f * float(k % 3); v.v = .5f; if (k > 2) v.c[2] = v.c[1] = v.c[0] = 128; x.mesh.push_back(v); } g.bits.push_back(x); }
            studio::Mesh m; tex::Image s; studio::merge(g, m, s); CHECK(m.size() == 12); for (size_t i = 0; i < 12; i++) { const uint8_t* p = &s.px[(size_t(m[i].v * float(s.h)) * size_t(s.w) + size_t(m[i].u * float(s.w))) * 4]; int want = i % 6 > 2 ? 100 : 200; CHECK(std::abs(p[i < 6 ? 0 : 1] - want) < 12 && p[i < 6 ? 1 : 0] < 14); }
        }
        {   // what a character changes about a part ends up in the same place in the preview and in the game
            Choice h; h.pos[0] = .5f; h.pos[1] = 1; h.rot[1] = 40; h.scale = 2; studio::toOffset(h, "Hat", 3); studio::Vec g{.02f, .03f, .05f}, l = studio::locator(3), a = studio::apply(studio::adjusted(h, studio::pivotOf("Hat", 3)), studio::onMannequin(g + l)); studio::Mat o; for (int i = 0; i < 16; i++) o.m[i / 4][i % 4] = h.offset[i]; studio::Vec b = studio::onMannequin(studio::apply(o, g) + l), d = a - b; CHECK(studio::dot(d, d) < 1e-6f);
            tex::Image im = flat(64, 9, 9, 9); for (int y = 28; y < 36; y++) for (int x = 28; x < 36; x++) im.px[size_t(y * 64 + x) * 4] = 250; Choice k; k.pos[0] = .25f; k.pos[1] = .25f; tex::Image q = movePicture(im, k, 1); CHECK(q.px[(16 * 64 + 48) * 4] > 240 && q.px[(32 * 64 + 32) * 4] < 20);
        }
        {   // a print keeps its shape, goes where it is put, and fills up with a chosen color
            NewPart p; p.pool = "Body Front"; tex::Image im = flat(64, 200, 10, 10), wide = im; wide.h = 32; wide.px.resize(64 * 32 * 4); auto at = [](const tex::Image& i, double x, double y) { return &i.px[(size_t(y * i.h) * size_t(i.w) + size_t(x * i.w)) * 4]; };
            tex::Image a = printed(p, im); CHECK(a.w == 512 && a.h == 512 && at(a, .01, .01)[0] == 200 && at(a, .99, .99)[1] == 10); p.scale = .5f; a = printed(p, im); CHECK(at(a, .01, .01)[1] == 10);  // the edge color goes on
            p.behind = true; p.base[0] = 0; p.base[1] = 1; p.base[2] = 0; p.pos[0] = .25f; p.pos[1] = .25f; a = printed(p, im); CHECK(at(a, .75, .25)[0] == 200 && at(a, .52, .02)[0] == 200 && at(a, .48, .25)[1] == 255 && at(a, .75, .55)[1] == 255);
            NewPart q; q.pool = "Body Front"; a = printed(q, wide); CHECK(at(a, .5, .5)[1] == 10 && at(a, .5, .1)[1] == 255 && at(a, .01, .5)[1] == 10); q.back = BACK_OWN; q.backPos[0] = .5f; q.behind = true; a = printed(q, im, true); CHECK(at(a, .2, .5)[1] == 255 && at(a, .8, .5)[1] == 10);
            tex::Image hole = im; for (size_t i = 3; i < hole.px.size(); i += 4) hole.px[i] = i < hole.px.size() / 2 ? 0 : 255; q.behind = false; a = printed(q, hole); CHECK(at(a, .5, .2)[1] == 255 && at(a, .5, .8)[1] == 10 && at(a, .5, .8)[3] == 255); q.pool = "Hips"; a = printed(q, im); CHECK(a.w == 256 && a.h == 128);
            {   // a back without a picture is the color of the shirt, whatever is in the corners of the picture
                tex::Image shirt = flat(64, 30, 60, 160); for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) if (x < 4 || x > 59 || y < 5 || y > 56) { uint8_t* c = &shirt.px[size_t(y * 64 + x) * 4]; c[0] = c[1] = c[2] = 255; c[3] = 0; } else if (x > 24 && x < 40) shirt.px[size_t(y * 64 + x) * 4 + 1] = 200;
                NewPart n; n.pool = "Body Front"; const tex::Image all = printed(n, shirt); auto blue = [](cd::Color c) { return c.r < .2f && c.g < .35f && c.b > .5f; }; CHECK(at(all, .02, .9)[0] == 255 && blue(plainBack(all, {})));
                Seam edge; for (int i = 0; i < 30; i++) edge.push_back({i % 2 ? .1f : 1.9f, .2f + .02f * float(i)}); CHECK(blue(plainBack(all, edge))); edge.assign(1, {.01f, .01f}); CHECK(plainBack(all, edge).r > .99f && plainBack(tex::Image(), edge).r == 1);
            }
            q.pool = "Body Front"; q.scale = 2; q.pos[1] = -.5f; q.behind = true; CHECK(toText(partFromText("x", toText(q))) == toText(q)); NewPart r = partFromText("x", toText(q)); CHECK(r.back == BACK_OWN && r.backPos[0] == .5f && r.behind && r.scale == 2); r = partFromText("x", "name=Old\npool=Body Front\nback=junk\nback_scale=nan\n"); CHECK(r.back == BACK_PLAIN && r.backScale == 1 && !r.behind);
        }
        {   // the skin-colored square a face is drawn on disappears, its lines stay
            tex::Image f = flat(128, 247, 207, 60); auto px = [&](int x, int y) { return &f.px[size_t(y * 128 + x) * 4]; }; for (int y = 50; y < 70; y++) for (int x = 30; x < 50; x++) { uint8_t* p = px(x, y); p[0] = p[1] = p[2] = 12; } for (int y = 90; y < 100; y++) for (int x = 40; x < 80; x++) { uint8_t* p = px(x, y); p[0] = 190; p[1] = 40; p[2] = 40; } for (int y = 50; y < 70; y++) { uint8_t* p = px(50, y); p[0] = 130; p[1] = 110; p[2] = 36; } px(5, 5)[0] = 243;
            tex::Image before = f; cutOutFace(f); CHECK(px(5, 5)[3] == 0 && px(100, 20)[3] == 0 && px(40, 60)[3] > 250 && px(60, 95)[3] > 250 && px(60, 95)[0] > 180 && px(60, 95)[1] < 50); CHECK(px(50, 60)[3] > 90 && px(50, 60)[3] < 255 && px(50, 60)[0] < 90);  // half a line is half a line, not yellow
            tex::Image again = f; cutOutFace(again); CHECK(again.px == f.px); Choice k; k.recolor = true; k.color[0] = 0; k.color[1] = 0; k.color[2] = 1; change(f, k, true); CHECK(px(40, 60)[2] > 180 && px(40, 60)[0] < 40 && px(5, 5)[3] == 0);
            NewPart p; p.pool = "FaceTex"; p.pos[0] = .25f; f = printed(p, before); CHECK(f.w == 128 && f.px[size_t(60 * 128 + 72) * 4 + 3] > 250 && f.px[size_t(60 * 128 + 40) * 4 + 3] == 0 && f.px[size_t(60 * 128 + 2) * 4 + 3] == 0);
        }
        NewCharacter n; n.id = "raider"; n.name = "Rai\"der"; n.moves = "PIRATE"; n.weapon = "item:custom_blade|Lava"; n.armor[0] = "custom_cap|Lava"; n.armor[2] = "custom_pants|LegoBrick_Metal_WarmGold"; n.mood = HOSTILE; n.price = 1234; n.unlock.kind = sm::Unlock::STUDS; n.maybe[sm::HEAD] = {"custom_cap", "gone"}; n.maybe[sm::WEAPON] = {"custom_blade"}; n.weight = 2; n.parts["Body Front"] = {c.outfit("PIRATE").at("Body Front"), true, {1, 0, 0}}; n.parts["Hat"] = {c.outfit("PIRATE").at("Hat")}; n.parts["Hat"].scale = 1.5f; n.parts["Hat"].pos[1] = .25f; n.parts["Hat"].recolor = true; n.parts["Hat"].color[1] = 0;
        CHECK(toText(characterFromText("raider", toText(n))) == toText(n)); CHECK(characterFromText("x", toText(n)).parts["Hat"].scale == 1.5f); sm::writeFile(dir / "SurvivalMode" / "characters" / "guard.txt", std::string("name=Guard\nweapon=game:SWORD_GOLD\npart=Body Front\tlwsm:shirt\t0 1 0\nspawns=0\n")); { sm::fs::create_directories(dir / "SurvivalMode" / "gear"); sm::writeFile(dir / "SurvivalMode" / "gear" / "game_sword_gold.txt", std::string("name=x\npower=77\nprice=5\ndurability=9\n")); }
        sm::writeFile(dir / "SurvivalMode" / "parts" / "shirt.txt", std::string("name=Shirt\npool=Body Front\n")); sm::writeFile(dir / "SurvivalMode" / "parts" / "both.txt", std::string("name=Both\npool=Body Front\nback=own\n")); sm::writeFile(dir / "SurvivalMode" / "characters" / "twin.txt", std::string("name=Twin\npart=Body Front\tlwsm:both\nspawns=0\n")); { sm::ItemDef h; h.id = "custom_cap"; h.name = "Cap"; h.custom = true; h.model = "item:SWORD_KNIGHT"; h.slot = sm::HEAD; h.bends = true; sm::ItemDef b = sm::itemFromText("cap", sm::itemToText(h)); CHECK(b.model == h.model && b.bends && b.slot == sm::HEAD); sm::fs::create_directories(dir / "SurvivalMode" / "items"); sm::writeFile(dir / "SurvivalMode" / "items" / "cap.txt", sm::itemToText(h));
          h.name = "Vest"; h.slot = sm::TORSO; { sm::ItemDef v = h; v.scale = 1.5f; v.pos[1] = .25f; sm::Extra a; a.number = 2; a.pos[0] = 1; a.scale = .5f; a.look = sm::Extra::COLOR; a.color[1] = a.color[2] = 0; sm::Extra g; g.model = "part:" + c.outfit("PIRATE").at("Hat"); g.look = sm::Extra::MATERIAL; g.material = "Lava"; g.pos[2] = -1; v.extras = {a, g}; sm::writeFile(dir / "SurvivalMode" / "items" / "vest.txt", sm::itemToText(v)); sm::writeFile(dir / "SurvivalMode" / "items" / "vest.2.fbx", "v -1 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nvt 1 0\nvt 0 1\nf 1/1 2/2 3/3\n"); } h.name = "Pants"; h.slot = sm::LEGS; sm::writeFile(dir / "SurvivalMode" / "items" / "pants.txt", sm::itemToText(h)); h.name = "Blade \"One\""; h.slot = sm::WEAPON; h.like = "PickaxeA"; sm::writeFile(dir / "SurvivalMode" / "items" / "blade.txt", sm::itemToText(h)); h.name = "Bare"; h.slot = sm::HEAD; h.model = h.like = ""; sm::writeFile(dir / "SurvivalMode" / "items" / "bare.txt", sm::itemToText(h)); } { const uint8_t png[] = {137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,1,0,0,0,1,8,2,0,0,0,144,119,83,222,0,0,0,12,73,68,65,84,120,156,99,248,207,192,0,0,3,1,1,0,201,254,146,239,0,0,0,0,73,69,78,68,174,66,96,130}; for (const char* f : {"shirt.png", "both.png", "both.back.png"}) sm::writeFile(dir / "SurvivalMode" / "parts" / f, std::string((const char*)png, sizeof png)); }
        {   // arms with a shape of their own, and characters whose left arm is another one. The made-up body has no list of its objects, so what is drawn of it is told here.
            CHECK(w->limbs.empty()); uint32_t at = 3000; for (auto& b : w->body) for (int k : {int(limbs::LEFT_ARM), int(limbs::RIGHT_ARM)}) if (std::string(k == limbs::LEFT_ARM ? "Left Arm" : "Right Arm") == b.pool) for (int role : {int(limbs::MAIN), int(limbs::SHADOW)}) {
                body::Limb l; l.draw = {k, role, 0, at += 60, uint32_t(6 + role * 3), 0, 0, w->rig.skeleton.bones[b.weights[0].bone[0]].pos}; l.mesh = b.mesh; l.weights = b.weights; l.slots = {b.weights[0].bone[0]}; for (auto& x : l.weights) x.bone[0] = 0; l.layout.attrs = {{0, 6, 0}, {1, 8, 8}, {5, 5, 12}, {9, 7, 16}, {10, 8, 20}}; l.layout.stride = 24; w->limbs.push_back(l); }
            CHECK(w->limbs.size() == 4); const fs::path q = dir / "SurvivalMode"; std::string box; { studio::Mesh m; studio::prism(m, {0, 0, 0}, {.3f, 1, .3f}); int n = 0; for (auto& v : m) { char l[200]; snprintf(l, sizeof l, "v %f %f %f\nvt %f %f\n%s", v.p.x, v.p.y, v.p.z, v.p.x + .3f, v.p.y / 2 + .5f, ++n % 3 ? "" : ("f " + std::to_string(n - 2) + "/" + std::to_string(n - 2) + " " + std::to_string(n - 1) + "/" + std::to_string(n - 1) + " " + std::to_string(n) + "/" + std::to_string(n) + "\n").c_str()); box += l; } }
            NewPart claw; claw.id = "claw"; claw.name = "Claw"; claw.pool = "Right Arm"; claw.model = true; claw.scale = 1.2f; CHECK(toText(partFromText("claw", toText(claw))) == toText(claw)); NewPart odd = claw; odd.pool = "Hat"; CHECK(!partFromText("x", toText(odd)).model); sm::writeFile(q / "parts" / "claw.txt", toText(claw)); sm::writeFile(q / "parts" / "claw.fbx", box);
            std::string cowboy = c.outfit("Cowboy").at("Right Arm"), pirate = c.outfit("Pirate").at("Right Arm"); auto who = [&](const char* id, const std::string& right, const std::string& left, bool red) { NewCharacter k; k.id = id; k.name = id; k.parts["Right Arm"].key = right; k.parts["Left Arm"].key = left; if (red) { k.parts["Left Arm"].recolor = true; k.parts["Left Arm"].color[1] = k.parts["Left Arm"].color[2] = 0; } CHECK(toText(characterFromText(id, toText(k))) == toText(k)); sm::writeFile(q / "characters" / (std::string(id) + ".txt"), toText(k)); };
            who("lefty", cowboy, "lwsm:claw", false); who("righty", "lwsm:claw", cowboy, true); who("mixed", cowboy, pirate, false); who("pair", "lwsm:claw", "", false);
            CHECK(leftOf("Right Hand") == "Left Hand" && leftOf("Hips").empty() && listOf("Left Leg") == "Right Leg" && listOf("LegRight_Attachment") == "LegRight_Attachment");
            studio::Mesh two, side[2]; studio::prism(two, {-.5f, 0, 0}, {.3f, 1, .3f}); studio::prism(two, {.5f, 0, 0}, {.3f, 1, .3f}); CHECK(studio::looksPaired(two) && studio::connected(two).size() == two.size() / 3); studio::halves(two, studio::connected(two), side); CHECK(side[0].size() == side[1].size() && !side[0].empty() && side[0][0].p.x < 0); studio::Mesh one; studio::prism(one, {}, {.3f, 1, .3f}); CHECK(!studio::looksPaired(one));
            { claw.both = false; auto l = studio::limbsFrom(claw, one); CHECK(l.size() == 2 && l[0].first == limbs::RIGHT_ARM && l[1].first == limbs::LEFT_ARM); float x[2] = {}; for (int k = 0; k < 2; k++) for (auto& v : l[size_t(k)].second) x[k] += v.p.x / float(l[size_t(k)].second.size()); CHECK(x[0] < -.5f && std::fabs(x[0] + x[1]) < 1e-4f); Choice up; up.pos[1] = 1; auto m = studio::limbsFrom(claw, one, &up, true); CHECK(std::fabs(m[1].second[0].p.y - l[1].second[0].p.y - 1) < 1e-4f && std::fabs(m[0].second[0].p.y - l[0].second[0].p.y - 1) < 1e-4f); }
        }
        {   // the biome: the game's own with snow on top, and kept the same through a save
            CHECK(w->lands.size() == 1 && w->lands[0] == "PLAINS"); biome::NewBiome b; b.id = "hills"; b.name = "Snowy Hills"; b.often = 3; b.land[0] = .25f; b.def = biome::parse(w->files.readText(studio::kLands + "PLAINS.TXT")); b.theme = biome::parse(w->files.readText(studio::kThemes + "DESERT.TXT"));
            for (auto& l : biome::stage(b.def, "Composition")->in) for (auto& x : l.in) if (biome::same(x.word(), "Grass")) x.v = {"#Snow"};
            const fs::path d = dir / "SurvivalMode" / "biomes"; fs::create_directories(d); sm::writeFile(d / "hills.txt", biome::settingsText(b)); sm::writeFile(d / "hills.land", biome::write(b.def)); sm::writeFile(d / "hills.theme", biome::write(b.theme)); auto v = studio::loadBiomes(dir);
            CHECK(v.size() == 1 && v[0].name == "Snowy Hills" && v[0].often == 3 && v[0].land[0] == .25f && biome::write(v[0].def) == biome::write(b.def) && biome::write(v[0].theme) == biome::write(b.theme) && biome::settingsText(v[0]) == biome::settingsText(b));
            const studio::Land l = studio::landOf(*biome::grow(b.def, {}, 3, 2), w->materials); CHECK(l.strange.empty() && l.ground.size() > 64 * 64 * 6);
        }
        sm::writeFile(dir / "SurvivalMode" / "characters" / "raider.txt", toText(n)); { NewCharacter k = n; k.id = "bare"; k.name = "Bare"; for (auto& a : k.armor) a = ""; for (auto& m : k.maybe) m.clear(); k.unlock = {}; k.unlock.kind = sm::Unlock::BRICKS; k.unlock.count = 5; k.unlock.material = "Lava"; k.parts["Head Front"] = {}; k.parts.erase("Head Front"); k.parts["Body Front"] = {"lwsm:shirt"}; sm::writeFile(dir / "SurvivalMode" / "characters" / "bare.txt", toText(k)); } std::string numbers;
        {   // a character based on another one of the player's: all of it but who it is, where it lives and how it is unlocked
            NewCharacter from, n, hero; from.id = "a"; from.name = "A"; from.parts["Hat"] = {"x", true}; from.parts["Hat"].pos[1] = 2; from.moves = "m"; from.voice = "v"; from.weapon = "item:axe|Lava"; from.armor[1] = "custom_plate|Wood"; from.maybe[0] = {"custom_h"}; from.mood = HOSTILE; from.health = 9; from.damage = 7; from.themes = {"T"}; from.spawns = false; from.unlock.kind = sm::Unlock::STUDS;
            n.id = "b"; n.name = "B"; n.parts["Hair"] = {"y"}; studio::copyOutfit(from, n); CHECK(n.id == "b" && n.name == "B" && n.themes.empty() && n.spawns && n.unlock.kind == NewCharacter().unlock.kind);
            CHECK(n.parts.size() == 1 && n.parts["Hat"].recolor && n.parts["Hat"].pos[1] == 2 && n.moves == "m" && n.voice == "v" && n.weapon == from.weapon && n.armor[1] == from.armor[1] && n.maybe[0] == from.maybe[0] && n.mood == HOSTILE && n.health == 9 && n.damage == 7);
            hero.id = "survivor"; studio::copyOutfit(from, hero); CHECK(hero.parts.size() == 1 && hero.weapon == from.weapon && hero.maybe[0].empty() && hero.mood == FRIENDLY && hero.health == NewCharacter().health);
        }
        { NewCharacter k = studio::survivor(w->catalog); k.parts["Body Front"] = {"lwsm:shirt"}; k.parts["Hat"] = {w->catalog.outfit("Pirate").at("Hat")}; CHECK(!k.parts["Right Arm"].key.empty()); for (const char* pool : {"Body Front", "Hat"}) { Choice& f = k.parts[pool]; f.recolor = true; f.color[0] = f.color[1] = 0; } sm::writeFile(dir / "SurvivalMode" / "characters" / "survivor.txt", toText(k)); }  // one part of the player's own and one of the game's, both in blue, and the rest as it is
        sm::writeFile(dir / "SurvivalMode" / "parts" / "broken.txt", std::string("name=Broken\npool=Hat\n"));
        for (int round = 0; round < 2; round++) {  // the second build replaces the first
            for (const char* old : {"pictures.txt", "tools.txt"}) sm::writeFile(dir / "SurvivalMode" / old, "x"); auto r = studio::rebuild(dir, *w, quiet); CHECK(r.file == "PATCH0.DAT" && r.characters == 9); auto noted = [&](const char* k) { for (auto& x : r.notes) if (x.find(k) != x.npos) return true; return false; }; CHECK(r.notes.size() == 3 && noted("Broken") && noted("Bare isn't in the game yet") && noted("Unlocking Bare: No biome has Lava")); if (r.notes.size() != 3) for (auto& x : r.notes) printf("  note: %s\n", x.c_str());
            CHECK(r.items == 900 && r.places == 900); std::string now = sm::readFile(dir / "SurvivalMode" / "standins.txt"); CHECK(!now.empty() && (!round || now == numbers)); numbers = now;  // saved games know the items by name
        }
        CHECK(sm::readFile(dir / "PATCH.DAT") == theirs); CHECK(!fs::exists(dir / "PATCH1.DAT")); CHECK(!fs::exists(dir / "SurvivalMode" / "pictures.txt") && !fs::exists(dir / "SurvivalMode" / "tools.txt"));  // from an older version
        { auto v = sm::defaultMaterials(); std::vector<std::string> b; sm::applyMaterials(sm::readFile(dir / "SurvivalMode" / "materials.txt"), v, b); CHECK(v.size() == 161 && b.size() == 2); }
        dat::Archive p((dir / "PATCH0.DAT").string(), true); auto get = [&](const char* f) { return text(p.read(f)); };
        std::string col = get("chars\\collection.txt"); CHECK(col.find("SomeoneElse") != col.npos);  // builds on the other mod's copy
        CHECK(col.find("collect \"LWSM_raider\" locked buy_in_shop 1234") != col.npos && col.find("customiser_parts") != col.npos && col.find("collect \"LWSM_survivor\" UnlockedByDefault") != col.npos);
        cd::File d(p.read("chars\\minifig\\lwsm\\lwsm_raider.cd")); CHECK(cd::readAnimSet(d.list("Animation Sets")->at(0)) == "Anims_Pirate"); std::set<std::string> on; for (auto& a : *d.list("Attachment")) on.insert(cd::readAttachment(a).file); { uint64_t want = 1 | 1 << 5 | 1 << 12; for (auto& a : *d.list("Attachment")) want |= 1ull << cd::readAttachment(a).layer; if (!(want >> 13 & 1) || layersOf(d) != want) printf("layers %llx, wanted %llx\n", (unsigned long long)layersOf(d), (unsigned long long)want); CHECK((want >> 13 & 1) && layersOf(d) == want); }  // what they wear shows { int worn = 0, hats = 0; for (auto& f : on) { worn += f.find("LWSM_custom_") != f.npos || f.find("LWSM_" + studio::heldId("custom_cap|Lava")) != f.npos; hats += f.find("Hat\\Cap") != f.npos; } CHECK(on.size() == 3 && worn == 3 && !hats); if (on.size() != 3 || hats) for (auto& f : on) printf("  has %s\n", f.c_str()); }  // the helmet replaces the hat
        { cd::File k(p.read("chars\\minifig\\lwsm\\lwsm_bare.cd")); int hats = 0; for (auto& a : *k.list("Attachment")) { auto t = cd::readAttachment(a); if (t.locator == 3) { hats++; CHECK(t.offset[0] == 1.5f && std::fabs(t.offset[13] - .25f * studio::kUnit) < 1e-5f && t.tint.g == 0 && t.tint.r == 1); } } CHECK(hats == 1); }
        {   // what a character carries is an item the game gives it, and it knows how to use one
            const std::string him = get("chars\\minifig\\lwsm\\lwsm_raider.txt"), g = get("chars\\minifig\\lwsm\\lwsm_guard.txt"), twin = get("chars\\minifig\\lwsm\\lwsm_twin.txt"), list = get("chars\\items.txt"); size_t at = him.find("clear_default_items\r\ndefault_item LWSM_hold_001 always_got held\r\n"); CHECK(at != him.npos);
            for (const char* k : {"HasInventory", "CanUseMeleeWeapons", "CanShoot"}) { const std::string line = std::string("\r\nAbility \"") + k + "\"\r\n"; CHECK(him.find(line) < at && g.find(line) < g.find("default_item") && twin.find(line) == twin.npos); }
            size_t i = list.find("item_type LWSM_hold_001"); CHECK(i != list.npos); const std::string b = list.substr(i, list.find("item_type ", i + 5) - i); const size_t m = b.find("scn \"LWSM\\M"); CHECK(m != b.npos && b.find("Lava Blade 'One'") != b.npos); const std::string file = "chars\\misc\\items\\lwsm\\m" + std::to_string(atoi(b.c_str() + m + 11));
            auto in = sm::standinsFromText(sm::readFile(dir / "SurvivalMode" / "standins.txt")); const int n = atoi(b.c_str() + m + 11); CHECK(in.patterns.count("LWSM_hold_001") && in.looks.count(n) && in.looks[n].def == "custom_blade" && in.looks[n].piece == models::HAND); gsc::Model(p.read(file + "_dx11.gsc")).firstMesh(); gsc::Textures t(p.read(file + "_dx11.nxg_textures")); CHECK(models::findMark(&t.d[t.list[0].dds + 128]) == n);
            const auto* like = w->catalog.items.find("PickaxeA"); CHECK(like); for (auto& raw : like->block) if (raw.find("damage") != raw.npos) CHECK(b.find(noComment(raw)) != b.npos);  // used like the pickaxe
        }
        std::string guard = get("chars\\minifig\\lwsm\\lwsm_guard.txt"); CHECK(guard.find("clear_default_items\r\ndefault_item SWORD_GOLD always_got held") != guard.npos); cd::File gd(p.read("chars\\minifig\\lwsm\\lwsm_guard.cd")); { auto t = cd::readTexture(gd.list("Texture")->at(0)).path; tex::Image shirt; CHECK(t.find("LWSM_shirt_") != t.npos && tex::decode(p.read(t + "_DX11.TEX"), shirt) && shirt.px[1] > 200 && shirt.px[0] < 40); }
        {   // a torso print is on the front only, unless the back got one too
            auto sides = [&](const char* who) { cd::File f(p.read(std::string("chars\\minifig\\lwsm\\lwsm_") + who + ".cd")); std::map<int, std::string> v; for (auto& t : *f.list("Texture")) { auto q = cd::readTexture(t); v[q.material] = q.path; } return v; }; auto one = sides("guard"), two = sides("twin"); CHECK(one.count(3) && one.count(4) && one[4] == one[3] + "_back"); { tex::Image front, back; CHECK(tex::decode(p.read(one[3] + "_DX11.TEX"), front) && tex::decode(p.read(one[4] + "_DX11.TEX"), back)); for (size_t i = 0; i < back.px.size(); i += 4) if (back.px[i] > 40 || back.px[i + 1] < 200 || back.px[i + 2] > 40) { CHECK(!"the back has the color of the front"); break; } }  // plain: the color of the front, as a picture
            CHECK(two.count(3) && two.count(4) && two[4] == two[3] + "_back" && p.has(two[4] + "_DX11.TEX"));
        }
        {   // the shape of an arm is told to the in-game mod by the number on its picture
            auto in = sm::standinsFromText(sm::readFile(dir / "SurvivalMode" / "standins.txt")); int n = 0; for (auto& b : in.bodies) if (b.second == "claw") n = b.first; CHECK(n && in.bodies.size() == 1); limbs::Model m; CHECK(limbs::fromFile(sm::readFile(dir / "SurvivalMode" / "models" / "claw.limb"), m) && m.use.size() == 4 && m.use[0] >= 0 && m.use[1] >= 0 && m.meshes.size() >= 2 && m.meshes[0].stride == 24); CHECK(limbs::fromText(sm::readFile(dir / "SurvivalMode" / "models" / "body.limbs")).size() == 4);
            std::string clawTex; const std::string x = get(Catalog::kMainXml); auto arms = [&](const char* id) { cd::File f(p.read(std::string("chars\\minifig\\lwsm\\lwsm_") + id + ".cd")); std::map<int, std::string> v; for (auto& t : *f.list("Texture")) { auto q = cd::readTexture(t); if (!q.slot) v[q.material] = q.path; } return v; }; auto entry = [&](const char* id) { const size_t at = x.rfind("\"" + std::to_string(cd::nameHash(std::string("LWSM_") + id)) + "\"", x.find("</resource_pool>", x.find("name=\"Right Arm\""))); const size_t from = x.rfind("<resource ", at); return at == x.npos ? std::string() : x.substr(from, at - from); };
            auto pair = arms("pair"), lefty = arms("lefty"), righty = arms("righty"); clawTex = pair[5]; CHECK(pair[5] == pair[24] && clawTex.find("LWSM_claw") != clawTex.npos); const Bytes dds = p.read(clawTex + "_DX11.TEX"); CHECK(dds.size() > 144 && models::findMark(&dds[128]) == n);
            CHECK(upper(lefty[5]).find("ARM\\COWBOY") != std::string::npos && lefty[24] == clawTex); CHECK(righty[5] == clawTex && righty[24].find("LWSM_righty") != std::string::npos); { tex::Image im; CHECK(tex::decode(p.read(righty[24] + "_DX11.TEX"), im) && im.px[0] > im.px[1] + 60); }
            const std::string l = entry("lefty"), r = entry("righty"), mix = entry("mixed"); CHECK(attr(l.substr(0, l.find('>')), "path") == "Arm\\Cowboy" && attr(l.substr(l.find("<linked_resource")), "path").find("LWSM_claw") != std::string::npos); CHECK(attr(r.substr(0, r.find('>')), "path").find("LWSM_claw") != std::string::npos && attr(r.substr(r.find("<linked_resource")), "path").find("LWSM_righty") != std::string::npos); CHECK(attr(mix.substr(0, mix.find('>')), "path") == "Arm\\Cowboy" && attr(mix.substr(mix.find("<linked_resource")), "tint") == "-16776961");
            { cd::File f(p.read("chars\\minifig\\lwsm\\lwsm_mixed.cd")); bool blue = false; for (auto& q : *f.list("Material")) { auto t = cd::readMaterial(q); if (t.material == 24) blue = t.tint[0].r == 1 && t.tint[0].g == 0 && t.tint[0].b == 0; CHECK(t.material != 5); } CHECK(blue); }
        }
        {   // armor of three pieces: its own model, an imported one in red, and something of the game's in lava
            auto file = [&](const char* f) { return sm::readFile(dir / "SurvivalMode" / "models" / (std::string("custom_vest") + f)); }; sm::ItemDef d; for (auto& i : sm::loadItems(dir / "SurvivalMode" / "items")) if (i.id == "custom_vest") d = i; CHECK(d.extras.size() == 2 && d.extras[0].number == 2 && !d.extras[1].model.empty() && sm::itemToText(sm::itemFromText("custom_vest", sm::itemToText(d))) == sm::itemToText(d));
            gsc::Mesh low; CHECK(studio::lowFromFile(file(".low"), low) && low.idx.size() == 9); int in[4] = {}; for (auto& v : low.verts) in[int(v.v * 2) * 2 + int(v.u * 2)]++; CHECK(in[0] == 3 && in[1] == 3 && in[2] == 3 && !in[3]);
            CHECK(!file(".dds").empty() && file(".1.dds").empty() && !file(".2.dds").empty()); const std::string where = file(".icon.map"); std::set<char> seen(where.begin(), where.end()); CHECK(where.size() == 128 * 128 && seen.count(1) && seen.count(2)); CHECK(sm::readFile(dir / "SurvivalMode" / "models" / "custom_cap.icon.map").empty());
            const studio::Shaped all = studio::itemShape(w.get(), dir / "SurvivalMode" / "items", d); CHECK(all.pictures.size() == 3 && all.mesh.size() == 9); const studio::Vec anchor = studio::fitFor(sm::TORSO).anchor; const studio::Mat main = studio::placeAt(anchor, d.pos, d.rot, d.scale); auto same = [](studio::Vec a, studio::Vec b) { a = a - b; return studio::dot(a, a) < 1e-8f; };
            CHECK(same(all.mesh[3].p, {.75f, -.125f, 0}) || same(all.mesh[4].p, {.75f, -.125f, 0})); studio::Mesh hat; tex::Image im; studio::gameShape(w->files, w->catalog, *w->finder, d.extras[1].model, anchor, hat, im); for (size_t i = 0; i < 3; i++) CHECK(same(studio::apply(main, all.mesh[6 + i].p), hat[i].p + anchor + studio::Vec{0, 0, -1}));  // stays where the game has it, wherever the armor goes
            const int silver = sm::findMaterial(w->materials, "LegoBrick_Metal_SilverMetallic"); const tex::Image look = models::dressed(d, all.pictures, w->materials, silver); auto at = [&](int x, int y) { return &look.px[(size_t(y * look.h / 4) * size_t(look.w) + size_t(x * look.w / 4)) * 4]; }; CHECK(look.w == look.h && at(1, 1)[3] < 255 && at(1, 1)[0] < at(1, 1)[2] + 30 && at(3, 1)[0] > 200 && at(3, 1)[1] < 20 && at(3, 1)[3] == 255 && at(1, 3)[3] < 255 && at(1, 3)[0] > at(1, 3)[2] + 60);
            tex::Image grey; std::string ib = file(".icon.dds"); CHECK(tex::decode(Bytes(ib.begin(), ib.end()), grey)); const tex::Image icon = models::dressedIcon(d, grey, where, w->materials, silver); int red = 0; for (size_t i = 0; i < where.size(); i++) if (where[i] == 1) red += icon.px[i * 4] > icon.px[i * 4 + 1] + 60; CHECK(icon.w == 128 && red > 50 && red == int(std::count(where.begin(), where.end(), 1)));
            sm::ItemDef none = d; none.extras[0].number = 7; bool threw = false; try { studio::itemShape(w.get(), dir / "SurvivalMode" / "items", none); } catch (std::exception&) { threw = true; } CHECK(threw);
            NewPart q; q.pool = "Torso_Attachment"; q.id = "vest"; q.extras = {d.extras[0]}; q.extras[0].look = sm::Extra::OWN; CHECK(toText(partFromText("vest", toText(q))) == toText(q)); sm::writeFile(dir / "vest.fbx", sm::readFile(dir / "SurvivalMode" / "items" / "vest.2.fbx")); sm::writeFile(dir / "vest.2.fbx", sm::readFile(dir / "vest.fbx")); const studio::Shaped two = studio::partShape(w.get(), dir, q); const float blue[3] = {0, 0, 1}; const tex::Image painted = studio::partPicture(two, q.extras, w->materials, blue); auto spot = [&](int x) { return &painted.px[(size_t(painted.h / 4) * size_t(painted.w) + size_t(x * painted.w / 4)) * 4]; }; CHECK(two.mesh.size() == 6 && spot(1)[2] == 255 && spot(1)[0] == 0 && spot(3)[0] == spot(3)[2] && spot(3)[3] == 255);
        }
        {   // armor that bends has its bones next to it
            auto file = [&](const char* f) { return sm::readFile(dir / "SurvivalMode" / "models" / f); }; rig::Skeleton s; CHECK(rig::fromText(file("body.rig"), s) && s.bones.size() == 10); for (const char* f : {"custom_vest.chest", "custom_pants.leg_r", "custom_pants.leg_l", "custom_cap.helmet"}) { rig::Rigged r; models::Mesh m; CHECK(rig::fromFile(file((std::string(f) + ".bend").c_str()), r) && models::fromFile(file((std::string(f) + ".mesh").c_str()), m) && m.verts == r.rest.size() && r.normal.stream == 1); } CHECK(file("custom_blade.weapon.bend").empty() && !file("custom_blade.weapon.mesh").empty() && !file("custom_cap.item.mesh").empty() && !file("custom_cap.dds").empty() && !file("custom_cap.icon.dds").empty() && file("custom_bare.helmet.mesh").empty());
        }
        { auto gear = sm::gearFromText(sm::readFile(dir / "SurvivalMode" / "gear.txt")); CHECK(gear.size() == 4); for (auto& x : gear) if (x.id == "game_sword_gold") CHECK(x.power == 77 && x.durability == 9 && x.name == "Knight's Sword (Sword Gold)"); models::Mesh gm; CHECK(models::fromFile(sm::readFile(dir / "SurvivalMode" / "models" / "game_pickaxea.weapon.mesh"), gm)); tex::Image ic; std::string raw = sm::readFile(dir / "SurvivalMode" / "models" / "game_pickaxea.icon.dds"); CHECK(tex::decode(bytes(raw), ic) && ic.w == models::kPicture); }
        std::string tex = cd::readTexture(d.list("Texture")->at(0)).path; tex::Image im; CHECK(tex.find("LWSM_raider") != tex.npos && tex::decode(p.read(tex + "_DX11.TEX"), im) && im.px[0] > 200 && im.px[2] < 60);
        cd::File s(p.read("chars\\minifig\\lwsm\\lwsm_survivor.cd")); CHECK(s.list("Attachment") != nullptr); for (auto& a : *s.list("Attachment")) CHECK(cd::readAttachment(a).file.find("LWSM") == std::string::npos);  // nobody starts with gear
        CHECK(cd::File(p.read("chars\\badger_minifig.cpj")).list("Char Def Files")->size() == 9);
        std::string x = get(Catalog::kMainXml); CHECK(x.find("name=\"" + std::to_string(cd::nameHash("LWSM_raider")) + "\"") != x.npos);
        std::string theme = get("stuff\\terraform\\themes\\desert.txt"); CHECK(theme.find("AddCharacter = \"LWSM_raider\"") != theme.npos && theme.find("LWSM_survivor") == theme.npos && theme.find("Cowboy") != theme.npos); CHECK(!p.has("stuff\\terraform\\themes\\piratestartertheme.txt") && firstWorld("PirateStarterTheme") && !firstWorld("PirateTheme") && !firstWorld("LWSM_starterTheme"));  // "every biome" leaves the first worlds to the animals their quests need
        {   // how common the player's own characters are is a real share of everyone who appears
            auto shares = [&](const std::string& t) { std::map<std::string, double> v; std::string who; double all = 0; for (auto& l : lines(t)) { auto q = words(noComment(l)); if (q.size() < 2) continue; if (q[0] == "AddCharacter") { who = q[1]; v[who] = 1; } else if (q[0] == "Weight" && !who.empty()) v[who] = atof(q[1].c_str()); } for (auto& x : v) all += x.second; for (auto& x : v) x.second /= all; return v; };
            auto near_ = [](double a, double b) { return std::abs(a - b) < b * .01; }; auto s = shares(theme); CHECK(near_(s["LWSM_raider"], 1 / 40.) && near_(s["LWSM_bare"], 1 / 40.)); const std::string list = "Characters\r\n{\r\n"; auto with = [&](const std::string& t, const std::vector<Spawn>& v) { return shares(t + spawnText(v, usualWeight(t))); };
            std::string t = list + "\tAddCharacter = \"A\"\r\n\t\tWeight = 3\r\n\tEndCharacter\r\n\tAddCharacter = \"B\"\r\n\tEndCharacter\r\n"; CHECK(usualWeight(t) == 4); s = with(t, {{"r", RARE}, {"s", SOMETIMES}, {"o", OFTEN}, {"v", VERY_OFTEN}}); CHECK(near_(s["r"], 1 / 500.) && near_(s["s"], 1 / 150.) && near_(s["o"], 1 / 40.) && near_(s["v"], 1 / 10.));
            std::vector<Spawn> crowd; for (int i = 0; i < 40; i++) crowd.push_back({"s" + std::to_string(i), SOMETIMES}); for (int i = 0; i < 9; i++) crowd.push_back({"v" + std::to_string(i), VERY_OFTEN}); s = with(t, crowd); double few = 0, many = 0; for (auto& x : s) (x.first[0] == 's' ? few : many) += x.first[0] == 's' || x.first[0] == 'v' ? x.second : 0; CHECK(near_(few, .1) && near_(many, .4));  // however many there are
            CHECK(usualWeight(t + "AddCharacter = \"Fish\"\r\nWeight = 50\r\nSetFlag = \"WaterSpawn\"\r\nEndCharacter\r\nAddCharacter = \"King\"\r\nWeight 9\r\nSetFlag = \"OnlyOne\"\r\nEndCharacter\r\nAddCharacter = \"Bat\"\r\nWeight = 2\r\nSpawn_Time = Night\r\nEndCharacter\r\nAddCharacter = \"LWSM_x\"\r\nEndCharacter\r\n") == 4);
            CHECK(usualWeight(list) == 0 && spawnText({{"a", OFTEN}}, 0).empty() && spawnText({{"a", OFTEN, true}}, 0).find("OnlyOne") != std::string::npos); CHECK(spawnText({{"a", SOMETIMES}}, 4).find("SetFlag = \"OnlyOne\"") != std::string::npos && spawnText({{"a", OFTEN}}, 4).find("OnlyOne") == std::string::npos);
            for (int k = 0; k < 4; k++) CHECK(howCommon(kCommonWeight[k]) == k); CHECK(howCommon(NewCharacter().weight) == SOMETIMES && howCommon(3) == OFTEN && howCommon(.05f) == RARE);  // characters made before keep the word they had
        }
        {   // a biome of the player's own is next to the game's in every list
            auto read = [&](const std::string& f) { return get(f.c_str()); }; const std::string t = "stuff\\terraform\\"; const std::string def = read(t + "biomes\\definitions\\lwsm_hills.txt"), th = read(t + "themes\\lwsm_hillstheme.txt"), types = read(t + "worldtypes.txt"), groups = read(t + "biomes\\groups\\index.txt");
            CHECK(!def.compare(0, 20, "BiomeFileVersion 5\r\n") && def.find("DefaultTheme \"LWSM_hillsTheme\" 1.0") != def.npos && def.find("IconFileName \"ThemeIcon_LWSM_hills\"") != def.npos && def.find("AddBrickType = #Snow") != def.npos);
            CHECK(th.find("AddCharacter = \"LWSM_raider\"") != th.npos && th.find("Cowboy") != th.npos); CHECK(read(t + "biomes\\groups\\singlebiome_lwsm_hills.txt").find("Type = \"LWSM_hills\"") != std::string::npos);
            CHECK(groups.find("Tier1SingleBiomeGroup\r\n") != groups.npos && groups.find("BiomeGroup SingleBiome_LWSM_hills 3.0 Tier3SingleBiomeGroup") != groups.npos && groups.find("BiomeGroup SingleBiome_LWSM_hills 1.0 LWSM_Biomes") != groups.npos);
            CHECK(types.find("ShortName = \"T\"") != types.npos && types.find("BiomeGroup = \"LWSM_Biomes\"") != types.npos); CHECK(read(t + "biomes\\groups\\allbiomes.txt").find("Type = \"LWSM_hills\"") != std::string::npos); CHECK(read(t + "biomes\\galaxymapbiomecolours.txt").find("Name = \"LWSM_hills\"") != std::string::npos);
            CHECK(read(t + "themes\\index.txt").find("LWSM_hillsTheme.txt 1\r\n") != std::string::npos); CHECK(get("stuff\\text\\patch.csv").find("\"LWSM_HILLSTHEME\",\"All\",\"Game\",\"Snowy Hills\"") != std::string::npos); tex::Image icon; CHECK(tex::decode(p.read("icons\\themeicons\\themeicon_lwsm_hills_dx11.tex"), icon) && icon.w == 256);
        }
        CHECK(!p.has("chars\\templatecharacters\\minifigtemplate_standard.txt") && !p.has("chars\\minifig\\custom\\custom_01.txt"));  // the game's own characters stay as they are
        CHECK(get("abilities\\lwsm_characters.txt").find("AggressiveBehaviour") != std::string::npos); CHECK(get("stuff\\text\\patch.csv").find("Rai'der") != std::string::npos);
        {   // The character editor: only what characters have that the player can meet, the way they have it, and armor in every material. All of it is locked.
            std::vector<std::string> rows; for (size_t at = 0; (at = x.find("<resource ", at)) != x.npos; at++) rows.push_back(x.substr(at, x.find("</resource>", at) - at)); auto by = [&](const std::string& e, const char* who) { return e.find("\"" + std::to_string(cd::nameHash(who)) + "\"") != e.npos; };
            auto entries = [&](const std::string& part) { std::vector<std::string> v; for (auto& e : rows) if (e.find("LWSM_" + part) != e.npos) v.push_back(e); return v; };
            for (auto& e : rows) if (e.find("LWSM_") != e.npos || by(e, "LWSM_raider") || by(e, "LWSM_bare")) CHECK((e.find("unlocked_by_default=\"true\"") != e.npos) == by(e, "LWSM_survivor")); for (auto& e : rows) CHECK(!by(e, "LWSM_guard") && !by(e, "LWSM_twin"));
            {   // what the Survivor has on is the player's from the start, the way they have it on, and nothing else is
                const NewCharacter hero = characterFromText("survivor", sm::readFile(dir / "SurvivalMode" / "characters" / "survivor.txt")); size_t theirs_ = 0; int shirts = 0, hats = 0, plain = 0; for (auto& e : rows) if (by(e, "LWSM_survivor")) { theirs_++; const std::string path = attr(e.substr(0, e.find('>')), "path"); const bool tint = !attr(e.substr(0, e.find('>')), "tint").empty(); shirts += path.find("LWSM_shirt_") != path.npos; hats += tint && path.find("Hat") == 0; plain += !tint && path.find("LWSM_") == path.npos; } else CHECK(e.find("unlocked_by_default=\"true\"") == e.npos);
                printf("the Survivor has %zu parts, and %zu are open: %d shirt, %d hat, %d unchanged\n", hero.parts.size(), theirs_, shirts, hats, plain); CHECK(theirs_ == hero.parts.size() && shirts == 1 && hats == 1 && plain == 1);
            }
            auto shirt = entries("shirt"); CHECK(shirt.size() == 2 && by(shirt[1], "LWSM_survivor") && !by(shirt[0], "LWSM_survivor") && by(shirt[0], "LWSM_bare") && shirt[0].find("path=\"Body\\LWSM_shirt\"") != std::string::npos); CHECK(entries("both").empty());  // the green one of the guard, who never appears, isn't there
            auto cap = entries(studio::heldId("custom_cap|Lava") + "_helmet"), other = entries(studio::heldId("custom_cap|Stone") + "_helmet"), vest = entries(studio::heldId("custom_vest|Lava") + "_chest"); CHECK(cap.size() == 1 && by(cap[0], "LWSM_raider") && other.size() == 1 && other[0].find("<character") == std::string::npos && vest.size() == 1);
            CHECK(entries("custom_cap_").size() == w->materials.size() && entries("custom_vest_").size() == w->materials.size() && entries("custom_pants_").empty() && entries("custom_blade").empty()); size_t hats = x.find("<resource_pool name=\"Hat\">"), backs = x.find("<resource_pool name=\"Torso_Attachment\">"); CHECK(hats != x.npos && backs != x.npos && x.find(studio::heldId("custom_cap|Lava")) > hats && x.find(studio::heldId("custom_vest|Lava")) > backs);
            const auto in = sm::standinsFromText(sm::readFile(dir / "SurvivalMode" / "standins.txt")); std::map<std::string, int> bases; CHECK(!in.object.empty()); for (auto& b : in.bases) { bases[b.def]++; Bytes a = p.read("chars\\super_character\\" + b.file + "_dx11.gsc"), t = p.read("chars\\super_character\\" + b.file + "_dx11.nxg_textures"); CHECK(!b.sceneIds.empty() && b.textureIds.size() == 1 && b.marks.size() >= 3 && b.marks[1] - b.marks[0] == size_t(models::kSkin * models::kSkin / 2) && !memcmp(&a[b.sceneIds[0]], &t[b.textureIds[0]], 16)); gsc::Model(a).firstMesh(); }
            CHECK(bases["custom_cap"] == 1 && bases["custom_vest"] == 1 && bases["custom_pants"] == 2 && bases.size() == 3); CHECK(p.has("icons\\lwsm\\row_dx11.tsh"));
            auto locks = sm::unlocksFromText(sm::readFile(dir / "SurvivalMode" / "unlocks.txt")); CHECK(locks["LWSM_raider"].how.kind == sm::Unlock::STUDS && locks["LWSM_bare"].how.material == "Lava" && !locks.count("LWSM_survivor")); auto may = sm::chancesFromText(sm::readFile(dir / "SurvivalMode" / "chances.txt")); CHECK(may.size() == 1 && may["LWSM_raider"].items[sm::HEAD] == std::vector<std::string>{"custom_cap"} && may["LWSM_raider"].usual[sm::HEAD] == "Lava" && may["LWSM_raider"].usual[sm::WEAPON] == "Lava");
            CHECK(get("chars\\collection.txt").find("collect \"LWSM_bare\" locked no_progress") != std::string::npos);
        }
        {   // the game gets room for the records of all these items, and its saved games keep their size
            const std::string c = get("collectables\\collectables.cfg"), l = get("chars\\items.txt"); int mine = 0; for (size_t at = 0; (at = l.find("item_type LWSM_", at)) != l.npos; at++) mine++; CHECK(mine >= 900);
            CHECK(c == "; NumOfCollectableInstancesInMemoryPool 7\r\nNumOfCollectableInstancesInMemoryPool\t" + std::to_string(1400 + mine + 1500) + "\t; most\r\nNumOfCollectableInstancesInSavePool BASE 1000\r\nNumOfCollectableInstancesInSavePool DLC 50\r\n");
            std::string t = "Other 5"; content::makeRoom(t, 10); CHECK(t == "Other 5\r\nNumOfCollectableInstancesInMemoryPool 2810\r\n"); t = "NumOfCollectableInstancesInMemoryPool 900"; content::makeRoom(t, 10); CHECK(t == "NumOfCollectableInstancesInMemoryPool 2810");
        }
        {   // everything of the player's own has an icon in the character editor, found the way the game finds it
            auto in = sm::standinsFromText(sm::readFile(dir / "SurvivalMode" / "standins.txt")); const std::string xml = get(Catalog::kMainXml); auto up = [](std::string s) { for (char& c : s) c = char(toupper(uint8_t(c))); return s; };
            auto shown = [&](const std::string& name, tex::Image& icon) {
                auto it = in.icons.find(up(name)); if (it == in.icons.end()) return false;
                const Bytes b = p.read("icons\\lwsm\\parts" + std::to_string(it->second) + "_dx11.tsh"); auto u = [&](size_t at) { return uint32_t(b[at]) << 24 | uint32_t(b[at + 1]) << 16 | uint32_t(b[at + 2]) << 8 | b[at + 3]; }; auto f = [&](size_t at) { uint32_t v = u(at); float x; memcpy(&x, &v, 4); return x; };
                const size_t pic = 0x55 + u(0x51); tex::Image sheet; if (memcmp(&b[0x55], ".CC4HSXTHSXT", 12) || memcmp(&b[pic], "DDS ", 4) || !tex::decode(Bytes(b.begin() + long(pic), b.end()), sheet)) return false;
                uint32_t h = 0x811C9DC5; for (char c : up(name)) h = h * 0x1000193 ^ uint8_t(c);
                for (uint32_t i = 0; i < u(0x69); i++) if (const size_t e = 0x6D + i * 56; u(e + 52) == h) {
                    const float x0 = f(e) * float(sheet.w), y0 = (1 - f(e + 12)) * float(sheet.h), x1 = f(e + 8) * float(sheet.w), y1 = (1 - f(e + 4)) * float(sheet.h); if (u(e + 16) != uint32_t(x0) || u(e + 20) != uint32_t(y0) || x1 - x0 != 256 || y1 - y0 != 256 || memcmp(&b[e + 32], "1TXD", 4)) return false;
                    icon.w = icon.h = 256; icon.px.clear(); for (size_t y = 0; y < 256; y++) { const uint8_t* r = &sheet.px[((y + size_t(y0)) * size_t(sheet.w) + size_t(x0)) * 4]; icon.px.insert(icon.px.end(), r, r + 1024); } int solid = 0; for (size_t k = 3; k < icon.px.size(); k += 4) solid += icon.px[k] > 128; return solid > 500 && solid < 64000;
                }
                return false; };
            int mine = 0, without = 0; tex::Image icon; for (size_t at = 0; (at = xml.find("icon_path=\"LWSM_part.", at)) != xml.npos; at++) { const std::string n = xml.substr(at + 11, xml.find('"', at + 11) - at - 11); CHECK(shown(n, icon)); mine++; } for (size_t at = 0; (at = xml.find("<resource path=\"", at)) != xml.npos; at++) { const std::string l = xml.substr(at, xml.find('>', at) - at); without += l.find("LWSM_") != l.npos && l.find("icon_path=\"\"") != l.npos && l.find("LWSM_custom") != l.npos; }
            printf("icons: %d parts, %zu in all\n", mine, in.icons.size()); CHECK(mine >= 3 && !without); for (const char* who : {"raider", "guard", "survivor", "bare"}) { CHECK(shown(std::string("LWSM_") + who, icon)); CHECK(get((std::string("chars\\minifig\\lwsm\\lwsm_") + who + ".txt").c_str()).find(std::string("icon_override \"LWSM_") + who + "\"") != std::string::npos); }
            // The brick that drops has the shape of the game's Gold Brick, or else of a brick of the mod's own.
            for (int own = 0; own < 2; own++) { bool is = false; studio::World none; none.finder = std::make_unique<ModelFinder>(none.files); studio::Mesh m = studio::looseBrick(own ? none : *w, &is); studio::Vec lo, hi; studio::bounds(m, lo, hi); const studio::Vec s = hi - lo, c = lo + hi; CHECK(is == bool(own) && !m.empty() && std::fabs(std::max({s.x, s.y, s.z}) * studio::kUnit - .18f) < 1e-4f && std::fabs(c.x) + std::fabs(c.y) + std::fabs(c.z) < 1e-4f); }
            models::Mesh brick; CHECK(models::fromFile(sm::readFile(dir / "SurvivalMode" / "models" / "material_brick.weapon.mesh"), brick));
        }
        std::string mark; {   // every weapon and piece of armor is an item of the game's own
            auto in = sm::standinsFromText(sm::readFile(dir / "SurvivalMode" / "standins.txt")); CHECK(in.stands.size() == 900 && in.looks.size() == 4 && in.like.size() == 13 && in.shapes.size() == 14 && in.shapes.back().def == sm::kLooseBrick); const std::string list = get("chars\\items.txt"); std::set<int> seen; std::set<std::string> known; for (size_t at = 0; (at = list.find("item_type ", at)) != list.npos; at += 10) known.insert(list.substr(at + 10, list.find_first_of(" \r\n", at + 10) - at - 10));
            for (auto& i : in.stands) { seen.insert(i.number); CHECK(known.count(i.type)); } for (auto& m : in.shapes) { seen.insert(m.number); CHECK(m.number < sm::kCopies && p.has("chars\\misc\\items\\" + m.file + "_dx11.gsc")); if (m.def == "custom_blade") mark = m.file.substr(5); } for (auto& m : in.shapes) {  // a copy of a model is told apart by what the mod changes in it, and still fits together
                Bytes a = p.read("chars\\misc\\items\\" + m.file + "_dx11.gsc"), b = p.read("chars\\misc\\items\\" + m.file + "_dx11.nxg_textures"); CHECK(!m.sceneIds.empty() && m.textureIds.size() == 1 && m.marks.size() >= 3 && m.marks[1] - m.marks[0] == size_t(models::kSkin * models::kSkin / 2) && !memcmp(&a[m.sceneIds[0]], &b[m.textureIds[0]], 16) && a[m.sceneIds[0] + 2] == 0); if (m.sceneIds.empty() || m.textureIds.empty()) continue;
                copies::Name n; const std::string path = "x\\" + m.file + "_9001_DX11."; CHECK(copies::parse((path + "GSC").c_str(), n) && n.model == m.number && n.copy == 9001); copies::fill(m, n, 0, a.data(), a.size()); CHECK(copies::parse((path + "NXG_TEXTURES").c_str(), n)); copies::fill(m, n, 0, b.data(), b.size());
                gsc::Model(a).firstMesh(); gsc::Textures t(b); CHECK(gameReads(a, 48) && models::findMark(&t.d[t.list[0].dds + 128]) == 9001 && !memcmp(&a[m.sceneIds[0]], &b[m.textureIds[0]], 16) && a[m.sceneIds[0] + 2] == 1);
            }
            for (auto& l : in.looks) seen.insert(l.first); CHECK(seen.size() == 900 + 14 + 4); for (auto& l : in.like) CHECK(!l.second.empty() && (in.patterns.count(l.second) ? known.count(l.second) > 0 : w->catalog.items.find(l.second) != nullptr));
            CHECK(in.like["custom_blade"] == in.like["game_pickaxea"] && in.like["custom_blade"] != in.like["game_sword_gold"]); const std::string place = in.stands[0].type; std::string b = list.substr(list.find("item_type " + place)); b.resize(b.find('}')); CHECK(list.find("item_type Cookie") < list.find(place) && b.find("\ticon \"LWSM\\I\"") != b.npos && b.find("ItemCanBeCollected") != b.npos); if (in.like["custom_blade"].empty() || in.like["custom_blade"] != in.like["game_pickaxea"]) for (auto& l : in.like) printf("  %s is like %s\n", l.first.c_str(), l.second.c_str());
            tex::Image icon; Bytes ib = p.read("icons\\lwsm\\i_dx11.tex"); CHECK(tex::decode(ib, icon) && icon.w == models::kPicture && icon.px[3] == 0 && !models::findMark(&ib[128])); CHECK(sm::readFile(dir / "SurvivalMode" / "owners.txt").find("custom_blade LWSM_") == sm::readFile(dir / "SurvivalMode" / "owners.txt").find("custom_blade"));
        }
        Bytes g = p.read("chars\\misc\\items\\lwsm\\" + mark + "_dx11.gsc"); gsc::Mesh m = gsc::Model(g).firstMesh(); CHECK(m.idx.size() == 3); int wrong = 0; for (size_t i = 0; i + 2 < m.idx.size(); i += 3) wrong += Template::facing(m, i) < -1e-9f; CHECK(!wrong);
        int models = 0; for (auto& n : p.names) if (n.size() > 4 && !n.compare(n.size() - 4, 4, ".gsc") && n.find("lwsm") != n.npos) { models++; CHECK(gameReads(p.read(n), 48)); } { auto f = [&](size_t back, int k) { uint32_t v = 0; for (int i = 0; i < 4; i++) v = v << 8 | g[g.size() - 128 - back + size_t(k * 4 + i)]; float x; memcpy(&x, &v, 4); return x; }; for (int k = 0; k < 3; k++) CHECK(f(40, k) == f(48 + 36, k) && f(16, k) == f(48 + 20, k)); CHECK(f(40, 3) == 600 && std::abs(f(16, 0) - .05f) < .001f && std::abs(f(16, 3) - .0707f) < .001f); } CHECK(models >= 8 + 5 && gameReads(model(), 48));
        gsc::Textures t(p.read("chars\\misc\\items\\lwsm\\" + mark + "_dx11.nxg_textures")); CHECK(models::findMark(&t.d[t.list[0].dds + 128])  > 0); CHECK(std::search(g.begin(), g.end(), kId, kId + 16) == g.end());
        auto r = studio::rebuild(dir, *w, quiet); dat::Archive q((dir / r.file).string(), true); CHECK(!Files::outdated(dir));
        {   // only what changed is fitted and drawn again, and the result is always the same as that of doing everything
            const fs::path m = dir / "SurvivalMode"; auto all = [&] { std::map<std::string, std::string> v; v["patch"] = sm::readFile(dir / "PATCH0.DAT"); for (const char* f : {"standins.txt", "capes.txt", "owners.txt"}) v[f] = sm::readFile(m / f); for (auto& e : fs::directory_iterator(m / "models")) v[e.path().filename().string()] = sm::readFile(e.path()); return v; };
            typedef std::set<std::string> Names; auto go = [&](bool everything = false, const char* app = "") { auto x = studio::rebuild(dir, *w, quiet, everything, app); Names n(x.made.begin(), x.made.end()); CHECK(n.size() == x.made.size()); n.erase("part.broken"); n.erase("item.custom_bare"); return n; };  // those two have a problem, so they are tried each time
            auto edit = [&](const fs::path& f, const std::string& from, const std::string& to) { std::string t = sm::readFile(f); const size_t at = t.find(from); CHECK(at != t.npos); if (at != t.npos) t.replace(at, from.size(), to); sm::writeFile(f, t); };
#ifdef COMPARE  // takes a while, so not in the build that looks for memory mistakes
            auto compare = [&] { const auto now = all(); go(true); CHECK(now == all()); };
#else
            auto compare = [&] { CHECK(all().size() > 20); };
#endif
            auto check = [&](const char* what, const Names& want, bool exact = true) { const Names n = go(); const bool ok = exact ? n == want : std::includes(n.begin(), n.end(), want.begin(), want.end()); CHECK(ok); if (!ok) { printf("  %s:", what); for (auto& x : n) printf(" %s", x.c_str()); printf("\n"); } compare(); };
            const Names full = go(true); CHECK(full.size() > 20 && full.count("item.custom_vest") && full.count("portrait.raider")); check("nothing", {});
            const fs::path raider = m / "characters" / "raider.txt", vest = m / "items" / "vest.txt"; edit(raider, "health=", "health=1"); edit(raider, "name=", "name=Old "); check("a character's numbers", {});
            edit(vest, "power=", "power=1"); edit(vest, "name=", "name=Old "); check("an item's name and numbers", {});
            NewCharacter k = characterFromText("raider", sm::readFile(raider)); k.parts["Body Front"] = {"lwsm:shirt"}; sm::writeFile(raider, toText(k)); check("what a character wears", {"portrait.raider"});
            edit(vest, "scale=1.5", "scale=1.4"); { const Names n = go(); CHECK(n.count("item.custom_vest") && n.count("base.custom_vest.chest")); for (auto& x : n) { const bool mine = x.find("vest") != x.npos || !x.compare(0, 9, "portrait."); CHECK(mine); if (!mine) printf("  %s\n", x.c_str()); } compare(); }
            std::string shirt; for (auto& e : fs::directory_iterator(m / "parts")) if (e.path().filename() == "shirt.png") shirt = sm::readFile(e.path()); CHECK(!shirt.empty()); sm::writeFile(m / "parts" / "shirt.png", shirt + "x"); check("a picture", {"part.shirt", "icon.shirt", "portrait.raider", "portrait.bare"}, false);
            // Something is missing, damaged, cut short, or from another version of the app
            fs::remove(m / "models" / "custom_vest.low"); check("a lost file", {"item.custom_vest"}); sm::writeFile(m / "models" / "custom_vest.low", "x"); check("a damaged file", {"item.custom_vest"});
            for (const char* f : {"item.custom_vest", "part.shirt", "portrait.raider"}) { const std::string t = finished::load(m / "finished" / f); CHECK(t.size() > 60); finished::Work o; const std::string body = t.substr(32); CHECK(finished::fromBytes(body, o) && finished::toBytes(o) == body); for (size_t n = 0; n < body.size(); n += 1 + body.size() / 60) CHECK(!finished::fromBytes(body.substr(0, n), o)); CHECK(!finished::fromBytes(body + "x", o)); sm::writeFile(m / "finished" / f, t.substr(0, t.size() / 2)); }
            check("cut short", {"item.custom_vest", "part.shirt", "portrait.raider"});
            const Names other = go(false, "2"); CHECK(other == full); CHECK(go(false, "2").empty());
            sm::writeFile(m / "finished" / "item.custom_gone", "x"); fs::remove(m / "characters" / "bare.txt"); go(false, "2"); CHECK(!fs::exists(m / "finished" / "item.custom_gone") && !fs::exists(m / "finished" / "portrait.bare"));
            std::mt19937 dice(4); for (int kind = 0; kind < 6; kind++) for (int side : {1, 3, 64, 200}) { tex::Image a, b; a.w = side; a.h = side + kind; for (int i = 0; i < a.w * a.h; i++) for (int c = 0; c < 4; c++) a.px.push_back(uint8_t(kind == 0 ? 7 : kind == 1 ? dice() : kind == 2 ? (c == 3 ? 255 : i / 3 + c) : kind == 3 ? (c == 3 ? 255 : i * 5 * (c + 1) / 7) : kind == 4 ? (i / 90 % 3) * 80 : (c == 3 ? i / 50 : i * 13))); b.w = a.w; b.h = a.h; const std::string t = finished::packed(a); CHECK(finished::unpacked(t, b) && b.px == a.px); b.w++; CHECK(!finished::unpacked(t, b)); }
        }
    } catch (std::exception& e) { CHECK(!"no exception"); printf("  %s\n", e.what()); }
    try { studio::removePatch(dir); } catch (std::exception&) { CHECK(!"patch removal"); }
    CHECK(!fs::exists(dir / "PATCH0.DAT") && sm::readFile(dir / "PATCH.DAT") == theirs); std::error_code ec; fs::remove_all(dir, ec);
    capesTest();
    if (failed) printf("%d FAILED\n", failed); else printf("content: all passed\n");
    return failed != 0;
}
