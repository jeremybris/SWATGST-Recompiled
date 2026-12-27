#include "gpu/shader_builds.h"

#ifdef _WIN32
#include <d3dcompiler.h>
#endif

#include <algorithm>
#include <cstring>
#include <deque>
#include <thread>

#include "core/log.h"
#include "gpu/shader_store.h"
#include "gpu/shaders.h"

using Microsoft::WRL::ComPtr;

namespace gpu {

namespace {

struct Pool {
    std::mutex lock;
    std::condition_variable wake;
    std::condition_variable idle;  // running fell to 0
    std::deque<std::function<void()>> jobs;
    bool started = false;
    int running = 0;
};

// never freed: build threads may still run when the process exits
Pool& Builds() {
    static Pool* p = new Pool;
    return *p;
}

void Run() {
    Pool& p = Builds();
    for (;;) {
        std::function<void()> job;
        {
            std::unique_lock lock(p.lock);
            p.wake.wait(lock, [&] { return !p.jobs.empty(); });
            job = std::move(p.jobs.front());
            p.jobs.pop_front();
            p.running++;
        }
        job();
        std::lock_guard lock(p.lock);
        if (--p.running == 0) p.idle.notify_all();
    }
}

void StartThreads() {
    // the title's thread, the render thread and audio keep theirs
    int cores = int(std::thread::hardware_concurrency());
    int n = std::clamp(cores / 2, 1, 8);
    for (int i = 0; i < n; i++) std::thread(Run).detach();
    LOGR("Shader build threads: %d", n);
}

}  // namespace

void PostBuild(std::function<void()> job, bool first) {
    Pool& p = Builds();
    {
        std::lock_guard lock(p.lock);
        if (first) p.jobs.push_front(std::move(job));
        else p.jobs.push_back(std::move(job));
        if (!p.started) StartThreads();
        p.started = true;
    }
    p.wake.notify_one();
}

void DropBuilds() {
    Pool& p = Builds();
    std::unique_lock lock(p.lock);
    p.idle.wait(lock, [&] {
        p.jobs.clear();  // each time: a running job may post another
        return p.running == 0;
    });
}

#ifdef _WIN32
ComPtr<ID3DBlob> ShaderBuilds::CompileDxbc(const std::string& src, const std::string& entry,
                                           const std::string& profile, std::string& errors) {
    ComPtr<ID3DBlob> code;
    ComPtr<ID3DBlob> err;
    HRESULT hr = D3DCompile(src.data(), src.size(), nullptr, nullptr, nullptr, entry.c_str(), profile.c_str(),
                            D3DCOMPILE_OPTIMIZATION_LEVEL1, 0, &code, &err);
    if (SUCCEEDED(hr)) return code;
    if (err) errors = static_cast<const char*>(err->GetBufferPointer());
    return nullptr;
}
#endif

void ShaderBuilds::Both(uint64_t first, uint64_t second, ID3DBlob*& a, ID3DBlob*& b) {
    if (!Ready(first) && !Ready(second)) PostBuild([this, second] { Code(second); }, true);
    a = Code(first);
    b = Code(second);  // here when no build thread took it yet
}

uint64_t ShaderBuilds::Register(std::string src, const char* entry, const char* profile) {
    // one source can hold several entry points
    uint64_t profile_seed = Hash(profile, std::strlen(profile));
    uint64_t entry_seed = Hash(entry, std::strlen(entry), profile_seed);
    uint64_t hash = Hash(src.data(), src.size(), entry_seed);
    std::lock_guard lock(lock_);
    auto [it, fresh] = shaders_.try_emplace(hash);
    if (fresh && !FromStore(hash, it->second)) {
        it->second.text = std::move(src);
        it->second.entry = entry;
        it->second.profile = profile;
    }
    return hash;
}

// the code an earlier run compiled from the same source
bool ShaderBuilds::FromStore(uint64_t hash, Shader& s) {
    std::vector<uint8_t> data;
    if (!CompiledShaders().Find(hash, data)) return false;
#ifdef _WIN32
    if (FAILED(D3DCreateBlob(data.size(), &s.code))) return false;
#else
    s.code.Attach(new ID3DBlob(data.size()));
#endif
    std::memcpy(s.code->GetBufferPointer(), data.data(), data.size());
    s.state = State::Done;
    return true;
}

bool ShaderBuilds::Stored(uint64_t hash) {
    std::lock_guard lock(lock_);
    auto it = shaders_.find(hash);
    if (it != shaders_.end()) return it->second.state == State::Done;
    Shader s;
    if (!FromStore(hash, s)) return false;
    shaders_.emplace(hash, std::move(s));
    return true;
}

bool ShaderBuilds::Ready(uint64_t hash) {
    std::lock_guard lock(lock_);
    return shaders_[hash].state == State::Done;
}

bool ShaderBuilds::ReadyBy(uint64_t hash, std::chrono::steady_clock::time_point deadline) {
    std::unique_lock lock(lock_);
    Shader& s = shaders_[hash];
    return done_.wait_until(lock, deadline, [&] { return s.state == State::Done; });
}

ID3DBlob* ShaderBuilds::Code(uint64_t hash) {
    std::unique_lock lock(lock_);
    Shader& s = shaders_[hash];
    done_.wait(lock, [&] { return s.state != State::Compiling; });
    if (s.state == State::Done) return s.code.Get();
    s.state = State::Compiling;
    lock.unlock();
    std::string errors;
    ComPtr<ID3DBlob> code = compiler_(s.text, s.entry, s.profile, errors);
    if (!code) {
        LOGE("%s compile failed: %s", s.profile.c_str(), errors.c_str());
        LOGE("%s", s.text.c_str());
    } else {
        CompiledShaders().Add(hash, code->GetBufferPointer(), code->GetBufferSize());
    }
    lock.lock();
    s.code = std::move(code);
    s.text = {};
    s.state = State::Done;
    done_.notify_all();
    return s.code.Get();
}

}  // namespace gpu
