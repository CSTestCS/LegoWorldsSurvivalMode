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
tex::Bytes iconFile(const sm::ItemDef& d, int material);              // the same for the character editor
void addLook(int number, const sm::FixedLook& look);                 // the game is about to read a texture with that number, and this is what it is on. Any thread
void capesTagged();                                                  // from now on there may be capes whose tint names a material (capes.h)
}
namespace terrain {
void install();                                                     // once, before a world is loaded
bool active();
std::vector<int> around(const float* place); bool isFree(const float* place);                        // what the ground there is made of. The game's own thread, g_lock not held
}
namespace native {
void install(bool backpack);                                        // once, before a world is loaded. Without the backpack, the game is only kept from tripping over the added items
bool active();                                                      // the game's own backpack and chests are connected
int tool();                                                          // sm::LANDSCAPE while the player has the Landscape Tool in hand, or else -1
int usedTool();                                                      // the one last used: the ground changes a little later
bool toolsActive(); bool flyingActive(); bool hasPlayer(); bool traderSells(); bool friendsTrade();
struct Hit { bool on = false, players = false; const void* by = nullptr; }; Hit hit();              // whether someone is being hit right now, and by whom, if anyone. players: by the player
int isPlayers(const void* health, sm::Spot* where = nullptr, std::string* own = nullptr, const void** body = nullptr);  // body: where the game keeps whoever it is. own: which of the player's own characters it is. where: gets the place of whoever it is. 1: that health is the player's, 0: someone else's, -1: not known. g_lock not held
int slot(bool* saved);                                               // which of the game's saved games is being played: 0 to 3, -1: none, -2: not known in this game version, -3: something else for a moment. saved: which of the four there are
bool inLava();                                                      // the damage that is dealt right now comes from lava
void eat(const std::string& type);                                  // some food the player has
std::vector<std::pair<std::string, std::string>> lacking();          // what the first world needs and the player doesn't have: what it is, and what it is called
void find(const std::vector<std::string>& ids);                     // gives the player some of those
bool eats(); bool mends();                                          // food works, and the player doesn't heal on their own
void hold(int stand);                                               // takes an item out of the backpack, or puts it away
}
namespace input {
void hook();
void early(HMODULE self);                                           // as soon as the mod is loaded
}
