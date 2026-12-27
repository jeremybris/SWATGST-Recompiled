// The kinds of draw the game was seen to make, so their shaders are built while it starts: sdk/runtime/gpu/shader_list.h.
// shader_list.inc is written by tools/shader_list.sh and has none of the game's shaders in it, only hashes of them.
#include "gpu/shader_list.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace {

constexpr const char* kLines[] = {
#include "shader_list.inc"
};

const bool g_set = [] {
    gpu::shader_list::g_lines = kLines;
    return true;
}();

}  // namespace

// 0x100422 in 0x1003A0, which keeps one pixel shader for each different definition: esi = a new one's, as its material
// is loaded and some time before it is drawn
void SwatPixelShader(X86Context& ctx, uint8_t*) {
    gpu::shader_list::AddDefinition(static_cast<const uint32_t*>(kernel::HostPtr(ctx.esi)));
}
