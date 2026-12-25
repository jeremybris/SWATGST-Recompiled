// The game's script threads. 0x16A470 gives one thread its turn: it copies the thread's stack into a 64 KB buffer all of
// them share, jumps into the thread with its own setjmp (0x187B10) and longjmp (0x187B40), and copies the stack out again
// when the thread yields. Recompiled functions live on the host's stack, which such a jump cannot switch, so each thread
// runs in a host fiber here (host_fiber.h); the guest's stack is still copied in and out, its addresses are in use by the scripts.
#include <cstring>
#include <memory>
#include <thread>
#include <unordered_map>
#include <vector>

#include "core/log.h"
#include "game/host_fiber.h"
#include "xdk/hle.h"

using kernel::R32;
using kernel::W32;

namespace {
constexpr uint32_t kStack = 0x2EBC94;         // the shared stack, allocated at the first turn
constexpr uint32_t kStackSize = 0x10000;
constexpr uint32_t kStackTop = 0xFFF8;        // esp of a new thread in it, after the setjmp call it returns from
constexpr uint32_t kSchedulerJump = 0x2EB870; // jmp_buf of 0x16A470
constexpr uint32_t kYielded = 1, kFinished = 2;  // what the threads jump there with
constexpr uint32_t kPool = 0x2C02E0;
// the thread object
constexpr uint32_t kSaved = 0x24, kSavedSize = 0x28, kTarget = 0x2C, kArg = 0x30, kFlag = 0x34;
constexpr uint32_t kFirstSave = 0x80;
constexpr size_t kHostCommit = 64u << 10, kHostReserve = 4u << 20;

struct Regs {
    uint32_t eax, ecx, edx, ebx, esp, ebp, esi, edi;
    explicit Regs(const X86Context& c)
        : eax(c.eax), ecx(c.ecx), edx(c.edx), ebx(c.ebx), esp(c.esp), ebp(c.ebp), esi(c.esi), edi(c.edi) {}
    void Put(X86Context& c) const {
        c.eax = eax, c.ecx = ecx, c.edx = edx, c.ebx = ebx, c.esp = esp, c.ebp = ebp, c.esi = esi, c.edi = edi;
    }
};

struct Thread {
    uint32_t object;
    X86Context* ctx;
    fiber::Fiber* fiber = nullptr;
    uint32_t result = 0;
    bool gone = false;              // its object was destroyed
    std::vector<uint8_t> stack;     // of the guest, while it does not run
    uint32_t esp = 0;
    ~Thread() {
        if (fiber) fiber::Delete(fiber);
    }
};

std::unordered_map<uint32_t, std::shared_ptr<Thread>> g_threads;  // by object
std::shared_ptr<Thread> g_running;
fiber::Fiber* g_scheduler = nullptr;  // the fiber the game's main thread became
std::thread::id g_owner;

// The other side of a switch changes ctx. A recompiled function's ctx is __restrict, so the compiler takes it as
// unchanged by a call that is not given it, and drops the restoring of registers after one: the empty statements are
// given it, and may change it as far as the compiler knows.
inline void Switch(X86Context& ctx, fiber::Fiber* to) {
    asm volatile("" : : "r"(&ctx) : "memory");
    fiber::Switch(to);
    asm volatile("" : : "r"(&ctx) : "memory");
}

void Run(void* p) {
    Thread* t = static_cast<Thread*>(p);
    X86Context& ctx = *t->ctx;
    // 0x16A519
    uint32_t target = R32(t->object + kTarget);
    ctx.ecx = target;
    kernel::CallGuest(ctx, R32(R32(target) + 8), {R32(t->object + kArg), R32(t->object + kFlag) & 0xFF});
    t->result = kFinished;
    Switch(ctx, g_scheduler);
}
}  // namespace

// 0x16A43B, in the thread object's destructor
void SwatScriptThreadGone(X86Context& ctx, uint8_t*) {
    auto it = g_threads.find(ctx.esi);
    if (it == g_threads.end()) return;
    it->second->gone = true;  // one that destroys itself is still running, 0x16A470 below has it until it yields
    g_threads.erase(it);
}

// (thread): one turn, true once the thread's function has returned
X86_FUNC(sub_0016A470) {
    (void)base;
    const Regs caller(ctx);
    const uint32_t object = R32(ctx.esp + 4);
    if (!g_scheduler) {
        g_scheduler = fiber::Own();
        g_owner = std::this_thread::get_id();
    }
    if (std::this_thread::get_id() != g_owner || g_running) LOGE("scripts: turn of %08X inside another or on another thread", object);

    if (!R32(kStack)) W32(kStack, kernel::CallGuest(ctx, 0x21AEFC, {kStackSize}));
    const uint32_t bottom = R32(kStack), end = bottom + kStackSize;

    std::shared_ptr<Thread>& slot = g_threads[object];
    if (!R32(object + kSaved)) {
        // a new thread; the game frees this block with the object
        slot.reset();
        ctx.eax = R32(kPool);
        ctx.ebx = kFirstSave;
        W32(object + kSaved, kernel::CallGuest(ctx, 0x13D040, {}));
        W32(object + kSavedSize, kFirstSave);
    }
    if (slot && slot->result == kFinished) slot.reset();  // its first setjmp still stands: it starts over
    if (!slot) {
        slot = std::make_shared<Thread>();
        slot->object = object;
        slot->ctx = &ctx;
        slot->fiber = fiber::Create(kHostCommit, kHostReserve, Run, slot.get());
        if (!slot->fiber) LOGE("scripts: no fiber for %08X", object);
        slot->esp = bottom + kStackTop;
        LOG_FIRST(8, "scripts: thread %08X starts", object);
    }
    std::shared_ptr<Thread> t = slot;
    if (!t->stack.empty()) std::memcpy(kernel::HostPtr(t->esp), t->stack.data(), t->stack.size());

    g_running = t;
    ctx.esp = t->esp;
    ctx.ebp = ctx.eax = object;
    Switch(ctx, t->fiber);
    g_running.reset();

    if (t->result == kYielded) {
        t->esp = ctx.esp;
        const uint8_t* from = static_cast<const uint8_t*>(kernel::HostPtr(t->esp));
        t->stack.assign(from, from + (end - t->esp));
    }
    const bool finished = t->result == kFinished;
    caller.Put(ctx);
    kernel::Return(ctx, finished, 1);
}

// longjmp (jmp_buf, value). The two that go to the scheduler (0x157F93, 0x169FB1) are yields: each has just made its own
// setjmp, which returns to the instruction after this call.
X86_EXTERN_FUNC(__imp__sub_00187B40);
X86_FUNC(sub_00187B40) {
    const uint32_t jump = R32(ctx.esp + 4), value = R32(ctx.esp + 8);
    if (jump != kSchedulerJump || !g_running || std::this_thread::get_id() != g_owner) {
        LOGE("scripts: longjmp to %08X with %X outside a script thread", jump, value);
        __imp__sub_00187B40(ctx, base);
        return;
    }
    const Regs here(ctx);
    g_running->result = value;
    Switch(ctx, g_scheduler);
    here.Put(ctx);
    kernel::Return(ctx, 1, 0);
}
