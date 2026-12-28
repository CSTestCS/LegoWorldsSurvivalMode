# Survival Mode for LEGO Worlds (Steam, DirectX 11)

**Not yet run in the real game.** No copy of LEGO Worlds was available while making it. It was tested against a stand-in
program, and against files from published LEGO Worlds mods. Back up your saves before trying it:
`%APPDATA%\Warner Bros. Interactive Entertainment\LEGOWorlds\SavedGames`

## Install

1. Close LEGO Worlds.
2. Download `dist/SurvivalForge.exe` and open it. Windows may warn that it's from an unknown publisher.
3. Press **Install**. The app reads your own game files and builds the new content from them.
4. Start the DirectX 11 version of LEGO Worlds, press **F8**, and switch Survival Mode on.
5. Choose the **Survivor** in the character menu. Your armor and weapons show on them.

**Uninstall** in the same app removes the mod. No original game file is changed. If you're playing as a character made
with the app, switch to another one first.

## In the game

- **Tools** wear out, work at the speed of their material, and don't fly. Without a working tool you can't use it.
- **Materials** are the game's own: grass, mud, sand, stone, lava, ice, wood, crystal, candy, water, the LEGO colors,
  metals, see-through and glowing bricks, 160 in all. The app also adds any others it finds in your game files.
- **Collecting:** whatever destroys terrain gives you its bricks: the Landscape and Build Tools, spades, pickaxes,
  pneumatic hammers, explosions, things that dig where they land, and vehicles that dig, drill or flatten. The mod reads
  this from the game's own terrain, so you get exactly what was removed, in the right material, on screen or not.
- **Spending:** building, painting, placing copies and raising land use up exactly the bricks you put down. When a material runs
  out, the build stops there. Undo gives the bricks back. What vehicles and paint bolts leave behind is free.
- **Gear in every material:** your first brick of a material unlocks gear made from it in the F8 workshop. You can also
  find finished gear: on defeated enemies, with big studs, and now and then while digging, the more so with big digs.
  Each material has its own strength, durability, price, bonus, color, surface and light effect.
- **Props and creatures:** the Discovery Tool only places as many things as you picked up with it (12 at most).
- **Armor** for head, torso and legs shows on your character and reduces damage. **Weapons** add damage. Everything
  breaks at zero durability and then disappears from your character.

## Survival Forge

- **Previews** use the game's own minifigure model, faces and prints, read from your game files.
- **Armor, weapons and tools:** import an `.fbx` model and a `.png` texture, line them up on the character, set the
  stats, and add the item to the game's workshop.
- **Character parts:** add hats, hair, back items, capes, beards, faces, and torso, arm, hip and leg prints to the
  game's character editor.
- **Characters:** combine any part in the game with your own, in any color. Choose how the character moves, what it
  carries, whether it is friendly or attacks you, where it lives and what it costs. Buying it in the game unlocks its
  parts, including the new colors.

## Good to know

- **Tool recognition:** the mod recognises a tool by the menu pictures on screen. If the **Tools** page in the F8 menu
  doesn't follow the tool you're using, teach it there. That takes a few seconds per tool.
- **Terrain code** belongs to the last Steam version of the game. In any other version the mod leaves it alone and the
  Status page in the F8 menu says so. Bricks aren't collected or used up then.
- **Playing online:** building isn't stopped when you run out, because everyone's world has to stay the same. Your count
  goes to zero instead.
- **Characters that dig near you**, without you, can add to your bricks too.
- **Saves from earlier versions** keep their bricks times ten, and gear costs about ten times more. Digs give more now.
- **Water, clouds and music bricks** are in the list too. The 24 music notes count as one material.
- **Placed things** are counted, not told apart: picking up a chair lets you place one thing of any kind.
- **Your own characters** can wear the survival helmet and chestplate from the character editor. Leg armor and held items
  show on the Survivor and on characters made with "Shows the armor and weapon I'm wearing".
- **Weapon damage** applies to any creature losing health while you have a weapon equipped, whatever caused it.
- **Gear** is shared by all your worlds.
- **Other mods** that use `PATCH.DAT` files keep working; press Install again after adding one. ReShade and other mods
  that use `d3d11.dll` can't run together with this one.
- **Something not working?** The Status page in the F8 menu shows what the mod found. If the game version doesn't match,
  the affected features stay off. **Save problem report** in the app collects the details.

## For developers

`make` builds everything from Linux with mingw-w64. `tests/run.sh` runs the tests (needs wine and Xvfb).

- `src/rules.h`: the survival rules. `src/mod.cpp`, `scene.cpp`, `input.cpp`: the in-game part.
- `src/terrain.cpp`: counts the bricks taken from and put into the world.
- `src/materials.h`: the materials.
- `src/dat.h`, `gsc.h`, `cd.h`, `tex.h`, `body.h`: the game's file formats. `src/content.h`, `studio.h`: what gets built from them.
- `src/forge.cpp`: the app.

The health and stud code locations come from Cheat Engine tables published on fearlessrevolution.com; see `src/mod.cpp`.
Third-party code: Dear ImGui (MIT), stb (public domain or MIT), ufbx (MIT or Unlicense).

Not affiliated with the LEGO Group, TT Games or Warner Bros.
