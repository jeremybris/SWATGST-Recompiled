#pragma once
// fopen of a path as the system has it: wide on Windows, bytes on Linux
#include <cstdio>
#include <filesystem>

inline std::FILE* OpenFile(const std::filesystem::path& path, const char* mode) {
#ifdef _WIN32
    wchar_t wide[8] = {};
    for (int i = 0; i < 7 && mode[i]; i++) wide[i] = wchar_t(mode[i]);
    return _wfopen(path.c_str(), wide);
#else
    return std::fopen(path.c_str(), mode);
#endif
}
