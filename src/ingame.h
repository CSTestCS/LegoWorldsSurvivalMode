// What the in-game parts share. mod.cpp owns the rules and the overlay, scene.cpp the drawing of gear, input.cpp keeps
// the game still while the menu is open, terrain.cpp counts bricks, native.cpp is the backpack, the tools, what can be picked up and the player.
#pragma once
#include <windows.h>
#include <d3d11.h>
#include <atomic>
#include <mutex>
#include "models.h"
#include "rules.h"

extern sm::fs::path g_dir;       // <game>\SurvivalMode
extern std::mutex g_lock;        // guards g_game; the game's threads and the render thread both use it
extern sm::Survival g_game;
extern std::atomic<bool> g_menuOpen;
void logLine(const char* fmt, ...);
double seconds();
bool filterMessage(const MSG& message, LRESULT& result);  // true: the game doesn't get it
extern int g_care;               // crash::Care: what to leave out because the game crashed while starting

namespace scene {
void hookDevice(ID3D11Device* device, ID3D11DeviceContext** context);  // context: what the game is about to get
void beforeOverlay(ID3D11Device* device, ID3D11DeviceContext* context);  // once per frame, g_lock held
void playerAt(const float* position);                                // where the player stands, or null when that isn't known
bool covered(int piece);                                             // the player wears armor there, and it has been drawn
ID3D11ShaderResourceView* iconOf(ID3D11Device* device, const sm::ItemDef& d, int material);  // its picture, made of that. g_lock held
tex::Bytes skinFile(const sm::ItemDef& d, int material, int number);  // the picture on its model, for the game to read. Any thread
tex::Bytes pictureFile(const sm::ItemDef& d, int material);           // the same, as a file for the game. Any thread
bool armorSeen();
void capesTagged();                                                  // from now on there may be capes whose tint names a material (capes.h)
}
namespace terrain {
void install();                                                     // once, before a world is loaded
bool active();
}
namespace native {
void install(bool backpack);                                        // once, before a world is loaded. Without the backpack, the game is only kept from tripping over the added items
bool active();                                                      // the game's own backpack and chests are connected
int tool();                                                          // the building tool in the player's hands: a sm::Slot, or -1
int usedTool();                                                      // the one last used: the ground changes a little later
bool toolsActive(); bool flyingActive(); bool hasPlayer(); bool traderSells(); bool friendsTrade();
int isPlayers(const void* health, sm::Spot* where = nullptr);        // where: gets the place of whoever it is. 1: that health is the player's, 0: someone else's, -1: not known. g_lock not held
void hold(int stand);                                               // takes an item out of the backpack, or puts it away
}
namespace input {
void hook();
void early(HMODULE self);                                           // as soon as the mod is loaded
}
