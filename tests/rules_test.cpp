#include "../src/rules.h"
#include <cstdio>
using namespace sm;
static int failed = 0;
#define CHECK(x) do { if (!(x)) { failed++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

static int M(const char* id) { return findMaterial(id); }
#define B(t, id) t.bricks(M(id))

static ItemDef gear(const char* id, const char* name, int slot, int power, int lasts, int price) { ItemDef d; d.id = id; d.name = name; d.slot = slot; d.power = power; d.durability = lasts; d.price = price; d.custom = true; return d; }
// A player who has a wooden set of things made in Forge.
struct Player : Survival {
    Player() { for (auto& d : {gear("helmet", "Helmet", HEAD, 12, 60, 400), gear("chestplate", "Chestplate", TORSO, 20, 80, 800), gear("leggings", "Leggings", LEGS, 14, 70, 600), gear("sword", "Sword", WEAPON, 50, 80, 700), gear("hammer", "Hammer", WEAPON, 90, 45, 900)}) defs.push_back(d);
        for (const char* id : {"helmet", "chestplate", "leggings", "sword"}) { add(*def(id), 0); equip(int(bag.size()) - 1); }
        known[0] = 1; }
};

int main() {
    // Nobody starts with armor, a weapon or bricks. Only the tools are there, because nothing could be built without them.
    { Survival t; t.setEnabled(true); CHECK(t.bag.size() == 5 && t.protection() == 0 && t.weaponBonus() == 0); for (int k = HEAD; k <= WEAPON; k++) CHECK(t.equipped[k] < 0); for (auto c : t.cells) CHECK(c == 0); CHECK(builtinItems().size() == 5); }
    Player s;
    CHECK(s.onPlayerHealth(12, 10, 99) == 10);  // off: game untouched
    s.setEnabled(true);
    CHECK(s.bag.size() == 9 && s.protection() == 6 + 10 + 7 && s.weaponBonus() == 25);
    s.setEnabled(false); s.setEnabled(true);
    CHECK(s.bag.size() == 9);  // the tools only once

    // 100 one-point hits at 23% protection cost 77 health (fractions carry), wearing 1 durability each.
    { Player t; t.setEnabled(true); for (auto& b : t.bag) b.durability = 1000;
      int lost = 0; for (int i = 0; i < 100; i++) lost += 5 - t.onPlayerHealth(5, 4, 99);
      CHECK(lost == 77 || lost == 76); CHECK(t.bag[0].durability == 900); CHECK(t.bag[3].durability == 1000); }
    CHECK(s.onPlayerHealth(12, 0, 99) == 0);   // instant death stays instant death
    CHECK(s.onPlayerHealth(4, 6, 99) == 6);    // healing untouched

    // Breaking removes the right item and keeps the others equipped.
    s.bag[0].durability = 1; s.messages.clear();
    s.onPlayerHealth(8, 7, 99);
    CHECK(s.bag.size() == 8 && s.equipped[HEAD] == -1);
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
      t.bag.insert(t.bag.begin(), {"custom_hat", M("Granite"), 9}); for (int& e : t.equipped) e++; t.equip(0);
      Player u; u.fromText(t.toText());
      CHECK(u.enabled && u.toolsGiven && u.bag.size() == 9 && u.equipped[HEAD] == -1 && u.bag[u.equipped[WEAPON]].def == "sword");
      Player v; v.defs.push_back(c); v.fromText(t.toText()); CHECK(v.toText() == t.toText()); }
    { Player t; t.bag.clear(); t.fromText("version 2\nitem sword nonsense 5\nitem\nequipped 9 -4 x\nitem sword iron 999999\n"); CHECK(t.bag.size() == 1 && t.bag[0].durability == 120 && t.bag[0].material == M("LegoBrick_Metal_SilverMetallic")); }

    // Item files: round trip and hostile values.
    { ItemDef d; d.id = "x"; d.name = "Dragon Helm"; d.slot = LEGS; d.power = 33; d.pos[1] = 1.5f; d.scale = 0.25f; d.materialTint = 0.5f;
      ItemDef r = itemFromText("x", itemToText(d)); CHECK(itemToText(r) == itemToText(d));
      ItemDef h = itemFromText("x", "power=99999\ndurability=-5\nscale=nan\nposition=1e30 a\nslot=zzz\r\n");
      CHECK(h.power == 40 && h.durability == 1 && h.scale > 0 && std::isfinite(h.pos[0])); }
    // Tools: they wear out and work at the speed of their material, and the Discovery Tool only places what it picked up.
    { Player t; std::string why; CHECK(t.useTool(BUILD, PLACE, 50, why)); t.setEnabled(true); int d0 = t.bag[size_t(t.equipped[BUILD])].durability;
      CHECK(t.useTool(BUILD, PLACE, 50, why) && t.useTool(BUILD, REMOVE, 50, why)); CHECK(t.bag[size_t(t.equipped[BUILD])].durability == d0 - 2);
      CHECK(!t.useTool(DISCOVER, PLACE, 50, why)); CHECK(t.useTool(DISCOVER, REMOVE, 50, why) && t.carried == 1); CHECK(t.useTool(DISCOVER, PLACE, 50, why) && t.carried == 0); CHECK(!t.useTool(DISCOVER, CLONE, 50, why));
      t.bag[size_t(t.equipped[PAINT])].durability = 1; CHECK(t.useTool(PAINT, PLACE, 50, why)); CHECK(t.equipped[PAINT] < 0 && !t.useTool(PAINT, PLACE, 50, why));
      CHECK(t.toolDelay(BUILD) > .49 && t.toolDelay(BUILD) < .51); }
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
      Survival u; u.setEnabled(true); u.enemyDefeated(5, 7000); CHECK(u.bag.size() == 5); u.gain(int(stone), 1); u.enemyDefeated(5, 7000); CHECK(u.bag.size() == 6 && u.known[size_t(u.bag.back().material)]); }
    // Lava swords hit twice as hard now and then; sand digs up extra bricks.
    { Player t; t.setEnabled(true); t.add(*t.def("sword"), M("Lava")); t.equip(int(t.bag.size()) - 1); CHECK(t.onEnemyHealth(30, 28, 99) == 27 && t.onEnemyHealth(30, 28, 0) <= 23); t.add(*t.def("landscape_tool"), M("Sand")); t.equip(int(t.bag.size()) - 1); std::vector<int> none(gMaterials.size()), dug = none; dug[size_t(M("Mud"))] = 100; t.terrainChanged(BY_TOOL, dug, none, -1, LANDSCAPE, 1, 999, 0); CHECK(t.cells[size_t(M("Mud"))] == 115); t.terrainChanged(BY_FORCE, dug, none, -1, LANDSCAPE, 1, 999, 0); CHECK(t.cells[size_t(M("Mud"))] == 215); }
    // Every one of the game's materials makes sensible gear, and names are unique.
    { std::vector<std::string> names; for (int m = 0; m < materialCount(); m++) { const Material& x = gMaterials[size_t(m)]; names.push_back(x.name); CHECK(findMaterial(x.id) == m && x.power > 0 && x.durability > 0 && !effectText(x).empty()); for (auto& d : builtinItems()) { Stats k = statsFor(d, m); CHECK(k.durability > 0 && (d.slot >= WEAPON || k.power <= 40)); } }
      std::sort(names.begin(), names.end()); for (size_t i = 1; i < names.size(); i++) if (names[i] == names[i - 1]) printf("  twice: %s\n", names[i].c_str()); CHECK(std::adjacent_find(names.begin(), names.end()) == names.end() && names.size() == 160); }
    // Saves from before gear was real: the wooden set and the free bricks the mod handed out go, what the player got themselves stays.
    { Survival t; t.defs.push_back(gear("sword", "Sword", WEAPON, 50, 80, 700)); t.defs.push_back(gear("hammer", "Hammer", WEAPON, 90, 45, 900)); t.fromText("enabled 1\nstarter 1\nbrick VariedColWood 400\nitem helmet wood 30\nitem chestplate wood 40\nitem leggings wood 35\nitem sword wood 40\nitem hammer Lava 20\nequipped 0 1 2 3\n"); for (auto& o : t.bag) CHECK(o.def == "hammer"); CHECK(t.bag.size() == 1 && t.equipped[HEAD] < 0 && t.equipped[WEAPON] < 0); t.setEnabled(true); CHECK(t.bag.size() == 6); Survival u; u.defs = t.defs; u.fromText(t.toText()); CHECK(u.toText() == t.toText() && u.bag.size() == 6); }
    // Real items: a few of each kind, each its own thing.
    { Player t; t.setEnabled(true); std::map<int, FixedLook> looks; t.stands = standsFromText("item 1 LWSM_a_0 helmet\nitem 2 LWSM_b_0 sword\nitem 3 LWSM_b_1 sword\nlook 40 Lava sword 2\nitem 0 LWSM_x sword\nitem 99999 LWSM_x sword\nitem\nlook 41 Nothing sword 2\nlook 42 Lava sword 9\njunk\n", &looks);
      CHECK(t.stands.size() == 3 && looks.size() == 1 && looks[40].material == M("Lava") && looks[40].piece == 2 && looks[40].def == "sword"); t.giveStands(); CHECK(t.bag[0].stand == 1 && t.bag[1].stand < 0 && t.bag[3].stand == 2 && t.indexOf(2) == 3 && t.indexOf(-1) < 0 && t.standOf(3)->type == "LWSM_b_1");
      t.held(-1); CHECK(t.equipped[WEAPON] < 0 && t.weaponBonus() == 0); t.held(2); CHECK(t.equipped[WEAPON] == 3); t.held(1); CHECK(t.equipped[WEAPON] < 0);  // armor isn't a weapon
      t.toggleWorn(0); CHECK(t.equipped[HEAD] < 0); t.toggleWorn(0); CHECK(t.equipped[HEAD] == 0); t.toggleWorn(3); CHECK(t.equipped[WEAPON] < 0);
      const size_t lava = size_t(M("Lava")); t.gain(int(lava), 1200000); CHECK(t.craft(*t.def("sword"), int(lava)) && t.bag.back().stand == 3); const int64_t left = t.cells[lava]; CHECK(!t.room(*t.def("sword")) && !t.craft(*t.def("sword"), int(lava)) && t.cells[lava] == left); CHECK(!t.room(*t.def("hammer")));  // no more than can be carried
      Player u; u.stands = t.stands; u.fromText(t.toText()); CHECK(u.toText() == t.toText() && u.bag.back().stand == 3); t.remove(3); CHECK(t.room(*t.def("sword")) && t.freeStand("sword") == 2); }
    // Chests: every kind and many materials, and it is the player's once it is picked up.
    { Survival t; t.defs.push_back(gear("cap", "Cap", HEAD, 10, 50, 300)); t.defs.push_back(gear("axe", "Axe", WEAPON, 40, 50, 300)); t.defs.push_back(gear("secret", "Secret", WEAPON, 40, 50, 300)); t.stands = standsFromText("item 5 A cap\nitem 6 B axe\nitem 7 C secret\n"); applyOwners("secret LWSM_kai LWSM_jay\nnothing LWSM_kai\n", t.defs); t.locksKnown = true;
      CHECK(t.chestLoot(3, 500) < 0); t.setEnabled(true); std::set<int> got, made; for (int i = 0; i < 3000; i++) { int n = t.chestLoot(i * 37 % 10000, i * 7 % 1000); CHECK(n == 5 || n == 6); got.insert(n); if (!t.waiting.empty()) made.insert(t.waiting.back().material); } CHECK(got.size() == 2 && made.size() > 60 && t.waiting.size() == 2 && t.bag.size() == 5);
      t.pickedUp(5); t.pickedUp(5); t.pickedUp(77); CHECK(t.bag.size() == 6 && t.bag.back().stand == 5 && t.bag.back().def == "cap" && t.waiting.size() == 1 && t.messages[t.messages.size() - 2].find("You found a ") == 0);
      CHECK(t.locked(*t.def("secret")) && !t.offered(*t.def("secret")) && !t.locked(*t.def("axe"))); t.gain(0, 1200000); CHECK(!t.craft(*t.def("secret"), 0)); t.unlocked.insert("LWSM_jay"); CHECK(t.offered(*t.def("secret")) && t.craft(*t.def("secret"), 0)); bool secret = false; t.remove(int(t.bag.size()) - 1); for (int i = 0; i < 300; i++) secret = secret || t.chestLoot(i * 37 % 10000, 1) == 7; CHECK(secret); }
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
    CHECK(safeId("../My  Hat!! ") == "my_hat"); CHECK(safeId("®®").empty());
    printf(failed ? "%d FAILED\n" : "rules: all passed\n", failed);
    return failed != 0;
}
