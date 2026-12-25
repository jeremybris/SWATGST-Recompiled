// Hooks for default.xbe, which plays the videos and starts swat.xbe.
#include "xdk/hle.h"

// ---- Startup -------------------------------------------------------------------------------------------------------
// The XAPI's look at the DVD drive: it asks for the pressed disc's signed control data, which no PC drive or disc image
// has. The game runs from the player's own disc image, so the answer is STATUS_SUCCESS. A failure here would leave for
// the dashboard before the save drive U: is mounted.
X86_FUNC(sub_000184C2) {
    (void)base;
    kernel::Return(ctx, 0, 0);
}

// ---- Intro videos --------------------------------------------------------------------------------------------------
// Which video to play. The game asks for one by name when it starts this program. Without a name [ABDE0] stays 0 and the
// startup row plays: copyright, sierra, argonaut, attract. With skip_intro on, that row is left out and the game starts
// at once, with the launch data the program itself passes at the row's end (at 16811). A video asked for by name plays.
extern bool g_swat_skip_intro;  // src/common/game_info.cpp
X86_EXTERN_FUNC(__imp__sub_00016430);
X86_EXTERN_FUNC(sub_00016834);  // XLaunchNewImageA(path, launch data)
X86_FUNC(sub_00016430) {
    __imp__sub_00016430(ctx, base);
    if (!g_swat_skip_intro || kernel::g_base[0xABDE0]) return;
    LOGI("videos: intro skipped, on to the game");
    const X86Context saved = ctx;
    ctx.esp -= 12;
    kernel::W32(ctx.esp + 4, 0xA6590);  // d:\\swat.xbe
    kernel::W32(ctx.esp + 8, 0xABDE8);
    sub_00016834(ctx, base);
    ctx = saved;  // only a failed launch comes back: play the videos then
}
