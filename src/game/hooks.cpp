// Hooks for swat.xbe, the game. A strong definition replaces the recompiled function at that address.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

#include "app/app.h"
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

// 0xF7530, see config/game.toml: what the pass pushed is run, the wait for the GPU behind it is left out
bool SwatPassEnd(X86Context&, uint8_t*) { return d3d::RunPushed(), true; }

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
    if (trace) {  // the player's health, and both weapons' rounds
        static uint32_t before[3];
        const uint32_t now[3] = {R32(player + 0x130), R32(player + 0x914), R32(player + 0x960)};
        if (std::memcmp(before, now, sizeof(now))) LOGR("player: health %.0f rounds %u %u", G<float>(player + 0x130), now[1], now[2]);
        std::memcpy(before, now, sizeof(now));
    }
    if ((dx == 0 && dy == 0) || dt <= 0) return;
    float k = kRadiansPerCount * float(mouse::sensitivity) / 100.0f / dt;
    if (R32(player + kPlayerZoomed)) k *= G<float>(player + kPlayerZoom) * G<float>(kZoomScale);
    ctx.xmm[0].f[0] += dx * k;
    tilt += mouse::invert_y ? -dy * k : dy * k;  // positive is down
}

// ---- Frame rate ----------------------------------------------------------------------------------------------------
// 0x10200E in 0x102000, the renderer's present (esi = the renderer): it waits until [esi+18] vertical blanks have passed,
// two, so 30 frames a second. The game steps by the measured time, so with FRAME RATE (settings.toml: fps_cap) above 30 the
// wait is left out and app::Pace holds the rate. What the game counts in frames is held to its speed at 30 by the hooks
// below. The main menu and the loading screens count frames in many places and keep the wait.
namespace {

constexpr uint32_t kSinceLast = 0x2AB810;  // 1/30, the least time an enemy's update takes to have passed since its last

int g_outside = 0;        // in one of the functions of the main loop below, not in play
bool g_unlocked = false;
bool g_tick = true;       // in this frame a count of frames goes on; 30 times a second
bool g_decided = false;   // this frame's deciding (0x22620 below) is done
uint32_t g_ticks = 0;
float g_part = 0;         // of the next tick
float g_since = 0;        // the time since the last tick,
float g_tick_time = 0;    // and from the one before it to the last

float FrameTime() {
    const uint32_t game = kernel::R32(kGame);
    return game ? kernel::G<float>(game + kFrameTime) : 0.0f;
}

// this frame's share of a frame at 30
float Step() { return g_unlocked ? std::clamp(FrameTime() * 30.0f, 0.0f, 1.0f) : 1.0f; }

}  // namespace

// The main loop, 0xB2370, calls these to leave play: for the menus and the level picked there, for the next level, and for
// the start of a level. Each shows frames of its own until it is done.
#define SWAT_OUTSIDE_PLAY(name)          \
    X86_EXTERN_FUNC(__imp__sub_##name);  \
    X86_FUNC(sub_##name) {               \
        g_outside++;                     \
        __imp__sub_##name(ctx, base);    \
        g_outside--;                     \
    }
SWAT_OUTSIDE_PLAY(000B1BC0)
SWAT_OUTSIDE_PLAY(000B1DD0)
SWAT_OUTSIDE_PLAY(000B1F20)
#undef SWAT_OUTSIDE_PLAY

// The pixels the GPU counted of an object when the scene's depth was drawn, by which the game leaves out the hidden ones.
// It waits for the count, longer than drawing them takes: above 30 every object counts as seen. (The game's own switch for
// a GPU without such counts, 0x2D99F4, also leaves out the lit surfaces.)
X86_EXTERN_FUNC(__imp__sub_001017D0);
X86_FUNC(sub_001017D0) {
    if (g_unlocked) return kernel::Return(ctx, 1, 1);
    __imp__sub_001017D0(ctx, base);
}

bool SwatFrameWait(X86Context&, uint8_t*) {
    cheats::Frame();
    const uint32_t cap = app::Get().fps_cap;
    // A level puts its characters in place over its first frames, against the clocks of those already there: one second as
    // it was, then the limit goes
    static uint32_t level = 0, played = 0;
    if (g_outside || level != kernel::R32(kGame)) played = 0;
    level = kernel::R32(kGame);
    if (played < 30) played++;
    const bool unlocked = (cap == 0 || cap == app::kFpsCapRefresh || cap > app::kFpsCapOriginal) && !g_outside && played == 30;
    if (unlocked != g_unlocked) {
        static const float original = kernel::G<float>(kSinceLast);
        kernel::G<float>(kSinceLast) = unlocked ? 0.001f : original;
        g_unlocked = unlocked;
        g_part = 0;
    }
    if (unlocked) {
        g_part = std::min(g_part + Step(), 1.999f);
        g_tick = g_part >= 1.0f;
        if (g_tick) g_part -= 1.0f;
    } else {
        g_tick = true;
    }
    g_ticks += g_tick;
    g_since += FrameTime();
    if (g_tick) g_tick_time = std::exchange(g_since, 0.0f);
    g_decided = false;
    return unlocked;
}

// What the bodies noted for the deciding below in frames it has not seen: each clears its own at every frame's start.
struct Notes {
    uint32_t id = 0;
    uint32_t bits[4] = {};
};
std::array<Notes, 1024> g_notes;  // by the object's number

// 0x40460 and 0x438B8, a body (ecx) about to clear them
void SwatKeepNotes(X86Context& ctx, uint8_t*) {
    using kernel::R32;
    if (!g_unlocked || g_decided) return;
    const uint32_t id = R32(ctx.ecx + 8);
    Notes& notes = g_notes[id % g_notes.size()];
    if (notes.id != id) notes = {id};
    for (uint32_t i = 0; i < 4; i++) notes.bits[i] |= R32(ctx.ecx + 0x250 + i * 4) & R32(0x2E2AF4 + i * 4);
}

// 0x22620, what every character of the level that isn't a player decides, once a frame and apart from what their bodies
// do. It takes a frame for a fixed time in many places (six frames without getting nearer: another way), so it stays at 30.
X86_EXTERN_FUNC(__imp__sub_00022620);
X86_FUNC(sub_00022620) {
    using kernel::R32;
    if (!g_tick) return kernel::Return(ctx, 1, 0);
    const uint32_t game = R32(kGame);
    for (uint32_t i = 0; i < g_notes.size(); i++) {
        Notes& notes = g_notes[i];
        if (!notes.id) continue;
        const uint32_t body = R32(game + i * 8 + 0x30);
        if (g_unlocked && body && R32(game + i * 8 + 0x2C) == notes.id)
            for (uint32_t k = 0; k < 4; k++) kernel::G<uint32_t>(body + 0x250 + k * 4) |= notes.bits[k];
        notes = {};
    }
    g_decided = true;
    __imp__sub_00022620(ctx, base);
}

// 0x10BE70 measures the light on the player, by which the enemies see and hit. It belongs to the deciding: each measure
// adds to a weight, each question takes from it, and an entry nobody asks for is dropped.
X86_EXTERN_FUNC(__imp__sub_0010BE70);
X86_FUNC(sub_0010BE70) {
    if (!g_tick) return kernel::Return(ctx, 0, 0);
    __imp__sub_0010BE70(ctx, base);
}

// The measure compares the player's points with their shadow map in the game's memory. A drawn depth image never gets there:
// it read as all dark, and the enemies missed on purpose. Measured as for a player without a shadow map.
bool SwatNoShadowMap(X86Context&, uint8_t*) { return true; }

// 0x165814: a body on the ground that moved less than one unit in a frame is put back, and a walk is slower than that
// above 30: the distance counts as it would at 30
void SwatMovedEnough(X86Context& ctx, uint8_t*) {
    if (const float step = Step(); step > 0) ctx.xmm[3].f[0] /= step * step;
}

// 0x211D60, a teammate's walk (esi = the teammate): five frames slower than a quarter of its best, and it is given up. From
// one short frame to the next the speed jumps, so the look at it is taken on the ticks, over the time since the last one.
bool SwatWalkUnseen(X86Context&, uint8_t*) { return !g_tick; }
void SwatWalkTime(X86Context& ctx, uint8_t*) {
    if (g_unlocked) kernel::G<float>(ctx.esp + 0x10) = std::min(g_tick_time, kernel::G<float>(ctx.esi + 0x984));
}

// 0x386B1 in 0x38620, an aim that sweeps (edi = the character, xmm0 = the time): the speed was added once a frame
bool SwatAimSweep(X86Context& ctx, uint8_t*) {
    if (!g_unlocked) return false;
    const float dt = ctx.xmm[0].f[0];
    for (uint32_t i = 0; i < 12; i += 4) {
        float& speed = kernel::G<float>(ctx.edi + 0x370 + i);
        speed += kernel::G<float>(ctx.edi + 0x37C + i) * dt;
        kernel::G<float>(ctx.edi + 0x31C + i) += speed * dt * 30.0f;
    }
    return true;
}

// counts of frames: true leaves the step out
bool SwatFrameCount(X86Context&, uint8_t*) { return !g_tick; }

// the frame's number (eax), by which 0x164270 picks the part of the body it looks for
void SwatFrameNumber(X86Context& ctx, uint8_t*) {
    if (g_unlocked) ctx.eax = g_ticks;
}

// 0x83D70, the picture through night vision and the like: fades of a fixed step each frame
bool SwatFadeUp(X86Context& ctx, uint8_t*) { return ctx.xmm[0].f[0] += 0.05f * Step(), true; }
bool SwatFadeDown(X86Context& ctx, uint8_t*) { return ctx.xmm[0].f[0] -= 0.05f * Step(), true; }
bool SwatGlowUp(X86Context& ctx, uint8_t*) { return ctx.xmm[2].f[0] += 0.02f * Step(), true; }
bool SwatGlowDown(X86Context& ctx, uint8_t*) { return ctx.xmm[1].f[0] -= 0.02f * Step(), true; }

// 0xB0410: a speed that grows or falls by a factor each frame
bool SwatFasterEachFrame(X86Context& ctx, uint8_t*) {
    return ctx.xmm[0].f[0] *= std::pow(kernel::G<float>(0x2ABDE0), Step()), true;
}
bool SwatSlowerEachFrame(X86Context& ctx, uint8_t*) {
    return ctx.xmm[0].f[0] *= std::pow(kernel::G<float>(0x2ABDDC), Step()), true;
}

// 0x9E776: the turn of a flying shard each frame, from its turn each second
bool SwatShardSpin(X86Context& ctx, uint8_t*) { return ctx.xmm[0].f[0] *= Step() / 30.0f, true; }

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
