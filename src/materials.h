// The game's own materials: everything terrain and builds are made of, and what the Paint, Build and Landscape tools offer.
//
// Names and ids are the game's. The colors here are a starting point: Forge reads the player's game files and writes
// SurvivalMode/materials.txt with the real names, colors and biomes, and anything this list doesn't know.
#pragma once
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace sm {
enum Look { PLASTIC, LEAFY, EARTH, SANDY, ROCK, WOODEN, ICY, LIQUID, GEM, MOLTEN, NEON, SWEET, METAL, GOLDEN, CLEAR, LOOKS };
enum Bonus { NOTHING, MEND, STUDS, BLOCK, CRIT, GATHER };
struct Material {
    std::string id, name; float rgb[3]; Look look;
    float power, durability, price;  // multiply protection / damage / speed, durability, and price
    Bonus bonus; int amount;         // seconds per point mended, or a percentage
    std::vector<int> biomes{};
    // How the game itself draws it (CellTypes.txt): bricks blend between two colors, and may glow, shine like metal, flow or be see-through.
    float rgb2[3] = {}, alpha = 1; bool glows = false, metal = false, flows = false, exact = false;  // exact: read from the game's files
    int has(Bonus b) const { return bonus == b ? amount : 0; }
};
// For some of the game's characters it matters what a weapon is made of.
inline std::string metalWord(const Material& m) { return m.look == GOLDEN ? "gold" : m.look == METAL ? "silver" : m.look == GEM || m.look == CLEAR ? "crystal" : m.name.find("Black") != std::string::npos || m.id == "Basalt" || m.id == "Bedrock" ? "black" : ""; }
inline const std::string kCountsItem = "LWSM_item_", kCountsMade = "LWSM_made_";
inline std::string effectText(const Material& m) {
    const std::string n = std::to_string(m.amount) + "% ";
    switch (m.bonus) {
        case MEND: return "Mends itself, 1 durability every " + std::to_string(m.amount) + " seconds";
        case STUDS: return "+" + n + "studs per worn piece; tools sometimes work for free";
        case BLOCK: return n + "chance per armor piece to block a hit; tools sometimes don't wear";
        case CRIT: return n + "chance to hit twice as hard; armor and tools sometimes don't wear";
        case GATHER: return n + "chance of an extra brick when you collect";
        default: return "Plain and dependable";
    }
}

// Until the game's own numbers are known: two shades of the color, and the effects that go with the kind of material.
inline void guessLook(Material& m) {
    const float by = m.look == PLASTIC || m.look == METAL || m.look == GOLDEN || m.look == CLEAR || m.look == NEON ? 1.f : .8f; for (int k = 0; k < 3; k++) m.rgb2[k] = m.rgb[k] * by;
    m.glows = m.look == MOLTEN || m.look == NEON; m.metal = m.look == METAL || m.look == GOLDEN; m.flows = m.id == "Lava" || m.look == LIQUID; if (m.id == "Lava") { m.rgb2[0] = 1; m.rgb2[1] = .72f; m.rgb2[2] = .12f; }
}
// How strongly it gives off light of its own. Flowing lava is the brightest thing the game has.
inline float glowOf(const Material& m) { return !m.glows ? 0.f : m.look == MOLTEN && m.flows ? 3.f : m.look == MOLTEN ? 1.6f : 1.8f; }
inline float metalOf(const Material& m) { return m.metal ? 1.f : 0.f; }
inline float shineOf(const Material& m) { return m.metal ? .9f : m.look == GEM || m.look == ICY || m.look == LIQUID || m.look == CLEAR ? .8f : m.look == PLASTIC || m.look == NEON ? .5f : .3f; }

inline std::vector<Material> defaultMaterials() {
    std::vector<Material> v;
    auto m = [&](const char* id, const char* name, uint32_t c, Look l, float power, float dur, float price, Bonus b, int amount) { v.push_back({id, name, {float(c >> 16) / 255, float(c >> 8 & 255) / 255, float(c & 255) / 255}, l, power, dur, price, b, amount}); guessLook(v.back()); };
    // wood, the starter material, comes first
    m("VariedColWood", "Wood", 0x8C592B, WOODEN, .50f, .50f, .4f, MEND, 90); m("DarkWood", "Dark Wood", 0x523119, WOODEN, .58f, .62f, .5f, MEND, 90); m("LightWood", "Light Wood", 0xC29157, WOODEN, .48f, .55f, .45f, MEND, 70);
    m("Grass", "Grass", 0x5C9E33, LEAFY, .30f, .35f, .2f, MEND, 30); m("Grass_Plains", "Plains Grass", 0x7AAD3D, LEAFY, .30f, .38f, .2f, MEND, 30); m("Grass_Woodland", "Woodland Grass", 0x47802E, LEAFY, .33f, .38f, .22f, MEND, 28);
    m("DryGrass", "Dry Grass", 0xB8A84D, LEAFY, .32f, .30f, .2f, MEND, 45); m("DryMedGrass", "Parched Grass", 0xCCB361, LEAFY, .34f, .28f, .2f, MEND, 50); m("TallGrass", "Tall Grass", 0x4D9429, LEAFY, .28f, .42f, .25f, MEND, 25);
    m("SnowyGrass", "Snowy Grass", 0xC7DBCC, LEAFY, .36f, .40f, .3f, MEND, 40); m("MushroomGrass", "Mushroom Grass", 0x6B8C73, LEAFY, .40f, .45f, .4f, MEND, 20); m("SpookyGrass01", "Spooky Grass", 0x4D5C38, LEAFY, .45f, .42f, .4f, CRIT, 5); m("SpookyGrass02", "Spooky Foliage", 0x5C4D57, LEAFY, .48f, .40f, .45f, CRIT, 6);
    m("TaigaGrass01", "Forest Grass", 0x3D6B33, LEAFY, .34f, .40f, .25f, MEND, 28); m("TaigaGrass02", "Bracken", 0x806B2E, LEAFY, .38f, .42f, .3f, MEND, 35); m("TaigaGrass03", "Moss", 0x668029, LEAFY, .32f, .55f, .3f, MEND, 15);
    m("RainforestFloor", "Rainforest Floor", 0x425724, LEAFY, .38f, .48f, .3f, MEND, 25); m("Foliage", "Foliage", 0x2E7529, LEAFY, .30f, .45f, .25f, MEND, 18); m("AutumnLeaves", "Autumn Leaves", 0xD16B1F, LEAFY, .36f, .32f, .3f, MEND, 40);
    m("Mud", "Mud", 0x5C3D26, EARTH, .35f, .60f, .2f, GATHER, 8); m("DryMud", "Dry Mud", 0x8C6B47, EARTH, .45f, .65f, .25f, GATHER, 8); m("DullMud", "Dull Mud", 0x615442, EARTH, .38f, .62f, .22f, GATHER, 8);
    m("RustyDirt", "Rusty Dirt", 0x7A4529, EARTH, .50f, .60f, .35f, GATHER, 10); m("DirtyRust", "Dirty Rust", 0x944D29, EARTH, .60f, .55f, .4f, GATHER, 10);
    m("Sand", "Sand", 0xE6CC8C, SANDY, .35f, .45f, .2f, GATHER, 15); m("WetSand", "Wet Sand", 0xB39461, SANDY, .40f, .55f, .25f, GATHER, 14); m("RedSand", "Red Sand", 0xCC7340, SANDY, .42f, .50f, .3f, GATHER, 15); m("DarkRedSand", "Dark Red Sand", 0xA8542E, SANDY, .46f, .55f, .35f, GATHER, 15); m("DarkerRedSand", "Darker Red Sand", 0x853D24, SANDY, .50f, .60f, .4f, GATHER, 16); m("RustySand", "Rusty Sand", 0xBD7A47, SANDY, .48f, .52f, .35f, GATHER, 15);
    m("CanyonFloor", "Canyon Floor", 0xC2804D, SANDY, .55f, .70f, .4f, GATHER, 10); m("CanyonTop", "Canyon Plateau", 0xD6995C, SANDY, .58f, .72f, .42f, GATHER, 10); m("MesaCol1", "Mesa Desert", 0xC76E3D, SANDY, .56f, .70f, .42f, GATHER, 11);
    m("Stone", "Stone", 0x8C8C8A, ROCK, .75f, 1.00f, .7f, NOTHING, 0); m("DarkStone", "Dark Stone", 0x545759, ROCK, .82f, 1.15f, .85f, NOTHING, 0); m("CaveStone01", "Cave Stone", 0x6B6661, ROCK, .80f, 1.10f, .8f, NOTHING, 0); m("Limestone", "Limestone", 0xCCC2A3, ROCK, .68f, .95f, .65f, GATHER, 6); m("Sandstone", "Sandstone", 0xD1AD70, ROCK, .65f, .85f, .6f, GATHER, 10);
    m("Granite", "Granite", 0x9E857A, ROCK, .90f, 1.60f, 1.2f, NOTHING, 0); m("Basalt", "Basalt", 0x333338, ROCK, 1.05f, 2.00f, 2.0f, CRIT, 4); m("Bedrock", "Bedrock", 0x242426, ROCK, 1.30f, 4.00f, 8.0f, BLOCK, 4); m("Chalk", "Chalk", 0xEDEBE0, ROCK, .55f, .60f, .5f, GATHER, 12); m("Moon_Rock", "Moon Rock", 0xA8A8AD, ROCK, 1.00f, 1.50f, 2.2f, BLOCK, 3); m("Brick", "Brick", 0xA33D2E, ROCK, .85f, 1.30f, 1.0f, NOTHING, 0);
    m("HotRock", "Hot Rock", 0x732914, MOLTEN, 1.10f, .90f, 1.8f, CRIT, 12); m("CoolingLava", "Cooling Lava", 0x591A0F, MOLTEN, 1.20f, 1.10f, 2.4f, CRIT, 14); m("Lava", "Lava", 0xFF610D, MOLTEN, 1.50f, .55f, 3.5f, CRIT, 25);
    m("Ice", "Ice", 0xADDBF5, ICY, .80f, .45f, .8f, BLOCK, 5); m("Snow", "Snow", 0xF2F7FF, ICY, .30f, .30f, .2f, BLOCK, 3); m("Cloud", "Cloud", 0xF7F7FA, ICY, .25f, .80f, 1.0f, BLOCK, 8);
    m("RiverWater", "River Water", 0x408CBF, LIQUID, .35f, .90f, .8f, MEND, 20); m("OceanWater", "Ocean Water", 0x1A619E, LIQUID, .45f, 1.00f, 1.0f, MEND, 20); m("DeepOceanWater", "Deep Ocean Water", 0x0D336B, LIQUID, .60f, 1.20f, 1.6f, MEND, 18); m("RainforestWater", "Rainforest Water", 0x33806B, LIQUID, .40f, .95f, .9f, MEND, 18); m("SwampWater", "Swamp Water", 0x4D5C2E, LIQUID, .50f, .80f, .9f, CRIT, 6); m("WhiteWater", "Volcanic Water", 0xCCE0E6, LIQUID, .65f, .85f, 1.4f, CRIT, 10); m("CreamSodaWater", "Soda Water", 0xF2CC9E, LIQUID, .45f, .85f, 1.2f, STUDS, 4); m("ToxicGoo", "Slime", 0x73D926, LIQUID, .85f, 1.10f, 2.0f, CRIT, 12);
    m("CrystalSeamBG", "Blue Crystal", 0x338CF2, GEM, 1.30f, .80f, 4.0f, BLOCK, 6); m("CrystalSeamP", "Purple Crystal", 0x9940E6, GEM, 1.35f, .78f, 4.2f, CRIT, 10); m("CrystalSeamW", "Green Crystal", 0x4DE680, GEM, 1.20f, .85f, 4.0f, MEND, 30); m("CrystalSeamY", "Yellow Crystal", 0xFAD940, GEM, 1.25f, .80f, 4.2f, STUDS, 6);
    m("Emerald", "Emerald", 0x0DA64D, GEM, 1.40f, 1.60f, 6.0f, STUDS, 8); m("Ruby", "Ruby", 0xCC0D26, GEM, 1.60f, 1.50f, 6.5f, CRIT, 15); m("Sapphire", "Sapphire", 0x1433BF, GEM, 1.45f, 1.70f, 6.5f, BLOCK, 9); m("Jade", "Jade", 0x59B380, GEM, 1.15f, 2.00f, 4.5f, MEND, 40);
    m("Glow_Neon", "Neon Red", 0xFF2633, NEON, 1.10f, .70f, 3.0f, CRIT, 10); m("Glow_Neon2", "Neon Purple", 0xB333FF, NEON, 1.05f, .75f, 3.0f, BLOCK, 5); m("Glow_Neon3", "Neon Yellow", 0xFFF233, NEON, 1.00f, .70f, 3.0f, GATHER, 20);
    m("CandyFloss", "Candy Floss", 0xFA9ECC, SWEET, .30f, .40f, .6f, MEND, 12); m("Chocolate", "Chocolate", 0x542E1A, SWEET, .60f, .65f, .8f, MEND, 25); m("RedLiquorice", "Red Liquorice", 0xBF0F1A, SWEET, .70f, .75f, .9f, CRIT, 6); m("SpongeCake", "Sponge Cake", 0xF2C773, SWEET, .35f, .70f, .6f, BLOCK, 6); m("StrawberryJam", "Strawberry Jam", 0xCC1A33, SWEET, .45f, .60f, .8f, MEND, 15); m("Moon_Cheese", "Moon Cheese", 0xF2D973, SWEET, .65f, .90f, 1.8f, STUDS, 5); m("Squeaky_Floor", "Squeaky Floor", 0xD9B880, WOODEN, .55f, .80f, .8f, GATHER, 8); m("Music", "Music Brick", 0xE6E6F2, NEON, .80f, .90f, 1.5f, STUDS, 5);

    // The LEGO colors. Metals, glowing and see-through bricks are special; the plain ones differ a little by shade.
    auto metal = [&](const char* id, const char* name, uint32_t c, Look l, float p, float d, float price, Bonus b, int a) { m((std::string("LegoBrick_Metal_") + id).c_str(), name, c, l, p, d, price, b, a); };
    metal("SilverMetallic", "Silver Metallic", 0xB8BDC2, METAL, 1.00f, 1.50f, 1.5f, NOTHING, 0); metal("TitaniumMetallic", "Titanium Metallic", 0x6E7378, METAL, 1.25f, 2.80f, 5.0f, BLOCK, 5); metal("Copper", "Copper Metallic", 0xB8703D, METAL, .90f, 1.20f, 1.3f, GATHER, 12); metal("White", "Platinum Metallic", 0xE3E6E8, METAL, 1.35f, 2.20f, 6.0f, STUDS, 6); metal("WarmGold", "Warm Gold", 0xE0AD2B, GOLDEN, .80f, .60f, 3.0f, STUDS, 10); metal("MetalizedGold", "Metalized Gold", 0xF5C738, GOLDEN, .90f, .75f, 4.5f, STUDS, 14);
    for (auto& g : std::vector<std::tuple<const char*, const char*, uint32_t>>{{"Fluores_FlBlue", "Fluorescent Blue", 0x40C7FF}, {"Fluores_FlGreen", "Fluorescent Green", 0x8CFF33}, {"Fluores_FlRedOrange", "Fluorescent Reddish Orange", 0xFF6B33}, {"Phosphor_Green", "Phosphorescent Green", 0xC2F2B8}, {"Phosphor_White", "Phosphorescent White", 0xE8F2DB}, {"White_Glow", "White Glow", 0xFFFFFF}}) m((std::string("LegoBrick_") + std::get<0>(g)).c_str(), std::get<1>(g), std::get<2>(g), NEON, .95f, .90f, 2.0f, CRIT, 6);
    for (auto& g : std::vector<std::tuple<const char*, const char*, uint32_t>>{{"Blue", "Transparent Blue", 0x2B7ABF}, {"BrightGreen", "Transparent Bright Green", 0x57BF4D}, {"BrightOrange", "Transparent Bright Orange", 0xED8C2B}, {"BrightViolet", "Transparent Bright Bluish Violet", 0x7359BF}, {"Brown", "Transparent Brown", 0x735E4D}, {"Clear", "Transparent (Clear)", 0xE3EBEB}, {"Green", "Transparent Green", 0x2B8C54}, {"LightBlue", "Transparent Light Blue", 0xA3DBEB}, {"MediumViolet", "Transparent Medium Reddish Violet", 0xE373B8}, {"Red", "Transparent Red", 0xD1262B}, {"White", "Transparent White", 0xF2F2F2}, {"Yellow", "Transparent Yellow", 0xF5DE4D}}) m((std::string("LegoBrick_Trans_") + std::get<0>(g)).c_str(), std::get<1>(g), std::get<2>(g), CLEAR, .85f, .70f, 1.6f, BLOCK, 5);
    for (auto& g : std::vector<std::tuple<const char*, const char*, uint32_t>>{{"White", "White", 0xF4F4F4}, {"Black", "Black", 0x1B1B1D}, {"Grey", "Grey", 0xA1A5A2}, {"DarkGrey", "Dark Grey", 0x6D6E6C}, {"LightStoneGrey", "Light Stone Grey", 0xE5E4DE}, {"MedStoneGrey", "Medium Stone Grey", 0xA3A2A4}, {"DarkStoneGrey", "Dark Stone Grey", 0x635F61}, {"BrightRed", "Bright Red", 0xC4281B}, {"NewDarkRed", "Dark Red", 0x7B2E2F}, {"BrightBlue", "Bright Blue", 0x0D69AB}, {"EarthBlue", "Earth Blue", 0x203A56}, {"RoyalBlue", "Royal Blue", 0x4354A3}, {"LightRoyalBlue", "Light Royal Blue", 0x9FC3E9}, {"MediumBlue", "Medium Blue", 0x6E99C9}, {"PastelBlue", "Pastel Blue", 0x80BBDB}, {"LightPastelBlue", "Light Pastel Blue", 0xB4D2E3}, {"SandBlue", "Sand Blue", 0x74869C}, {"MetallicSandBlue", "Metallic Sand Blue", 0x7988A1}, {"DarkAzur", "Dark Azure", 0x469BC3}, {"MediumAzur", "Medium Azure", 0x68C3E2}, {"Aqua", "Aqua", 0xD3F2EA}, {"BrightBlueGreen", "Bright Blue Green", 0x008F9B},
        {"BrightYellow_", "Bright Yellow", 0xF5CD2F}, {"CoolYellow", "Cool Yellow", 0xFFEC6C}, {"LightYellow", "Light Yellow", 0xF9E999}, {"LightPastelYellow", "Light Pastel Yellow", 0xFBF3C2}, {"BrickYellow", "Brick Yellow", 0xD7C59A}, {"SandYellow", "Sand Yellow", 0x958A73}, {"MetallicSandYellow", "Metallic Sand Yellow", 0x948470}, {"FlameYelOrange", "Flame Yellowish Orange", 0xE29B40}, {"BrightOrange", "Bright Orange", 0xDA8541}, {"DarkOrange", "Dark Orange", 0xA05F35}, {"EarthOrange", "Earth Orange", 0x624732}, {"Copper", "Copper", 0x8F5A3C}, {"Brown", "Brown", 0x7C5C46}, {"ReddishBrown", "Reddish Brown", 0x694028}, {"DarkBrown", "Dark Brown", 0x372111}, {"Nougat", "Nougat", 0xCC8E69}, {"LightNougat", "Light Nougat", 0xEAB892}, {"MediumNougat", "Medium Nougat", 0xAA7D55},
        {"BrightGreen", "Bright Green", 0x4B974B}, {"DarkGreen", "Dark Green", 0x287F47}, {"EarthGreen", "Earth Green", 0x27462D}, {"SandGreen", "Sand Green", 0x789082}, {"OliveGreen", "Olive Green", 0x7F8F54}, {"BrightYelGreen", "Bright Yellowish Green", 0xA4BD47}, {"SpringYelGreen", "Spring Yellowish Green", 0xD9E4A7}, {"LightPastelGreen", "Light Pastel Green", 0xCDE8C9}, {"BrightPurple", "Bright Purple", 0xCD6298}, {"LightPurple", "Light Purple", 0xE8BAC8}, {"LightPastelPink", "Light Pastel Pink", 0xF5D9DE}, {"BrightRedViolet", "Bright Red Violet", 0x923978}, {"LightRedViolet", "Light Red Violet", 0xE4ADC8}, {"SandRed", "Sand Red", 0x957976}, {"MediumLilac", "Medium Lilac", 0x342B75}, {"Lavender", "Lavender", 0xCFB0E0}, {"MediumLavender", "Medium Lavender", 0xAC78BA}, {"CoolSilver", "Cool Silver", 0xB0B5B8}, {"SilverFlipFlop", "Silver Flip Flop", 0x898788}}) {
        uint32_t c = std::get<2>(g); float r = float(c >> 16) / 255, gr = float(c >> 8 & 255) / 255, b = float(c & 255) / 255, hi = std::max({r, gr, b}), lo = std::min({r, gr, b}), sat = hi > 0 ? (hi - lo) / hi : 0;
        m((std::string("LegoBrick_Solid_") + std::get<0>(g)).c_str(), std::get<1>(g), c, PLASTIC, .80f + .30f * sat, .90f + .45f * (1 - hi), 1.1f, sat > .6f ? CRIT : hi > .8f ? STUDS : BLOCK, sat > .6f ? 3 : 2);
    }
    return v;
}
inline std::vector<Material> gMaterials = defaultMaterials();
inline std::vector<std::string> gBiomes;
inline int materialCount() { return int(gMaterials.size()); }

inline std::string plainId(const std::string& s) { std::string o; for (unsigned char c : s) if (std::isalnum(c)) o += char(std::toupper(c)); return o; }
// Finds a material by the game's id. Also understands the six made-up materials of the mod's first version.
inline int findMaterial(const std::vector<Material>& v, const std::string& id) {
    std::string k = plainId(id); static const std::map<std::string, std::string> also = {{"WOOD", "VARIEDCOLWOOD"}, {"IRON", "LEGOBRICKMETALSILVERMETALLIC"}, {"GOLD", "LEGOBRICKMETALWARMGOLD"}, {"CRYSTAL", "CRYSTALSEAMBG"}, {"OBSIDIAN", "BASALT"}, {"LEAF", "GRASS"}, {"CLAY", "BRICK"}, {"0", "VARIEDCOLWOOD"}, {"1", "STONE"}, {"2", "LEGOBRICKMETALSILVERMETALLIC"}, {"3", "LEGOBRICKMETALWARMGOLD"}, {"4", "CRYSTALSEAMBG"}, {"5", "BASALT"}, {"MESACOL2", "MESACOL1"}, {"MESACOL3", "MESACOL1"}, {"MESACOL4", "MESACOL1"}};
    if (!k.compare(0, 6, "OCTAVE")) k = "MUSIC";
    auto a = also.find(k); if (a != also.end()) k = a->second;
    for (size_t i = 0; i < v.size(); i++) if (plainId(v[i].id) == k) return int(i);
    return -1;
}
inline int findMaterial(const std::string& id) { return findMaterial(gMaterials, id); }

// The material a name sounds like, or null.
inline const char* soundsLike(const std::string& id) {
    static const struct { const char *part, *like; } k[] = {{"GRASS", "Grass"}, {"LEAVES", "Foliage"}, {"FOLIAGE", "Foliage"}, {"SANDSTONE", "Sandstone"}, {"SAND", "Sand"}, {"MUD", "Mud"}, {"DIRT", "DryMud"}, {"WOOD", "VariedColWood"}, {"WATER", "RiverWater"}, {"LAVA", "Lava"}, {"ICE", "Ice"}, {"SNOW", "Snow"}, {"CRYSTAL", "CrystalSeamBG"}, {"GLOW", "Glow_Neon"}, {"NEON", "Glow_Neon"}, {"TRANS", "LegoBrick_Trans_Clear"}, {"METAL", "LegoBrick_Metal_SilverMetallic"}, {"ROCK", "Stone"}, {"STONE", "Stone"}, {"SOLID", "LegoBrick_Solid_Grey"}};
    std::string u = plainId(id); for (auto& x : k) if (u.find(x.part) != u.npos) return x.like;
    return nullptr;
}
// A material only this player's game has: the look is judged by its name.
inline Material unknownMaterial(const std::string& id, const std::string& name) {
    static const std::vector<Material> base = defaultMaterials(); const char* like = soundsLike(id);
    Material m = base[size_t(findMaterial(base, like ? like : "Stone"))]; m.id = id; m.name = name; m.exact = false; return m;
}
// What a cell of the game's terrain counts as: its own material, or for variants without a name of their own the one they sound like.
inline int materialOfCell(const std::string& type) { int i = findMaterial(type); if (i >= 0) return i; const char* like = soundsLike(type); return like ? findMaterial(like) : -1; }

// materials.txt: "material <tab> id <tab> name <tab> r g b, second r g b, alpha, glows metal flows exact <tab> biome,biome"
inline std::string materialsToText(const std::vector<Material>& v, const std::vector<std::string>& biomes) {
    std::ostringstream o; for (auto& m : v) { o << "material\t" << m.id << '\t' << m.name << '\t' << m.rgb[0] << ' ' << m.rgb[1] << ' ' << m.rgb[2] << ' ' << m.rgb2[0] << ' ' << m.rgb2[1] << ' ' << m.rgb2[2] << ' ' << m.alpha << ' ' << m.glows << ' ' << m.metal << ' ' << m.flows << ' ' << m.exact << '\t'; for (size_t i = 0; i < m.biomes.size(); i++) o << (i ? "," : "") << biomes[size_t(m.biomes[i])]; o << "\n"; } return o.str();
}
inline void applyMaterials(const std::string& text, std::vector<Material>& v, std::vector<std::string>& biomes) {
    std::istringstream in(text); for (auto& m : v) m.biomes.clear(); biomes.clear();
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::vector<std::string> f; size_t a = 0; for (;;) { size_t b = line.find('\t', a); f.push_back(line.substr(a, b == line.npos ? b : b - a)); if (b == line.npos) break; a = b + 1; }
        if (f.size() < 4 || f[0] != "material" || plainId(f[1]).empty() || f[1].find(' ') != f[1].npos || f[1].size() > 80 || v.size() > 1000) continue;
        int i = findMaterial(v, f[1]); if (i < 0) { i = int(v.size()); v.push_back(unknownMaterial(f[1], f[2])); }
        Material& m = v[size_t(i)]; if (!f[2].empty()) m.name = f[2].substr(0, 60);
        std::istringstream c(f[3]); float rgb[3]; if (c >> rgb[0] >> rgb[1] >> rgb[2]) for (int k = 0; k < 3; k++) if (std::isfinite(rgb[k])) m.rgb[k] = std::clamp(rgb[k], 0.f, 1.f);
        float two[3], alpha; bool on[4]; if (c >> two[0] >> two[1] >> two[2] >> alpha >> on[0] >> on[1] >> on[2] >> on[3]) { for (int k = 0; k < 3; k++) m.rgb2[k] = std::isfinite(two[k]) ? std::clamp(two[k], 0.f, 1.f) : m.rgb[k]; m.alpha = std::isfinite(alpha) ? std::clamp(alpha, 0.f, 1.f) : 1; m.glows = on[0]; m.metal = on[1]; m.flows = on[2]; m.exact = on[3]; } else guessLook(m);
        if (f.size() > 4) { std::istringstream b(f[4]); for (std::string n; std::getline(b, n, ',');) { auto it = std::find(biomes.begin(), biomes.end(), n); if (it == biomes.end()) it = biomes.insert(biomes.end(), n); m.biomes.push_back(int(it - biomes.begin())); } }
    }
}
// CellTypes.txt, the game's own list of what the world is made of: "CellType <name> { Colour0 r g b  Colour1 r g b  Alpha a  Glows  Metallic  Flows ... }".
struct CellLook { float a[3] = {1, 1, 1}, b[3] = {1, 1, 1}, alpha = 1; bool one = false, two = false, glows = false, metal = false, flows = false; };
inline std::map<std::string, CellLook> cellLooks(const std::string& text) {
    std::map<std::string, CellLook> all; CellLook* now = nullptr; std::vector<std::string> w; bool quoted = false, ended = false;
    auto add = [&](const std::string& s) { if (!s.empty()) w.push_back(s); };
    std::istringstream in(text); for (std::string l; std::getline(in, l);) {  // one long list of words, without comments
        std::string at; quoted = false; ended = false; for (size_t i = 0; i < l.size() && !ended; i++) { char c = l[i]; if (c == '"') { quoted = !quoted; continue; } if (!quoted && ((c == '/' && i + 1 < l.size() && l[i + 1] == '/') || c == ';')) { ended = true; break; } if (!quoted && (std::isspace((unsigned char)c) || c == ',' || c == '=' || c == '{' || c == '}')) { add(at); at.clear(); if (c == '{' || c == '}') w.push_back(std::string(1, c)); } else at += c; } add(at); w.push_back("\n");
    }
    auto number = [&](size_t i, float& v) { if (i >= w.size()) return false; char* e; v = std::strtof(w[i].c_str(), &e); return e != w[i].c_str() && !*e && std::isfinite(v); };
    for (size_t i = 0; i < w.size(); i++) {
        const std::string k = plainId(w[i]);
        if (k == "CELLTYPE" && i + 1 < w.size() && w[i + 1] != "\n" && w[i + 1] != "{") { now = &all[plainId(w[++i])]; *now = {}; continue; }
        if (!now || k.empty()) continue;
        // A switch may stand alone or be followed by a number or a word.
        auto on = [&] { float v; if (number(i + 1, v)) return v != 0; std::string n = i + 1 < w.size() ? plainId(w[i + 1]) : ""; return n != "FALSE" && n != "NO" && n != "OFF"; };
        if (k == "COLOUR0" || k == "COLOR0" || k == "COLOUR1" || k == "COLOR1") { float c[3]; if (!number(i + 1, c[0]) || !number(i + 2, c[1]) || !number(i + 3, c[2])) continue; bool first = k.back() == '0'; for (int j = 0; j < 3; j++) (first ? now->a : now->b)[j] = std::clamp(c[j] / 255, 0.f, 1.f); (first ? now->one : now->two) = true; i += 3; }
        else if (k == "ALPHA") { float a; if (number(i + 1, a)) now->alpha = std::clamp(a > 1 ? a / 255 : a, 0.f, 1.f); }
        else if (k == "GLOWS") now->glows = on(); else if (k == "METALLIC") now->metal = on(); else if (k == "FLOWS" || k == "FLOWSLAVA") now->flows = now->flows || on();
    }
    for (auto& c : all) if (c.second.one && !c.second.two) std::copy_n(c.second.a, 3, c.second.b);
    return all;
}
inline void applyLook(Material& m, const CellLook& c) { if (!c.one) return; std::copy_n(c.a, 3, m.rgb); std::copy_n(c.b, 3, m.rgb2); m.alpha = c.alpha; m.glows = c.glows; m.metal = c.metal; m.flows = c.flows; m.exact = true; }
inline void applyMaterials(const std::string& text) { applyMaterials(text, gMaterials, gBiomes); }

}  // namespace sm
