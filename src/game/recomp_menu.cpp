// The Recomp page: the settings of the F10 panel in the game's own Options menus, drawn with the game's own functions.
// The main menu and the pause menu are two systems, so the page has a front for each: a screen object of its own for the
// main menu, a state of its own for the pause menu. Both show one section of the settings at a time; the first row, PAGE,
// goes through the sections. The CHEATS page is the same page with the one section of cheats and no PAGE row. At the end of
// the file is QUIT TO DESKTOP, for the same two menus.
#include <algorithm>
#include <bit>
#include <cstring>
#include <string>
#include <vector>

#include "app/app.h"
#include "app/panel.h"
#include "audio/audio.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dispatch {
uint32_t HostThunk(X86Func* fn);  // sdk/runtime/cpu/dispatch.cpp: an address the game can call the function by
}

namespace {

using kernel::CallGuest;
using kernel::G;
using kernel::R32;
using kernel::W32;

uint32_t Bits(float f) { return std::bit_cast<uint32_t>(f); }

// ---- Texts ---------------------------------------------------------------------------------------------------------
// The game draws a text by the hash of its name. Hashes from kTextBase up are ours: 16-bit strings in kTextSlots slots
constexpr uint32_t kTextBase = 0xFEED0000, kTextSlots = 64, kTextLength = 256;
constexpr uint32_t kTextPtr = 0x2EBBB4;  // the game's text object
enum Slot : uint32_t { kSlotEntry, kSlotTitle, kSlotSection, kSlotHelp, kSlotLabels, kSlotValues = kSlotLabels + 24, kSlotQuit = kSlotValues + 24, kSlotQuestion, kSlotNo, kSlotYes, kSlotCheats };

uint32_t TextBlock() {
    static const uint32_t block = mem::AllocSystem(kTextSlots * kTextLength * 2);
    return block;
}

// The three pause menus each end in a row the game never shows, for its debug page; nothing else uses the row's text.
// It is QUIT TO DESKTOP now
constexpr uint32_t kDebugRow = 0xAAFC9C54;

bool Ours(uint32_t hash) { return (hash >= kTextBase && hash < kTextBase + kTextSlots) || hash == kDebugRow; }
uint32_t TextAt(uint32_t hash) { return TextBlock() + (hash == kDebugRow ? uint32_t(kSlotQuit) : hash - kTextBase) * kTextLength * 2; }

uint32_t SetText(uint32_t slot, const std::string& s) {
    uint32_t at = TextAt(kTextBase + slot);
    size_t n = std::min<size_t>(s.size(), kTextLength - 1);
    for (size_t i = 0; i < n; i++) kernel::W16(at + uint32_t(i) * 2, uint8_t(s[i]));
    kernel::W16(at + uint32_t(n) * 2, 0);
    return kTextBase + slot;
}

void SetQuitTexts() {
    static const bool done = [] {
        SetText(kSlotQuit, "QUIT TO DESKTOP");
        SetText(kSlotQuestion, "QUIT TO DESKTOP?");
        SetText(kSlotNo, "NO");
        SetText(kSlotYes, "YES");
        return true;
    }();
    (void)done;
}

// ---- The page ------------------------------------------------------------------------------------------------------

struct Shown {
    const char* label;  // the panel's
    const char* text;   // here, null for the same
    const char* help;
};
constexpr Shown kShown[] = {
    {"WIDESCREEN", nullptr, "AUTOMATIC FOLLOWS THE SHAPE OF THE WINDOW OR SCREEN"},
    {"MONITOR", nullptr, "THE MONITOR THE GAME IS SHOWN ON"},
    {"DISPLAY MODE", nullptr, "FULLSCREEN, BORDERLESS OR IN A WINDOW"},
    {"RESOLUTION", nullptr, "THE SIZE OF THE PICTURE. CHANGES APPLY AT ONCE"},
    {"RENDER RESOLUTION", nullptr, "ABOVE 100% IS SHARPER, BELOW 100% IS FASTER"},
    {"VERTICAL SYNC", nullptr, "STOPS TEARING BY WAITING FOR THE MONITOR"},
    {"HDR OUTPUT", nullptr, "FOR A MONITOR WITH WINDOWS HDR TURNED ON"},
    {"MAX FRAME RATE", nullptr, "THE MOST FRAMES SHOWN EACH SECOND"},
    {"COLOUR BLIND MODE", nullptr, "SHIFTS COLOURS THAT ARE HARD TO TELL APART"},
    {"RENDERER", nullptr, "WHAT DRAWS THE GAME. TRY ANOTHER IF THERE ARE PROBLEMS"},
    {"MSAA", nullptr, "SMOOTHS THE EDGES OF OBJECTS"},
    {"ANISOTROPIC FILTERING", "TEXTURE FILTERING", "ANISOTROPIC: KEEPS SURFACES SHARP AT AN ANGLE"},
    {"PAUSE ON FOCUS LOSS", "PAUSE IN BACKGROUND", "STOPS THE GAME WHILE ANOTHER WINDOW IS IN FRONT"},
    {"AUDIO MODE", nullptr, "HOW THE SOUND IS SENT TO THE SPEAKERS"},
    {"MOUSE SENSITIVITY", nullptr, "HOW FAST THE MOUSE TURNS THE VIEW"},
    {"INVERT MOUSE", nullptr, "MOUSE UP LOOKS DOWN"},
    {"60 FPS (ORIGINAL IS 30)", "60 FPS", "THE ORIGINAL GAME RUNS AT 30 FRAMES A SECOND"},
    {"SKIP INTRO VIDEOS", nullptr, "GOES STRAIGHT TO THE TITLE SCREEN AT THE START"},
    {"TEXTURE REPLACEMENT", nullptr, "USES THE IMAGES IN TEXTURES/REPLACEMENT"},
    {"TEXTURE DUMPING", nullptr, "SAVES THE GAME'S TEXTURES TO TEXTURES/DUMPS"},
    {"DUMP FORMAT", nullptr, "THE FILE TYPE OF THE SAVED TEXTURES"},
    {"INVINCIBILITY", nullptr, "YOU TAKE NO DAMAGE. YOUR TEAM STILL DOES"},
    {"INFINITE AMMO", nullptr, "THE MAGAZINE IS ALWAYS FULL"},
    {"AUTOMATIC FIRE", nullptr, "FOR THE TRANQUILIZER, SHOTGUN AND SNIPER RIFLE"},
    {"UNLOCK ALL MISSIONS", nullptr, "EVERY MISSION CAN BE PICKED IN SELECT MISSION"},
    {"UNLOCK ACTION MOVIES", nullptr, "THE THREE MOVIES IN EXTRAS"},
    {"EXTRA UPGRADE POINTS", nullptr, "ALWAYS 10 POINTS FOR WEAPONS. YOU KEEP WHAT YOU BUY"},
};

const Shown* Find(const std::string& label) {
    for (const Shown& s : kShown)
        if (label == s.label) return &s;
    return nullptr;
}

constexpr uint32_t kMaxRows = 11;  // PAGE and ten settings are what fits above the help line

constexpr char kCheatSection[] = "CHEATS";  // src/common/game_info.cpp

struct Page {
    bool cheats = false;                         // the CHEATS page, not the RECOMP page
    std::vector<app::panel::MenuRow> all, rows;  // every setting, and those of the section shown
    std::vector<std::string> sections;           // a section with more than fits counts again
    uint32_t section = 0;
    uint32_t age = 0;

    uint32_t Head() const { return cheats ? 0 : 1; }  // the rows above the settings: PAGE
    uint32_t Count() const { return uint32_t(rows.size()) + Head(); }
    const app::panel::MenuRow* Row(uint32_t row) const { return row >= Head() && row < Count() ? &rows[row - Head()] : nullptr; }

    void Read() {
        age = 0;
        all = app::panel::SettingsRows();
        std::erase_if(all, [this](const auto& r) { return (r.section == kCheatSection) != cheats; });
        sections.clear();
        for (const auto& r : all)
            if (sections.empty() || sections.back() != r.section) sections.push_back(r.section);
        if (section >= sections.size()) section = 0;
        rows.clear();
        for (const auto& r : all)
            if (!sections.empty() && r.section == sections[section] && Count() < kMaxRows) rows.push_back(r);
        SetText(kSlotSection, cheats ? "CHEAT CODES" : sections.empty() ? "" : sections[section]);
        if (!cheats) SetText(kSlotLabels, "PAGE");
        if (!cheats) SetText(kSlotValues, sections.empty() ? "" : sections[section] + "  " + std::to_string(section + 1) + "/" + std::to_string(sections.size()));
        for (uint32_t i = 0; i < rows.size(); i++) {
            const Shown* s = Find(rows[i].label);
            SetText(kSlotLabels + Head() + i, s && s->text ? s->text : rows[i].label);
            SetText(kSlotValues + Head() + i, rows[i].value);
        }
    }

    // the panel on F10 changes the same settings
    void Refresh() {
        if (++age >= 30) Read();
    }

    void Open(bool cheat_page);

    bool Steps(uint32_t row) const {
        const auto* r = Row(row);
        return row < Head() || (r && r->value != "NOT SUPPORTED");
    }

    void Step(uint32_t row, int step) {
        if (!Steps(row)) return;
        if (row < Head()) section = uint32_t(app::panel::Wrap(int(section), step, int(std::max<size_t>(sections.size(), 1))));
        else app::panel::StepSettingsRow(Row(row)->label, step);
        Read();
    }

    uint32_t Help(uint32_t row) const {
        const auto* r = Row(row);
        const Shown* s = r ? Find(r->label) : nullptr;
        return SetText(kSlotHelp, row >= Head() ? (s ? s->help : "") : "LEFT AND RIGHT SHOW THE OTHER SETTINGS");
    }

    void Revert();
} g_page;

// what the settings were when the page opened, for REVERT SETTINGS
struct Before {
    app::Settings settings;
    std::vector<uint32_t> options;
} g_before;

std::vector<uint32_t> GameOptions() {
    std::vector<uint32_t> now;
    for (const auto& o : app::kGame.options) now.push_back(o.flag ? uint32_t(*o.flag) : o.value ? *o.value : 0);
    return now;
}

void Page::Open(bool cheat_page) {
    cheats = cheat_page;
    section = 0;
    g_before = {app::Get(), GameOptions()};
    SetText(kSlotTitle, cheats ? "CHEATS" : "RECOMP");
    Read();
}

void Page::Revert() {
    app::Settings& s = app::Get();
    const app::Settings& b = g_before.settings;
    const bool display = s.monitor != b.monitor || s.display_mode != b.display_mode || s.width != b.width || s.height != b.height;
    s = b;
    size_t i = 0;
    for (const auto& o : app::kGame.options) {
        if (o.flag) *o.flag = g_before.options[i] != 0;
        else if (o.value) *o.value = g_before.options[i];
        i++;
    }
    audio::SetOutputMode(s.audio_output);
    if (display) app::ApplyDisplay();
    app::Save();
    Read();
}

// ---- Drawing -------------------------------------------------------------------------------------------------------
// a screen object of the game: where its rows are, which is selected and how far it has faded
constexpr uint32_t kSelected = 0x18, kCount = 0x1C, kX = 0x24, kY = 0x28, kRowHeight = 0x2C, kWidth = 0x30, kValueX = 0x34, kFade = 0x40,
                   kSlide = 0x44, kNoFade = 0x78;
enum : uint32_t { kRight = 1, kCentre = 2, kNormal = 4, kSelectedText = 0x14, kIcons = 0x4000 };

uint32_t Colour(uint32_t screen, uint32_t rgb) {
    float shown = kernel::g_base[screen + kNoFade] ? 1.0f : 1.0f - G<float>(screen + kFade);
    uint32_t alpha = uint32_t(std::clamp(shown, 0.0f, 1.0f) * 255.0f);
    return (alpha < 0x20 ? 0 : alpha << 24) | rgb;
}

// the game's drawing functions take the screen or the text object in esi, which a caller of ours expects back
struct KeepEsi {
    X86Context& ctx;
    uint32_t esi = ctx.esi;
    ~KeepEsi() { ctx.esi = esi; }
};

void DrawText(X86Context& ctx, uint32_t hash, float x, float y, uint32_t flags, float selected = 0) {
    KeepEsi keep{ctx};
    ctx.esi = R32(kTextPtr);
    CallGuest(ctx, 0xE42D0, {hash, Bits(x), Bits(y), flags, Bits(selected)});
}

void DrawHelp(X86Context& ctx, uint32_t screen, uint32_t row) {
    W32(R32(kTextPtr) + 0x4C, Colour(screen, 0xB2F3FD));
    DrawText(ctx, g_page.Help(row), 320, 384, kCentre);
}

void DrawRows(X86Context& ctx, uint32_t screen) {
    const uint32_t text = R32(kTextPtr);
    const float x = G<float>(screen + kX), y = G<float>(screen + kY), width = G<float>(screen + kWidth), value_x = G<float>(screen + kValueX);
    const float line = G<float>(screen + kRowHeight);
    ctx.eax = screen;
    CallGuest(ctx, 0xC81E0, {TextAt(kTextBase + kSlotSection), 0, 0, Bits(x), Bits(y - line + 4), Bits(width), 0});
    for (uint32_t i = 0; i < g_page.Count(); i++) {
        const bool selected = i == R32(screen + kSelected);
        const uint32_t flags = selected ? kSelectedText : kNormal;
        const float at = y + 8 + line * float(i), big = selected ? 1.0f : 0.0f;
        W32(text + 0x4C, Colour(screen, 0xB2F3FD));
        W32(text + 0x50, Colour(screen, 0x5394C0));
        W32(text + 0x54, Colour(screen, 0));
        DrawText(ctx, kTextBase + kSlotLabels + i, x + 16, at, flags, big);
        DrawText(ctx, kTextBase + kSlotValues + i, x + (value_x + width) / 2 - 8, at, flags | kCentre, big);
        if (!selected || !g_page.Steps(i)) continue;
        KeepEsi keep{ctx};
        ctx.eax = flags;
        ctx.esi = screen;
        CallGuest(ctx, 0xC90C0, {Bits(at), Bits(4.0f)});
    }
}

void DrawButtons(X86Context& ctx, uint32_t screen) {
    const float y = 422 + G<float>(screen + kSlide) * G<float>(screen + kFade);
    W32(R32(kTextPtr) + 0x4C, Colour(screen, 0xFFFFFF));
    DrawText(ctx, 0x47D85641, 592, y, kIcons | kRight);  // BACK
    DrawText(ctx, 0xA8028A75, 48, y, kIcons);            // REVERT SETTINGS
}

void PlayMove(X86Context& ctx) { CallGuest(ctx, 0xC4B00, {}); }
void PlaySelect(X86Context& ctx) { CallGuest(ctx, 0xC4A60, {}); }

// ---- Main menu -----------------------------------------------------------------------------------------------------
// 0xC2E90 makes the next screen from its id, through a table up to 0x1D. The page's own id is kPageId; the Options list
// leads to it with another, as a row's id is also where the row finds its text: [id*4 + 0x2CBD78]
constexpr uint32_t kGameSelectId = 0, kOptionsId = 5, kPageId = 30, kQuitPageId = 31, kRowTexts = 0x2CBD78, kPlayers = 0x2C0331, kSavedSelection = 0x2E3498;
constexpr uint32_t kAudioVideoTable = 0x2A47B8, kTableEntries = 39;

uint32_t RowId(uint32_t text) {
    uint32_t at = mem::AllocSystem(16);
    W32(at, text);
    return (at - kRowTexts) / 4;
}

uint32_t EntryId() {
    static const uint32_t id = RowId(SetText(kSlotEntry, "RECOMP"));
    return id;
}

uint32_t CheatsEntryId() {
    static const uint32_t id = RowId(SetText(kSlotCheats, "CHEATS"));
    return id;
}

uint32_t NoId() {
    static const uint32_t id = RowId(kTextBase + kSlotNo);
    return id;
}

uint32_t YesId() {
    static const uint32_t id = RowId(kTextBase + kSlotYes);
    return id;
}

bool Joined(X86Context& ctx, uint32_t arg) { return uint8_t(R32(ctx.esp + 4 + arg * 4)) < kernel::g_base[kPlayers]; }

void ScreenId(X86Context& ctx, uint8_t*) { kernel::Return(ctx, kPageId, 0); }

void ScreenEnter(X86Context& ctx, uint8_t*) {
    const uint32_t screen = ctx.ecx;
    g_page.Open(g_page.cheats);
    kernel::g_base[kSavedSelection + kPageId] = 0xFF;
    W32(screen + kSelected, g_page.Head());
    W32(screen + kCount, g_page.Count());
    kernel::Return(ctx, 0, 0);
}

void ScreenStep(X86Context& ctx, int step) {
    const uint32_t screen = ctx.ecx;
    if (Joined(ctx, 0)) {
        PlayMove(ctx);
        g_page.Step(R32(screen + kSelected), step);
        W32(screen + kCount, g_page.Count());
    }
    kernel::Return(ctx, 0, 1);
}
void ScreenLeft(X86Context& ctx, uint8_t*) { ScreenStep(ctx, -1); }
void ScreenRight(X86Context& ctx, uint8_t*) { ScreenStep(ctx, 1); }

void ScreenButton(X86Context& ctx, uint8_t*) {
    constexpr uint32_t kY = 4;
    if (Joined(ctx, 1) && R32(ctx.esp + 4) == kY) {
        PlaySelect(ctx);
        g_page.Revert();
    }
    kernel::Return(ctx, 0, 2);
}

void ScreenDraw(X86Context& ctx, uint8_t*) {
    const uint32_t screen = ctx.ecx;
    g_page.Refresh();
    W32(screen + kCount, g_page.Count());
    DrawRows(ctx, screen);
    DrawHelp(ctx, screen, R32(screen + kSelected));
    DrawButtons(ctx, screen);
    kernel::Return(ctx, 0, 0);
}

uint32_t ScreenTable() {
    static const uint32_t table = [] {
        uint32_t at = mem::AllocSystem(kTableEntries * 4);
        for (uint32_t i = 0; i < kTableEntries; i++) W32(at + i * 4, R32(kAudioVideoTable + i * 4));
        W32(at + 0x1C, dispatch::HostThunk(ScreenId));
        W32(at + 0x28, dispatch::HostThunk(ScreenEnter));
        W32(at + 0x40, dispatch::HostThunk(ScreenLeft));
        W32(at + 0x44, dispatch::HostThunk(ScreenRight));
        W32(at + 0x78, dispatch::HostThunk(ScreenButton));
        W32(at + 0x80, R32(at + 0x84));  // the page has no question of its own to close first: true
        W32(at + 0x88, R32(at + 0x84));
        W32(at + 0x8C, dispatch::HostThunk(ScreenDraw));
        return at;
    }();
    return table;
}

// the question behind QUIT TO DESKTOP: a list like Options, of NO and YES
constexpr uint32_t kOptionsTable = 0x2A40D8, kListSelected = 0x10;

void QuitId(X86Context& ctx, uint8_t*) { kernel::Return(ctx, kQuitPageId, 0); }

void QuitEnter(X86Context& ctx, uint8_t*) {
    kernel::g_base[kSavedSelection + kQuitPageId] = 0xFF;
    W32(ctx.ecx + kListSelected, 0);
    kernel::Return(ctx, 0, 0);
}

void QuitDraw(X86Context& ctx, uint8_t*) {
    const uint32_t screen = ctx.ecx;
    KeepEsi keep{ctx};
    CallGuest(ctx, 0xC7810, {});  // the rows
    ctx.eax = 1;
    ctx.edx = screen;
    CallGuest(ctx, 0xC8050, {0xDCE887B0, Bits(592), Bits(422)});  // SELECT, BACK
    kernel::Return(ctx, 0, 0);
}

uint32_t QuitTable() {
    static const uint32_t table = [] {
        uint32_t at = mem::AllocSystem(kTableEntries * 4);
        for (uint32_t i = 0; i < kTableEntries; i++) W32(at + i * 4, R32(kOptionsTable + i * 4));
        W32(at + 0x1C, dispatch::HostThunk(QuitId));
        W32(at + 0x28, dispatch::HostThunk(QuitEnter));
        W32(at + 0x8C, dispatch::HostThunk(QuitDraw));
        return at;
    }();
    return table;
}

constexpr uint32_t kNew = 0x21AED8;

uint32_t MakeScreen(X86Context& ctx, uint32_t constructor, uint32_t size) {
    ctx.eax = CallGuest(ctx, kNew, {size});
    return ctx.eax ? CallGuest(ctx, constructor, {}) : 0;
}

}  // namespace

// 0xC2EDF in 0xC2E90, the change of screen: eax = the next screen's id. True: eax = the screen made here
bool SwatNextScreen(X86Context& ctx, uint8_t*) {
    if (ctx.eax == kOptionsId) {
        // the game's list with two rows more behind its four
        uint32_t screen = MakeScreen(ctx, 0xE1FB0, 0xF0);
        if (!screen) return false;
        W32(screen + 0xE0, EntryId());
        W32(screen + 0xE4, CheatsEntryId());
        W32(screen + 0x14, 6);
        G<float>(screen + kY) = 288;
        G<float>(screen + kRowHeight) = 20;
        ctx.eax = screen;
        return true;
    }
    if (ctx.eax == EntryId() || ctx.eax == CheatsEntryId() || ctx.eax == kPageId) {
        if (ctx.eax != kPageId) g_page.cheats = ctx.eax == CheatsEntryId();
        uint32_t screen = MakeScreen(ctx, 0xE22C0, 0xF0);  // as AUDIO / VIDEO
        if (!screen) return false;
        W32(screen, ScreenTable());
        W32(screen + 0x14, 1);
        W32(screen + 0x20, 0);
        W32(screen + 0x70, kTextBase + kSlotTitle);
        G<float>(screen + kValueX) = 256;
        ctx.eax = screen;
        return true;
    }
    if (ctx.eax == kQuitPageId) {
        uint32_t screen = MakeScreen(ctx, 0xE1FB0, 0xF0);
        if (!screen) return false;
        SetQuitTexts();
        W32(screen, QuitTable());
        W32(screen + 0xD0, NoId());
        W32(screen + 0xD4, YesId());
        W32(screen + 0x14, 2);
        W32(screen + 0x70, kTextBase + kSlotQuestion);
        G<float>(screen + kY) = 200;
        ctx.eax = screen;
        return true;
    }
    if (ctx.eax == YesId()) app::Quit();  // as the window's close button; GAME SELECT is there until it has gone
    if (ctx.eax == YesId() || ctx.eax == NoId()) ctx.eax = kGameSelectId;
    return false;
}

// ---- The game's texts by hash: esi = the text object -----------------------------------------------------------------

// draws one (hash, x, y, flags, scale), returns the height past its first line
X86_EXTERN_FUNC(__imp__sub_000E42D0);
X86_FUNC(sub_000E42D0) {
    const uint32_t hash = R32(ctx.esp + 4);
    if (!Ours(hash)) return __imp__sub_000E42D0(ctx, base);
    const uint32_t sp = ctx.esp;
    ctx.ecx = TextAt(hash);
    kernel::Return(ctx, CallGuest(ctx, 0xE4460, {ctx.esi, R32(sp + 8), R32(sp + 12), R32(sp + 16), R32(sp + 20)}), 5);
}

// the string (hash)
X86_EXTERN_FUNC(__imp__sub_000E4240);
X86_FUNC(sub_000E4240) {
    const uint32_t hash = R32(ctx.esp + 4);
    if (!Ours(hash)) return __imp__sub_000E4240(ctx, base);
    kernel::Return(ctx, TextAt(hash), 1);
}

// its width in xmm0 (hash, scale)
X86_EXTERN_FUNC(__imp__sub_000E4CF0);
X86_FUNC(sub_000E4CF0) {
    const uint32_t hash = R32(ctx.esp + 4);
    if (!Ours(hash)) return __imp__sub_000E4CF0(ctx, base);
    ctx.xmm[1].f[0] = G<float>(ctx.esp + 8);
    ctx.ecx = TextAt(hash);
    ctx.edx = ctx.esi;
    CallGuest(ctx, 0xE4E20, {});
    kernel::Return(ctx, 0, 2);
}

// ---- Pause menu ----------------------------------------------------------------------------------------------------
// A machine of named states. A state: its table, then the record the game's drawing of a page reads (0x97740). The tables
// are {delete, enter, update (machine), draw (time), leave}; update returns the name of the next state or 0
namespace {

constexpr uint32_t kHud = 0x2E31B4, kNameOptions = 0x2BEDF4;
constexpr uint32_t kRecord = 8, kStateX = 0x18, kNext = 0x34, kCheats = 0x38, kStateSize = 0x40;
constexpr uint32_t kRowSize = 0x20;
enum Button : uint32_t { kButtonBack = 1, kButtonRevert = 2, kButtonUp = 4, kButtonDown = 5, kButtonLeft = 6, kButtonRight = 7 };

uint32_t Name(const char* name) {
    const uint32_t size = uint32_t(std::strlen(name)) + 1, at = mem::AllocSystem(size);
    std::memcpy(kernel::HostPtr(at), name, size);
    return at;
}

uint32_t PageName(bool cheats) {
    static const uint32_t recomp = Name("recompOptions"), cheat = Name("cheatOptions");
    return cheats ? cheat : recomp;
}

// {type, label, texts of the values, the value, its largest, its least, ...}: type 1 is a byte that picks a text
uint32_t PauseRows() {
    static const uint32_t rows = mem::AllocSystem(kMaxRows * kRowSize + kMaxRows * 4 + 4);
    const uint32_t texts = rows + kMaxRows * kRowSize, zero = texts + kMaxRows * 4;
    for (uint32_t i = 0; i < kMaxRows; i++) {
        const uint32_t row = rows + i * kRowSize, value[] = {1, kTextBase + kSlotLabels + i, texts + i * 4, zero, g_page.Steps(i), 0};
        for (uint32_t k = 0; k < std::size(value); k++) W32(row + k * 4, value[k]);
        W32(texts + i * 4, kTextBase + kSlotValues + i);
    }
    return rows;
}

void FillRecord(uint32_t state) {
    const uint32_t record = state + kRecord;
    W32(record, R32(state + 4));
    W32(record + 4, g_page.Count());
    W32(record + 8, PauseRows());
    W32(record + 0xC, kTextBase + kSlotSection);
}

void StateEnter(X86Context& ctx, uint8_t*) {
    const uint32_t state = ctx.ecx;
    g_page.Open(R32(state + kCheats));
    W32(state + 4, g_page.Head());
    W32(state + kNext, 0);
    FillRecord(state);
    kernel::Return(ctx, 0, 0);
}

bool Pressed(X86Context& ctx, uint32_t pad, uint32_t button) {
    const uint32_t input = CallGuest(ctx, 0x85D10, {});
    ctx.ecx = input;
    return CallGuest(ctx, R32(R32(input) + 0x10), {pad, button}) & 0xFF;
}

void StateUpdate(X86Context& ctx, uint8_t*) {
    const uint32_t state = ctx.ecx, owner = R32(R32(ctx.esp + 4) + 8);
    const uint32_t pad = R32(owner + (R32(owner + 0x10C) + 3) * 0x18);
    if (uint32_t next = R32(state + kNext)) {  // faded out yet?
        ctx.ecx = R32(kHud);
        const bool gone = CallGuest(ctx, R32(R32(ctx.ecx) + 0xA8), {0}) & 0xFF;
        return kernel::Return(ctx, gone ? next : 0, 1);
    }
    const uint32_t row = R32(state + 4), count = g_page.Count();
    if (Pressed(ctx, pad, kButtonBack)) {
        W32(state + kNext, R32(kNameOptions));
        PlaySelect(ctx);
    } else if (Pressed(ctx, pad, kButtonRevert)) {
        g_page.Revert();
        PlaySelect(ctx);
    } else if (const int move = int(Pressed(ctx, pad, kButtonDown)) - int(Pressed(ctx, pad, kButtonUp))) {
        W32(state + 4, uint32_t(app::panel::Wrap(int(row), move, int(count))));
        PlayMove(ctx);
    } else if (const int step = int(Pressed(ctx, pad, kButtonRight)) - int(Pressed(ctx, pad, kButtonLeft))) {
        g_page.Step(row, step);
        PlayMove(ctx);
    }
    kernel::Return(ctx, 0, 1);
}

void StateDraw(X86Context& ctx, uint8_t*) {
    const uint32_t state = ctx.ecx, hud = R32(kHud), table = R32(hud);
    float time = G<float>(R32(ctx.esp + 4));
    g_page.Refresh();
    FillRecord(state);
    if (R32(state + kNext)) {
        time = -time;
    } else {
        ctx.ecx = hud;
        CallGuest(ctx, R32(table + 0xA0), {1});
    }
    ctx.ecx = hud;
    CallGuest(ctx, R32(table + 0xB8), {state + kRecord, Bits(time)});
    DrawHelp(ctx, hud, R32(state + 4));
    kernel::Return(ctx, 0, 1);
}

uint32_t StateTable() {
    static const uint32_t table = [] {
        constexpr uint32_t kDelete = 0x95120, kNothing = 0xF41B0;
        const uint32_t entries[] = {kDelete, dispatch::HostThunk(StateEnter), dispatch::HostThunk(StateUpdate), dispatch::HostThunk(StateDraw), kNothing};
        uint32_t at = mem::AllocSystem(sizeof(entries));
        for (uint32_t i = 0; i < std::size(entries); i++) W32(at + i * 4, entries[i]);
        return at;
    }();
    return table;
}

}  // namespace

// Makes the pause menu's "options" state, in each of the three places that fill a machine (esi) with its states. The states
// of the two pages go in with it
X86_EXTERN_FUNC(__imp__sub_0008ED20);
X86_FUNC(sub_0008ED20) {
    __imp__sub_0008ED20(ctx, base);
    const uint32_t options = ctx.eax, machine = ctx.esi;
    for (const bool cheats : {false, true}) {
        const uint32_t state = CallGuest(ctx, kNew, {kStateSize});
        if (!state) break;
        std::memset(kernel::HostPtr(state), 0, kStateSize);
        W32(state, StateTable());
        W32(state + kCheats, cheats);
        const float box[] = {48, 100, 544, 256};  // x, y, width, where the values start
        for (uint32_t i = 0; i < std::size(box); i++) G<float>(state + kStateX + i * 4) = box[i];
        static const uint32_t pair = mem::AllocSystem(8);
        W32(pair, PageName(cheats));
        W32(pair + 4, state);
        ctx.ecx = machine;
        CallGuest(ctx, R32(R32(machine) + 4), {pair});
    }
    ctx.eax = options;
}

// 0x8D665 in 0x8D650, the drawing of the pause menu's Options (ecx = the state): its list, two rows longer
void SwatPauseOptions(X86Context& ctx, uint8_t*) {
    static const uint32_t list = [] {
        uint32_t at = mem::AllocSystem(16);
        W32(at, R32(0x291A5C));
        W32(at + 4, R32(0x291A60));
        W32(at + 8, SetText(kSlotEntry, "RECOMP"));
        W32(at + 12, SetText(kSlotCheats, "CHEATS"));
        return at;
    }();
    W32(ctx.ecx + 0x10, list);
    W32(ctx.ecx + 0xC, 4);
}

// 0x8D959 in 0x8D6C0, down: eax = the new row, past what the game takes for the last
bool SwatPauseDown(X86Context& ctx, uint8_t*) {
    W32(ctx.edi + 4, std::min(ctx.eax, 3u));
    return true;
}

// 0x8DA33 in 0x8D6C0, a row picked: eax = the row, edi = the state
bool SwatPausePick(X86Context& ctx, uint8_t*) {
    if (ctx.eax != 2 && ctx.eax != 3) return false;
    W32(ctx.edi + 0x20, PageName(ctx.eax == 3));
    return true;
}

// ---- Widescreen while the game runs ----------------------------------------------------------------------------------
// The width over the height of an area of the screen (ecx), which the cameras ask for each frame: its size times a pixel's
// shape. The game settles that shape at its start from the console's setting; here it follows the setting
X86_EXTERN_FUNC(__imp__sub_00114340);
X86_FUNC(sub_00114340) {
    constexpr uint32_t kRenderer = 0x2EBC08, kScreen = 0x20, kParent = 4, kPixelShape = 0x18;
    uint32_t root = ctx.ecx;
    for (int i = 0; i < 8 && R32(root + kParent); i++) root = R32(root + kParent);
    const uint32_t renderer = R32(kRenderer);
    if (renderer && root == R32(renderer + kScreen)) G<float>(ctx.ecx + kPixelShape) = app::Widescreen() ? 4.0f / 3.0f : 1.0f;
    __imp__sub_00114340(ctx, base);
}

// ---- Quit to desktop -------------------------------------------------------------------------------------------------
// GAME SELECT: an eighth row
namespace {
constexpr uint32_t kGameSelectRows = 7;
}

// its enter (ecx = the screen), which sets the number of rows
X86_EXTERN_FUNC(__imp__sub_000CF0E0);
X86_FUNC(sub_000CF0E0) {
    const uint32_t screen = ctx.ecx;
    __imp__sub_000CF0E0(ctx, base);
    SetQuitTexts();
    W32(screen + kCount, kGameSelectRows + 1);
}

// 0xCF3F2 in its drawing, 0xCF260: ebp = the row, edx = its text from the game's table of seven
void SwatGameSelectText(X86Context& ctx, uint8_t*) {
    if (ctx.ebp == kGameSelectRows) ctx.edx = kTextBase + kSlotQuit;
}

// a row picked (ecx = the screen). The game's own does nothing for a row past its seven but note who picked
X86_EXTERN_FUNC(__imp__sub_000CF4B0);
X86_FUNC(sub_000CF4B0) {
    const uint32_t screen = ctx.ecx;
    if (R32(screen + kSelected) == kGameSelectRows && G<float>(screen + kFade) == 0) {
        PlaySelect(ctx);
        ctx.eax = kQuitPageId;
        CallGuest(ctx, 0xC4A30, {});  // the screen to go to
        ctx.ecx = screen;
    }
    __imp__sub_000CF4B0(ctx, base);
}

// The pause menus, of a mission, of a co-op mission and of a deathmatch: made with a row more, the debug row
X86_EXTERN_FUNC(__imp__sub_0009CEF0);
X86_FUNC(sub_0009CEF0) {
    __imp__sub_0009CEF0(ctx, base);
    SetQuitTexts();
    if (ctx.eax) W32(ctx.eax + 4, 6);
}

X86_EXTERN_FUNC(__imp__sub_0009D100);
X86_FUNC(sub_0009D100) {
    __imp__sub_0009D100(ctx, base);
    SetQuitTexts();
    if (ctx.eax) W32(ctx.eax + 4, 5);
}

X86_EXTERN_FUNC(__imp__sub_00094F60);
X86_FUNC(sub_00094F60) {
    __imp__sub_00094F60(ctx, base);
    SetQuitTexts();
    if (ctx.eax) W32(ctx.eax + 8, 5);
}

// The debug row picked: on to what EXIT MISSION does, which asks its question
bool SwatPauseQuit(X86Context&, uint8_t*) { return true; }

// The question just set, esi = who asks: ours for our row
namespace {
void Ask(uint32_t asker) { W32(asker + 0xC8, kTextBase + kSlotQuestion); }
}
void SwatPauseAskMission(X86Context& ctx, uint8_t*) {
    if (R32(ctx.ebp + 8 + R32(ctx.ebp + 0x24) * 4) == 5) Ask(ctx.esi);
}
void SwatPauseAskCoop(X86Context& ctx, uint8_t*) {
    if (R32(ctx.ebx + 8) == 4) Ask(ctx.esi);
}
void SwatPauseAskMatch(X86Context& ctx, uint8_t*) {
    if (R32(ctx.ebx + 4) == 4) Ask(ctx.esi);
}

// Answered with YES, eax = what the row does: the game goes on to do nothing for ours. The state waits for no answer any more
void SwatPauseYesMission(X86Context& ctx, uint8_t*) {
    if (ctx.eax != 5) return;
    W32(ctx.ebp + 0x28, 0);
    app::Quit();
}
void SwatPauseYesSplit(X86Context& ctx, uint8_t*) {
    if (ctx.eax != 4) return;
    W32(ctx.ebx + 0xC, 0);
    app::Quit();
}
