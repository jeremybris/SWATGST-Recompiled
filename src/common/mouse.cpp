#include "common/mouse.h"

#ifdef _WIN32
#include <windows.h>
#endif

#include <atomic>
#include <chrono>
#include <mutex>

#include "app/app.h"
#include "app/panel.h"

namespace mouse {

uint32_t sensitivity = 100;
bool invert_y = false;

namespace {

constexpr int64_t kPlayMs = 250;  // a menu or a load has begun when the look has not run for this long
std::atomic<int64_t> g_looked{-10000};
std::mutex g_lock;
float g_dx = 0, g_dy = 0;

int64_t NowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

#ifdef _WIN32
HWND g_hwnd = nullptr;
bool g_held = false;  // window thread: the cursor is hidden and kept in the window

bool Wanted() { return g_hwnd && GetForegroundWindow() == g_hwnd && !app::panel::IsOpen() && InPlay(); }

void Hold(bool on) {
    if (on) {
        RECT r, cur;
        GetClientRect(g_hwnd, &r);
        MapWindowPoints(g_hwnd, nullptr, reinterpret_cast<POINT*>(&r), 2);
        if (!GetClipCursor(&cur) || !EqualRect(&r, &cur)) ClipCursor(&r);
    }
    if (on == g_held) return;
    g_held = on;
    if (!on) ClipCursor(nullptr);
}
#endif

}  // namespace

void Looked() { g_looked = NowMs(); }
bool InPlay() { return NowMs() - g_looked < kPlayMs; }

void Add(float dx, float dy) {
    std::lock_guard lock(g_lock);
    g_dx += dx;
    g_dy += dy;
}

void Take(float& dx, float& dy) {
    std::lock_guard lock(g_lock);
    dx = g_dx;
    dy = g_dy;
    g_dx = g_dy = 0;
}

#ifdef _WIN32
void Start(void* hwnd) {
    g_hwnd = static_cast<HWND>(hwnd);
    RAWINPUTDEVICE d{1, 2, 0, g_hwnd};  // generic desktop page, mouse
    RegisterRawInputDevices(&d, 1, sizeof(d));
    SetTimer(g_hwnd, 0x6E5, 100, nullptr);  // the cursor goes free in a menu even when the mouse rests
}

bool Message(uint32_t msg, intptr_t lp, intptr_t* result) {
    if (!g_hwnd) return false;
    if (msg == WM_TIMER || msg == WM_KILLFOCUS) Hold(msg == WM_TIMER && Wanted());
    if (msg == WM_SETCURSOR && g_held && LOWORD(lp) == HTCLIENT) {
        SetCursor(nullptr);
        *result = TRUE;
        return true;
    }
    if (msg != WM_INPUT) return false;
    RAWINPUT ri;
    UINT size = sizeof(ri);
    if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_INPUT, &ri, &size, sizeof(RAWINPUTHEADER)) == UINT(-1)) return false;
    if (ri.header.dwType != RIM_TYPEMOUSE) return false;
    bool on = Wanted();
    Hold(on);
    if (on && !(ri.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) Add(float(ri.data.mouse.lLastX), float(ri.data.mouse.lLastY));
    return false;
}
#else
void Start(void*) {}

// the runtime's window thread, in Windows' terms (app/app.h)
bool Message(uint32_t msg, intptr_t lp, intptr_t*) {
    if (msg != app::kMsgTimer && msg != app::kMsgKillFocus && msg != app::kMsgMouseMove) return false;
    bool on = msg != app::kMsgKillFocus && app::Focused() && !app::panel::IsOpen() && InPlay();
    app::HoldMouse(on);
    const float* counts = reinterpret_cast<const float*>(lp);
    if (on && msg == app::kMsgMouseMove) Add(counts[0], counts[1]);
    return false;
}
#endif

}  // namespace mouse
