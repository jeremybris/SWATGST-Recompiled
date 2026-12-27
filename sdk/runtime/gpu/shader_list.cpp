// local change (SWAT port): see shader_list.h
#include "gpu/shader_list.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

#include "core/log.h"
#include "core/open_file.h"

namespace gpu::shader_list {

static_assert(std::is_trivially_copyable_v<Entry> && alignof(PsoKey) == 8);

namespace {

constexpr size_t kDefWords = 0xF0 / 4;
// D3DPIXELSHADERDEF, in words
constexpr size_t kDefAlphaIn = 0, kDefAbcd = 8, kDefEfg = 9, kDefAlphaOut = 26, kDefRgbIn = 34, kDefCompare = 42,
                 kDefRgbOut = 45, kDefCount = 53, kDefDotMapping = 55, kDefInputTexture = 56;

struct List {
    std::mutex lock;
    bool read = false;
    std::vector<Entry> waiting, known;
    std::unordered_map<uint64_t, std::vector<uint32_t>> programs;
    std::unordered_map<uint64_t, PixelKey> definitions;
    std::unordered_set<uint64_t> wanted;  // definitions
};
// never freed: build threads may still run when the process exits
List& L() {
    static List* l = new List;
    return *l;
}
std::atomic<size_t> g_known{0};

uint64_t Join(const uint32_t v[2]) { return v[0] | uint64_t(v[1]) << 32; }
void Split(uint64_t v, uint32_t out[2]) {
    out[0] = uint32_t(v);
    out[1] = uint32_t(v >> 32);
}

// the words of k that MakePixelKey takes from a definition, all else 0
PixelKey Combiners(const PixelKey& k) {
    PixelKey c;
    std::memset(&c, 0, sizeof(c));
    c.count = k.count;
    std::copy(std::begin(k.rgb_in), std::end(k.rgb_in), c.rgb_in);
    std::copy(std::begin(k.rgb_out), std::end(k.rgb_out), c.rgb_out);
    std::copy(std::begin(k.a_in), std::end(k.a_in), c.a_in);
    std::copy(std::begin(k.a_out), std::end(k.a_out), c.a_out);
    c.final_abcd = k.final_abcd;
    c.final_efg = k.final_efg;
    c.dot_mapping = k.dot_mapping;
    c.input_texture = k.input_texture;
    c.compare_mode = k.compare_mode;
    return c;
}

PixelKey CombinersOf(const uint32_t* def) {
    PixelKey c;
    std::memset(&c, 0, sizeof(c));
    c.count = def[kDefCount];
    for (uint32_t i = 0; i < std::min<uint32_t>(c.count & 0xFF, 8); i++) {
        c.a_in[i] = def[kDefAlphaIn + i];
        c.a_out[i] = def[kDefAlphaOut + i];
        c.rgb_in[i] = def[kDefRgbIn + i];
        c.rgb_out[i] = def[kDefRgbOut + i];
    }
    c.final_abcd = def[kDefAbcd];
    c.final_efg = def[kDefEfg];
    c.dot_mapping = def[kDefDotMapping];
    c.input_texture = def[kDefInputTexture];
    c.compare_mode = def[kDefCompare];
    return c;
}

void PutBack(PixelKey& k, const PixelKey& c) {
    k.count = c.count;
    std::copy(std::begin(c.rgb_in), std::end(c.rgb_in), k.rgb_in);
    std::copy(std::begin(c.rgb_out), std::end(c.rgb_out), k.rgb_out);
    std::copy(std::begin(c.a_in), std::end(c.a_in), k.a_in);
    std::copy(std::begin(c.a_out), std::end(c.a_out), k.a_out);
    k.final_abcd = c.final_abcd;
    k.final_efg = c.final_efg;
    k.dot_mapping = c.dot_mapping;
    k.input_texture = c.input_texture;
    k.compare_mode = c.compare_mode;
}

uint64_t HashOf(const PixelKey& combiners) { return Hash(&combiners, sizeof(combiners)) | 1; }
uint64_t HashOf(const std::vector<uint32_t>& program) { return Hash(program.data(), program.size() * 4) | 1; }

// a line: words in hex with a space between, a run of n zeroes as zN
bool Parse(const char* line, Entry& e) {
    uint32_t words[sizeof(Entry) / 4] = {};
    size_t n = 0;
    for (const char* p = line; *p;) {
        char* end;
        if (*p == ' ') { p++; continue; }
        if (*p == 'z') {
            n += std::strtoul(p + 1, &end, 10);
        } else {
            uint32_t v = uint32_t(std::strtoul(p, &end, 16));
            if (n < std::size(words)) words[n] = v;
            n++;
        }
        if (end == p) return false;
        p = end;
    }
    if (n != std::size(words)) return false;
    std::memcpy(static_cast<void*>(&e), words, sizeof(e));
    return true;
}

std::string Line(const Entry& e) {
    uint32_t words[sizeof(Entry) / 4];
    std::memcpy(words, &e, sizeof(e));
    std::string s;
    for (size_t i = 0; i < std::size(words);) {
        size_t run = i;
        while (run < std::size(words) && !words[run]) run++;
        char text[16];
        if (run > i) std::snprintf(text, sizeof(text), "z%zu", run - i), i = run;
        else std::snprintf(text, sizeof(text), "%x", words[i++]);
        if (!s.empty()) s += ' ';
        s += text;
    }
    return s;
}

void Read(List& l) {
    if (l.read) return;
    l.read = true;
    size_t bad = 0;
    for (const char* line : g_lines) {
        Entry e;
        if (!Parse(line, e)) { bad++; continue; }
        l.waiting.push_back(e);
        if (uint64_t c = Join(e.combiners)) l.wanted.insert(c);
    }
    // made for other fields: harmless, those shaders are built when they are drawn
    if (bad) LOGR("Shader list: %zu lines do not fit this version", bad);
}

// entries whose parts have all turned up
void Sort(List& l) {
    std::erase_if(l.waiting, [&](const Entry& e) {
        uint64_t p = Join(e.program), c = Join(e.combiners);
        if ((p && !l.programs.count(p)) || (c && !l.definitions.count(c))) return false;
        l.known.push_back(e);
        return true;
    });
    g_known = l.known.size();
}

void AddDefinition(List& l, const uint32_t* def) {
    PixelKey c = CombinersOf(def);
    uint64_t h = HashOf(c);
    if (l.wanted.erase(h)) l.definitions.emplace(h, c);
}

}  // namespace

bool Recording() {
    static const char* const file = std::getenv("XBE_SHADER_LIST");
    return file != nullptr;
}

void Record(const State& s, const Assembled& a, const DrawShaders& sh, const PixelKey& pk, const PsoKey& k) {
    Entry e;
    std::memset(static_cast<void*>(&e), 0, sizeof(e));
    if (sh.prog) Split(s.vs->hash, e.program);
    else e.fixed = sh.fk;
    Split(a.decode, e.decode);
    e.regs = a.regs;
    e.pretransformed = a.pretransformed;
    e.quad = sh.quad;
    e.sprite = sh.sprite;
    std::memcpy(&e.pixel, &pk, sizeof(pk));
    if (pk.programmable) {
        Split(HashOf(Combiners(pk)), e.combiners);
        PixelKey none;
        std::memset(&none, 0, sizeof(none));
        PutBack(e.pixel, none);
    }
    std::memcpy(&e.pso, &k, sizeof(k));
    e.pso.vs = e.pso.ps = 0;
    static std::unordered_set<uint64_t> seen;
    if (!seen.insert(Hash(&e, sizeof(e))).second) return;
    if (FILE* f = OpenFile(std::getenv("XBE_SHADER_LIST"), "ab")) {
        std::fprintf(f, "%s\n", Line(e).c_str());
        std::fclose(f);
    }
}

void AddProgram(const std::vector<uint32_t>& program) {
    if (g_lines.empty() || program.empty()) return;
    List& l = L();
    std::lock_guard lock(l.lock);
    Read(l);
    if (l.programs.emplace(HashOf(program), program).second) Sort(l);
}

void AddDefinition(const uint32_t* def) {
    if (g_lines.empty()) return;
    List& l = L();
    std::lock_guard lock(l.lock);
    Read(l);
    size_t before = l.definitions.size();
    AddDefinition(l, def);
    if (l.definitions.size() == before) return;
    Sort(l);
    LOGI("Shader list: %zu ready, %zu waiting", l.known.size(), l.waiting.size());
}

void FindDefinitions(const void* memory, size_t bytes) {
    if (g_lines.empty()) return;
    List& l = L();
    std::lock_guard lock(l.lock);
    Read(l);
    const auto* words = static_cast<const uint32_t*>(memory);
    size_t n = bytes / 4;
    for (size_t i = 0; i + kDefWords <= n && !l.wanted.empty(); i++) {
        // 1 to 8 stages, the flags above them in bits 8, 12 and 16
        uint32_t count = words[i + kDefCount];
        if (count & ~0x1110Fu || (count & 0xF) - 1 > 7) continue;
        AddDefinition(l, words + i);
    }
    Sort(l);
    LOGR("Shader list: %zu ready, %zu waiting, %zu pixel shaders not found yet", l.known.size(), l.waiting.size(), l.wanted.size());
}

size_t Known() { return g_known; }

std::vector<Entry> KnownFrom(size_t first) {
    List& l = L();
    std::lock_guard lock(l.lock);
    return {l.known.begin() + ptrdiff_t(std::min(first, l.known.size())), l.known.end()};
}

std::string EntryVertexHlsl(const Entry& e) {
    State s;
    Assembled a;
    DrawShaders sh;
    a.regs = uint16_t(e.regs);
    a.decode = Join(e.decode);
    a.pretransformed = e.pretransformed != 0;
    sh.sprite = e.sprite != 0;
    sh.fk = e.fixed;
    if (uint64_t p = Join(e.program)) {
        sh.prog = true;
        s.vs = std::make_shared<VertexShader>();
        List& l = L();
        std::lock_guard lock(l.lock);
        s.vs->program = l.programs.at(p);
    }
    std::string src = ReversedDepthHlsl(VertexHlsl(s, a, sh));
    return e.quad ? QuadHlsl(std::move(src)) : src;
}

std::string EntryPixelHlsl(const Entry& e) {
    PixelKey k = e.pixel;
    if (uint64_t c = Join(e.combiners)) {
        List& l = L();
        std::lock_guard lock(l.lock);
        PutBack(k, l.definitions.at(c));
    }
    return PixelHlsl(k);
}

}  // namespace gpu::shader_list
