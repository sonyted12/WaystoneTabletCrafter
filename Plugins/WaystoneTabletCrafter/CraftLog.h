// File: Plugins/WaystoneTabletCrafter/CraftLog.h
//
// config/craft_log.txt: what a run clicked and what came of it, for finding out why a run went wrong.
// It holds item names, orbs and screen positions only.

#pragma once

#include <Windows.h>

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

namespace CraftLog {

constexpr std::uintmax_t kMaxBytes = 512 * 1024;  // then the file becomes craft_log.old.txt

inline std::filesystem::path& FilePath() {
    static std::filesystem::path path;
    return path;
}

inline void Open(const std::filesystem::path& pluginDir) {
    FilePath() = pluginDir / "config" / "craft_log.txt";
    std::error_code ec;
    std::filesystem::create_directories(FilePath().parent_path(), ec);
}

inline void Line(const char* fmt, ...) {
    const auto& path = FilePath();
    if (path.empty()) return;
    char text[512];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);

    std::error_code ec;
    if (std::filesystem::file_size(path, ec) > kMaxBytes && !ec) {
        std::filesystem::rename(path, path.parent_path() / "craft_log.old.txt", ec);
    }
    std::ofstream out(path, std::ios::app);
    if (!out.is_open()) return;
    SYSTEMTIME t{};
    GetLocalTime(&t);
    char stamp[40];
    std::snprintf(stamp, sizeof(stamp), "%04d-%02d-%02d %02d:%02d:%02d.%03d  ", t.wYear, t.wMonth, t.wDay,
                  t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    out << stamp << text << '\n';
}

} // namespace CraftLog
