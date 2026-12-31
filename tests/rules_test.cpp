#include "../src/capes.h"
#include "../src/rules.h"
#include <cstdio>
using namespace sm;
static int failed = 0;
#define CHECK(x) do { if (!(x)) { failed++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

static int M(const char* id) { return findMaterial(id); }
#define B(t, id) t.bricks(M(id))

// What the game asks for its own weapons is a thousandth of what they cost here. Making and fixing them isn't any dearer.
static void prices() {
    ItemDef d; d.id = "game_sword"; d.name = "Sword"; d.slot = WEAPON; d.game = true; d.power = 50; d.durability = 100; d.price = 900 * kGamePrice; sanitize(d); ItemDef own = d; own.game = false; own.custom = true; own.id = "own"; own.price = 900; int plain = -1; for (int i = 0; i < materialCount(); i++) if (gMaterials[size_t(i)].price == 1) plain = i; if (plain < 0) plain = 0;
    const Stats a = statsFor(d, plain), b = statsFor(own, plain); CHECK(a.price >= 999 * b.price && a.price <= 1001 * b.price && a.bricks == b.bricks && d.price == 900000);
    Survival t; t.defs.push_back(d); t.defs.push_back(own); Owned x{"game_sword", plain, 50}, y{"own", plain, 50}; CHECK(std::abs(t.repairPrice(x) - t.repairPrice(y)) <= 1 && t.repairBricks(x) == t.repairBricks(y) && t.askingPrice(x) == (int64_t(a.price) * 3 + 25) / 50 * 50);
    t.defs[t.defs.size() - 2].price = kMostPrice; for (int i = 0; i < materialCount(); i++) { x.material = i; CHECK(t.askingPrice(x) > 0 && t.askingPrice(x) <= kMostPrice && statsFor(*t.def("game_sword"), i).price >= 0); }
    CHECK(gearDef("game_sword", itemToText(d)).price == 900000 && itemToText(d).find("studs=1000") != std::string::npos && itemToText(own).find("studs=") == std::string::npos && grouped(900000) == "900,000" && grouped(1234567) == "1,234,567" && grouped(12) == "12" && grouped(-1000) == "-1,000");
    // Bricks that can't lie there like studs do lie there as an item, and are bricks again once picked up.
    std::string s = "folder CHARS\\MISC\\\nlike sword SWORD\n"; for (int i = 1; i <= 30; i++) s += "slot " + std::to_string(i) + " P" + std::to_string(i) + "\n"; s += "model 50 LWSM\\M50 material_brick\n"; const Standins in = standinsFromText(s); CHECK(in.folder == "CHARS\\MISC\\");
    Survival k; k.places(in); k.setEnabled(true); const int64_t had = k.cells[1]; CHECK(k.looseItem({1, 24}, 10) && k.looseItem({1, 12}, 12) && k.dropped.size() == 1 && k.waiting.size() == 1 && k.toText().find("waiting") == std::string::npos); k.pickedUp(k.waiting[0].stand); CHECK(k.cells[1] == had + 36 && k.waiting.empty()); size_t bag = k.bag.size();
    int n = 0; for (int i = 0; i < 40; i++) n += k.looseItem({i, 12}, 20); CHECK(n == int(Survival::kBrickItems) && k.bag.size() == bag); k.expire(1000); CHECK(k.waiting.empty());
    // What a chest had in it lies in front of the player.
    k.gearDrops = true; k.dropped.clear(); k.defs.push_back(d); k.defs.back().id = "sword"; k.messages.clear(); k.waiting.push_back({"sword", 1, 5, 7}); CHECK(k.outOfChest("P7", {}) && k.dropped.size() == 1 && k.dropped[0].stand == 7 && k.dropped[0].away && k.bag.size() == bag && !k.outOfChest("P8", {}) && !k.outOfChest("Apple", {}));
}
static ItemDef gear(const char* id, const char* name, int slot, int power, int lasts, int price) { ItemDef d; d.id = id; d.name = name; d.slot = slot; d.power = power; d.durability = lasts; d.price = price; d.custom = true; return d; }
// A player who has a wooden set of things made in Forge.
struct Player : Survival {
    Player() { for (auto& d : {gear("helmet", "Helmet", HEAD, 12, 60, 400), gear("chestplate", "Chestplate", TORSO, 20, 80, 800), gear("leggings", "Leggings", LEGS, 14, 70, 600), gear("sword", "Sword", WEAPON, 50, 80, 700), gear("hammer", "Hammer", WEAPON, 90, 45, 900)}) defs.push_back(d);
        for (const char* id : {"helmet", "chestplate", "leggings", "sword"}) { add(*def(id), 0); equip(int(bag.size()) - 1); }
        known[0] = 1; }
};

int main() {
    prices();
    // Nobody starts with armor, a weapon or bricks. Only the tools are there, because nothing could be built without them.
    { Survival t; t.setEnabled(true); CHECK(t.bag.size() == 1 && t.protection() == 0 && t.weaponBonus() == 0); for (int k = HEAD; k <= WEAPON; k++) CHECK(t.equipped[k] < 0); for (auto c : t.cells) CHECK(c == 0); CHECK(builtinItems().size() == 1); }
    Player s;
    CHECK(s.onPlayerHealth(12, 10, 99) == 10);  // off: game untouched
    s.setEnabled(true);
    CHECK(s.bag.size() == 5 && s.protection() == 6 + 10 + 7 && s.weaponBonus() == 25);
    s.setEnabled(false); s.setEnabled(true);
    CHECK(s.bag.size() == 5);  // the tools only once

    // 100 one-point hits at 23% protection cost 77 health (fractions carry), wearing 1 durability each.
    { Player t; t.setEnabled(true); for (auto& b : t.bag) b.durability = 1000;
      int lost = 0; for (int i = 0; i < 100; i++) lost += 5 - t.onPlayerHealth(5, 4, 99);
      CHECK(lost == 77 || lost == 76); CHECK(t.bag[0].durability == 900); CHECK(t.bag[3].durability == 1000); }
    CHECK(s.onPlayerHealth(12, 0, 99) == 0);   // instant death stays instant death
    CHECK(s.onPlayerHealth(4, 6, 99) == 6);    // healing untouched

    // Breaking removes the right item and keeps the others equipped.
    s.bag[0].durability = 1; s.messages.clear();
    s.onPlayerHealth(8, 7, 99);
    CHECK(s.bag.size() == 4 && s.equipped[HEAD] == -1);
    CHECK(s.bag[s.equipped[TORSO]].def == "chestplate" && s.bag[s.equipped[WEAPON]].def == "sword");
    CHECK(s.messages.size() == 1 && s.messages[0] == "Wood Helmet broke!");

    // Weapon: +25% => one extra point every 4 points, never below 0, 1 durability per hit.
    { Player t; t.setEnabled(true); int hp = 40, d0 = t.bag[3].durability;
      for (int i = 0; i < 8; i++) hp = t.onEnemyHealth(hp, hp - 1);
      CHECK(hp == 30); CHECK(t.bag[3].durability == d0 - 8);
      CHECK(t.onEnemyHealth(1, 0) == 0);
      t.bag[3].durability = 1; t.onEnemyHealth(9, 8); CHECK(t.equipped[WEAPON] == -1 && t.weaponBonus() == 0); }

    // Gold studs bonus; loading a save is not a pickup.
    { Player t; t.setEnabled(true); t.add(*t.def("helmet"), M("LegoBrick_Metal_WarmGold")); t.equip((int)t.bag.size() - 1);
      CHECK(t.onStuds(100, 200) == 210); CHECK(t.onStuds(0, 500) == 500); CHECK(t.onStuds(10, 90000) == 90000); CHECK(t.onStuds(500, 100) == 100); }
    // Crystal block.
    { Player t; t.setEnabled(true); t.add(*t.def("helmet"), M("CrystalSeamBG")); t.equip((int)t.bag.size() - 1);
      CHECK(t.onPlayerHealth(6, 4, 5) == 6); CHECK(t.onPlayerHealth(6, 4, 6) < 6); }
    // Wood mends.
    { Player t; t.setEnabled(true); t.bag[0].durability = 5; for (int i = 0; i < 90; i++) t.tickSecond(); CHECK(t.bag[0].durability == 6); }

    // Save round trip, including an item that was deleted in Forge.
    { Player t; ItemDef c; c.id = "custom_hat"; c.slot = HEAD; t.defs.push_back(c); t.setEnabled(true); t.discover(M("Granite"));
      t.bag.insert(t.bag.begin(), {"custom_hat", M("Granite"), 9}); t.had(t.bag[0]); for (int& e : t.equipped) e++; t.equip(0);
      Player u; u.fromText(t.toText());
      CHECK(u.enabled && u.toolsGiven && u.bag.size() == 5 && u.equipped[HEAD] == -1 && u.bag[u.equipped[WEAPON]].def == "sword");
      Player v; v.defs.push_back(c); v.fromText(t.toText()); CHECK(v.toText() == t.toText()); }
    { Player t; t.bag.clear(); t.fromText("version 2\nitem sword nonsense 5\nitem\nequipped 9 -4 x\nitem sword iron 999999\n"); CHECK(t.bag.size() == 1 && t.bag[0].durability == 120 && t.bag[0].material == M("LegoBrick_Metal_SilverMetallic")); }

    // Item files: round trip and hostile values.
    { ItemDef d; d.id = "x"; d.name = "Dragon Helm"; d.slot = LEGS; d.power = 33; d.pos[1] = 1.5f; d.scale = 0.25f; d.materialTint = 0.5f;
      ItemDef r = itemFromText("x", itemToText(d)); CHECK(itemToText(r) == itemToText(d));
      ItemDef h = itemFromText("x", "power=99999\ndurability=-5\nscale=nan\nposition=1e30 a\nslot=zzz\r\n");
      CHECK(h.power == 40 && h.durability == 1 && h.scale > 0 && std::isfinite(h.pos[0])); }
    { ItemDef d; d.name = "Kit"; d.slot = TORSO; Extra e; e.number = 3; e.look = Extra::MATERIAL; e.material = "Lava"; e.pos[2] = -.5f; Extra c; c.model = "part:Cape|a b=c"; c.look = Extra::COLOR; c.color[1] = .25f; d.extras = {e, c}; const ItemDef r = itemFromText("x", itemToText(d)); CHECK(r.extras.size() == 2 && r.extras[1].model == c.model && !r.extras[1].along() && r.extras[0].along() && r.extras[0].material == "Lava" && itemToText(r) == itemToText(d));
      CHECK(itemFromText("x", "extra_look=color\nextra=\nextra=0\n").extras.empty()); std::string many; for (int i = 0; i < 40; i++) many += "extra=" + std::to_string(i + 2) + "\nextra_scale=nan\n"; const ItemDef m = itemFromText("x", many); CHECK(m.extras.size() == kExtras && m.extras[3].scale > 0); CHECK(sideOf(1) == 1 && sideOf(2) == 2 && sideOf(4) == 2 && sideOf(5) == 4 && sideOf(16) == 4); }
    // The tint of a cape says what material it is made of, and nothing the game itself tints a cape with does.
    { const capes::Tags t(gMaterials); for (size_t i = 0; i < gMaterials.size(); i++) { auto c = capes::tintOf(gMaterials[i]); CHECK(t.find(c.data()) == int(i)); for (float k : {.5f, .8f, 1.3f}) { const float dim[3] = {c[0] * k, c[1] * k, c[2] * k}; CHECK(t.find(dim) == int(i)); } for (int k = 0; k < 3; k++) CHECK(std::fabs(c[size_t(k)] - std::clamp((gMaterials[i].rgb[k] + gMaterials[i].rgb2[k]) / 2, .06f, .98f)) < .009f); }
      int hits = 0; for (int r = 0; r < 256; r += 5) for (int g = 0; g < 256; g += 5) for (int b = 0; b < 256; b += 5) { const float c[3] = {float(r) / 255, float(g) / 255, float(b) / 255}; hits += t.find(c) >= 0; } CHECK(!hits); for (float v : {0.f, 1.f, NAN, INFINITY}) { const float c[3] = {v, v, v}; CHECK(t.find(c) < 0); }
      capes::List l; l.tagged = true; capes::Cape c; c.owner = "item:custom_vest"; c.file = "LWSM_CAPE_RED_0A"; c.same = true; c.offset[13] = -.125f; l.all = {c}; const auto r = capes::fromText(capes::toText(l)); CHECK(r.tagged && r.all.size() == 1 && r.of("item:Custom_Vest") && !r.of("item:x") && r.all[0].same && r.all[0].offset[13] == -.125f && r.all[0].file == c.file && r.all[0].layer == 10);
      CHECK(capes::fromText("cape a b\ncape item:x f 9 10 0 1 nan\ncape\n\nother 3\ncape item:x f 900 10 0 1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1\n").all.empty()); }
    // The Landscape Tool wears out and works at the speed of its material. The other building tools are the game's own business.
    CHECK(gamesTool("ModelCannon") && gamesTool("Multitool_Colour") && !gamesTool("Sword") && !gamesTool("Apple"));  // these never get lost
    { Player t; std::string why; CHECK(t.hasTool(LANDSCAPE, why)); t.setEnabled(true); auto left = [&](int s) { return t.bag[size_t(t.equipped[s])].durability; }; int d0 = left(LANDSCAPE); CHECK(builtinItems().size() == 1);
      t.wearTool(LANDSCAPE, 10, 50); t.wearTool(LANDSCAPE, 10.1, 50); CHECK(left(LANDSCAPE) == d0 - 1); t.wearTool(LANDSCAPE, 11, 50); CHECK(left(LANDSCAPE) == d0 - 2);  // not more than a few times a second
      std::vector<int> none(gMaterials.size()), dug = none; dug[0] = 12; d0 = left(LANDSCAPE); t.terrainChanged(BY_TOOL, dug, none, -1, LANDSCAPE, 40, 999, 0); CHECK(left(LANDSCAPE) == d0 - 1); t.terrainChanged(BY_FORCE, dug, none, -1, LANDSCAPE, 50, 999, 0); t.terrainChanged(BY_TOOL, none, none, -1, LANDSCAPE, 60, 999, 0); CHECK(left(LANDSCAPE) == d0 - 1);
      CHECK(t.toolDelay(LANDSCAPE) > .59 && t.toolDelay(LANDSCAPE) < .61); t.bag[size_t(t.equipped[LANDSCAPE])].durability = 1; t.wearTool(LANDSCAPE, 90, 50); CHECK(t.equipped[LANDSCAPE] < 0 && !t.hasTool(LANDSCAPE, why) && why == "You need a Landscape tool (F8, Workshop)");
      // A saved game from when the other tools were gear: they are gone, and everything else is where it was.
      Player v; v.fromText("enabled 1\nversion 2\nitem sword Stone 40\nitem build_tool Stone 60\nitem landscape_tool Stone 50\nitem discovery_tool Stone 60\ntools 1\ncarried 3\ndiscover 0\nequipped -1 -1 -1 0 1 -1 2 3 -1\n"); CHECK(v.bag.size() == 2 && v.equipped[WEAPON] == 0 && v.equipped[LANDSCAPE] == 1 && v.bag[1].def == "landscape_tool" && v.toText().find("carried") == std::string::npos); { Player w; w.fromText(v.toText()); CHECK(w.equipped[LANDSCAPE] == 1 && w.bag.size() == 2); }
      CHECK(itemFromText("x", "name=Old\nslot=discover\n").slot == LANDSCAPE); }
    // The ground changing: every cell taken out is kept, every cell put in is paid for, and the first of a material unlocks gear made from it.
    { Player t; const size_t n = gMaterials.size(), ice = size_t(M("Ice")), stone = size_t(M("Stone")); std::vector<int> none(n), dug(n), laid(n); double now = 1; dug[ice] = 30;
      auto change = [&](Cause c, const std::vector<int>& in, const std::vector<int>& out, int refused = -1, int roll = 999, int pick = 0) { t.terrainChanged(c, in, out, refused, -1, now += 5, roll, pick); };
      change(BY_FORCE, dug, none); CHECK(t.cells[ice] == 0); t.setEnabled(true); t.messages.clear(); size_t had = t.bag.size(); int sword = t.bag[size_t(t.equipped[WEAPON])].durability;
      t.cells[ice] = 1200; CHECK(!t.craft(*t.def("sword"), int(ice))); t.cells[ice] = 0;
      change(BY_FORCE, dug, none); CHECK(t.cells[ice] == 30 && t.bricks(int(ice)) == 2 && t.known[ice] && t.lastDug == int(ice) && t.messages.size() == 1 && t.messages[0].find("New material: Ice") == 0); CHECK(t.bag[size_t(t.equipped[WEAPON])].durability == sword);
      change(BY_HAND, dug, none); CHECK(t.cells[ice] == 60 && t.bag[size_t(t.equipped[WEAPON])].durability == sword - 1); t.terrainChanged(BY_HAND, dug, none, -1, -1, now + .1, 999, 0); CHECK(t.bag[size_t(t.equipped[WEAPON])].durability == sword - 1);  // a pneumatic hammer doesn't eat a weapon in seconds
      int64_t s0 = t.cells[stone] = 4800; laid[stone] = 500; change(BY_TOOL, none, laid); CHECK(t.cells[stone] == s0 - 500 && t.lastLaid == int(stone)); laid[stone] = 999999; change(BY_TOOL, none, laid); CHECK(t.cells[stone] == 0); laid[stone] = 0;
      t.messages.clear(); change(BY_TOOL, none, none, int(ice)); t.terrainChanged(BY_TOOL, none, none, int(ice), -1, now + .1, 999, 0); CHECK(t.messages.size() == 1 && t.messages[0] == "Out of Ice bricks" && t.lastLaid == int(ice));
      laid[ice] = 30; change(BY_UNDO, none, laid); CHECK(t.cells[ice] == 60); laid[ice] = 0;  // 90 less the 30 that went back
      dug[ice] = 12000; change(BY_FORCE, dug, none, -1, 19, 3); CHECK(t.bag.size() == had + 1 && t.bag.back().material == int(ice)); dug[ice] = 12; change(BY_FORCE, dug, none, -1, 1, 3); CHECK(t.bag.size() == had + 1);  // a blast may turn up gear, one brick doesn't
      t.cells[ice] = 350 * 12; CHECK(t.craft(*t.def("sword"), int(ice)) && t.cells[ice] == 0 && t.label(t.bag.back()) == "Ice Sword" && !t.craft(*t.def("sword"), int(ice)));
      dug[ice] = 2000000000; change(BY_FORCE, dug, none, -1, 999); CHECK(t.bricks(int(ice)) == Survival::kMaxBricks);
      had = t.bag.size(); t.studsFound(10, 0, 0); t.studsFound(90000, 0, 0); CHECK(t.bag.size() == had); t.studsFound(10000, 50, 3); CHECK(t.bag.size() == had + 1 && t.bag.back().material == int(ice)); t.enemyDefeated(50, 0); CHECK(t.bag.size() == had + 1); t.enemyDefeated(5, 0); CHECK(t.bag.size() == had + 2 && t.bag.back().durability >= 1);
      Survival u; u.setEnabled(true); u.enemyDefeated(5, 7000); CHECK(u.bag.size() == 1); u.gain(int(stone), 1); u.enemyDefeated(5, 7000); CHECK(u.bag.size() == 2 && u.known[size_t(u.bag.back().material)]); }
    // Lava swords hit twice as hard now and then; sand digs up extra bricks.
    { Player t; t.setEnabled(true); t.add(*t.def("sword"), M("Lava")); t.equip(int(t.bag.size()) - 1); CHECK(t.onEnemyHealth(30, 28, 99) == 27 && t.onEnemyHealth(30, 28, 0) <= 23); t.add(*t.def("landscape_tool"), M("Sand")); t.equip(int(t.bag.size()) - 1); std::vector<int> none(gMaterials.size()), dug = none; dug[size_t(M("Mud"))] = 100; t.terrainChanged(BY_TOOL, dug, none, -1, LANDSCAPE, 1, 999, 0); CHECK(t.cells[size_t(M("Mud"))] == 115); t.terrainChanged(BY_FORCE, dug, none, -1, LANDSCAPE, 1, 999, 0); CHECK(t.cells[size_t(M("Mud"))] == 215); }
    // Every one of the game's materials makes sensible gear, and names are unique.
    { std::vector<std::string> names; for (int m = 0; m < materialCount(); m++) { const Material& x = gMaterials[size_t(m)]; names.push_back(x.name); CHECK(findMaterial(x.id) == m && x.power > 0 && x.durability > 0 && !effectText(x).empty()); for (auto& d : builtinItems()) { Stats k = statsFor(d, m); CHECK(k.durability > 0 && (d.slot >= WEAPON || k.power <= 40)); } }
      std::sort(names.begin(), names.end()); for (size_t i = 1; i < names.size(); i++) if (names[i] == names[i - 1]) printf("  twice: %s\n", names[i].c_str()); CHECK(std::adjacent_find(names.begin(), names.end()) == names.end() && names.size() == 160); }
    // Saves from before gear was real: the wooden set and the free bricks the mod handed out go, what the player got themselves stays.
    { Survival t; t.defs.push_back(gear("sword", "Sword", WEAPON, 50, 80, 700)); t.defs.push_back(gear("hammer", "Hammer", WEAPON, 90, 45, 900)); t.fromText("enabled 1\nstarter 1\nbrick VariedColWood 400\nitem helmet wood 30\nitem chestplate wood 40\nitem leggings wood 35\nitem sword wood 40\nitem hammer Lava 20\nequipped 0 1 2 3\n"); for (auto& o : t.bag) CHECK(o.def == "hammer"); CHECK(t.bag.size() == 1 && t.equipped[HEAD] < 0 && t.equipped[WEAPON] < 0); t.setEnabled(true); CHECK(t.bag.size() == 2); Survival u; u.defs = t.defs; u.fromText(t.toText()); CHECK(u.toText() == t.toText() && u.bag.size() == 2); }
    // Real items: every place in the backpack can be anything, any number of times.
    auto places = [](int n, std::initializer_list<const char*> ids) { std::string o; for (int i = 1; i <= n; i++) o += "slot " + std::to_string(i) + " P" + std::to_string(i) + "\n"; int m = 1000; for (const char* d : ids) { o += std::string("like ") + d + " GAME_" + d + "\n"; m++; const std::string n = std::to_string(m); o += "model " + n + " M" + n + " " + d + "\nbytes " + n + " id 4 90\nbytes " + n + " texture 8\nbytes " + n + " mark 30\n"; } return o; };
    { Player t; t.setEnabled(true); Standins in = standinsFromText(places(10, {"helmet", "chestplate", "leggings", "sword"}) + "look 40 Lava sword 2\npattern LWSM_like_001\nslot 0 x\nslot 99999 x\nslot\nmodel 7\nlook 41 Nothing sword 2\nlook 42 Lava sword 9\njunk\n");
      CHECK(in.stands.size() == 10 && in.shapes.size() == 4 && in.shapes[3].sceneIds == std::vector<size_t>({4, 90}) && in.shapes[3].textureIds == std::vector<size_t>({8}) && in.shapes[3].marks == std::vector<size_t>({30}) && in.like.size() == 4 && in.patterns.size() == 1 && in.looks.size() == 1 && in.looks[40].material == M("Lava") && in.looks[40].piece == 2 && in.looks[40].def == "sword");
      t.places(in); t.giveStands(); std::set<int> used; for (size_t i = 0; i < 4; i++) { used.insert(t.bag[i].stand); CHECK(t.bag[i].shape == kCopies + int(i) && t.modelOf(t.bag[i]) == "M" + std::to_string(1001 + i) + "_" + std::to_string(t.bag[i].shape)); } CHECK(used == std::set<int>({1, 2, 3, 4}) && t.standOf(3)->type == "P3" && t.indexOf(-1) < 0 && t.indexOf(4) == 3);
      t.held(-1); CHECK(t.equipped[WEAPON] < 0 && t.weaponBonus() == 0); t.held(4); CHECK(t.equipped[WEAPON] == 3); t.held(1); CHECK(t.equipped[WEAPON] < 0);  // armor isn't a weapon
      t.toggleWorn(0); CHECK(t.equipped[HEAD] < 0); t.toggleWorn(0); CHECK(t.equipped[HEAD] == 0); t.toggleWorn(3); CHECK(t.equipped[WEAPON] < 0);
      // Far more swords than places. All of them are the player's, ten things have a place, and any of the others can get one.
      const int lava = M("Lava"), stone = M("Stone"); t.gain(lava, 120000000); t.gain(stone, 120000000); t.held(4); const int64_t before = t.cells[size_t(lava)]; for (int i = 0; i < 50; i++) CHECK(t.craft(*t.def("sword"), i % 2 ? lava : stone)); CHECK(t.cells[size_t(lava)] < before && std::count_if(t.bag.begin(), t.bag.end(), [](const Owned& o) { return o.def == "sword"; }) == 51);
      auto placed = [&] { std::set<int> p; int n = 0; for (auto& o : t.bag) if (o.stand >= 0) { p.insert(o.stand); n++; } CHECK(int(p.size()) == n); return n; }; CHECK(placed() == 10); int last = int(t.bag.size()) - 1; CHECK(t.bag.back().stand < 0 && t.bring(last) && t.bag.back().stand >= 0 && placed() == 10 && t.bag[0].stand == 1 && t.bag[3].stand == 4);  // what is in use stays where it is
      CHECK(!t.bring(-1) && !t.bring(999)); { Survival& s = t; int hammer = -1; for (size_t i = 0; i < s.bag.size(); i++) if (!s.fits(*s.def(s.bag[i].def))) hammer = int(i); CHECK(hammer < 0 || !s.bring(hammer)); }
      // Every material of a thing has a model of its own, and the same thing in the same material shares one.
      { std::map<int, std::set<int>> of; for (auto& o : t.bag) if (o.stand >= 0 && o.def == "sword") of[o.shape].insert(o.material); CHECK(of.size() == 3); for (auto& k : of) CHECK(k.second.size() == 1); std::set<int> all; for (int k = 0; k < int(gMaterials.size()); k++) for (const char* d : {"sword", "helmet"}) all.insert(t.lookOf(d, k)); CHECK(all.size() == gMaterials.size() * 2 && t.lookOf("sword", 5) == t.lookOf("sword", 5) && t.lookOf("nothing", 0) < 0); }
      { auto m = t.shown(); CHECK(m.at(1004) == &t.bag[3]); t.held(t.bag.back().stand); m = t.shown(); CHECK(m.at(1004) == &t.bag.back()); }  // a file that is used as it is shows what is in hand
      { Survival few = t; for (auto& x : few.shapes) x.marks.clear(); few.looks.clear(); CHECK(few.lookOf("sword", 3) == 1004 && few.modelOf(Owned{"sword", 3, 1, 1, 1004}) == "M1004"); }
      Player u; u.places(in); u.fromText(t.toText()); CHECK(u.toText() == t.toText() && u.bag.back().stand == t.bag.back().stand && u.modelOf(u.bag.back()).find("M1004_") == 0); 
      Player old; old.places(in); old.fromText("enabled 1\nstarter 1\nitem sword Lava 20 3\nitem sword Stone 20 3\nitem helmet Stone 20 700\n"); { std::set<int> s; for (auto& o : old.bag) { CHECK(o.stand > 0 && o.stand <= 10); s.insert(o.stand); } CHECK(s.size() == old.bag.size() && old.bag[0].stand == 3); }  // numbers from before
      t.remove(3); CHECK(placed() == 10);  // the next one moves up
      { Player v; v.setEnabled(true); v.places(in); v.giveStands(); int n = v.bag[3].stand; v.remove(3); v.gain(lava, 1200000); CHECK(v.craft(*v.def("sword"), lava) && v.bag.back().stand != n && v.bag.back().stand == 5); } }  // the place that was just left is the last to be used again
    // Chests: every kind and many materials, and it is the player's once it is picked up.
    { Survival t; t.defs.push_back(gear("cap", "Cap", HEAD, 10, 50, 300)); t.defs.push_back(gear("axe", "Axe", WEAPON, 40, 50, 300)); t.defs.push_back(gear("secret", "Secret", WEAPON, 40, 50, 300)); t.places(standinsFromText(places(60, {"cap", "axe", "secret"}))); applyOwners("secret LWSM_kai LWSM_jay\nnothing LWSM_kai\n", t.defs); t.locksKnown = true; auto kind = [&](int n) { for (auto& o : t.waiting) if (o.stand == n) return o.def; return std::string(); };
      CHECK(t.chestLoot(3, 500) < 0); t.setEnabled(true); std::set<std::string> got; std::set<int> made; for (int i = 0; i < 3000; i++) { int n = t.chestLoot(i * 37 % 10000, i * 7 % 1000); CHECK(n > 0 && n <= 60); got.insert(kind(n)); made.insert(t.waiting.back().material); } CHECK(got == std::set<std::string>({"cap", "axe"}) && made.size() > 60 && t.waiting.size() == 40 && t.bag.size() == 1);
      int n = t.waiting.back().stand; const std::string what = t.waiting.back().def; t.pickedUp(n); t.pickedUp(n); t.pickedUp(777); CHECK(t.bag.size() == 2 && t.bag.back().stand == n && t.bag.back().def == what && t.waiting.size() == 39); CHECK(std::any_of(t.messages.begin(), t.messages.end(), [](const std::string& m) { return m.find("You found a ") == 0; }));
      CHECK(t.locked(*t.def("secret")) && !t.offered(*t.def("secret")) && !t.locked(*t.def("axe"))); t.gain(0, 1200000); CHECK(!t.craft(*t.def("secret"), 0)); t.unlocked.insert("LWSM_jay"); CHECK(t.offered(*t.def("secret")) && t.craft(*t.def("secret"), 0)); bool secret = false; t.remove(int(t.bag.size()) - 1); for (int i = 0; i < 300; i++) secret = secret || kind(t.chestLoot(i * 37 % 10000, 1)) == "secret"; CHECK(secret);
      // A full backpack doesn't stop chests: something that isn't in use makes room.
      t.waiting.clear(); t.gain(0, 1200000000); while (t.bag.size() < 300) t.add(*t.def("axe"), 0); t.held(t.bag[10].stand); n = t.chestLoot(37, 500); CHECK(n > 0 && t.waiting.size() == 1 && t.bag[10].stand > 0 && t.bag.size() == 300); t.pickedUp(n); CHECK(t.bag.size() == 301 && t.bag.back().stand == n); }
    // Saves from the first version had eight kinds of brick.
    { Player t; t.fromText("bricks 5 6 7 8 9 10 11 12\n"); CHECK(B(t, "VariedColWood") == 50 && B(t, "Stone") == 60 && B(t, "LegoBrick_Metal_SilverMetallic") == 70 && B(t, "LegoBrick_Metal_WarmGold") == 80 && B(t, "CrystalSeamBG") == 90 && B(t, "Basalt") == 100 && B(t, "Grass") == 110 && B(t, "Brick") == 120); t.cells[3] = 7; t.known[3] = 1; Survival u; u.fromText(t.toText()); CHECK(u.cells == t.cells && u.known == t.known);
      u.fromText("brick Stone 39\nbrick Mud 99999999999\nbrick Sand -4\n"); CHECK(B(u, "Stone") == 390 && B(u, "Mud") <= Survival::kMaxBricks && B(u, "Mud") > 900000 && B(u, "Sand") == 0); }
    // Cells of the terrain: by name, by family, or nothing.
    CHECK(materialOfCell("Granite") == M("Granite") && materialOfCell("OCTAVE3_F") == M("Music") && materialOfCell("SwampGrass_Edge") == M("Grass") && materialOfCell("Air") < 0 && materialOfCell("None") < 0);
    CHECK(M("Octave1_CSharp") == M("Music") && M("moon_rock") == M("Moon_Rock") && M("nonsense") < 0 && M("LEGOBRICK_SOLID_Bright_Yellow") >= 0);
    // What Forge read from the game's files.
    { std::vector<Material> before = gMaterials; std::string text = "material\tSpookyGrass01\tSpooky Grass\t.3 .36 .22\tSpooky\nmaterial\tToxicGoo\tSlime\t.45 .85 .15\tSpooky\nmaterial\tMud\tMud\t.36 .24 .15\tSwamp\nmaterial\tStone\tStone\t.55 .55 .54\tSpooky,Swamp\nmaterial\tSwampWater\tSwamp Water\t.3 .36 .18\tSwamp\nmaterial\tNewRock\tNew Rock\t.1 .9 .9\t\nmaterial\tbad id\tx\t0 0 0\t\nrubbish\n"; applyMaterials(text);
      CHECK(gMaterials.size() == before.size() + 1 && gMaterials.back().look == ROCK && gBiomes.size() == 2); std::string out = materialsToText(gMaterials, gBiomes); auto copy = before; std::vector<std::string> bio; applyMaterials(out, copy, bio); CHECK(materialsToText(copy, bio) == out);
      gMaterials = before; gBiomes.clear(); }
    {   // Bricks that drop: nothing is the player's before it is picked up, and nothing gets lost or made up on the way.
        Survival t; t.setEnabled(true); t.bricksDrop = true; const std::vector<int> none(gMaterials.size()); double now = 100; int64_t dug = 0, there = 0; unsigned r = 7;
        auto change = [&](Cause c, int in, int out, const std::vector<Spot>& spots = {}) { auto a = none, b = none; a[1] = in; b[1] = out; t.terrainChanged(c, a, b, -1, -1, now += 5, 999, 0, spots); };
        Spot here; here.material = 1; here.at[0] = 5; here.known = true; Spot other = here; other.material = 2; other.at[0] = 9;
        for (int i = 0; i < 400; i++) { r = r * 1103515245 + 12345; const int n = int(r >> 16) % (i % 50 ? 40 : 60000); change(i % 2 ? BY_FORCE : BY_HAND, n, 0, {other, here}); dug += n; CHECK(t.cells[1] == 0 && t.loose.size() <= Survival::kMostLoose); }
        for (auto& l : t.loose) { there += l.cells; CHECK(l.material == 1 && l.cells > 0 && l.cells % Survival::kBrick == 0 && l.from.known && l.from.at[0] == 5); }
        CHECK(there + t.crumbs[1] == dug && t.crumbs[1] < Survival::kBrick);
        for (auto& l : t.loose) t.collected(l.material, l.cells);
        t.loose.clear(); CHECK(t.cells[1] == there && t.lastDug == 1 && t.known[1]);
        // Undoing a dig before its bricks were picked up can't be used to get them twice.
        const int64_t had = t.cells[1]; t.cells[1] = 0; t.crumbs[1] = 0; change(BY_HAND, 120, 0); change(BY_UNDO, 0, 120); CHECK(t.cells[1] == 0); for (auto& l : t.loose) t.collected(1, l.cells);
        CHECK(t.cells[1] == 0); t.collected(1, 24); CHECK(t.cells[1] == 24 && had > 0);
    }
    {   // Loot rates: the player's choice, kept in the save, back to normal in a new one.
        Survival t; t.setEnabled(true); t.gain(1, 12); auto found = [&](int roll) { const size_t n = t.bag.size(); t.enemyDefeated(roll, 0); return t.bag.size() > n; }; CHECK(found(11) && !found(12)); t.rates[RATE_ENEMIES] = 100; CHECK(found(99)); t.rates[RATE_ENEMIES] = 0; CHECK(!found(0));
        const std::vector<int> none(gMaterials.size()); auto dig = [&](Cause c, int n) { auto a = none; a[1] = n; const int64_t had = t.cells[1]; t.terrainChanged(c, a, none, -1, -1, 1, 999, 0); return t.cells[1] - had; };
        CHECK(dig(BY_FORCE, 120) == 120); t.rates[RATE_BRICKS] = 250; CHECK(dig(BY_FORCE, 120) == 300 && dig(BY_UNDO, 120) == 120); t.rates[RATE_BRICKS] = 0; CHECK(dig(BY_FORCE, 120) == 0);
        CHECK(t.onStuds(1000, 1100) == 1100); t.rates[RATE_WORTH] = 300; CHECK(t.onStuds(1000, 1100) == 1300); t.rates[RATE_WORTH] = 0; CHECK(t.onStuds(1000, 1100) == 1000);
        t.rates[RATE_TRADER] = 5; Survival u; u.fromText(t.toText()); for (int i = 0; i < RATE_COUNT; i++) CHECK(u.rates[i] == t.rates[i]); u.fromText("rate enemies 900\nrate nothing 4\nrate bricks -3\nrate trader\n"); CHECK(u.rates[RATE_ENEMIES] == 100 && u.rates[RATE_BRICKS] == 0 && u.rates[RATE_TRADER] == kRates[RATE_TRADER].usual && u.rates[RATE_STUDS] == kRates[RATE_STUDS].usual);
    }
    {   // On offer: never at the cost of what the player has, never in the save, and gone a while after whoever had it.
        Survival t; t.setEnabled(true); t.defs.push_back(gear("axe", "Axe", WEAPON, 40, 50, 300)); t.places(standinsFromText(places(8, {"axe"}))); for (int i = 0; i < 6; i++) t.add(*t.def("axe"), 0);
        const int a = t.offer(3, 100), b = t.offer(5, 900); CHECK(a > 0 && b > 0 && a != b && t.offer(7, 10) < 0 && t.waiting[0].durability == statsFor(*t.def("axe"), t.waiting[0].material).durability); for (auto& o : t.bag) if (o.def == "axe") CHECK(o.stand > 0);
        CHECK(t.toText().find("waiting") == std::string::npos && t.askingPrice(t.waiting[0]) >= 250); const size_t had = t.bag.size(); t.pickedUp(a); CHECK(t.bag.size() == had + 1 && !t.bag.back().offer && std::any_of(t.messages.begin(), t.messages.end(), [](auto& m) { return m.find("You got a ") == 0; }));
        t.withdraw(b, 50); t.expire(49); CHECK(t.waiting.size() == 1); t.expire(50); CHECK(t.waiting.empty()); const int c = t.offer(1, 1); t.withdraw(c, 90); CHECK(t.chestLoot(4, 4) == c && t.waiting.size() == 1 && !t.waiting[0].offer);  // a chest may use the place of what is no longer on offer
    }
    {   // Throwing things away: they leave the player, lie in the world, and are only the player's again when picked up.
        Survival t; for (auto& d : {gear("helmet", "Helmet", HEAD, 12, 60, 400), gear("sword", "Sword", WEAPON, 25, 60, 400)}) t.defs.push_back(d);
        t.places(standinsFromText(places(8, {"helmet", "sword", "landscape_tool"}))); t.setEnabled(true); t.add(*t.def("helmet"), 1); t.equip(1); t.add(*t.def("sword"), 2); t.held(t.bag[2].stand);
        CHECK(!t.drop(1) && t.bag.size() == 3); t.gearDrops = t.bricksDrop = true; CHECK(!t.drop(-1) && !t.drop(99) && t.drop(1)); CHECK(t.bag.size() == 2 && t.equipped[HEAD] < 0 && t.bag[size_t(t.equipped[WEAPON])].def == "sword" && t.waiting.size() == 1 && t.dropped.size() == 1 && t.dropped[0].away && t.dropped[0].own && t.dropped[0].stand == t.waiting[0].stand);
        { std::set<int> all; for (auto* l : {&t.bag, &t.waiting}) for (auto& o : *l) if (o.stand >= 0) CHECK(all.insert(o.stand).second); }
        t.pickedUp(t.waiting[0].stand); CHECK(t.bag.size() == 3 && t.bag.back().def == "helmet" && t.bag.back().material == 1);
        CHECK(t.fits(*t.def("helmet")) && !t.fits(*t.def("landscape_tool")) && t.droppable(*t.def("landscape_tool")));
        CHECK(t.drop(0) && t.equipped[LANDSCAPE] < 0 && t.waiting.back().def == "landscape_tool" && t.waiting.back().stand > 0); t.pickedUp(t.waiting.back().stand); CHECK(t.bag.back().def == "landscape_tool" && t.bag.back().stand < 0);
        // The place of something thrown away isn't given to the next thing that wants one.
        while (t.bag.size() < 40) t.add(*t.def("sword"), 3); for (int i = 0; i < 30; i++) { CHECK(t.drop(int(t.bag.size()) - 1)); std::set<int> all; for (auto* l : {&t.bag, &t.waiting}) for (auto& o : *l) if (o.stand >= 0) CHECK(all.insert(o.stand).second); if (i % 3 == 0) t.pickedUp(t.waiting.back().stand); }
        t.gain(1, 100 * 12); CHECK(!t.dropBricks(2, 5) && t.dropBricks(1, 10) && t.bricks(1) == 90 && t.loose.size() == 4); int64_t lying = 0; for (auto& l : t.loose) { lying += l.cells; CHECK(l.away && l.material == 1); } CHECK(lying == 120); CHECK(t.dropBricks(1, 5000) && t.bricks(1) == 0);
    }
    {   // Being defeated: nothing happens with "keep", and ten things are left behind without it.
        auto fresh = [&] { Survival t; for (auto& d : {gear("helmet", "Helmet", HEAD, 12, 60, 400), gear("bound", "Bound", TORSO, 12, 60, 400), gear("sword", "Sword", WEAPON, 25, 60, 400)}) t.defs.push_back(d); t.defs[2].perks[KEPT] = 1; t.places(standinsFromText(places(60, {"helmet", "bound", "sword"}))); t.setEnabled(true); t.gearDrops = t.bricksDrop = true; for (int i = 0; i < 20; i++) t.add(*t.def("sword"), i); t.add(*t.def("bound"), 1); t.equip(21); t.gain(1, 1000 * 12); t.gain(2, 5 * 12); return t; };
        Spot here; here.known = true; here.at[0] = 3; { Survival t = fresh(); CHECK(t.keep); CHECK(t.onPlayerHealth(4, -40, 99, false, here, 7) == -40 && t.bag.size() == 22 && t.dropped.empty()); }
        std::set<size_t> many; int bricks = 0; for (unsigned luck = 1; luck < 60; luck++) {
            Survival t = fresh(); t.keep = false; t.tally["alive"] = 500; CHECK(t.onPlayerHealth(2, -5, 99, false, here, luck) <= 0); const size_t gone = 22 - t.bag.size(); std::set<int> kinds; for (auto& l : t.loose) { kinds.insert(l.material); CHECK(l.from.known && l.from.at[0] == 3 && !l.away); }
            CHECK(gone + kinds.size() == 10 && t.dropped.size() == gone && t.waiting.size() == gone && t.equipped[TORSO] >= 0 && t.bag[size_t(t.equipped[TORSO])].def == "bound"); many.insert(gone); bricks += t.bricks(1) == 1000 - 64; CHECK(t.tally["alive"] == 0);
            const size_t left = t.bag.size(); t.onPlayerHealth(8, 0, 99, false, here, luck); CHECK(t.bag.size() == left);  // the game says it twice
        }
        CHECK(many.size() > 1 && bricks > 5 && bricks < 55); { Survival t = fresh(); t.keep = false; t.bag.resize(1); t.cells.assign(t.cells.size(), 0); for (int& e : t.equipped) e = -1; t.defeated(here, 5); CHECK(t.bag.size() == 1); }  // the tool has no model here, so it stays
        {   // What the game itself put into the backpack counts as well, one thing each, and can be thrown away.
            Survival t = fresh(); t.keep = false; t.bag.clear(); t.cells.assign(t.cells.size(), 0); for (int& e : t.equipped) e = -1; t.meals.clear(); for (int i = 0; i < 30; i++) t.pack.push_back({"Thing" + std::to_string(i), "Thing"}); t.larder = {{"Thing3", "Thing"}}; t.gearDrops = true;
            CHECK(t.dropOther("Thing3", here) && !t.dropOther("Thing3") && t.larder.empty() && t.pack.size() == 29 && t.meals.size() == 1 && t.meals[0].theirs && t.meals[0].away); t.meals.clear(); t.defeated(here, 5);
            std::set<std::string> gone; for (auto& m : t.meals) { gone.insert(m.type); CHECK(m.theirs && !m.away && m.from.known); } CHECK(gone.size() == 10 && t.pack.size() == 19); for (auto& p : t.pack) CHECK(!gone.count(p.first)); }
        { Survival t = fresh(); t.keep = false; t.gameSaved = true; Survival u; u.defs = t.defs; u.places(standinsFromText(places(60, {"helmet", "bound", "sword"}))); u.fromText(t.toText()); CHECK(!u.keep && u.gameSaved && u.acquired == t.acquired && u.acquired.size() == 22); u.fromText(""); CHECK(u.keep && !u.enabled && !u.toolsGiven && u.acquired.empty() && u.bag.empty()); }
        { Survival t = fresh(); t.rates[RATE_ENEMIES] = 5; t.startOver(); CHECK(t.enabled && t.bag.size() == 1 && t.acquired.size() == 1 && t.bricks(1) == 0 && !t.known[1] && t.rates[RATE_ENEMIES] == 5); }
    }
    {   // What armor does.
        ItemDef d = itemFromText("custom_cap", "slot=head\nability=swift 40\nability=lava\nability=regrow 0\nability=nonsense 3\nability=guard 9999\n"); CHECK(d.perks.size() == 4 && d.perks[SWIFT] == 40 && d.perks[REGROW] == 12 && d.perks[GUARD] == 75 && itemFromText("x", itemToText(d)).perks == d.perks); CHECK(itemFromText("x", "slot=weapon\nability=swift 40\n").perks.empty() && perkText(SWIFT, 40) == "Moves 40% faster" && perkText(LAVA, 1) == "Lava does no damage"); std::set<std::string> ids; for (auto& p : kPerks) CHECK(ids.insert(p.id).second && (p.most == 0 || (p.least <= p.usual && p.usual <= p.most)));
        Survival t; auto make = [&](const char* id, int slot, Perks p) { ItemDef x = gear(id, id, slot, 0, 1000, 400); x.perks = p; t.defs.push_back(x); }; make("a", HEAD, {{SWIFT, 20}, {REGROW, 10}, {SELF_REPAIR, 5}}); make("b", TORSO, {{SWIFT, 30}, {REGROW, 4}, {LAVA, 1}, {HARVEST, 100}, {FORTUNE, 50}}); make("c", LEGS, {{MIGHT, 50}, {SECOND_WIND, 60}, {FEAST, 100}, {LUCK, 300}, {REVIVE, 100}});
        t.setEnabled(true); for (const char* id : {"a", "b", "c"}) { t.add(*t.def(id), 1); t.equip(int(t.bag.size()) - 1); } CHECK(t.perk(SWIFT) == 50 && t.perk(REGROW) == 4 && t.perk(WATER) == 0 && t.weaponBonus() == 0); t.unequip(TORSO); CHECK(t.perk(SWIFT) == 20 && t.perk(REGROW) == 10); t.equip(2);
        CHECK(t.onPlayerHealth(6, 4, 99, true) == 6 && t.onPlayerHealth(6, 4, 99, false) == 4); CHECK(t.onPlayerHealth(2, 0, 99) == 1 && t.onPlayerHealth(1, 0, 99) == 0); for (int i = 0; i < 60; i++) t.tickSecond(); CHECK(t.healing >= 14 && t.onPlayerHealth(2, 0, 99) == 1);
        t.bag[1].durability = 10; for (int i = 0; i < 50; i++) t.tickSecond(); CHECK(t.bag[1].durability >= 20); CHECK(t.odds(RATE_ENEMIES) == 48); t.healing = 0; t.enemyDefeated(99, 0); CHECK(t.healing == 1); CHECK(t.onStuds(1000, 1100) >= 1150);
        t.enabled = false; CHECK(t.perk(SWIFT) == 0);
    }
    {   // Food.
        for (const char* n : {"Apple", "Banana", "ChickenLeg", "Chicken Leg", "ICE_CREAM", "Ice Cream", "Croissant", "Bread Loaf", "Cherry Pie", "Pizza Slice", "Carrots", "HotDog", "Mushroom_Red", "Meatball", "TurkeyLeg", "Corn on the Cob"}) if (!foodValue(n)) { failed++; printf("not food: %s\n", n); }
        for (const char* n : {"Sword", "Banana Gun", "Apple Tree", "Ham Radio Tower Box", "PizzaCutter", "Pie Launcher", "Shield", "Chicken", "Hammer", "Pineapple Bomb", "Champion Belt", "Pearl", "Grapple", "Grappling Hook", "Pieces of eight", "Eggplant Costume", "Orange Brick House", "Candy Cane Sword", "Cartridge", "Hamster Ball", ""}) if (foodValue(n)) { failed++; printf("food: %s\n", n); }
        Survival t; t.foods = foodsFromText("Apple 25\nPie 60\nRock 0\n"); CHECK(t.foods.size() == 2 && t.eat("Apple", 3, 8) == -1); t.setEnabled(true); CHECK(t.eat("Apple", 3, 8) == 5 && t.eat("Pie", 5, 8) == 8 && t.eat("Apple", 8, 8) == -1 && t.eat("Sword", 3, 8) == -1 && t.eat("Apple", 0, 8) == -1 && t.eat("Apple", 1, 3) == 2 && t.tally["food"] == 3);
        t.gearDrops = true; int left = 0; std::set<std::string> kinds; for (int i = 0; i < 1000; i++) { t.meals.clear(); t.enemyDefeated(99, i * 7919); if (!t.meals.empty()) { left++; kinds.insert(t.meals[0].type); } } CHECK(left > 250 && left < 450 && kinds.size() == 2); t.rates[RATE_FOOD] = 0; t.meals.clear(); for (int i = 0; i < 100; i++) t.enemyDefeated(99, i * 11); CHECK(t.meals.empty());
    }
    {   // What unlocks a character.
        Unlock u; u.kind = Unlock::DEFEAT; u.count = 3; Unlock b; b.kind = Unlock::BRICKS; b.count = 20; b.material = "Lava"; b.find = false; Unlock g; g.kind = Unlock::GEAR; g.what = "sword"; g.material = "Stone"; Unlock f; f.kind = Unlock::FRIEND; f.what = "kai"; Unlock s; s.kind = Unlock::SURVIVE; s.count = 2; Unlock st; st.kind = Unlock::STUDS;
        std::map<std::string, Locked> all = {{"LWSM_kai", {u, "Kai | the red"}}, {"LWSM_jay", {b, "Jay"}}, {"LWSM_cole", {g, "Cole"}}, {"LWSM_zane", {f, "Zane"}}, {"LWSM_nya", {s, "Nya"}}, {"LWSM_wu", {st, "Wu"}}, {"LWSM_lloyd", {{}, "Lloyd"}}};
        Survival t; t.defs.push_back(gear("sword", "Sword", WEAPON, 25, 60, 400)); t.useLocks(unlocksFromText(unlocksToText(all))); CHECK(t.locks.size() == 5 && t.names.size() == 7 && t.names["LWSM_kai"] == "Kai   the red" && !t.locks["LWSM_jay"].how.find && t.locks["LWSM_kai"].how.find); CHECK(t.mayUnlock("LWSM_wu") && t.mayUnlock("LWSM_lloyd") && !t.mayUnlock("LWSM_kai"));
        for (auto& x : all) { Unlock back; std::istringstream in(unlockToText(x.second.how)); for (std::string l; std::getline(in, l);) { const size_t at = l.find('='); CHECK(unlockLine(back, l.substr(0, at), l.substr(at + 1))); } CHECK(back.kind == x.second.how.kind && back.count == x.second.how.count && back.what == x.second.how.what && back.material == x.second.how.material && back.find == x.second.how.find); }
        CHECK(t.task("LWSM_kai") == "defeat them 3 times" && t.task("LWSM_jay") == "collect 20 Lava bricks" && t.task("LWSM_cole") == "get a Stone Sword" && t.task("LWSM_zane") == "unlock Kai   the red" && t.task("LWSM_nya") == "survive for 2 minutes without being defeated");
        t.setEnabled(true); t.enemyDefeated(99, 0, {}, "LWSM_kai"); t.enemyDefeated(99, 0, {}, "LWSM_jay"); t.tickSecond(); CHECK(t.progress("LWSM_kai").first == 1 && t.earned.empty()); t.enemyDefeated(99, 0, {}, "LWSM_kai"); t.enemyDefeated(99, 0, {}, "LWSM_kai"); t.tickSecond(); CHECK(t.earned.count("LWSM_kai") && t.mayUnlock("LWSM_kai") && t.messages.back().find("Discovery Tool") != std::string::npos);
        t.collected(M("Lava"), 19 * 12); t.collected(M("Lava"), 50 * 12, true); t.tickSecond(); CHECK(!t.earned.count("LWSM_jay") && t.progress("LWSM_jay").first == 19); t.collected(M("Lava"), 12); t.tickSecond(); CHECK(t.earned.count("LWSM_jay") && t.messages.back() == "You unlocked Jay!");
        t.add(*t.def("sword"), M("Lava")); t.tickSecond(); CHECK(!t.earned.count("LWSM_cole")); t.add(*t.def("sword"), M("Stone")); t.remove(int(t.bag.size()) - 1); t.tickSecond(); CHECK(t.earned.count("LWSM_cole")); CHECK(!t.earned.count("LWSM_zane")); t.unlocked.insert("LWSM_kai"); t.tickSecond(); CHECK(t.earned.count("LWSM_zane"));
        for (int i = 0; i < 100; i++) t.tickSecond(); t.defeated({}, 1); for (int i = 0; i < 119; i++) t.tickSecond(); CHECK(!t.earned.count("LWSM_nya")); t.tickSecond(); t.tickSecond(); CHECK(t.earned.count("LWSM_nya"));
        Survival v; v.useLocks(all); v.fromText(t.toText()); CHECK(v.earned == t.earned && v.tally == t.tally); v.fromText("enabled 1\n"); CHECK(v.earned.empty() && v.tally.empty());
    }
    {   // What characters may come with.
        std::map<std::string, Chances> all; auto& c = all["LWSM_kai"]; c.items[HEAD] = {"cap", "hood"}; c.items[WEAPON] = {"sword", "deleted"}; c.usual[HEAD] = "Lava"; const std::string text = chancesToText(all); all = chancesFromText(text); CHECK(chancesToText(all) == text && all["LWSM_kai"].items[HEAD].size() == 2 && all["LWSM_kai"].usual[HEAD] == "Lava");
        Survival t; for (auto& d : {gear("cap", "Cap", HEAD, 1, 1, 1), gear("hood", "Hood", HEAD, 1, 1, 1), gear("sword", "Sword", WEAPON, 1, 1, 1)}) t.defs.push_back(d); std::map<std::string, int> items; std::map<int, int> made; int hits = 0; unsigned r = 5; auto next = [&] { r = r * 1103515245u + 12345u; return r >> 16 & 0x7FFF; };
        const auto& k = all["LWSM_kai"]; for (int i = 0; i < 20000; i++) { std::pair<std::string, int> got; if (!t.chance(k, HEAD, int(next() % 100), next(), next(), {1, 2, 3}, got)) continue; hits++; items[got.first]++; made[got.second]++; } CHECK(hits > 4700 && hits < 5300 && items.size() == 2 && items["cap"] > hits / 3 && made.size() == 4 && made[M("Lava")] > hits / 6);
        std::pair<std::string, int> got; CHECK(!t.chance(k, TORSO, 0, 1, 1, {1}, got) && !t.chance(k, HEAD, 25, 1, 1, {1}, got) && t.chance(k, WEAPON, 24, 7, 7, {}, got) && got.first == "sword" && got.second == 0);
        t.places(standinsFromText(places(9, {"sword"}))); std::set<int> used; for (int i = 0; i < 6; i++) { Owned o; o.def = "sword"; o.material = i; if (t.lend(o)) CHECK(used.insert(o.stand).second && !t.modelOf(o).empty()); } CHECK(used.size() == 4 && t.lent == used); t.setEnabled(true); for (int i = 0; i < 9; i++) t.add(*t.def("sword"), 1); for (auto& o : t.bag) CHECK(!used.count(o.stand));
    }
    {   // What the other characters have on does for them exactly what it does for the player, and some of it stays behind.
        std::vector<ItemDef> defs{gear("cap", "Cap", HEAD, 20, 60, 400), gear("vest", "Vest", TORSO, 10, 60, 400), gear("sword", "Sword", WEAPON, 50, 60, 400)}; defs[0].perks = {{LAVA, 1}, {SECOND_WIND, 60}, {REGROW, 5}}; defs[1].perks = {{MIGHT, 25}, {REVIVE, 100}, {SWIFT, 20}};
        auto fresh = [&] { Survival t; for (auto& d : defs) t.defs.push_back(d); t.places(standinsFromText(places(30, {"cap", "vest", "sword"}))); t.setEnabled(true); t.gearDrops = true; return t; }; int someone = 0; const void* c = &someone;
        const int stone = M("Stone"); auto dressed = [&](Survival& t) -> Kit& { Kit& k = t.kits[c]; k = Kit(); k.who = "LWSM_kai"; k.gear[HEAD].def = "cap"; k.gear[TORSO].def = "vest"; k.gear[WEAPON].def = "sword"; for (auto& g : k.gear) g.material = stone; return k; };
        for (int first : {1, 2, 3}) {  // hit for hit the same as for the player
            Survival me = fresh(), t = fresh(); for (const char* id : {"cap", "vest", "sword"}) { me.add(*me.def(id), stone); me.equip(int(me.bag.size()) - 1); me.bag.back().durability = 9999; } Kit& k = dressed(t); CHECK(t.protection(k.outfit()) == me.protection() && t.weaponBonus(k.outfit()) == me.weaponBonus() && t.perk(k.outfit(), SWIFT) == me.perk(SWIFT) && me.perk(SWIFT) == 20);
            for (int i = 0; i < 40; i++) { const int d = (i * first) % 4 + 1, roll = i * 13 % 100; CHECK(me.onPlayerHealth(12, 12 - d, roll) == t.hitOn(k, 12, 12 - d, roll, false, 1)); CHECK(me.onEnemyHealth(50, 50 - d, roll) == t.hitWith(k, 50, 50 - d, roll)); }
        }
        Survival t = fresh(); Kit& k = dressed(t); CHECK(t.hitOn(k, 4, 0, 99, true, 1) == 4 && t.hitOn(k, 12, 0, 99, false, 1) == 0);           // lava does nothing. What empties the bar in one go is left alone
        CHECK(t.hitOn(k, 1, -2, 99, false, 100) == 1 && t.hitOn(k, 1, -2, 99, false, 130) <= 0 && t.hitOn(k, 1, -2, 99, false, 161) == 1);  // a second wind, once a minute
        CHECK(!t.mends(k, 10) && !t.mends(k, 14.9) && t.mends(k, 15.1) == 1 && !t.mends(k, 16)); t.wonBy(k, 50); CHECK(t.mends(k, 16.5) == 1);
        CHECK(t.kit(c) == &k && !t.kit(&t) && !t.kit(nullptr)); t.enabled = false; CHECK(!t.kit(c) && !t.perk(k.outfit(), SWIFT) && t.hitOn(k, 12, 9, 50, false, 1) == 9 && t.hitWith(k, 12, 9, 50) == 9 && !t.outfit(c).on[HEAD]); t.enabled = true;
        t.rates[RATE_ENEMIES] = t.rates[RATE_FOOD] = 0; std::map<std::string, int> left; unsigned r = 7; const Spot where{-1, {1, 2, 3}, true}; for (int i = 0; i < 4000; i++) { r = r * 1103515245u + 12345u; t.enemyDefeated(int(r >> 16) % 100, int(r >> 16 & 0x7FFF), where, "LWSM_kai", &k); for (auto& d : t.dropped) { for (auto& o : t.waiting) if (o.stand == d.stand) { CHECK(o.material == stone && o.durability >= 1); left[o.def]++; } CHECK(d.from.known && !d.away); } t.dropped.clear(); t.waiting.clear(); }
        CHECK(left.size() == 3); for (auto& x : left) CHECK(x.second > 850 && x.second < 1150); t.rates[RATE_WORN] = 100; t.enemyDefeated(50, 5, where, "", &k); CHECK(t.dropped.size() == 3 && t.bag.size() == 1); t.dropped.clear(); t.waiting.clear(); t.rates[RATE_WORN] = 0; t.enemyDefeated(50, 5, where, "", &k); t.enemyDefeated(50, 5, where); CHECK(t.dropped.empty());
        // Unlocked, they bring the look of what they always have on, in that material and no other, and nothing the player could wear for real.
        std::map<std::string, Chances> all; all["LWSM_kai"].wears[HEAD] = "cap"; all["LWSM_kai"].usual[HEAD] = "Lava"; const std::string text = chancesToText(all); t.chances = chancesFromText(text); CHECK(chancesToText(t.chances) == text && !t.chances["LWSM_kai"].any() && t.chances["LWSM_kai"].gear());
        CHECK(!t.shownBy("cap", M("Lava"))); t.unlocked.insert("LWSM_kai"); CHECK(t.shownBy("cap", M("Lava")) && !t.shownBy("cap", stone) && !t.shownBy("vest", M("Lava")) && t.bag.size() == 1 && !t.acquired.count({"cap", M("Lava")}));
    }
    {   // The models of armor as it is worn.
        const Standins in = standinsFromText("object thing\nmodel 1001 LWSM\\M1001 cap\nbase 1002 Survival\\LWSM\\M1002 cap 0\nbase 1003 x cap 9\nbytes 1002 id 5 6\nbytes 1002 mark 7\n"); CHECK(in.object == "thing" && in.bases.size() == 1 && in.bases[0].piece == 0 && in.bases[0].sceneIds.size() == 2 && in.bases[0].marks.size() == 1 && in.shapes.size() == 1 && in.shapes[0].sceneIds.empty() && in.shapes[0].piece < 0);
        CHECK(heldId("custom_cap|Stone") != heldId("custom_cap|Lava") && heldId("custom_cap|Stone").find("custom_cap_") == 0);
    }
    {   // The game's own things become gear, and come back.
        auto own = [](const char* source, bool uses) { ItemDef d = gear((std::string("game_") + source).c_str(), source, WEAPON, 5, 60, 100); d.custom = false; d.game = true; d.source = source; d.uses = uses; return d; };
        Survival t; for (auto& d : {own("Lamp", true), own("Sword", false), own("GoldAxe", false), gear("mine", "Mine", WEAPON, 5, 60, 100)}) t.defs.push_back(d); t.places(standinsFromText(places(9, {"game_Lamp", "game_Sword", "game_GoldAxe", "mine"})));
        CHECK(t.swaps("Lamp", false) == 0); t.setEnabled(true); t.bag.clear(); for (int& e : t.equipped) e = -1; t.fresh = false; CHECK(t.swaps("Lamp", false) == 2 && t.swaps("Rock", false) == 0);
        const int i = t.receive("Lamp", {M("Lava")}, 1); CHECK(i == 0 && t.bag[0].material == M("Lava") && t.gearFor("Lamp") == 0); t.theirs["Lamp"] = Survival::TAKEN; CHECK(t.swaps("Lamp", false) == 2 && t.swaps("Lamp", true) == 1); t.fresh = true; CHECK(t.swaps("Lamp", false) == 1);
        t.theirs["Sword Two"] = Survival::BACK; Survival back; back.defs = t.defs; back.fresh = false; back.fromText(t.toText()); CHECK(back.fresh && back.theirs == t.theirs && back.theirs.size() == 2);
        t.equipped[WEAPON] = 0; const int had = t.bag[0].durability; t.used(1); t.used(1.1); t.used(2); t.hits(); CHECK(t.bag[0].durability == had - 2);
        const int s = t.receive("Sword", {M("Stone")}, 1); t.equipped[WEAPON] = s; const int sword = t.bag[size_t(s)].durability; t.used(9); CHECK(t.bag[size_t(s)].durability == sword); t.hits(); CHECK(t.bag[size_t(s)].durability == sword - 1);
        t.startOver(); CHECK(t.theirs.size() == 1 && t.theirs["Lamp"] == Survival::DUE && t.swaps("Lamp", false) == 2); t.traded("Lamp"); CHECK(t.theirs.empty());
        std::set<int> kinds; for (int k = 0; k < 1000; k++) kinds.insert(t.anyMaterial(k)); CHECK(kinds.size() > size_t(materialCount()) / 2 && *kinds.begin() == 0 && *kinds.rbegin() == materialCount() - 1);
        // What a hit counts as, for who isn't hurt by everything.
        Survival h; h.defs = t.defs; h.places(standinsFromText(places(9, {"game_Lamp", "game_Sword", "game_GoldAxe", "mine"}))); h.setEnabled(true); h.bag.clear(); for (int& e : h.equipped) e = -1; h.add(*h.def("mine"), M("LegoBrick_Metal_WarmGold")); h.add(*h.def("game_Sword"), M("Stone"));
        CHECK(h.settle(h.bag[0]) && h.settle(h.bag[1])); const auto a = h.countsAs(h.bag[0].stand), b = h.countsAs(h.bag[1].stand); CHECK(a == std::vector<std::string>({"GAME_mine", "LWSM_item_mine", "LWSM_made_" + gMaterials[size_t(M("LegoBrick_Metal_WarmGold"))].id, "GoldAxe"}) && b == std::vector<std::string>({"Sword", "LWSM_item_game_Sword", "LWSM_made_Stone"}) && h.countsAs(99).empty());
        CHECK(metalWord(gMaterials[size_t(M("Emerald"))]) == "crystal" && metalWord(gMaterials[size_t(M("Stone"))]).empty() && metalWord(gMaterials[size_t(M("LegoBrick_Solid_Black"))]) == "black");
    }
    CHECK(safeId("../My  Hat!! ") == "my_hat"); CHECK(safeId("®®").empty());
    printf(failed ? "%d FAILED\n" : "rules: all passed\n", failed);
    return failed != 0;
}
