# Survival Mode for LEGO Worlds (Steam, DirectX 11)

**Status: early version, not yet tested in the real game.** It was built and tested against a stand-in program, because
no copy of LEGO Worlds was available. Back up your saves before trying it:
`%APPDATA%\Warner Bros. Interactive Entertainment\LEGOWorlds\SavedGames`

## Install

1. Download `dist/SurvivalForge.exe` and open it. Windows may warn that it's from an unknown publisher.
2. Press **Install**.
3. Start the DirectX 11 version of LEGO Worlds and press **F8**.

**Uninstall** in the same app removes the mod. No original game file is changed.

## What it does

- Survival menu (F8) with a switch, your gear, a workshop and a status page.
- Armor for head, torso and legs that reduces damage taken, and weapons that increase damage dealt.
- Durability: gear wears out and breaks, and can be repaired for studs.
- Six materials for every item (Wood, Stone, Iron, Gold, Crystal, Obsidian), each with its own strength, durability,
  price, color and effect.
- Survival Forge: create armor and weapons, import `.fbx` models and `.png` textures, line them up on a character, set
  their stats, and add them to the game's workshop.

## What it doesn't do yet

| Wanted | What's missing |
| --- | --- |
| Building uses up collected bricks by material | The game code that places and removes bricks |
| Tools can't fly, tools have durability | The game code for the tools |
| Props and creatures are limited to what you carry | The game code that places them |
| Armor and materials visible on the character and on held items | The game's model format and character drawing code |
| New NPCs and enemies, recolored parts, unlocking parts | The game's character files and formats |

None of this is documented publicly. Finding it needs the installed game.

## Good to know

- Weapon damage applies to any creature or enemy losing health while you have a weapon equipped, whatever caused it.
- Gear is shared by all your worlds.
- It can't run together with ReShade or other mods that use `d3d11.dll`.
- If the game version doesn't match, the affected features switch themselves off. The Status page in the F8 menu shows
  which ones, and **Save problem report** in the app collects the details.

## For developers

`make` builds everything from Linux with mingw-w64. `tests/run.sh` runs the tests (needs wine and Xvfb). The code
locations come from Cheat Engine tables published on fearlessrevolution.com; see `src/mod.cpp`.
Third-party code: Dear ImGui (MIT), stb (public domain or MIT), ufbx (MIT or Unlicense).

Not affiliated with the LEGO Group, TT Games or Warner Bros.
