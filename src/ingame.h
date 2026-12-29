// What the in-game parts share. mod.cpp owns the rules and the overlay, scene.cpp the drawing hooks, input.cpp the controls,
// terrain.cpp the counting of bricks.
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
void loadKnown();                                                   // before the game creates its first texture
void hookDevice(ID3D11Device* device, ID3D11DeviceContext** context);  // context: what the game is about to get
void beforeOverlay(ID3D11Device* device, ID3D11DeviceContext* context);  // once per frame, g_lock held
void playerAt(const float* position);                                // where the player stands, or null when that isn't known
bool wearing(int piece);                                             // armor for that part of the body is being drawn on the player
ID3D11ShaderResourceView* iconOf(ID3D11Device* device, const sm::ItemDef& d, int material);  // its picture, made of that. g_lock held
tex::Bytes skinFile(const sm::ItemDef& d, int material, int number);  // the picture on its model, for the game to read. Any thread
tex::Bytes pictureFile(const sm::ItemDef& d, int material);           // the same, as a file for the game. Any thread
int activeTool();                                                   // a sm::Slot, or -1
void teach(int slot);                                               // slot -1: playing without a tool
int teachProgress(int slot);                                        // how many pictures are known for it
int knownPictures(); int seenPictures(); bool armorSeen();
}
namespace terrain {
void install();                                                     // once, before a world is loaded
bool active();
}
namespace native {
void install(bool backpack);                                        // once, before a world is loaded. Without the backpack, the game is only kept from tripping over the added items
bool active();                                                      // the game's own backpack and chests are connected
void hold(int stand);                                               // takes an item out of the backpack, or puts it away
}
namespace input {
void hook();
void early(HMODULE self);                                           // as soon as the mod is loaded
void frame(HWND window);                                            // charges for tools that are held down
bool windowMessage(UINT m, WPARAM w);                               // true: keep it from the game
extern std::atomic<bool> active;                                    // a tool action has been seen
}
