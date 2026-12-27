# SWAT: Global Strike Team - XBE Recomp

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

An unofficial native PC port of the original Xbox version of SWAT: Global Strike Team (USA), made by static recompilation with the [Xbox XBE Recomp](https://github.com/TGP482/XboxXBE-Recomp) tool.

> [!NOTE]
> This project does not include any game assets. You must provide the files from your own legally acquired copy of the game.

## Playing

- Put your disc image (`.iso`), or the extracted files with `default.xbe` and `swat.xbe`, in the `assets` folder beside the exe.
- Run `SWATGST.exe`. The disc holds two programs, and each starts the other when the game asks for it: `SWATGST_Videos.exe` plays the videos.
- The legal screen, logos and intro video are skipped, also the intro that the title screen starts after 30 seconds without input. To have them back, turn off **SKIP INTRO VIDEOS** in the settings (`skip_intro` in `settings.toml`) and start `SWATGST_Videos.exe`, as the console does. Videos the game asks for by name still play.
- **RECOMP** in the game's Options, in the main menu and in the pause menu, has the port's settings: monitor, display mode, resolution, widescreen, renderer (Direct3D 12, Direct3D 11, Vulkan), antialiasing, filtering, sound, mouse, frame rate, skipping the intro videos. The first row, PAGE, goes through its four pages. Changes apply at once and are saved; Y puts back what was set when the page opened.
- **CHEATS**, the row below it in both menus, switches the game's cheats on and off. All are off by default, take effect at once and are saved (`cheat_...` in `settings.toml`):
  - **INVINCIBILITY**: you take no damage. Your team still does.
  - **INFINITE AMMO**: the magazine is always full.
  - **AUTOMATIC FIRE**: the tranquilizer gun, the shotgun and the sniper rifle fire while the trigger is held, with larger magazines.
  - **UNLOCK ALL MISSIONS**: every mission can be picked in SELECT MISSION.
  - **UNLOCK ACTION MOVIES**: the three action movies in EXTRAS.
  - **EXTRA UPGRADE POINTS**: always at least 10 points for weapon upgrades, and what you buy costs none of the points you earned.
- The original button codes still work; entering one turns its switch on.
- F10 opens the same settings, cheats included, in a panel, at any time.
- **QUIT TO DESKTOP** is the last row of GAME SELECT and of the pause menu. It asks first. Progress since the last save is lost, as with the window's close button.

The game starts borderless, filling the screen. The mouse cursor is hidden over it in borderless and fullscreen, except while the F10 panel is open, where it shows as the mouse moves. In a window it shows in menus and is hidden in play.

**WIDESCREEN** picks the game's own 16:9 mode: a wider view of the scene, with the HUD stretched as on the console. AUTOMATIC uses it when the window or screen is wide, OFF keeps 4:3 with black bars at the sides. It can be changed in the middle of a mission.

Saves, logs and settings are written beside the exe (`hdd`, `logs`, `settings.toml`).

### With RecompLauncher

The release archives carry a `recomplauncher.json`, so [RecompLauncher](https://recomplauncher.com) can ask for your disc image, translate the game's code and show the settings. It was checked against the launcher's schema, not in the launcher itself.

### Requirements

- Windows 10 64-bit, or 64-bit x86 Linux with glibc 2.35 or newer (Ubuntu 22.04, Debian 12, Fedora 36, SteamOS 3)
- A graphics card with support for Direct3D 12, Direct3D 11 or Vulkan 1.3 (Vulkan 1.3 on Linux)

### Linux

The Linux build is the same game from the same sources: `SWATGST` and `SWATGST_Videos`, with the disc image in `assets`, or anywhere with `./SWATGST --game "/path/SWAT.iso"`. The first start translates the game's code on your PC, which takes a few minutes and needs Clang and LLD (`sudo apt install clang lld`), unless the release has them in `compiler/llvm`. It needs glibc 2.35 or newer and a graphics driver with Vulkan 1.3, the only renderer there. Saves are the same files as on Windows: copy `hdd` across to carry on.

### Keyboard and mouse

| In play | | In menus | |
|---|---|---|---|
| W A S D | Move | Arrows, W A S D | Move |
| Mouse | Look | Enter, Space | Select (A) |
| Left button | Fire | Esc, Backspace | Back (B) |
| Right button | Zoom | Q / R | X / Y |
| R or E | Reload, operate | P | START |
| F, middle button | Melee | | |
| Q or X | Order a suspect to comply | | |
| Space | Next weapon | | |
| C, left Ctrl | Crouch | | |
| G | Grenade | | |
| V | Equipment (night vision) | | |
| T | Left trigger (grenade, push to talk) | | |
| 1 2 3 4, arrows | Squad orders | | |
| Esc / Tab | Pause / status | | |

The keyboard is player 1's controller. Cooperative and Deathmatch open in the menu once a second controller is there.

### Frame rate

The original runs at 30 fps, and so does the port until **FRAME RATE** in the settings (`fps_cap` in `settings.toml`) says otherwise: 30, 60, 120, 144, the monitor's rate or no limit. Menus and loading screens stay at 30, because the game counts their frames. Above 30, what counts frames in play (the enemies' decisions, when a teammate gives up a walk, night vision's fade, spinning debris and the like) still goes 30 times a second, and so does the whole game for the first second of a level, in which it puts its characters in place.

Above 30 the port also does without the game's test for hidden objects, for which it would wait for the GPU in every frame. They are drawn and end up behind what hides them.

At any rate, how well enemies see and hit you no longer depends on the shadows cast on you, only on the light: the port does not copy the shadow maps back to the game, which took that for complete darkness and made enemies miss on purpose.

## Status (27 December 2026)

Checked with scripted input, by pictures of the game's own frames, on Direct3D 12 unless noted:

- Logos, intro videos and the way from them into the game, and skipping them.
- Menus, a new profile, loading a saved one, mission select, difficulty, equipment, briefing, first mission.
- All 29 campaign levels start and draw, with walking and shooting for a few seconds each.
- Cooperative and Deathmatch with two controllers, one map each. Deathmatch on all three renderers.
- The Recomp page in the main menu and in the pause menu, alone, in Cooperative (opened by player 2) and in Deathmatch: resolution, windowed and borderless, widescreen, renderer, MSAA, mouse sensitivity, putting the settings back, and playing on afterwards.
- The Cheats page in the main menu, in the pause menu and in Deathmatch. Each cheat on and off: health, magazines and shot times read from the running game, and pictures of SELECT MISSION, EXTRAS with one action movie played, and a weapon upgrade bought. The button codes.
- QUIT TO DESKTOP from GAME SELECT and from the pause menus of a mission (with and without a restart point), of Cooperative and of Deathmatch.
- Leaving a mission, a Cooperative mission and a Deathmatch for the menus and starting another, on all three renderers between them. RESTART MISSION.
- Night vision, crouch, grenades, reload, changing weapons, mouse look.
- A steady 30 fps in play. Set to 144, at 1920x1200 with HDR on a laptop with Intel Arc B390 graphics, the first mission ran at 144 and another at 122 to 144. All 29 levels start and play at that setting. Walking, turning, firing and reloading took the same time at 30, 60 and 144, and enemies hit the player about as often at 30 and 144 (6.9 and 7.3 times a fight in twelve fights each in one level, 2.2 and 2.8 in six each in another). Scripted scenes and physics were not compared. Sound plays in the menus and in play, by Windows' volume meter: nobody has listened to it.
- The first play with an empty shader cache: four missions, for 45 seconds each on routes made at random, without a frame held back for a shader on Direct3D 12, and the first mission likewise on Vulkan, Direct3D 11 and with 4x MSAA. Version 0.1.2 held back 9 to 23 times in the same runs. The start of a Cooperative mission still did once, for 60 ms.

On Linux, with a software Vulkan driver on a hidden X display (slow there, so nothing is known of its speed):

- The first start, from a packed release too, on Ubuntu 22.04 with the release's own Clang.
- Menus, a new profile and loading it, the first mission and leaving it, Cooperative and Deathmatch with two scripted controllers and leaving them.
- All 29 campaign levels start and draw, with a few steps walked in each (16-03 is a closing scene, skipped to its end).
- The logos and videos, skipping them, and the way from them into the game. QUIT TO DESKTOP from GAME SELECT.
- The Cheats page in the main menu and in the pause menu, with infinite ammo on and off. The other cheats were tried on Windows only.
- The F10 panel, the Recomp page, keyboard and mouse look, a controller plugged in while the game runs (a virtual one).
- Borderless filling the screen under a window manager on X11, and on Wayland as far as a level's PRESS START screen.

Not checked on Linux: a real graphics card, a real controller, HDR, sound by ear (the game's output is not silent), several monitors.

Not checked: playing a mission to its end or going from one to the next, long sessions, three or four players, the other Deathmatch maps, a real controller, keys pressed on a real keyboard, voice commands, system link.

Known:

- After EXIT MISSION from a level started with `SWAT_LEVEL`, the title screen shows only its text, no picture. Missions started from the menus return to SELECT MISSION as they should.
- The game frees a mission's textures and buffers while they are still set on the graphics device. The render thread counts such a resource as not set (`Header` in `sdk/runtime/gpu/render_thread.cpp`); reading it crashed the way back to the menus.
- The Xbox disc drive check in both programs is answered with success, because a PC has no Xbox drive (`src/game/hooks.cpp`, `src/videos/hooks.cpp`).
- Split screen can show a thin bright line at the right edge of a view.
- Script threads run on Windows fibers, and on Linux on `ucontext` stacks of their own (`src/game/host_fiber.cpp`).
- The Recomp page and the change of widescreen while the game runs are in `src/game/recomp_menu.cpp`, drawn with the game's own menu functions.
- The cheats are in `src/game/cheats.cpp`. The game's own codes set bytes that only a restart clears, so there each cheat also puts back what it changed when it is switched off.
- The pause menus' QUIT TO DESKTOP is the row the game kept for a debug page and never showed (`src/game/recomp_menu.cpp`, hooks at the end of `config/game.toml`).
- Shaders are made on the player's PC. So that they need not be made in the middle of play, `src/game/shader_list.inc` lists the 519 kinds of draw seen in all missions and in the menus, as settings and hashes without any of the game's shaders, and they are built in the background while the game starts (`sdk/runtime/gpu/shader_list.h`). A kind of draw that is not in the list can still cost a short stop the first time.

## Building

The folder `assets` and everything made from the game are kept out of this repository.

Install Visual Studio 2022 with **Desktop development with C++**, **C++ Clang tools for Windows** and **C++ CMake tools for Windows**. Put `default.xbe` and `swat.xbe` in `assets`, then run `tools\build.bat`. The exes are written to `out\build\release`. `release.bat v0.1.0` packs them (needs [7-Zip](https://www.7-zip.org)), with no game code in the zip.

### Linux

Install clang, lld, cmake (3.25 or newer), ninja, git and the development packages SDL builds against (on Ubuntu: `libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev libxss-dev libxtst-dev libxkbcommon-dev libwayland-dev wayland-protocols libdecor-0-dev libegl-dev libdbus-1-dev libudev-dev libasound2-dev libpulse-dev libpipewire-0.3-dev`). Put `default.xbe` and `swat.xbe` in `assets`, then run `tools/build.sh`. The executables are written to `out/build/linux-release`, or to `$SWAT_BUILD_DIR`.

`tools/package-linux.sh <version> [--llvm <dir>]` packs a release; see the notes at its top. Do not build one checkout on both systems: both write to `generated`.

## Testing tools

- `tools/test.sh <name> <seconds,...> [level] [input script]` builds, runs a separate copy in `out/sweep/<SLOT>` and saves frames to `analysis/`. See the notes at its top.
- `tools/linux-test.sh <name> <seconds,...> [input script]` runs the Linux build on a hidden X display and pictures its window. See the notes at its top.
- `tools/levels.sh <seconds> <level>...` starts several levels side by side.
- `tools/measure.sh` and `tools/frametimes.py` give frame times and sound level. Do not picture frames while measuring: a frame capture stalls the game.
- `tools/stutters.py <log>...` lists the stops and late frames of runs made with `XBE_PERF=1`. Delete the copy's `shadercache` first to see what a new player sees.
- `tools/shader_list.sh` records kinds of draw for the shader list. See the notes at its top.
- `tools/player.py <slot> <level> <script> <seconds> [setting=value,...]` plays a copy with a script and prints the player's health and weapons as they change.
- `tools/cursor.ps1` starts a copy and reports the window, the focus and whether the mouse cursor shows. See the notes at its top.
- Input scripts: lines of `<from> <to> <NAME>`, see `src/common/pad_input.cpp`. `2:` before a name is the second controller.
- `SWAT_LEVEL=2-01` in the environment starts in that level, `SWAT_ANY_LEVEL=1` lists every level in mission select, `SWAT_TRACE_LOOK=1` logs the player's place and the mouse.

## Credits

- [Xbox XBE Recomp](https://github.com/TGP482/XboxXBE-Recomp), the recompiler and runtime in `sdk/`, with changes for this game marked `local change (SWAT port)`.

## Licence

MIT, see [LICENSE](LICENSE). The SDK in `sdk/` has its own MIT licence, [sdk/LICENSE](sdk/LICENSE), and the libraries it uses are listed in [sdk/THIRD_PARTY.txt](sdk/THIRD_PARTY.txt). None of this covers the game, which belongs to its owners.
