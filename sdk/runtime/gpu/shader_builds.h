// Shaders and pipelines built off the render thread.
#pragma once
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3dcommon.h>
#include <wrl/client.h>
#else
#include "gpu/win_types.h"
#endif

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>

namespace gpu {

// longest a frame missing draws keeps the last whole frame on screen
constexpr auto kHoldMax = std::chrono::milliseconds(200);

// local change (SWAT port): how long a frame's draws may wait for new shaders in all before the frame is given up, which
// shows as a stutter twice as long as a frame. A frame of 30 a second has this much time over, and most builds need less
class BuildWait {
public:
    void NewFrame() { left_ = kFrame; }
    template <class Wait>  // bool(deadline): true when it is there
    bool operator()(Wait wait) {
        auto start = std::chrono::steady_clock::now();
        if (left_ <= left_.zero()) return false;
        bool there = wait(start + left_);
        left_ -= std::chrono::steady_clock::now() - start;
        return there;
    }

private:
    static constexpr std::chrono::nanoseconds kFrame = std::chrono::milliseconds(15);
    std::chrono::nanoseconds left_ = kFrame;
};

// runs job on a build thread; first: before the jobs that wait, as a draw waits for it
void PostBuild(std::function<void()> job, bool first = false);
// drops the jobs not started and waits for the running ones, before the renderer they reach goes
void DropBuilds();

// Shaders by source hash, any thread. Register keeps the source, Code compiles it the first time it is asked for.
class ShaderBuilds {
public:
    // null with the errors when it fails
    using Compiler = Microsoft::WRL::ComPtr<ID3DBlob> (*)(const std::string& src, const std::string& entry,
                                                          const std::string& profile, std::string& errors);
#ifdef _WIN32
    ShaderBuilds() : compiler_(CompileDxbc) {}
#endif
    explicit ShaderBuilds(Compiler compiler) : compiler_(compiler) {}
    uint64_t Register(std::string src, const char* entry, const char* profile);
    ID3DBlob* Code(uint64_t hash);  // null when it does not compile, the errors logged once
    void Both(uint64_t first, uint64_t second, ID3DBlob*& a, ID3DBlob*& b);  // Code of two, side by side
    bool Ready(uint64_t hash);      // Code returns at once
    bool ReadyBy(uint64_t hash, std::chrono::steady_clock::time_point deadline);  // waits for it, a build thread has it
    bool Stored(uint64_t hash);     // Ready, from an earlier run when this one has not registered it

private:
#ifdef _WIN32
    static Microsoft::WRL::ComPtr<ID3DBlob> CompileDxbc(const std::string& src, const std::string& entry,
                                                        const std::string& profile, std::string& errors);
#endif
    struct Shader;
    static bool FromStore(uint64_t hash, Shader& s);
    enum class State { Source, Compiling, Done };
    struct Shader {
        std::string text;
        std::string entry;
        std::string profile;
        Microsoft::WRL::ComPtr<ID3DBlob> code;
        State state = State::Source;
    };
    Compiler compiler_;
    std::unordered_map<uint64_t, Shader> shaders_;
    std::mutex lock_;
    std::condition_variable done_;
};

}  // namespace gpu
