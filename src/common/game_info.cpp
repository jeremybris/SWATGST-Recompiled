#include <algorithm>
#include <string>

#include <toml++/toml.hpp>

#include "app/app.h"
#include "app/panel.h"
#include "common/cheats.h"
#include "common/mouse.h"
#include "kernel/kernel.h"

void SwatPadInput(int port, input::Pad& pad);  // pad_input.cpp: keyboard and scripted pad

static bool Message(void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result) {
    return app::panel::Message(hwnd, msg, wp, lp, result) || mouse::Message(msg, lp, result);
}

bool g_swat_skip_intro = true;  // settings.toml: skip_intro, read by the video program in src/videos/hooks.cpp

static void FlagRow(const char* label, bool& flag) {
    if (!app::panel::OptionRow(label, flag ? "ON" : "OFF")) return;
    flag = !flag;
    app::Save();
}

// the game has a 16:9 mode of its own, see src/game/recomp_menu.cpp
static void WidescreenRow() {
    static const char* const kNames[] = {"AUTOMATIC", "ON", "OFF"};
    if (int step = app::panel::OptionRow("WIDESCREEN", kNames[app::g_widescreen < 3 ? app::g_widescreen : 0])) {
        app::g_widescreen = uint32_t(app::panel::Wrap(int(app::g_widescreen), step, 3));
        app::Save();
    }
}

// the panel's rows for this game
static void GameRows() {
    std::string speed = std::to_string(mouse::sensitivity) + "%";
    if (int step = app::panel::OptionRow("MOUSE SENSITIVITY", speed.c_str())) {
        mouse::sensitivity = uint32_t(std::clamp(int(mouse::sensitivity) + step * 10, 10, 500));
        app::Save();
    }
    FlagRow("INVERT MOUSE", mouse::invert_y);
    FlagRow("SKIP INTRO VIDEOS", g_swat_skip_intro);
}

static void RestoreGameRows() {
    mouse::sensitivity = 100;
    mouse::invert_y = false;
    g_swat_skip_intro = true;
}

// the game's cheats, see common/cheats.h
static void CheatRows() {
    app::panel::Section("CHEATS");  // src/game/recomp_menu.cpp makes a page of its own of it
    FlagRow("INVINCIBILITY", cheats::invincible);
    FlagRow("INFINITE AMMO", cheats::infinite_ammo);
    FlagRow("AUTOMATIC FIRE", cheats::automatic_fire);
    FlagRow("UNLOCK ALL MISSIONS", cheats::all_missions);
    FlagRow("UNLOCK ACTION MOVIES", cheats::action_movies);
    FlagRow("EXTRA UPGRADE POINTS", cheats::upgrade_points);
}

// Until 0.1.3 the game ran at 30 whatever fps_cap said, unless frame_rate_60 was on. The key goes with the next save.
static void LoadOld(const void* table) {
    const toml::table& t = *static_cast<const toml::table*>(table);
    uint32_t& cap = app::Get().fps_cap;
    if (!t["frame_rate_60"].value_or(true) && cap == 60) cap = app::kFpsCapOriginal;  // 60 was the default
}

static void Init() {
    app::panel::AddRows({"RESOLUTION", WidescreenRow, [] { app::g_widescreen = 0; }});
    app::panel::AddRows({"AUDIO MODE", GameRows, RestoreGameRows});
    app::panel::AddRows({"DUMP FORMAT", CheatRows, cheats::AllOff});
}

// what the runtime asks of the game; strings must be set, hooks may stay null
const app::GameInfo app::kGame = {
    .title = L"SWAT: Global Strike Team",  // window and splash
    .short_title = L"SWAT: GST",           // message boxes
    .name = L"SWATGST",                    // window classes, crash dumps, handover event
    .log = "swatgst",                      // log file prefix
    .settings = "settings.toml",           // settings file beside the exe
    .splash = L"splash",                   // optional splash.png or splash.bmp beside the exe
    .missing = L"Put the game in the assets folder: its disc image (.iso), or default.xbe and swat.xbe with the game's "
               L"other files beside them.",
    // each recompiled xbe and its exe, for title launches
    .images = {{"swat.xbe", "SWATGST"}, {"default.xbe", "SWATGST_Videos"}},
    .options = {{"mouse_sensitivity", nullptr, &mouse::sensitivity}, {"mouse_invert_y", &mouse::invert_y, nullptr},
                {"skip_intro", &g_swat_skip_intro, nullptr},
                {"widescreen", nullptr, &app::g_widescreen},
                {"cheat_invincible", &cheats::invincible, nullptr}, {"cheat_infinite_ammo", &cheats::infinite_ammo, nullptr},
                {"cheat_automatic_fire", &cheats::automatic_fire, nullptr}, {"cheat_all_missions", &cheats::all_missions, nullptr},
                {"cheat_action_movies", &cheats::action_movies, nullptr}, {"cheat_upgrade_points", &cheats::upgrade_points, nullptr}},
    .load = LoadOld,
    .save = nullptr,
    .init = Init,
    .loaded = nullptr,
    .window = mouse::Start,
    .message = Message,                    // window messages first; true takes one
    .ui = app::panel::Draw,                // ImGui drawing each frame, the settings panel on F10
    .pad = SwatPadInput,                   // keyboard as port 0, scripted pad
    .rumble = nullptr,
};
