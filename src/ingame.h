// What the in-game parts share. mod.cpp owns the rules and the overlay, scene.cpp the drawing hooks, input.cpp the controls.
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

namespace scene {
extern std::atomic<double> lastEnemyHit;                           // so that fighting doesn't count as digging
void loadKnown();                                                   // before the game creates its first texture
void hookDevice(ID3D11Device* device, ID3D11DeviceContext* context);
void beforeOverlay(ID3D11Device* device, ID3D11DeviceContext* context, ID3D11Texture2D* back, HWND window);  // once per frame, g_lock held
int activeTool();                                                   // a sm::Slot, or -1
int aimedAt();                                                      // the material under the pointer, or -1
int ground();                                                       // the material around the character's feet, or -1
int chosen();                                                       // the material picked in the game's menu, or -1 if that isn't visible
void used(int tool, int charged, int bricks);                       // a tool put something down: check what it was in a moment
void struck();                                                      // the player hit something without a tool
int usual(int tool);                                                // the material the tool used last, or -1
const float* aimedColor();                                          // for corrections, or null
extern sm::Eye eye;
void teach(int slot);                                               // slot -1: playing without a tool
int teachProgress(int slot);                                        // how many pictures are known for it
int knownPictures(); int seenPictures(); bool armorSeen();
}
namespace input {
void hook();
void frame(HWND window);                                            // charges for tools that are held down
bool windowMessage(UINT m, WPARAM w);                               // true: keep it from the game
extern std::atomic<bool> active;                                    // a tool action has been seen
}
