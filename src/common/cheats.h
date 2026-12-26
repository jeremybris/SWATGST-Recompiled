#pragma once
// The game's own cheats as settings, all off by default (settings.toml: cheat_*). The game has a button code for each; here
// they are switches on the CHEATS page and in the F10 panel, and a code entered in the game turns its switch on.
// What each does is in src/game/cheats.cpp
namespace cheats {

inline bool invincible = false;
inline bool infinite_ammo = false;
inline bool automatic_fire = false;
inline bool all_missions = false;
inline bool action_movies = false;
inline bool upgrade_points = false;

inline void AllOff() { invincible = infinite_ammo = automatic_fire = all_missions = action_movies = upgrade_points = false; }

void Frame();  // once a frame, src/game/cheats.cpp

}  // namespace cheats
