#include "game/host_fiber.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cxxabi.h>
#include <sys/mman.h>
#include <ucontext.h>
#include <unistd.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#endif

namespace fiber {

#ifdef _WIN32
// a Fiber is what Windows calls one

Fiber* Own() {
    void* own = IsThreadAFiber() ? GetCurrentFiber() : ConvertThreadToFiberEx(nullptr, FIBER_FLAG_FLOAT_SWITCH);
    return static_cast<Fiber*>(own);
}

Fiber* Create(size_t commit, size_t reserve, void (*run)(void*), void* arg) {
    return static_cast<Fiber*>(CreateFiberEx(commit, reserve, FIBER_FLAG_FLOAT_SWITCH, run, arg));
}

void Switch(Fiber* to) { SwitchToFiber(to); }
void Delete(Fiber* fiber) { DeleteFiber(fiber); }
#else

struct Fiber {
    ucontext_t context;
    void* memory = nullptr;  // null for a thread's own stack
    size_t bytes = 0;
    void (*run)(void*) = nullptr;
    void* arg = nullptr;
    // the exceptions being handled on this stack, which the C++ runtime keeps by thread: __cxa_eh_globals
    struct {
        void* caught;
        unsigned int uncaught;
    } exceptions{};
};

namespace {

thread_local Fiber* t_now = nullptr;

// makecontext passes ints alone, so the fiber comes in two halves
void Enter(unsigned int high, unsigned int low) {
    auto* f = reinterpret_cast<Fiber*>(uintptr_t(high) << 32 | low);
    f->run(f->arg);
    std::abort();
}

}  // namespace

Fiber* Own() {
    if (!t_now) t_now = new Fiber;
    return t_now;
}

// the pages come as they are touched; the lowest one stays out of reach, so running over the end is a fault
Fiber* Create(size_t, size_t reserve, void (*run)(void*), void* arg) {
    const size_t page = size_t(sysconf(_SC_PAGESIZE));
    const size_t bytes = reserve + page;
    void* memory = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_STACK, -1, 0);
    if (memory == MAP_FAILED) return nullptr;
    mprotect(memory, page, PROT_NONE);
    Fiber* f = new Fiber;
    f->memory = memory;
    f->bytes = bytes;
    f->run = run;
    f->arg = arg;
    getcontext(&f->context);
    f->context.uc_stack.ss_sp = memory;
    f->context.uc_stack.ss_size = bytes;
    f->context.uc_link = nullptr;
    const auto at = reinterpret_cast<uintptr_t>(f);
    makecontext(&f->context, reinterpret_cast<void (*)()>(Enter), 2, unsigned(at >> 32), unsigned(at));
    return f;
}

void Switch(Fiber* to) {
    Fiber* from = Own();
    void* globals = abi::__cxa_get_globals();
    static_assert(sizeof(from->exceptions) == 16);
    std::memcpy(&from->exceptions, globals, sizeof(from->exceptions));
    std::memcpy(globals, &to->exceptions, sizeof(to->exceptions));
    t_now = to;
    swapcontext(&from->context, &to->context);
}

void Delete(Fiber* fiber) {
    if (fiber->memory) munmap(fiber->memory, fiber->bytes);
    delete fiber;
}
#endif

}  // namespace fiber
