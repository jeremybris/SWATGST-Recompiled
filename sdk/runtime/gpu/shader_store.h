// What the renderers built in earlier runs, kept in app::ShaderCacheDir so a shader is compiled once, not each start.
#pragma once
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace gpu {

// A file of records by hash, any thread. Read whole at first use, new records go on its end. A record cut short, by a
// run that was closed or a full disk, is dropped with what follows it. Safe to delete: it is built again.
class ShaderStore {
public:
    explicit ShaderStore(const char* name) : name_(name) {}
    bool Find(uint64_t key, std::vector<uint8_t>& data);
    void Add(uint64_t key, const void* data, size_t size);
    std::vector<std::vector<uint8_t>> All();

private:
    void Load();  // with lock_ held
    const char* name_;
    std::mutex lock_;
    bool loaded_ = false;
    std::unordered_map<uint64_t, std::vector<uint8_t>> records_;
};

ShaderStore& CompiledShaders();    // by ShaderBuilds::Register's hash, every renderer's
ShaderStore& D3D12Pipelines();     // the PsoKeys drawn with

}  // namespace gpu
