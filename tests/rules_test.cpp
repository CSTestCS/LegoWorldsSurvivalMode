#include "../src/rules.h"
#include <cstdio>
using namespace sm;
static int failed = 0;
#define CHECK(x) do { if (!(x)) { failed++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

static int M(const char* id) { return findMaterial(id); }
#define B(t, id) t.bricks[size_t(M(id))]

int main() {
    Survival s;
    CHECK(s.onPlayerHealth(12, 10, 99) == 10);  // off: game untouched
    s.setEnabled(true);
    CHECK(s.bag.size() == 9 && s.protection() == 6 + 10 + 7 && s.weaponBonus() == 25);
    s.setEnabled(false); s.setEnabled(true);
    CHECK(s.bag.size() == 9);  // starter set only once

    // 100 one-point hits at 23% protection cost 77 health (fractions carry), wearing 1 durability each.
    { Survival t; t.setEnabled(true); for (auto& b : t.bag) b.durability = 1000;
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
    { Survival t; t.setEnabled(true); int hp = 40, d0 = t.bag[3].durability;
      for (int i = 0; i < 8; i++) hp = t.onEnemyHealth(hp, hp - 1);
      CHECK(hp == 30); CHECK(t.bag[3].durability == d0 - 8);
      CHECK(t.onEnemyHealth(1, 0) == 0);
      t.bag[3].durability = 1; t.onEnemyHealth(9, 8); CHECK(t.equipped[WEAPON] == -1 && t.weaponBonus() == 0); }

    // Gold studs bonus; loading a save is not a pickup.
    { Survival t; t.setEnabled(true); t.add(*t.def("helmet"), M("LegoBrick_Metal_WarmGold")); t.equip((int)t.bag.size() - 1);
      CHECK(t.onStuds(100, 200) == 210); CHECK(t.onStuds(0, 500) == 500); CHECK(t.onStuds(10, 90000) == 90000); CHECK(t.onStuds(500, 100) == 100); }
    // Crystal block.
    { Survival t; t.setEnabled(true); t.add(*t.def("helmet"), M("CrystalSeamBG")); t.equip((int)t.bag.size() - 1);
      CHECK(t.onPlayerHealth(6, 4, 5) == 6); CHECK(t.onPlayerHealth(6, 4, 6) < 6); }
    // Wood mends.
    { Survival t; t.setEnabled(true); t.bag[0].durability = 5; for (int i = 0; i < 90; i++) t.tickSecond(); CHECK(t.bag[0].durability == 6); }

    // Save round trip, including an item that was deleted in Forge.
    { Survival t; ItemDef c; c.id = "custom_hat"; c.slot = HEAD; t.defs.push_back(c); t.setEnabled(true); t.discover(M("Granite"));
      t.bag.insert(t.bag.begin(), {"custom_hat", M("Granite"), 9}); for (int& e : t.equipped) e++; t.equip(0);
      Survival u; u.fromText(t.toText());
      CHECK(u.enabled && u.starterGiven && u.bag.size() == 9 && u.equipped[HEAD] == -1 && u.bag[u.equipped[WEAPON]].def == "sword");
      Survival v; v.defs.push_back(c); v.fromText(t.toText()); CHECK(v.toText() == t.toText()); }
    { Survival t; t.fromText("item sword nonsense 5\nitem\nequipped 9 -4 x\nitem sword iron 999999\n"); CHECK(t.bag.size() == 1 && t.bag[0].durability == 120 && t.bag[0].material == M("LegoBrick_Metal_SilverMetallic")); }

    // Item files: round trip and hostile values.
    { ItemDef d; d.id = "x"; d.name = "Dragon Helm"; d.slot = LEGS; d.power = 33; d.pos[1] = 1.5f; d.scale = 0.25f; d.materialTint = 0.5f;
      ItemDef r = itemFromText("x", itemToText(d)); CHECK(itemToText(r) == itemToText(d));
      ItemDef h = itemFromText("x", "power=99999\ndurability=-5\nscale=nan\nposition=1e30 a\nslot=zzz\r\n");
      CHECK(h.power == 40 && h.durability == 1 && h.scale > 0 && std::isfinite(h.pos[0])); }
    // Tools: bricks are used up by material, removing gives them back, and a worn-out tool stops working.
    { Survival t; std::string why; const int lava = M("Lava"), stone = M("Stone"); CHECK(t.useTool(BUILD, PLACE, 0, 50, why)); t.setEnabled(true); int d0 = t.bag[size_t(t.equipped[BUILD])].durability;
      t.bricks[size_t(lava)] = 1; CHECK(t.useTool(BUILD, PLACE, lava, 50, why) && B(t, "Lava") == 0); CHECK(!t.useTool(BUILD, PLACE, lava, 50, why) && why == "Not enough Lava bricks");
      CHECK(!t.useTool(PAINT, PLACE, lava, 50, why)); CHECK(t.useTool(BUILD, REMOVE, lava, 50, why) && B(t, "Lava") == 1); CHECK(t.bag[size_t(t.equipped[BUILD])].durability == d0 - 2); CHECK(t.useTool(PAINT, PLACE, lava, 50, why) && B(t, "Lava") == 0);  // painting costs bricks too
      CHECK(!t.useTool(DISCOVER, PLACE, -1, 50, why)); CHECK(t.useTool(DISCOVER, REMOVE, -1, 50, why) && t.carried == 1); CHECK(t.useTool(DISCOVER, PLACE, -1, 50, why) && t.carried == 0); CHECK(!t.useTool(DISCOVER, CLONE, -1, 50, why));
      CHECK(t.useTool(COPY, CLONE, stone, 50, why) && B(t, "Stone") == 40); CHECK(t.useTool(COPY, PLACE, stone, 50, why) && B(t, "Stone") == 20);
      CHECK(t.useTool(LANDSCAPE, REMOVE, M("Mud"), 50, why) && B(t, "Mud") == 3); CHECK(t.useTool(LANDSCAPE, PLACE, M("Mud"), 50, why) && B(t, "Mud") == 0); CHECK(!t.useTool(LANDSCAPE, PLACE, M("Mud"), 50, why));
      t.correct(stone, M("Grass"), 1); CHECK(B(t, "Stone") == 21 && B(t, "Grass") == 19); t.correct(stone, M("Ice"), 1); CHECK(B(t, "Ice") == 0);
      t.bag[size_t(t.equipped[PAINT])].durability = 1; CHECK(t.useTool(PAINT, PLACE, stone, 50, why)); CHECK(t.equipped[PAINT] < 0 && !t.useTool(PAINT, PLACE, stone, 50, why));
      CHECK(t.toolDelay(BUILD) > .49 && t.toolDelay(BUILD) < .51); }
    // Breaking things gives bricks of what they were, and the first brick unlocks gear made from it.
    { Survival t; const size_t ice = size_t(M("Ice")), base = size_t(M("Basalt")); CHECK(!t.chip(int(ice), 0, 1)); t.setEnabled(true); size_t had = t.bag.size(); t.bricks[ice] = 99; CHECK(!t.known[ice] && !t.craft(*t.def("sword"), int(ice))); t.bricks[ice] = 0; t.messages.clear();
      CHECK(t.chip(int(ice), 10, 1) && t.bricks[ice] == 1 && t.known[ice] && t.messages.size() == 1 && t.messages[0].find("New material: Ice") == 0); CHECK(!t.chip(int(ice), 60, 1) && !t.chip(-1, 0, 1)); t.bricks[ice] = 99; CHECK(t.craft(*t.def("sword"), int(ice)) && t.label(t.bag.back()) == "Ice Sword"); CHECK(t.bag.size() == had + 1);
      t.findBricks(10, int(base), 50, 0); CHECK(t.bricks[base] == 1); t.findBricks(10000, int(base), 50, 3); CHECK(t.bricks[base] == 11 && t.bag.size() == had + 2 && t.bag.back().material == int(base)); t.findBricks(90000, int(base), 0, 0); CHECK(t.bricks[base] == 11);
      t.enemyDefeated(M("Ruby"), 5, 0); CHECK(t.bag.size() == had + 3 && t.known[size_t(M("Ruby"))] && t.bag.back().durability >= 1); t.enemyDefeated(M("Ruby"), 50, 0); CHECK(t.bag.size() == had + 3); }
    // Lava swords hit twice as hard now and then; sand digs up extra bricks.
    { Survival t; t.setEnabled(true); t.add(*t.def("sword"), M("Lava")); t.equip(int(t.bag.size()) - 1); CHECK(t.onEnemyHealth(30, 28, 99) == 27 && t.onEnemyHealth(30, 28, 0) <= 23); t.add(*t.def("landscape_tool"), M("Sand")); t.equip(int(t.bag.size()) - 1); int got = 0; for (int i = 0; i < 100; i++) got += t.collect(M("Mud"), 1, i, LANDSCAPE); CHECK(got == 115); }
    // Every one of the game's materials makes sensible gear, and names are unique.
    { std::vector<std::string> names; for (int m = 0; m < materialCount(); m++) { const Material& x = gMaterials[size_t(m)]; names.push_back(x.name); CHECK(findMaterial(x.id) == m && x.power > 0 && x.durability > 0 && !effectText(x).empty()); for (auto& d : builtinItems()) { Stats k = statsFor(d, m); CHECK(k.durability > 0 && (d.slot >= WEAPON || k.power <= 40)); } }
      std::sort(names.begin(), names.end()); for (size_t i = 1; i < names.size(); i++) if (names[i] == names[i - 1]) printf("  twice: %s\n", names[i].c_str()); CHECK(std::adjacent_find(names.begin(), names.end()) == names.end() && names.size() == 160); }
    { Survival t; t.fromText("enabled 1\nstarter 1\nitem sword wood 9\nequipped -1 -1 -1 0\n"); CHECK(!t.toolsGiven && t.known[0] && t.equipped[WEAPON] == 0 && t.equipped[BUILD] < 0); t.setEnabled(true); CHECK(t.bag.size() == 6 && t.equipped[COPY] == 5); }
    // Saves from the first version had eight kinds of brick.
    { Survival t; t.fromText("bricks 5 6 7 8 9 10 11 12\n"); CHECK(B(t, "VariedColWood") == 5 && B(t, "Stone") == 6 && B(t, "LegoBrick_Metal_SilverMetallic") == 7 && B(t, "LegoBrick_Metal_WarmGold") == 8 && B(t, "CrystalSeamBG") == 9 && B(t, "Basalt") == 10 && B(t, "Grass") == 11 && B(t, "Brick") == 12); Survival u; u.fromText(t.toText()); CHECK(u.bricks == t.bricks && u.known == t.known); }
    CHECK(M("Octave1_CSharp") == M("Music") && M("moon_rock") == M("Moon_Rock") && M("nonsense") < 0 && M("LEGOBRICK_SOLID_Bright_Yellow") >= 0);
    // Recognising materials by color, in different light, with the biome's help, and after a correction.
    { auto look = [](Eye& e, const char* id, float light) { float c[3]; for (int k = 0; k < 3; k++) c[k] = std::min(1.f, gMaterials[size_t(M(id))].rgb[k] * light); return e.see(c); };
      Eye e; for (const char* id : {"Grass", "Sand", "Lava", "Stone", "Brick", "VariedColWood", "Snow", "Chocolate", "CandyFloss"}) for (float light : {.9f, 1.f}) if (look(e, id, light) != M(id)) { failed++; printf("FAIL: %s in light %.1f looks like %s\n", id, light, gMaterials[size_t(look(e, id, light))].name.c_str()); }
      std::vector<Material> before = gMaterials; std::string text = "material\tSpookyGrass01\tSpooky Grass\t.3 .36 .22\tSpooky\nmaterial\tToxicGoo\tSlime\t.45 .85 .15\tSpooky\nmaterial\tMud\tMud\t.36 .24 .15\tSwamp\nmaterial\tStone\tStone\t.55 .55 .54\tSpooky,Swamp\nmaterial\tSwampWater\tSwamp Water\t.3 .36 .18\tSwamp\nmaterial\tNewRock\tNew Rock\t.1 .9 .9\t\nmaterial\tbad id\tx\t0 0 0\t\nrubbish\n"; applyMaterials(text);
      CHECK(gMaterials.size() == before.size() + 1 && gMaterials.back().look == ROCK && gBiomes.size() == 2); std::string out = materialsToText(gMaterials, gBiomes); auto copy = before; std::vector<std::string> bio; applyMaterials(out, copy, bio); CHECK(materialsToText(copy, bio) == out);
      Eye swamp, spooky; const float murky[3] = {.3f, .36f, .2f}; for (int i = 0; i < 60; i++) { look(swamp, i % 2 ? "Mud" : "Stone", 1); look(spooky, i % 2 ? "ToxicGoo" : "Stone", 1); } CHECK(swamp.see(murky) == M("SwampWater") && spooky.see(murky) == M("SpookyGrass01"));
      Eye learner; const float odd[3] = {.55f, .2f, .5f}; int wrong = learner.see(odd); CHECK(wrong != M("Jade")); learner.learn(odd, M("Jade")); CHECK(learner.see(odd) == M("Jade") && learner.nearest(odd)[0] == M("Jade")); Eye again; again.fromText(learner.toText() + "junk\nMud x\n"); CHECK(again.learned.size() == 1 && again.see(odd) == M("Jade")); learner.learn(odd, M("Ruby")); CHECK(learner.learned.size() == 1);
      gMaterials = before; gBiomes.clear(); }
    CHECK(safeId("../My  Hat!! ") == "my_hat"); CHECK(safeId("®®").empty());
    printf(failed ? "%d FAILED\n" : "rules: all passed\n", failed);
    return failed != 0;
}
