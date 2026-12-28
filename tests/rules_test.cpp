#include "../src/rules.h"
#include <cstdio>
using namespace sm;
static int failed = 0;
#define CHECK(x) do { if (!(x)) { failed++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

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
    { Survival t; t.setEnabled(true); t.add(*t.def("helmet"), 3); t.equip((int)t.bag.size() - 1);
      CHECK(t.onStuds(100, 200) == 210); CHECK(t.onStuds(0, 500) == 500); CHECK(t.onStuds(10, 90000) == 90000); CHECK(t.onStuds(500, 100) == 100); }
    // Crystal block.
    { Survival t; t.setEnabled(true); t.add(*t.def("helmet"), 4); t.equip((int)t.bag.size() - 1);
      CHECK(t.onPlayerHealth(6, 4, 5) == 6); CHECK(t.onPlayerHealth(6, 4, 6) < 6); }
    // Wood mends.
    { Survival t; t.setEnabled(true); t.bag[0].durability = 5; for (int i = 0; i < 90; i++) t.tickSecond(); CHECK(t.bag[0].durability == 6); }

    // Save round trip, including an item that was deleted in Forge.
    { Survival t; ItemDef c; c.id = "custom_hat"; c.slot = HEAD; t.defs.push_back(c); t.setEnabled(true);
      t.bag.insert(t.bag.begin(), {"custom_hat", 2, 9}); for (int& e : t.equipped) e++; t.equip(0);
      Survival u; u.fromText(t.toText());
      CHECK(u.enabled && u.starterGiven && u.bag.size() == 9 && u.equipped[HEAD] == -1 && u.bag[u.equipped[WEAPON]].def == "sword");
      Survival v; v.defs.push_back(c); v.fromText(t.toText()); CHECK(v.toText() == t.toText()); }
    { Survival t; t.fromText("item sword nonsense 5\nitem\nequipped 9 -4 x\nitem sword iron 999999\n"); CHECK(t.bag.size() == 1 && t.bag[0].durability == 120); }

    // Item files: round trip and hostile values.
    { ItemDef d; d.id = "x"; d.name = "Dragon Helm"; d.slot = LEGS; d.power = 33; d.pos[1] = 1.5f; d.scale = 0.25f; d.materialTint = 0.5f;
      ItemDef r = itemFromText("x", itemToText(d)); CHECK(itemToText(r) == itemToText(d));
      ItemDef h = itemFromText("x", "power=99999\ndurability=-5\nscale=nan\nposition=1e30 a\nslot=zzz\r\n");
      CHECK(h.power == 40 && h.durability == 1 && h.scale > 0 && std::isfinite(h.pos[0])); }
    // Tools: bricks are used up by material, removing gives them back, and a worn-out tool stops working.
    { Survival t; std::string why; CHECK(t.useTool(BUILD, PLACE, 0, 50, why)); t.setEnabled(true); int d0 = t.bag[t.equipped[BUILD]].durability;
      t.bricks[3] = 1; CHECK(t.useTool(BUILD, PLACE, 3, 50, why) && t.bricks[3] == 0); CHECK(!t.useTool(BUILD, PLACE, 3, 50, why) && why == "Not enough Gold bricks");
      CHECK(t.useTool(BUILD, REMOVE, 3, 50, why) && t.bricks[3] == 1); CHECK(t.bag[t.equipped[BUILD]].durability == d0 - 2);
      CHECK(!t.useTool(DISCOVER, PLACE, -1, 50, why)); CHECK(t.useTool(DISCOVER, REMOVE, -1, 50, why) && t.carried == 1); CHECK(t.useTool(DISCOVER, PLACE, -1, 50, why) && t.carried == 0); CHECK(!t.useTool(DISCOVER, CLONE, -1, 50, why));
      CHECK(t.useTool(COPY, CLONE, 1, 50, why) && t.bricks[1] == 40); CHECK(t.useTool(COPY, PLACE, 1, 50, why) && t.bricks[1] == 20);
      t.bag[t.equipped[PAINT]].durability = 1; CHECK(t.useTool(PAINT, PLACE, 1, 50, why)); CHECK(t.equipped[PAINT] < 0 && !t.useTool(PAINT, PLACE, 1, 50, why));
      CHECK(t.toolDelay(BUILD) > .49 && t.toolDelay(BUILD) < .51); }
    { Survival t; t.setEnabled(true); int w = t.bricks[0]; t.findBricks(10, 10); CHECK(t.bricks[0] == w + 1); t.findBricks(1000, 0); CHECK(t.bricks[3] == 3); t.bricks[2] = 12; CHECK(t.craft(*t.def("build_tool"), 2) && t.bricks[2] == 0 && !t.craft(*t.def("build_tool"), 2)); }
    { Survival t; t.fromText("enabled 1\nstarter 1\nitem sword wood 9\nequipped -1 -1 -1 0\n"); CHECK(!t.toolsGiven && t.equipped[WEAPON] == 0 && t.equipped[BUILD] < 0); t.setEnabled(true); CHECK(t.bag.size() == 6 && t.equipped[COPY] == 5); }
    CHECK(brickKind(.35f, .21f, .1f) == 0 && brickKind(.6f, .6f, .6f) == 1 && brickKind(.95f, .95f, .95f) == 2 && brickKind(.98f, .8f, .1f) == 3 && brickKind(.1f, .5f, .9f) == 4 && brickKind(.05f, .05f, .05f) == 5 && brickKind(.2f, .6f, .2f) == LEAF && brickKind(.8f, .1f, .1f) == CLAY);
    CHECK(safeId("../My  Hat!! ") == "my_hat"); CHECK(safeId("®®").empty());
    printf(failed ? "%d FAILED\n" : "rules: all passed\n", failed);
    return failed != 0;
}
