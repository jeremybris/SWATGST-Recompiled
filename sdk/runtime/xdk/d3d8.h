#pragma once
#include <mutex>

#include "gpu/state.h"

namespace d3d {

gpu::State& State();
std::recursive_mutex& Lock();
// n values for the render hooks' Command, reached in order with the draws made before and after
void Post(uint32_t id, const float* p = nullptr, uint32_t n = 0);

// local change (SWAT port): draws the primitives a title has pushed itself so far, for a hook after its own end command:
// the states it sets next are not theirs
void RunPushed();
// local change (SWAT port): deletes the shader whose object is at this address, for a title whose inlined DeleteVertexShader
// and DeletePixelShader hand the object to XMemFree themselves; false when it is no shader of the host's
bool FreeShader(uint32_t object);
}  // namespace d3d
