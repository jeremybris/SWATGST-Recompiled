// local change (SWAT port): the shaders a title is known to draw with, built while it starts instead of when it first
// draws them, which holds the picture until they are done.
//
// The list has no shader of the title's in it. A line says how a draw used one (vertex layout, blending, textures...) and
// names the vertex program and the pixel shader definition by a hash; both come from the player's own copy, the programs
// as the title makes them and the definitions from its image in memory.
#pragma once
#include <cstdint>
#include <span>
#include <vector>

#include "gpu/backend_common.h"

namespace gpu::shader_list {

// everything a draw's shaders and pipeline are made from. All 32 bit words, so no padding: a line is its bytes
struct Entry {
    uint32_t program[2] = {};    // hash of the vertex program, 0 the fixed function
    uint32_t combiners[2] = {};  // hash of the pixel shader's definition, 0 the fixed function
    uint32_t decode[2] = {};
    uint32_t regs = 0;
    uint32_t pretransformed = 0;
    uint32_t quad = 0;
    uint32_t sprite = 0;
    FixedKey fixed;
    PixelKey pixel;  // without the definition's words
    PsoKey pso;      // without the shaders' hashes
};

// the title's list, lines of hex; set before the renderer starts
inline std::span<const char* const> g_lines;

// XBE_SHADER_LIST=<file> in the environment: writes a line for each new kind of draw there
bool Recording();
void Record(const State& s, const Assembled& a, const DrawShaders& sh, const PixelKey& pk, const PsoKey& k);

void AddProgram(const std::vector<uint32_t>& program);  // a vertex program the title made
void AddDefinition(const uint32_t* def);                // a D3DPIXELSHADERDEF it uses
void FindDefinitions(const void* memory, size_t bytes); // looks for those the list names

// the entries whose shaders are known, from the first'th on; they only grow
size_t Known();
std::vector<Entry> KnownFrom(size_t first);

// the HLSL of an entry KnownFrom gave
std::string EntryVertexHlsl(const Entry& e);
std::string EntryPixelHlsl(const Entry& e);

}  // namespace gpu::shader_list
