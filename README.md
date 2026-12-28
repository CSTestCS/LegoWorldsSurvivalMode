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
- **Bricks:** building uses up bricks of the material you build with. Get more by removing bricks and collecting studs.
- **Props and creatures:** the Discovery Tool only places as many things as you picked up with it (12 at most).
- **Armor** for head, torso and legs shows on your character and reduces damage. **Weapons** add damage. Everything
  breaks at zero durability and then disappears from your character.
- **Six materials** (Wood, Stone, Iron, Gold, Crystal, Obsidian), each with its own strength, durability, bonus, color,
  surface and light effect. Make and repair things with bricks, or pay with studs.

## Survival Forge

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
- **Brick materials** are judged by the color you're aiming at: grey counts as stone, brown as wood, and so on.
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
- `src/dat.h`, `gsc.h`, `cd.h`, `tex.h`: the game's file formats. `src/content.h`, `studio.h`: what gets built from them.
- `src/forge.cpp`: the app.

The code locations come from Cheat Engine tables published on fearlessrevolution.com; see `src/mod.cpp`.
Third-party code: Dear ImGui (MIT), stb (public domain or MIT), ufbx (MIT or Unlicense).

Not affiliated with the LEGO Group, TT Games or Warner Bros.
