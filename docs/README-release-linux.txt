SWAT: GLOBAL STRIKE TEAM (XBOX) - RECOMPILED, LINUX BUILD
An unofficial native Linux port of the original Xbox version of the game.

This download contains NO game code and NO game data. You need your own copy of the game: a disc
image (.iso) of "SWAT: Global Strike Team (USA)" for the original Xbox, made from your own disc.
Not affiliated with or endorsed by the game's owners or Microsoft.


HOW TO START

1. Extract the whole archive into a folder you can write to:  tar -xf SWATGST-*-Linux-x64.tar.xz
2. Copy your disc image (.iso) into the "assets" folder.
3. Start SWATGST (from a terminal: ./SWATGST).

The FIRST start translates the game's code from your disc image for your PC. A progress window
shows while it works; it takes a few minutes and happens only once.

To use a disc image where it is, without copying it:  ./SWATGST --game "/path/SWAT.iso"


REQUIREMENTS

A 64-bit x86 Linux with glibc 2.35 or newer (Ubuntu 22.04, Debian 12, Fedora 36, SteamOS 3 and
later). A graphics card and driver with Vulkan 1.3. X11 or Wayland. About 5 GB of free space with
your disc image.

If the archive has no "compiler/llvm" folder, the first start needs Clang and LLD from your system:
  Ubuntu / Debian:  sudo apt install clang lld
  Fedora:           sudo dnf install clang lld
  Arch:             sudo pacman -S clang lld


CONTROLS

A controller works as on the console. Keyboard and mouse are player 1's controller too:

  W A S D ......... move              Mouse ........... look
  Left button ..... fire              Right button .... zoom
  R or E .......... reload, operate   F, middle button  melee
  Q or X .......... comply            Space ........... next weapon
  C, left Ctrl .... crouch            G ............... grenade
  V ............... equipment         T ............... left trigger
  1 2 3 4, arrows . squad orders      Esc / Tab ....... pause / status

  In menus: arrows or W A S D, Enter selects, Esc goes back.


SETTINGS

RECOMP in the game's Options has the port's settings: display mode, resolution, widescreen,
antialiasing, sound, mouse, 60 fps, skipping the intro videos. F10 opens the same settings at any
time. CHEATS, the row below RECOMP, switches the game's cheats on and off; all are off by default.
QUIT TO DESKTOP is the last row of the main menu and of the pause menu. This build always
draws with Vulkan.


WHERE THINGS ARE

  hdd/ .................. your save games, the same files as the Windows build's
  settings.toml ......... your settings
  logs/ ................. the log of the last run
  SWATGST.so,
  SWATGST_Videos.so ..... the game's code, translated on your PC at the first start

Keep SWATGST, SWATGST_Videos, libdxcompiler.so and the compiler and assets folders together.


KNOWN ISSUES

The Linux build is new. It has been run with a software Vulkan driver only, under X11 and briefly
under Wayland. A real graphics card, a real controller, HDR and heard sound are untested.


CREDITS AND LICENCES

This program is under the MIT licence (LICENSE). That does not cover the game.

Built on Xbox XBE Recomp by TGP482: https://github.com/TGP482/XboxXBE-Recomp (compiler/LICENSE).
The libraries built into the program are listed in compiler/THIRD_PARTY.txt. When the compiler
folder holds Clang and LLD, they are from the LLVM project (compiler/llvm/LLVM-LICENSE.txt).
libdxcompiler.so is Microsoft's DirectX Shader Compiler. The game belongs to its owners.
