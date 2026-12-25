// Keyboard as the controller in port 0, and a scripted pad for unattended testing.
//
// Keyboard (only while the game window has the focus; merged with a real controller if one is plugged in), for the
// game's own button layout:
//   in play     W A S D move, mouse look (mouse.cpp), left button fires (right trigger), right button zoom (right stick
//               click), R or E reload and operate (A), F or middle button melee (B), Q or X comply (X), Space next weapon (Y),
//               C or left Ctrl crouch (left stick click), G grenade (white), V equipment, such as night vision (black),
//               T left trigger, 1 2 3 4 or the arrows squad orders (D-pad left, up, down, right), Esc or P pause (START),
//               Tab status (BACK), I J K L the right stick
//   in a menu   arrows or W A S D (D-pad), Enter or Space A, Esc or Backspace B, Q X, R Y, Tab BACK, P START
// A key keeps the meaning it was pressed with until it is let go, so the Esc that pauses does not also back out.
//
// Script: set SWAT_INPUT_SCRIPT to a text file of lines "<from seconds> <to seconds> <NAME>", times counted from the
// first poll, or from SWAT_INPUT_T0 (Unix time in milliseconds) when that is set: so a
// script carries on across a restart of the process. Names: UP DOWN LEFT RIGHT START BACK LTHUMB RTHUMB A B X Y BLACK WHITE LT RT LS_UP LS_DOWN LS_LEFT
// (with 2: before a name for the second controller)
// LS_RIGHT RS_UP RS_DOWN RS_LEFT RS_RIGHT, and MOUSE:<x>:<y>, counts spread over the step. Lines starting with # are skipped. The script works without the window focus.
#ifdef _WIN32
#include <windows.h>
#endif

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "app/panel.h"
#include "common/mouse.h"
#include "core/input.h"
#include "core/log.h"

#ifndef _WIN32
#include "app/app.h"
#endif

namespace {

enum : uint16_t { kUp = 1, kDown = 2, kLeft = 4, kRight = 8, kStart = 16, kBack = 32, kLThumb = 64, kRThumb = 128 };
enum { kA, kB, kX, kY, kBlack, kWhite, kLT, kRT };

struct Step {
    double from, to;
    uint16_t buttons;
    int analog;  // index, -1 none
    int lx, ly;  // -1, 0, 1
    int rx = 0, ry = 0;
    float mx = 0, my = 0;  // mouse counts still to give
    int port = 0;
};

std::vector<Step> g_script;
bool g_script_loaded = false;
std::chrono::steady_clock::time_point g_start;

void LoadScript() {
    g_script_loaded = true;
    g_start = std::chrono::steady_clock::now();
    if (const char* t0 = std::getenv("SWAT_INPUT_T0"); t0 && *t0) {
        using namespace std::chrono;
        auto since = system_clock::now().time_since_epoch() - milliseconds(std::atoll(t0));
        g_start -= duration_cast<steady_clock::duration>(since);
    }
    const char* path = std::getenv("SWAT_INPUT_SCRIPT");
    if (!path || !*path) return;
    FILE* f = std::fopen(path, "r");
    if (!f) {
        LOGE("input script: cannot open %s", path);
        return;
    }
    static const struct {
        const char* name;
        uint16_t buttons;
        int analog, lx, ly;
    } kNames[] = {{"UP", kUp, -1, 0, 0},        {"DOWN", kDown, -1, 0, 0},     {"LEFT", kLeft, -1, 0, 0},
                  {"RIGHT", kRight, -1, 0, 0},  {"START", kStart, -1, 0, 0},   {"BACK", kBack, -1, 0, 0},
                  {"LTHUMB", kLThumb, -1, 0, 0}, {"RTHUMB", kRThumb, -1, 0, 0}, {"A", 0, kA, 0, 0},
                  {"B", 0, kB, 0, 0},           {"X", 0, kX, 0, 0},            {"Y", 0, kY, 0, 0},
                  {"BLACK", 0, kBlack, 0, 0},   {"WHITE", 0, kWhite, 0, 0},    {"LT", 0, kLT, 0, 0},
                  {"RT", 0, kRT, 0, 0},         {"LS_UP", 0, -1, 0, 1},        {"LS_DOWN", 0, -1, 0, -1},
                  {"LS_LEFT", 0, -1, -1, 0},    {"LS_RIGHT", 0, -1, 1, 0}};
    static const struct {
        const char* name;
        int rx, ry;
    } kRight[] = {{"RS_UP", 0, 1}, {"RS_DOWN", 0, -1}, {"RS_LEFT", -1, 0}, {"RS_RIGHT", 1, 0}};
    char line[128], name[32];
    while (std::fgets(line, sizeof(line), f)) {
        double from, to;
        if (line[0] == '#' || std::sscanf(line, "%lf %lf %31s", &from, &to, name) != 3) continue;
        int port = 0;
        if (name[0] == '2' && name[1] == ':') port = 1, std::memmove(name, name + 2, std::strlen(name) - 1);
        const size_t before = g_script.size();
        if (float mx, my; std::sscanf(name, "MOUSE:%f:%f", &mx, &my) == 2) g_script.push_back({from, to, 0, -1, 0, 0, 0, 0, mx, my});
        for (auto& n : kNames)
            if (!std::strcmp(n.name, name)) g_script.push_back({from, to, n.buttons, n.analog, n.lx, n.ly});
        for (auto& n : kRight)
            if (!std::strcmp(n.name, name)) g_script.push_back({from, to, 0, -1, 0, 0, n.rx, n.ry});
        for (size_t i = before; i < g_script.size(); ++i) g_script[i].port = port;
    }
    std::fclose(f);
    LOGR("input script: %zu steps from %s", g_script.size(), path);
}

#ifdef _WIN32
bool Key(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

bool Focused() {
    DWORD pid = 0;
    HWND fg = GetForegroundWindow();
    return fg && GetWindowThreadProcessId(fg, &pid) && pid == GetCurrentProcessId();
}
#else
// Linux: the runtime's window keeps the keys by their Windows codes, and holds none without the keyboard focus
enum { VK_LBUTTON = 0x01, VK_RBUTTON = 0x02, VK_MBUTTON = 0x04, VK_BACK = 0x08, VK_TAB = 0x09, VK_RETURN = 0x0D,
       VK_ESCAPE = 0x1B, VK_LSHIFT = 0xA0, VK_LCONTROL = 0xA2, VK_SPACE = 0x20, VK_LEFT = 0x25, VK_UP = 0x26, VK_RIGHT = 0x27, VK_DOWN = 0x28 };

bool Key(int vk) { return app::KeyHeld(vk); }

bool Focused() { return true; }
#endif

int16_t Axis(int dir, int16_t current) { return dir > 0 ? 32767 : dir < 0 ? -32768 : current; }

// the script's steps for this port; a second controller is plugged in as soon as a step names it
void RunScript(int port, input::Pad& p) {
    if (!g_script_loaded) LoadScript();
    if (!g_script.empty()) {
        double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - g_start).count();
        for (Step& s : g_script) {
            if (s.port != port) continue;
            p.connected = true;
            if ((s.mx != 0 || s.my != 0) && t >= s.from) {  // the share due by now
                float part = t >= s.to ? 1.0f : float((t - s.from) / (s.to - s.from));
                mouse::Add(s.mx * part, s.my * part);
                s.mx -= s.mx * part;
                s.my -= s.my * part;
                s.from = t;
            }
            if (t < s.from || t >= s.to) continue;
            p.buttons |= s.buttons;
            if (s.analog >= 0) p.analog[s.analog] = 0xFF;
            p.lx = Axis(s.lx, p.lx);
            p.ly = Axis(s.ly, p.ly);
            p.rx = Axis(s.rx, p.rx);
            p.ry = Axis(s.ry, p.ry);
        }
    }
}

}  // namespace

void SwatPadInput(int port, input::Pad& p) {
    if (port != 0) {
        RunScript(port, p);
        if (app::panel::Steer(port, p)) p = input::Pad{.connected = p.connected};
        return;
    }
    RunScript(port, p);

    // the keyboard is always a controller in port 0, so the game finds a pad on a PC without one
    p.connected = true;
    static uint8_t held[256] = {};  // 0 up, 1 pressed in play, 2 pressed in a menu, 3 in the settings: not the game's
    // the settings have the controller and the keyboard: the game sees an idle pad
    if (app::panel::Steer(port, p)) p = input::Pad{.connected = true};
    if (app::panel::IsOpen()) {
        std::memset(held, 3, sizeof(held));
        return;
    }
    if (!Focused()) return;
    enum { kLSUp = 8, kLSDown, kLSLeft, kLSRight, kRSUp, kRSDown, kRSLeft, kRSRight };  // after the analog buttons
    struct Bind {
        int vk;
        uint16_t button;
        int analog;  // -1 for a button
    };
    static const Bind kPlay[] = {
        {'W', 0, kLSUp},       {'S', 0, kLSDown},      {'A', 0, kLSLeft},       {'D', 0, kLSRight},
        {'I', 0, kRSUp},       {'K', 0, kRSDown},      {'J', 0, kRSLeft},       {'L', 0, kRSRight},
        {VK_LBUTTON, 0, kRT},  {VK_RBUTTON, kRThumb, -1}, {'R', 0, kA},         {'E', 0, kA},
        {'F', 0, kB},          {VK_MBUTTON, 0, kB},    {'Q', 0, kX},            {'X', 0, kX},
        {VK_SPACE, 0, kY},     {'C', kLThumb, -1},     {VK_LCONTROL, kLThumb, -1}, {'G', 0, kWhite},
        {'V', 0, kBlack},      {'T', 0, kLT},          {'1', kLeft, -1},        {'2', kUp, -1},
        {'3', kDown, -1},      {'4', kRight, -1},      {VK_LEFT, kLeft, -1},    {VK_UP, kUp, -1},
        {VK_DOWN, kDown, -1},  {VK_RIGHT, kRight, -1}, {VK_ESCAPE, kStart, -1},
        {'P', kStart, -1},     {VK_TAB, kBack, -1}};
    static const Bind kMenu[] = {
        {'W', kUp, -1},        {'S', kDown, -1},       {'A', kLeft, -1},        {'D', kRight, -1},
        {VK_UP, kUp, -1},      {VK_DOWN, kDown, -1},   {VK_LEFT, kLeft, -1},    {VK_RIGHT, kRight, -1},
        {VK_RETURN, 0, kA},    {VK_SPACE, 0, kA},      {VK_ESCAPE, 0, kB},      {VK_BACK, 0, kB},
        {'Q', 0, kX},          {'R', 0, kY},           {'P', kStart, -1},       {VK_TAB, kBack, -1}};
    const uint8_t now = mouse::InPlay() ? 1 : 2;
    for (int vk = 1; vk < 256; ++vk) held[vk] = !Key(vk) ? 0 : held[vk] ? held[vk] : now;
    int dir[8] = {};
    auto apply = [&](const Bind& k, uint8_t mode) {
        if (held[k.vk] != mode) return;
        p.buttons |= k.button;
        if (k.analog >= kLSUp) dir[k.analog - kLSUp] = 1;
        else if (k.analog >= 0) p.analog[k.analog] = 0xFF;
    };
    for (const Bind& k : kPlay) apply(k, 1);
    for (const Bind& k : kMenu) apply(k, 2);
    p.ly = Axis(dir[0] - dir[1], p.ly);
    p.lx = Axis(dir[3] - dir[2], p.lx);
    p.ry = Axis(dir[4] - dir[5], p.ry);
    p.rx = Axis(dir[7] - dir[6], p.rx);
}
