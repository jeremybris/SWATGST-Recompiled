// the settings panel on F10
#include "app/panel.h"

#include <algorithm>
#include <atomic>
#include <iterator>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "app/app.h"
#include "audio/audio.h"
#include "core/input.h"
#include "gpu/backend.h"
#include "gpu/backend_common.h"

namespace app::panel {

namespace {

std::atomic<bool> g_open{false};
Colors g_colors;
std::vector<Tab> g_tabs;
std::vector<Rows> g_game_rows;
const char* g_hint = "";

// the settings page being read, and one of its rows stepped, in place of being drawn
struct Reading {
    std::vector<MenuRow> rows;
    std::string section;
    std::string stepped;
    int step = 0;
};
thread_local Reading* t_reading = nullptr;

constexpr uint32_t kMsaaValues[] = {0, 2, 4, 8};
const char* const kMsaaNames[] = {"OFF", "2x", "4x", "8x"};
constexpr uint32_t kAnisoValues[] = {0, 2, 4, 8, 16};
const char* const kAnisoNames[] = {"OFF", "2x", "4x", "8x", "16x"};
constexpr Renderer kRenderers[] = {Renderer::D3D12, Renderer::D3D11, Renderer::Vulkan};
const char* const kRendererNames[] = {"DIRECTX 12", "DIRECTX 11", "VULKAN"};
constexpr uint32_t kFpsCaps[] = {30, 60, 75, 90, 120, 144, 165, 240, 360, kFpsCapRefresh, 0};
// in DisplayMode order
const char* const kDisplayModeNames[] = {"FULLSCREEN", "BORDERLESS", "WINDOWED"};
const char* const kColourBlindNames[] = {"OFF", "PROTANOPIA", "DEUTERANOPIA", "TRITANOPIA"};
const char* const kDumpFormatNames[] = {"PNG", "DDS"};
constexpr uint32_t kAudioOutputs[] = {audio::kOutputAuto, audio::kOutputMono, audio::kOutputStereo,
                                      audio::kOutputSurround};
const char* const kAudioOutputNames[] = {"AUTOMATIC", "MONO", "STEREO", "SURROUND"};

// render resolution in percent of the output
constexpr int kRenderMin = 20;
constexpr int kRenderMax = 200;
constexpr int kRenderStep = 5;

enum class RowId {
    Heading,
    Monitor,
    DisplayMode,
    Resolution,
    RenderResolution,
    Vsync,
    HdrOutput,
    MaxFps,
    ColourBlind,
    Renderer,
    Msaa,
    Aniso,
    PauseOnFocusLoss,
    AudioOutput,
    TextureReplacement,
    TextureDumping,
    DumpFormat,
};

struct Row {
    RowId id;
    const char* label;
};

constexpr Row kRows[] = {
    {RowId::Heading, "DISPLAY"},
    {RowId::Monitor, "MONITOR"},
    {RowId::DisplayMode, "DISPLAY MODE"},
    {RowId::Resolution, "RESOLUTION"},
    {RowId::RenderResolution, "RENDER RESOLUTION"},
    {RowId::Vsync, "VERTICAL SYNC"},
    {RowId::HdrOutput, "HDR OUTPUT"},
    {RowId::MaxFps, "FRAME RATE"},
    {RowId::ColourBlind, "COLOUR BLIND MODE"},
    {RowId::Heading, "GRAPHICS"},
    {RowId::Renderer, "RENDERER"},
    {RowId::Msaa, "MSAA"},
    {RowId::Aniso, "ANISOTROPIC FILTERING"},
    {RowId::Heading, "GENERAL"},
    {RowId::PauseOnFocusLoss, "PAUSE ON FOCUS LOSS"},
    {RowId::AudioOutput, "AUDIO MODE"},
    {RowId::Heading, "TEXTURES"},
    {RowId::TextureReplacement, "TEXTURE REPLACEMENT"},
    {RowId::TextureDumping, "TEXTURE DUMPING"},
    {RowId::DumpFormat, "DUMP FORMAT"},
};

// Values

template <size_t N>
int NearestIndex(const uint32_t (&values)[N], uint32_t value) {
    int best = 0;
    uint32_t best_d = UINT32_MAX;
    for (int i = 0; i < int(N); i++) {
        uint32_t d = values[i] > value ? values[i] - value : value - values[i];
        if (d < best_d) {
            best_d = d;
            best = i;
        }
    }
    return best;
}

template <size_t N>
void StepTable(const uint32_t (&values)[N], uint32_t& value, int step) {
    value = values[Wrap(NearestIndex(values, value), step, int(N))];
}

bool SameMode(const Mode& a, const Mode& b) { return a.width == b.width && a.height == b.height; }

std::string ModeText(const Mode& m) { return std::to_string(m.width) + "x" + std::to_string(m.height); }

// the display rows' settings, which wait for Apply on the panel
struct DisplayChoice {
    std::string monitor;
    DisplayMode mode;
    uint32_t width;
    uint32_t height;
    bool operator==(const DisplayChoice&) const = default;
};

DisplayChoice CurrentDisplay() {
    const Settings& s = Get();
    return {s.monitor, s.display_mode, s.width, s.height};
}

// where the monitor is in the list, or the primary if it's unplugged
size_t MonitorIndex(const std::vector<Monitor>& list, const std::string& monitor) {
    size_t primary = 0;
    for (size_t i = 0; i < list.size(); i++) {
        if (list[i].device == monitor) return i;
        if (list[i].primary) primary = i;
    }
    return primary;
}

Monitor ChosenMonitor(const DisplayChoice& d) {
    std::vector<Monitor> list = Monitors();
    return list[MonitorIndex(list, d.monitor)];
}

void StepMonitor(DisplayChoice& d, int step) {
    std::vector<Monitor> list = Monitors();
    if (list.size() < 2) return;
    int index = Wrap(int(MonitorIndex(list, d.monitor)), step, int(list.size()));
    const Monitor& next = list[size_t(index)];
    d.monitor = next.primary ? "" : next.device;
    // the old resolution may not exist there
    d.width = 0;
    d.height = 0;
}

std::string MonitorText(const Monitor& m) {
    std::string text = std::to_string(m.number) + ": " + ModeText(m.desktop);
    return m.primary ? text + " (PRIMARY)" : text;
}

#ifdef _WIN32
// smallest first so Left steps down
std::vector<Mode> ReadModes(const std::string& name) {
    std::wstring monitor(name.begin(), name.end());
    std::vector<Mode> modes;
    DEVMODEW dm{};
    dm.dmSize = sizeof(dm);
    for (DWORD i = 0; EnumDisplaySettingsW(monitor.c_str(), i, &dm); i++) {
        if (dm.dmBitsPerPel < 32 || dm.dmPelsWidth < 640) continue;
        Mode m{dm.dmPelsWidth, dm.dmPelsHeight};
        auto same = [&](const Mode& o) { return SameMode(o, m); };
        if (std::none_of(modes.begin(), modes.end(), same)) modes.push_back(m);
    }
    std::sort(modes.begin(), modes.end(), [](const Mode& a, const Mode& b) {
        return a.width != b.width ? a.width < b.width : a.height < b.height;
    });
    return modes;
}
#else
std::vector<Mode> ReadModes(const std::string& name) { return DisplayModes(name); }
#endif

const std::vector<Mode>& Modes(const std::string& monitor) {
    static std::map<std::string, std::vector<Mode>> cache;
    auto [it, fresh] = cache.try_emplace(monitor);
    if (fresh) it->second = ReadModes(monitor);
    return it->second;
}

Mode ShownMode(const DisplayChoice& d) {
    return d.width && d.height ? Mode{d.width, d.height} : ChosenMonitor(d).desktop;
}

void StepResolution(DisplayChoice& d, int step) {
    Monitor monitor = ChosenMonitor(d);
    const std::vector<Mode>& modes = Modes(monitor.device);
    if (modes.empty()) return;
    Mode now = ShownMode(d);
    int index = 0;
    for (size_t i = 0; i < modes.size(); i++) {
        if (SameMode(modes[i], now)) index = int(i);
    }
    Mode m = modes[size_t(Wrap(index, step, int(modes.size())))];
    // the desktop's own mode is kept as 0, which follows the desktop
    bool native = SameMode(m, monitor.desktop);
    d.width = native ? 0 : m.width;
    d.height = native ? 0 : m.height;
}

std::string DisplayText(RowId id, const DisplayChoice& d) {
    if (id == RowId::Monitor) return MonitorText(ChosenMonitor(d));
    if (id == RowId::DisplayMode) return kDisplayModeNames[std::min(uint32_t(d.mode), 2u)];
    return ModeText(ShownMode(d));
}

// the setting an ON / OFF row flips, nullptr for any other row
bool* ToggleFlag(Settings& s, RowId id) {
    switch (id) {
        case RowId::Vsync: return &s.vsync;
        case RowId::HdrOutput: return &s.hdr_output;
        case RowId::PauseOnFocusLoss: return &s.pause_on_focus_loss;
        case RowId::TextureReplacement: return &s.custom_textures;
        case RowId::TextureDumping: return &s.dump_textures;
        default: return nullptr;
    }
}

// Direct3D 12 needs a feature level 11_0 device on the dedicated GPU, Vulkan a 1.3 one; each asked once.
// Linux has Vulkan alone
bool Offered(Renderer r) {
#ifndef _WIN32
    return r == Renderer::Vulkan;
#endif
    static const bool d3d12 = gpu::D3D12Supported();
    static const bool vulkan = gpu::VulkanSupported();
    if (r == Renderer::D3D12) return d3d12;
    return r != Renderer::Vulkan || vulkan;
}

// Direct3D 11 always starts: the row has a choice when another renderer does too
bool RendererChoice() {
    return Offered(Renderer::D3D11) && (Offered(Renderer::D3D12) || Offered(Renderer::Vulkan));
}

// the setting's renderer in kRenderers, the one the game swaps to at its next frame
int RendererIndex(const Settings& s) {
    auto at = std::find(std::begin(kRenderers), std::end(kRenderers), gpu::Renderer(s.renderer));
    return int(at - std::begin(kRenderers));
}

void StepRenderer(Settings& s, int step) {
    int i = RendererIndex(s);
    do {
        i = Wrap(i, step, int(std::size(kRenderers)));
    } while (!Offered(kRenderers[i]));
    s.renderer = kRenderers[i];
}

void Step(RowId id, int step, Settings& s) {
    if (bool* flag = ToggleFlag(s, id)) {
        *flag = !*flag;
        return;
    }
    switch (id) {
        case RowId::RenderResolution:
            s.render_percent = uint32_t(StepRange(int(s.render_percent), kRenderMin, kRenderMax, kRenderStep, step));
            break;
        case RowId::ColourBlind: s.colour_blind = uint32_t(Wrap(int(s.colour_blind), step, 4)); break;
        case RowId::MaxFps: StepTable(kFpsCaps, s.fps_cap, step); break;
        case RowId::Msaa: StepTable(kMsaaValues, s.msaa, step); break;
        case RowId::Aniso: StepTable(kAnisoValues, s.aniso, step); break;
        case RowId::Renderer: StepRenderer(s, step); break;
        case RowId::AudioOutput:
            StepTable(kAudioOutputs, s.audio_output, step);
            audio::SetOutputMode(s.audio_output);
            break;
        case RowId::DumpFormat: s.texture_dump_format = uint32_t(Wrap(int(s.texture_dump_format), step, 2)); break;
        default: break;
    }
}

std::string FpsCapText(uint32_t cap) {
    if (cap == kFpsCapRefresh) return "REFRESH RATE";
    if (cap == kFpsCapOriginal) return "30 (ORIGINAL)";  // local change (SWAT port)
    return cap ? std::to_string(cap) : "UNLIMITED";
}

std::string RenderText(const Settings& s) {
    Mode out = ShownMode(CurrentDisplay());
    Mode render{out.width * s.render_percent / 100, out.height * s.render_percent / 100};
    return std::to_string(s.render_percent) + "% (" + ModeText(render) + ")";
}

std::string Text(RowId id, Settings& s) {
    if (id == RowId::HdrOutput && !gpu::HdrOn()) return "NOT SUPPORTED";
    if (bool* flag = ToggleFlag(s, id)) return *flag ? "ON" : "OFF";
    switch (id) {
        case RowId::RenderResolution: return RenderText(s);
        case RowId::ColourBlind: return kColourBlindNames[std::min(s.colour_blind, 3u)];
        case RowId::MaxFps: return FpsCapText(kFpsCaps[NearestIndex(kFpsCaps, s.fps_cap)]);
        case RowId::Msaa: return kMsaaNames[NearestIndex(kMsaaValues, s.msaa)];
        case RowId::Aniso: return kAnisoNames[NearestIndex(kAnisoValues, s.aniso)];
        case RowId::Renderer: return kRendererNames[RendererIndex(s)];
        case RowId::AudioOutput: return kAudioOutputNames[NearestIndex(kAudioOutputs, s.audio_output)];
        case RowId::DumpFormat: return kDumpFormatNames[std::min(s.texture_dump_format, 1u)];
        default: return "";
    }
}

// Changes

// the monitor, display mode and resolution wait for Apply, as Windows' display settings do; closing drops them
std::atomic<bool> g_display_held{false};
DisplayChoice g_held;

bool DisplayRow(RowId id) { return id == RowId::Monitor || id == RowId::DisplayMode || id == RowId::Resolution; }

void HoldDisplay(RowId id, int step) {
    if (!g_display_held) g_held = CurrentDisplay();
    if (id == RowId::Monitor) StepMonitor(g_held, step);
    else if (id == RowId::DisplayMode) g_held.mode = DisplayMode(Wrap(int(g_held.mode), step, 3));
    else StepResolution(g_held, step);
    g_display_held = !(g_held == CurrentDisplay());
}

void ApplyHeld() {
    Settings& s = Get();
    s.monitor = g_held.monitor;
    s.display_mode = g_held.mode;
    s.width = g_held.width;
    s.height = g_held.height;
    g_display_held = false;
    ApplyDisplay();
    Save();
}

void ChangeRow(RowId id, int step) {
    if (DisplayRow(id)) {
        HoldDisplay(id, step);
        return;
    }
    Step(id, step, Get());
    Save();
}

void RestoreDefaults() {
    std::string join_ip = Get().join_ip;  // no row on the panel
    Get() = Settings{};
    Get().join_ip = join_ip;
    audio::SetOutputMode(Get().audio_output);
    g_display_held = false;
    for (const Rows& rows : g_game_rows) {
        if (rows.restore) rows.restore();
    }
    ApplyDisplay();
    Save();
}

// shown dimmed and left as it is
bool Greyed(RowId id) {
    if (id == RowId::Renderer) return !RendererChoice();
    if (id == RowId::HdrOutput) return !gpu::HdrOn();
    return id == RowId::DumpFormat && !Get().dump_textures;
}

// Controllers. The game thread hands over what is held, the frame turns it into the panel's keys. ImGui reads none by
// itself

enum : uint32_t { kPadUp = 1, kPadDown = 2, kPadLeft = 4, kPadRight = 8, kPadA = 16, kPadL = 32, kPadR = 64 };
constexpr std::pair<uint32_t, ImGuiKey> kPadKeys[] = {
    {kPadUp, ImGuiKey_UpArrow},       {kPadDown, ImGuiKey_DownArrow}, {kPadLeft, ImGuiKey_LeftArrow},
    {kPadRight, ImGuiKey_RightArrow}, {kPadA, ImGuiKey_Space},        {kPadL, ImGuiKey_GamepadL1},
    {kPadR, ImGuiKey_GamepadR1},
};
std::atomic<uint32_t> g_pad_held{0};
std::atomic<bool> g_pad_apply{false};
std::atomic<bool> g_opened{false};  // opened since the last frame drawn

void FeedPad() {
    static uint32_t sent = 0;
    ImGuiIO& io = ImGui::GetIO();
    uint32_t held = IsOpen() ? g_pad_held.load(std::memory_order_relaxed) : 0;
    for (const auto& [bit, key] : kPadKeys) {
        if ((held ^ sent) & bit) io.AddKeyEvent(key, held & bit);
    }
    sent = held;
}

// Drawing

constexpr float kValueEms = 12.0f;  // the value column's width

// the last item's background when it is the focused row
bool FillFocused() {
    if (!ImGui::IsItemFocused()) return false;
    ImGui::GetWindowDrawList()->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                                              ImGui::GetColorU32(ImGuiCol_Header));
    return true;
}

// the focused row's arrow keys, as a step
int FocusedStep() {
    bool left = ImGui::IsKeyPressed(ImGuiKey_LeftArrow);
    bool right = ImGui::IsKeyPressed(ImGuiKey_RightArrow);
    return int(right) - int(left);
}

// the value centred between its arrows; a click on one is a step
int ValueBlock(const RowBox& box, const char* value) {
    const ImGuiStyle& style = ImGui::GetStyle();
    int step = 0;
    ImGui::PushItemFlag(ImGuiItemFlags_NoNav | ImGuiItemFlags_ButtonRepeat, true);  // held arrows keep stepping
    float block_x = box.row_x + box.row_w - box.block_w;
    ImGui::SetCursorPos(ImVec2(block_x, box.row_y));
    if (ImGui::ArrowButton("##dec", ImGuiDir_Left)) step = -1;
    float value_x = block_x + box.row_h + style.ItemSpacing.x;
    float pad = (box.value_w - ImGui::CalcTextSize(value).x) * 0.5f;
    ImGui::SetCursorPos(ImVec2(value_x + std::max(pad, 0.0f), box.row_y));
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(value);
    ImGui::SetCursorPos(ImVec2(value_x + box.value_w + style.ItemSpacing.x, box.row_y));
    if (ImGui::ArrowButton("##inc", ImGuiDir_Right)) step = 1;
    ImGui::PopItemFlag();
    return step;
}

void DrawRow(const Row& r) {
    if (r.id == RowId::Heading) {
        Section(r.label);
        return;
    }
    bool held = g_display_held && DisplayRow(r.id);
    std::string value = DisplayRow(r.id) ? DisplayText(r.id, held ? g_held : CurrentDisplay()) : Text(r.id, Get());
    bool greyed = Greyed(r.id);
    bool dimmed = greyed && !t_reading;
    if (dimmed) ImGui::BeginDisabled();
    int step = OptionRow(r.label, value.c_str());
    if (!t_reading && r.id == RowId::Monitor && g_opened.exchange(false)) ImGui::SetKeyboardFocusHere(-1);
    if (dimmed) ImGui::EndDisabled();
    if (step && !greyed) ChangeRow(r.id, step);
}

void DrawRows() {
    for (const Row& r : kRows) {
        DrawRow(r);
        for (const Rows& rows : g_game_rows) {
            if (std::string_view(rows.after) == r.label) rows.draw();
        }
    }
}

std::vector<MenuRow> ReadRows(const std::string& stepped, int step) {
    Reading reading{.rows = {}, .section = {}, .stepped = stepped, .step = step};
    t_reading = &reading;
    DrawRows();
    t_reading = nullptr;
    return reading.rows;
}

// the list of resolutions went around its end
bool WentAround(int step) {
    Mode from = ShownMode(CurrentDisplay());
    Mode to = ShownMode(g_held);
    bool up = to.width != from.width ? to.width > from.width : to.height > from.height;
    return up != (step > 0);
}

// Pages, the settings first and then the game's tabs

int g_page = 0;

int PageCount() { return int(g_tabs.size()) + 1; }

const Tab* GameTab() { return g_page ? &g_tabs[size_t(g_page - 1)] : nullptr; }

// one tab a page, as wide as they share the line; LB / RB step them
void DrawTabs() {
    int count = PageCount();
    int step = ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false) - ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false);
    if (step) g_page = Wrap(g_page, step, count);
    ImGui::PushStyleColor(ImGuiCol_Tab, g_colors.tab);
    ImGui::PushStyleColor(ImGuiCol_TabHovered, g_colors.tab_hovered);
    ImGui::PushStyleColor(ImGuiCol_TabSelected, g_colors.selected);
    ImGui::PushStyleColor(ImGuiCol_TabSelectedOverline, g_colors.border);
    ImGui::PushStyleVar(ImGuiStyleVar_TabRounding, 0.0f);
    if (ImGui::BeginTabBar("##pages")) {
        float gaps = ImGui::GetStyle().ItemInnerSpacing.x * float(count - 1);
        float w = (ImGui::GetContentRegionAvail().x - gaps) / float(count);
        for (int i = 0; i < count; i++) {
            ImGui::SetNextItemWidth(w);
            ImGui::PushStyleColor(ImGuiCol_Text, i == g_page ? g_colors.heading : g_colors.text);
            const char* title = i ? g_tabs[size_t(i - 1)].title : "RECOMP SETTINGS";
            if (ImGui::BeginTabItem(title, nullptr, step && i == g_page ? ImGuiTabItemFlags_SetSelected : 0)) {
                if (!step) g_page = i;
                ImGui::EndTabItem();
            }
            ImGui::PopStyleColor();
        }
        ImGui::EndTabBar();
    }
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(4);
}

void RestorePage() {
    if (const Tab* tab = GameTab()) tab->restore();
    else RestoreDefaults();
}

// Back, Defaults and Apply on the right
void DrawButtons() {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(g_hint);
    ImGui::SameLine();
    const Tab* tab = GameTab();
    bool settings = !tab || tab->restore;
    int count = settings ? 3 : 1;
    float bw = ImGui::GetFontSize() * 8;
    float gaps = ImGui::GetStyle().ItemSpacing.x * float(count - 1);
    float pad = ImGui::GetContentRegionAvail().x - bw * float(count) - gaps;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(pad, 0.0f));
    if (ImGui::Button("Back", ImVec2(bw, 0))) Toggle();
    if (!settings) return;
    ImGui::SameLine();
    if (ImGui::Button("Defaults", ImVec2(bw, 0))) RestorePage();
    ImGui::SameLine();
    ImGui::BeginDisabled(!g_display_held);
    if (ImGui::Button("Apply", ImVec2(bw, 0))) ApplyHeld();
    ImGui::EndDisabled();
}

int PushColors() {
    const Colors& c = g_colors;
    const std::pair<ImGuiCol, ImVec4> colors[] = {
        {ImGuiCol_WindowBg, c.background}, {ImGuiCol_Border, c.border}, {ImGuiCol_Text, c.text},
        {ImGuiCol_Header, c.selected}, {ImGuiCol_HeaderHovered, c.selected}, {ImGuiCol_HeaderActive, c.selected},
        {ImGuiCol_Button, c.button}, {ImGuiCol_ButtonHovered, c.button_hovered},
        {ImGuiCol_ButtonActive, c.button_hovered}, {ImGuiCol_FrameBg, c.tab}, {ImGuiCol_FrameBgHovered, c.tab_hovered},
        {ImGuiCol_FrameBgActive, c.selected}, {ImGuiCol_ScrollbarGrab, c.selected},
        {ImGuiCol_ScrollbarGrabHovered, c.button_hovered}, {ImGuiCol_ScrollbarGrabActive, c.border},
        {ImGuiCol_Separator, c.line}, {ImGuiCol_NavHighlight, c.border}, {ImGuiCol_TextSelectedBg, c.button_hovered},
    };
    for (const auto& [slot, color] : colors) ImGui::PushStyleColor(slot, color);
    return int(std::size(colors));
}

void DrawTitle(const char* title) {
    float pad = (ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(title).x) * 0.5f;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(pad, 0.0f));
    ImGui::TextUnformatted(title);
}

void DrawPanel() {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    float em = ImGui::GetFontSize();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(em * 50, em * 32), ImGuiCond_Always);
    int colors = PushColors();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(em * 1.6f, em * 1.2f));
    constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                                        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar;
    if (g_pad_apply.exchange(false) && g_display_held) ApplyHeld();
    if (ImGui::Begin("##settings", nullptr, kFlags)) {
        DrawTitle("SETTINGS");
        DrawTabs();
        float footer = ImGui::GetFrameHeightWithSpacing() + em;
        ImGui::BeginChild("##rows", ImVec2(0, -footer), ImGuiChildFlags_NavFlattened);
        g_hint = g_display_held ? "X or Apply: use the new display" : "Left / Right or A: change    B: back";
        if (const Tab* tab = GameTab()) tab->draw();
        else DrawRows();
        ImGui::EndChild();
        ImGui::Separator();
        DrawButtons();
    }
    ImGui::End();
    ImGui::PopStyleVar(4);
    ImGui::PopStyleColor(colors);
}

}  // namespace

void SetColors(const Colors& colors) { g_colors = colors; }

const Colors& GetColors() { return g_colors; }

void AddTab(const Tab& tab) { g_tabs.push_back(tab); }

void AddRows(const Rows& rows) { g_game_rows.push_back(rows); }

std::vector<MenuRow> SettingsRows() { return ReadRows("", 0); }

void StepSettingsRow(const std::string& label, int step) {
    g_display_held = false;
    ReadRows(label, step);
    if (!g_display_held) return;
    // applied at once, the largest resolution would jump to the smallest
    if (label == "RESOLUTION" && WentAround(step)) g_display_held = false;
    else ApplyHeld();
}

void SetHint(const char* text) { g_hint = text; }

int Wrap(int index, int step, int count) {
    index = (index + step) % count;
    return index < 0 ? index + count : index;
}

int StepRange(int value, int lo, int hi, int inc, int step) {
    int count = (hi - lo) / inc + 1;
    return lo + inc * Wrap((std::clamp(value, lo, hi) - lo) / inc, step, count);
}

RowBox MeasureRow() {
    const ImGuiStyle& style = ImGui::GetStyle();
    RowBox box;
    box.row_w = ImGui::GetContentRegionAvail().x;
    box.row_h = ImGui::GetFrameHeight();
    box.value_w = ImGui::GetFontSize() * kValueEms;
    box.block_w = box.row_h * 2 + box.value_w + style.ItemSpacing.x * 2;
    box.row_x = ImGui::GetCursorPosX();
    box.row_y = ImGui::GetCursorPosY();
    return box;
}

void RowLabel(const RowBox& box, const char* label) {
    ImGui::SetCursorPos(ImVec2(box.row_x + ImGui::GetStyle().ItemInnerSpacing.x, box.row_y));
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
}

void EndRow(const RowBox& box) {
    ImGui::SetCursorPos(ImVec2(box.row_x, box.row_y));
    ImGui::Dummy(ImVec2(box.row_w, box.row_h));
}

void Section(const char* title) {
    if (t_reading) {
        t_reading->section = title;
        return;
    }
    float em = ImGui::GetFontSize();
    ImGui::Dummy(ImVec2(0, em * 0.5f));
    ImGui::PushStyleColor(ImGuiCol_Text, g_colors.heading);
    ImGui::TextUnformatted(title);
    ImGui::PopStyleColor();
    ImGui::Separator();
    ImGui::Dummy(ImVec2(0, em * 0.2f));
}

int OptionRow(const char* label, const char* value) {
    if (t_reading) {
        t_reading->rows.push_back({t_reading->section, label, value});
        return t_reading->stepped == label ? t_reading->step : 0;
    }
    RowBox box = MeasureRow();
    ImGui::PushID(label);
    int step = 0;
    bool picked = ImGui::Selectable("##row", false, ImGuiSelectableFlags_AllowOverlap, ImVec2(box.row_w, box.row_h));
    if (FillFocused()) step = FocusedStep();
    // A or Enter goes to the next value, a click on the row only selects it
    if (picked && !step && !ImGui::IsMouseReleased(ImGuiMouseButton_Left)) step = 1;
    RowLabel(box, label);
    if (int clicked = ValueBlock(box, value)) step = clicked;
    ImGui::PopID();
    EndRow(box);
    return step;
}

bool ButtonRow(const char* label) {
    if (t_reading) return false;
    RowBox box = MeasureRow();
    ImGui::PushID(label);
    bool picked = ImGui::Selectable("##row", false, ImGuiSelectableFlags_None, ImVec2(box.row_w, box.row_h));
    FillFocused();
    RowLabel(box, label);
    ImGui::PopID();
    EndRow(box);
    return picked;
}

bool IsOpen() { return g_open.load(std::memory_order_relaxed); }

void Toggle() {
    g_opened = !IsOpen();
    g_open.store(!IsOpen(), std::memory_order_relaxed);
    g_display_held = false;
}

void Draw(double) {
    ImGuiIO& io = ImGui::GetIO();
    // the cursor is ImGui's only over the panel
    if (IsOpen()) io.ConfigFlags &= ~ImGuiConfigFlags_NoMouseCursorChange;
    else io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    io.KeyRepeatRate = 0.1f;  // held arrows step ten times a second, ImGui's twenty is too fast for settings
    // the panel keeps its share of the window, 4:3 ones too; ImGui's own small font is not made smaller
    float scale = std::min(io.DisplaySize.y / 720.0f, io.DisplaySize.x / 960.0f);
    io.FontGlobalScale = std::max(io.FontDefault ? 0.5f : 1.0f, scale);
    FeedPad();
    if (!IsOpen()) return;
    DrawPanel();
}

// F10 is a system key, so Windows' menu key handling is kept away from it
bool Message(void*, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result) {
    constexpr uintptr_t kF10 = 0x79, kEscape = 0x1B;
#ifdef _WIN32
    if (msg == WM_SYSKEYUP && wp == kF10) {
        *result = 0;
        return true;
    }
    bool pressed = msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN;
#else
    bool pressed = msg == kMsgKeyDown;
#endif
    if (lp & (1 << 30)) pressed = false;  // a held key's repeat
    if (!pressed || (wp != kF10 && !(wp == kEscape && IsOpen()))) return false;
    Toggle();
    *result = 0;
    return true;
}

bool Steer(int port, const input::Pad& pad) {
    constexpr int kPorts = 4;
    constexpr int16_t kPushed = 16000;
    constexpr uint32_t kPadB = 128, kPadX = 256, kOthers = 512;  // not keys of the panel's
    struct Port {
        uint32_t down = 0;     // that count, last time
        uint32_t ignored = 0;  // down since before the panel opened
        bool open = false;     // the panel was, last time
        bool swallow = false;  // closed by a button here that is still down
    };
    static Port ports[kPorts];
    if (port < 0 || port >= kPorts) return false;
    Port& me = ports[port];

    uint32_t raw = 0;
    auto hold = [&](bool down, uint32_t bit) { raw |= down ? bit : 0; };
    hold((pad.buttons & 1) || pad.ly > kPushed, kPadUp);
    hold((pad.buttons & 2) || pad.ly < -kPushed, kPadDown);
    hold((pad.buttons & 4) || pad.lx < -kPushed, kPadLeft);
    hold((pad.buttons & 8) || pad.lx > kPushed, kPadRight);
    hold(pad.analog[0] > 30, kPadA);
    hold(pad.analog[1] > 30, kPadB);
    hold(pad.analog[2] > 30, kPadX);
    hold(pad.analog[6] > 100, kPadL);
    hold(pad.analog[7] > 100, kPadR);
    hold((pad.buttons & 0xF0) || pad.analog[3] > 30, kOthers);

    const bool open = IsOpen();
    if (open && !me.open) me.ignored = raw;
    if (!open && me.open) me.swallow = true;
    me.open = open;
    me.ignored &= raw;
    me.swallow = me.swallow && raw;
    const uint32_t down = open ? raw & ~me.ignored : 0;
    const uint32_t pressed = down & ~me.down;
    me.down = down;
    uint32_t all = 0;
    for (const Port& p : ports) all |= p.down;
    g_pad_held.store(all, std::memory_order_relaxed);
    if (pressed & kPadX) g_pad_apply = true;
    if (pressed & kPadB) Toggle();
    return open || me.swallow;
}

void Pad(int, input::Pad& pad) {
    if (IsOpen()) pad = input::Pad{.connected = pad.connected};
}

}  // namespace app::panel
