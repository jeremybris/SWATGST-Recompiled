#pragma once
#include <cstddef>

// Stacks of the host's that one thread switches between by hand: Windows' fibers, ucontext on Linux.
namespace fiber {

struct Fiber;

Fiber* Own();                // the calling thread as a fiber, to switch back to
// a stack of its own that runs run(arg), which never returns; commit of its reserve bytes are there from the start.
// null when there is no memory
Fiber* Create(size_t commit, size_t reserve, void (*run)(void*), void* arg);
void Switch(Fiber* to);      // the calling fiber stands still until one switches back to it
void Delete(Fiber* fiber);   // not the calling one

}  // namespace fiber
