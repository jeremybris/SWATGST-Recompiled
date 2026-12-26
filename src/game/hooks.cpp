// Hooks for swat.xbe, the game. A strong definition replaces the recompiled function at that address.
#include <cstdio>
#include <cstdlib>

#include "common/cheats.h"
#include "common/mouse.h"
#include "core/log.h"
#include "xdk/d3d8.h"
#include "xdk/hle.h"

// The library's flush of its dirty state into the push buffer. The game calls it before primitives whose commands it
// writes itself; the host reads the state from the library's arrays when it draws, so there is nothing to push.
X86_FUNC(sub_0025D020) {
    (void)base;
    kernel::Return(ctx, 0, 0);
}

// after each end command the game pushes itself, see config/game.toml
void SwatDrawPushed(X86Context&, uint8_t*) { d3d::RunPushed(); }

// 0xF7396, see config/game.toml: past the look at the GPU's registers, with the two registers the code pops on its way
bool SwatSkipKick(X86Context& ctx, uint8_t*) {
    ctx.esi = kernel::R32(ctx.esp);
    ctx.ebx = kernel::R32(ctx.esp + 4);
    ctx.esp += 8;
    return true;
}

// XMemFree (address, attributes). The game's inlined copies of D3DDevice_DeleteVertexShader and DeletePixelShader, as in
// 0x1004E0 when a level goes, give it shader objects the host made
X86_EXTERN_FUNC(__imp__sub_001ADF2F);
X86_FUNC(sub_001ADF2F) {
    if (uint32_t p = kernel::R32(ctx.esp + 4); p && d3d::FreeShader(p)) return kernel::Return(ctx, 0, 2);
    __imp__sub_001ADF2F(ctx, base);
}

// ---- Mouse look ----------------------------------------------------------------------------------------------------
// 0x641C5 in 0x635C0, the look of one frame (edi = player). The rates are per second, so the mouse's angle goes in over
// the frame's time; the sticks' dead zone, ramp and smoothing are behind it. The game's zoom slows the mouse as the stick.
constexpr uint32_t kGame = 0x2E7860, kFrameTime = 0x2354;
constexpr uint32_t kPlayerIndex = 0x544, kPlayerZoomed = 0x4EC, kPlayerZoom = 0x4F0, kZoomScale = 0x2ABD7C;
constexpr float kRadiansPerCount = 0.04f * 0.017453292f;

void SwatMouseLook(X86Context& ctx, uint8_t*) {
    using kernel::G;
    using kernel::R32;
    const uint32_t player = ctx.edi;
    if (R32(player + kPlayerIndex)) return;  // the first player has it
    mouse::Looked();
    float dx, dy;
    mouse::Take(dx, dy);
    static const bool trace = std::getenv("SWAT_TRACE_LOOK") != nullptr;
    static uint32_t n = 0;
    float& tilt = G<float>(ctx.esp + 0xC);
    const float dt = G<float>(R32(kGame) + kFrameTime);
    if (trace && (n++ % 15 == 0 || dx != 0 || dy != 0))
        LOGR("look: turn %.4f tilt %.4f dt %.4f mouse %.1f %.1f at %.3f %.3f %.3f heading %.4f", ctx.xmm[0].f[0], tilt, dt, dx, dy,
             G<float>(player + 0x60), G<float>(player + 0x64), G<float>(player + 0x68), G<float>(player + 0xD4));
    if ((dx == 0 && dy == 0) || dt <= 0) return;
    float k = kRadiansPerCount * float(mouse::sensitivity) / 100.0f / dt;
    if (R32(player + kPlayerZoomed)) k *= G<float>(player + kPlayerZoom) * G<float>(kZoomScale);
    ctx.xmm[0].f[0] += dx * k;
    tilt += mouse::invert_y ? -dy * k : dy * k;  // positive is down
}

// ---- Frame rate ----------------------------------------------------------------------------------------------------
// 0x10200E in 0x102000, the renderer's present (esi = the renderer): it waits until [esi+18] vertical blanks have passed,
// two, so 30 frames a second. The game steps by the measured time, so one blank gives 60 (settings.toml: frame_rate_60).
extern bool g_swat_60fps;

void SwatFrameWait(X86Context& ctx, uint8_t*) {
    constexpr uint32_t kBlanks = 0x18;
    cheats::Frame();
    static uint32_t games = 0;  // the game's own count while ours stands in for it; it sets one now and then
    const uint32_t now = kernel::R32(ctx.esi + kBlanks);
    if (g_swat_60fps && now > 1) games = now, kernel::W32(ctx.esi + kBlanks, 1);
    if (!g_swat_60fps && games) {
        if (now == 1) kernel::W32(ctx.esi + kBlanks, games);
        games = 0;
    }
}

// ---- Testing -------------------------------------------------------------------------------------------------------
// 0xB1B90 looks for D:\\UseAnyLevel.txt, which opens the game's own level list after the menus. SWAT_ANY_LEVEL=1 stands in
// for the file, the disc image is not touched. SWAT_LEVEL=<name>, such as 7-02, starts in that level without menus or list.
static const char* TestLevel() {
    static const char* const level = [] {
        const char* v = std::getenv("SWAT_LEVEL");
        return v && *v ? v : nullptr;
    }();
    return level;
}

X86_EXTERN_FUNC(__imp__sub_000B1B90);
X86_FUNC(sub_000B1B90) {
    static const bool any = [] {
        const char* v = std::getenv("SWAT_ANY_LEVEL");
        return v && *v == '1';
    }();
    if (any || TestLevel()) return kernel::Return(ctx, 1, 0);
    __imp__sub_000B1B90(ctx, base);
}

// the front end, eax = its object
X86_EXTERN_FUNC(__imp__sub_000C5F10);
X86_FUNC(sub_000C5F10) {
    if (TestLevel()) return kernel::Return(ctx, 0, 0);
    __imp__sub_000C5F10(ctx, base);
}

// the level list (name out, its size, 0)
X86_EXTERN_FUNC(__imp__sub_000AD4F0);
X86_FUNC(sub_000AD4F0) {
    if (const char* level = TestLevel()) {
        std::snprintf(static_cast<char*>(kernel::HostPtr(kernel::R32(ctx.esp + 4))), kernel::R32(ctx.esp + 8), "%s", level);
        return kernel::Return(ctx, 0, 3);
    }
    __imp__sub_000AD4F0(ctx, base);
}

// ---- Sound ---------------------------------------------------------------------------------------------------------
// IDirectSound_AddRef (device): the host's device object lives as long as the game does
X86_FUNC(sub_002375AA) {
    (void)base;
    kernel::Return(ctx, 2, 1);
}

// ---- Startup -------------------------------------------------------------------------------------------------------
// The XAPI's look at the DVD drive: it asks for the pressed disc's signed control data, which no PC drive or disc image
// has. The game runs from the player's own disc image, so the answer is STATUS_SUCCESS. A failure here would leave for
// the dashboard before the save drive U: is mounted.
X86_FUNC(sub_001B0E7C) {
    (void)base;
    kernel::Return(ctx, 0, 0);
}

// ---- Intro video ---------------------------------------------------------------------------------------------------
// The title screen's update (object in ecx) counts frames without input at +D8 and leaves for the intro video at 900,
// 30 seconds. With skip_intro on, the count stays at 0.
extern bool g_swat_skip_intro;  // src/common/game_info.cpp
X86_EXTERN_FUNC(__imp__sub_000DD7F0);
X86_FUNC(sub_000DD7F0) {
    if (g_swat_skip_intro) kernel::W32(ctx.ecx + 0xD8, 0);
    __imp__sub_000DD7F0(ctx, base);
}
