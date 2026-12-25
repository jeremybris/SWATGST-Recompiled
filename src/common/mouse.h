#pragma once
#include <cstdint>

// The mouse and what the keyboard means just now. Windows' raw input, SDL's relative mouse on Linux.
namespace mouse {

extern uint32_t sensitivity;  // settings.toml: mouse_sensitivity in percent, 100 = 0.04 degrees a count
extern bool invert_y;         // settings.toml: mouse_invert_y

void Start(void* hwnd);                    // window thread, the game window is up
bool Message(uint32_t msg, intptr_t lp, intptr_t* result);  // window thread; true: taken
void Looked();                             // game thread, the player's look has run this frame: the game is in play
bool InPlay();                             // it ran within the last moments, so not a menu, a movie or a load
void Take(float& dx, float& dy);           // game thread: counts since the last call, right and down positive
void Add(float dx, float dy);              // counts from elsewhere (the input script)

}  // namespace mouse
