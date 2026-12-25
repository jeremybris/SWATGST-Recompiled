#include "gpu/shader_store.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <system_error>

#include "app/app.h"
#include "core/log.h"
#include "core/open_file.h"
#include "gpu/shaders.h"

namespace gpu {

namespace {

// changes with the compiler's settings or a record's layout: an older file is started over
constexpr char kMagic[8] = {'X', 'B', 'E', 'S', 'H', 'D', '0', '1'};
constexpr uint32_t kMaxRecord = 16u << 20;

struct Record {
    uint64_t key;
    uint64_t check;  // of the data
    uint64_t size;
};

}  // namespace

void ShaderStore::Load() {
    if (loaded_) return;
    loaded_ = true;
    std::error_code ec;
    std::filesystem::create_directories(app::ShaderCacheDir(), ec);
    std::filesystem::path file = app::ShaderCacheDir() / name_;
    uint64_t good = 0;
    if (FILE* f = OpenFile(file, "rb")) {
        char magic[sizeof(kMagic)];
        if (std::fread(magic, sizeof(magic), 1, f) == 1 && !std::memcmp(magic, kMagic, sizeof(magic))) {
            good = sizeof(magic);
            Record r;
            std::vector<uint8_t> data;
            while (std::fread(&r, sizeof(r), 1, f) == 1 && r.size && r.size <= kMaxRecord) {
                data.resize(size_t(r.size));
                if (std::fread(data.data(), data.size(), 1, f) != 1 || Hash(data.data(), data.size(), r.key) != r.check) break;
                records_[r.key] = data;
                good += sizeof(r) + r.size;
            }
        }
        std::fclose(f);
    }
    if (!good) {
        if (FILE* f = OpenFile(file, "wb")) {
            std::fwrite(kMagic, sizeof(kMagic), 1, f);
            std::fclose(f);
        }
    } else if (std::filesystem::file_size(file, ec) != good && !ec) {
        std::filesystem::resize_file(file, good, ec);
    }
    LOGR("Shader cache: %zu in %s", records_.size(), name_);
}

bool ShaderStore::Find(uint64_t key, std::vector<uint8_t>& data) {
    std::lock_guard lock(lock_);
    Load();
    auto it = records_.find(key);
    if (it == records_.end()) return false;
    data = it->second;
    return true;
}

void ShaderStore::Add(uint64_t key, const void* data, size_t size) {
    if (!size || size > kMaxRecord) return;
    std::lock_guard lock(lock_);
    Load();
    auto bytes = static_cast<const uint8_t*>(data);
    if (!records_.try_emplace(key, bytes, bytes + size).second) return;
    Record r{key, Hash(data, size, key), size};
    std::vector<uint8_t> out(sizeof(r) + size);
    std::memcpy(out.data(), &r, sizeof(r));
    std::memcpy(out.data() + sizeof(r), data, size);
    if (FILE* f = OpenFile(app::ShaderCacheDir() / name_, "ab")) {
        std::fwrite(out.data(), out.size(), 1, f);
        std::fclose(f);
    }
}

std::vector<std::vector<uint8_t>> ShaderStore::All() {
    std::lock_guard lock(lock_);
    Load();
    std::vector<std::vector<uint8_t>> all;
    for (auto& [key, data] : records_) all.push_back(data);
    return all;
}

// never freed: build threads may still run when the process exits
ShaderStore& CompiledShaders() {
    static ShaderStore* s = new ShaderStore("shaders.bin");
    return *s;
}

ShaderStore& D3D12Pipelines() {
    static ShaderStore* s = new ShaderStore("d3d12_pipelines.bin");
    return *s;
}

}  // namespace gpu
