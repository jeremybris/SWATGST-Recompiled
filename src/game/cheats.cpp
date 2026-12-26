// What the switches of common/cheats.h do in the game. Its button codes set bytes that nothing clears again but a restart
// of the mission, and some change more than they undo, so here every cheat ends when its switch goes off.
#include <algorithm>
#include <iterator>
#include <unordered_map>

#include "app/app.h"
#include "common/cheats.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace {

using kernel::CallGuest;
using kernel::R32;
using kernel::W32;

// the bytes behind the codes of the pause menu's Options (three from 0x2EB904, the first stays 0 here) and of the main
// menu (eight from 0x2EBB84, of which four are read)
constexpr uint32_t kInfiniteAmmo = 0x2EB905, kAutomaticFire = 0x2EB906, kAllMissions = 0x2EBB85;

void TurnOn(bool& cheat) {
    if (cheat) return;
    cheat = true;
    app::Save();
}

// ---- Automatic fire ------------------------------------------------------------------------------------------------
// With its byte set the game rewrites the time between two shots of the tranquiliser, the shotgun and the sniper rifle, in
// the weapon tables of the campaign and of deathmatch, and gives each such weapon a larger magazine
constexpr uint32_t kShotTimes[] = {0x2DCEE8, 0x2DCFD8, 0x2DD050, 0x2DD140, 0x2DD230, 0x2DD2A8};
constexpr uint32_t kAmmo = 4, kMagazine = 8, kMagazineKind = 0x38;  // in a weapon
uint32_t g_shot_times[std::size(kShotTimes)];
bool g_automatic = false;

// the weapons it has changed, with the kind of magazine each had
std::unordered_map<uint32_t, uint32_t> g_magazines;

void SetAutomatic(bool on) {
    if (on == g_automatic) return;
    g_automatic = on;
    for (size_t i = 0; i < std::size(kShotTimes); i++) {
        if (on) g_shot_times[i] = R32(kShotTimes[i]);
        else W32(kShotTimes[i], g_shot_times[i]);
    }
}

}  // namespace

void cheats::Frame() {
    SetAutomatic(automatic_fire);
    kernel::g_base[kAutomaticFire] = automatic_fire;
    kernel::g_base[kInfiniteAmmo] = infinite_ammo;  // every weapon's magazine is full in every frame
    kernel::g_base[kAllMissions] = all_missions;
}

// 0x6C4A2 in 0x6C300, a weapon's update (eax = the weapon), before the game looks at the byte
void SwatWeaponUpdate(X86Context& ctx, uint8_t*) {
    const uint32_t weapon = ctx.eax;
    if (g_automatic) {
        g_magazines.try_emplace(weapon, R32(weapon + kMagazineKind));
        return;
    }
    if (g_magazines.empty()) return;
    const auto it = g_magazines.find(weapon);
    if (it == g_magazines.end()) return;
    const uint32_t ammo = R32(weapon + kAmmo), ecx = ctx.ecx, edx = ctx.edx;
    W32(weapon + kMagazineKind, it->second);
    CallGuest(ctx, 0x6C730, {});  // drops the weapon from the list
    W32(weapon + kAmmo, std::min(ammo, R32(weapon + kMagazine)));
    ctx.eax = weapon;
    ctx.ecx = ecx;
    ctx.edx = edx;
}

// fills a weapon (eax) with a magazine of its kind. The game does this to a new weapon and after each change of the kind
X86_EXTERN_FUNC(__imp__sub_0006C730);
X86_FUNC(sub_0006C730) {
    if (!g_magazines.empty()) g_magazines.erase(ctx.eax);
    __imp__sub_0006C730(ctx, base);
}

// ---- Invincibility -------------------------------------------------------------------------------------------------
// The game marks the player as not to be harmed, as it also does in its own scenes, and would never take the mark back. So
// the two places that ask for it are answered instead: 0x5774D, a player is hit, and 0x5E5D1, killed outright. al = the mark
void SwatPlayerSafe(X86Context& ctx, uint8_t*) {
    if (cheats::invincible) ctx.eax = (ctx.eax & ~0xFFu) | 1;
}

// ---- Action movies -------------------------------------------------------------------------------------------------
// EXTRAS (ecx = the screen): which of its rows can be picked, the movies being rows 3 to 5. The game's list of the movies
// really earned stays as it is
X86_EXTERN_FUNC(__imp__sub_000CD770);
X86_FUNC(sub_000CD770) {
    constexpr uint32_t kRowOpen = 0x48;
    if (cheats::action_movies)
        for (uint32_t row = 3; row < 6; row++) kernel::g_base[ctx.ecx + kRowOpen + row] = 1;
    __imp__sub_000CD770(ctx, base);
}

// ---- Upgrade points ------------------------------------------------------------------------------------------------
// The code adds ten points for weapon upgrades each time. As a switch: never fewer than ten to spend, and what is bought
// costs none of the points earned
namespace {
uint32_t Points(uint32_t left) {
    constexpr uint32_t kPoints = 10;
    return cheats::upgrade_points && uint16_t(left) < kPoints ? (left & 0xFFFF0000) | kPoints : left;
}
}  // namespace

void SwatPointsShown(X86Context& ctx, uint8_t*) { ctx.ecx = Points(ctx.ecx); }     // 0xDFDCF, on the weapons page
void SwatPointsToBuy(X86Context& ctx, uint8_t*) { ctx.ecx = Points(ctx.ecx); }     // 0xE1478, an upgrade picked
void SwatPointsEnough(X86Context& ctx, uint8_t*) { ctx.edi = Points(ctx.edi); }    // 0xE15CE, is there one to buy
bool SwatPointsAny(X86Context&, uint8_t*) { return cheats::upgrade_points; }       // 0xCCC04, are any left
bool SwatPointsSpend(X86Context&, uint8_t*) { return cheats::upgrade_points; }     // 0xE1523, the price goes on those spent

// ---- The button codes ----------------------------------------------------------------------------------------------
// 0x8D8AA, a code of the pause menu's Options is complete: ecx = which
bool SwatPauseCode(X86Context& ctx, uint8_t*) {
    bool* const kCheats[] = {&cheats::invincible, &cheats::infinite_ammo, &cheats::automatic_fire};
    if (ctx.ecx < std::size(kCheats)) TurnOn(*kCheats[ctx.ecx]);
    return true;
}

// 0xC39C6, a code of the main menu is complete: esi = its byte. The others are read by nothing
bool SwatMenuCode(X86Context& ctx, uint8_t*) {
    constexpr uint32_t kCodes = 0x2EBB84;
    switch (ctx.esi - kCodes) {
        case 0: TurnOn(cheats::action_movies); break;
        case 1: TurnOn(cheats::all_missions); break;
        case 3: TurnOn(cheats::upgrade_points); break;
        default: return false;
    }
    return true;
}
