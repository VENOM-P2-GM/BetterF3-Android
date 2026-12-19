#pragma once

#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <string>

#if defined(__ANDROID__)
#include <android/log.h>
#endif

// Tiny diagnostic logger for the standalone mod.
//
// Every line is written to logcat (tag "BetterF3") and appended to a log file
// next to config.json so a device can share exactly what happened during load,
// hook installation, and world loading. The logger is dependency-free: it is
// safe to call from any thread, including game/EGL hook threads, before the
// menu or config are ready.
namespace bettertools::log {
namespace detail {

inline std::mutex& logMutex() {
    static std::mutex mutex;
    return mutex;
}

inline std::string& logFilePath() {
    static std::string path;
    return path;
}

inline void trimLogFileLocked(const std::string& path) {
    if (std::FILE* file = std::fopen(path.c_str(), "rb")) {
        std::fseek(file, 0, SEEK_END);
        const long size = std::ftell(file);
        std::fclose(file);
        if (size > 512 * 1024) std::remove(path.c_str());
    }
}

} // namespace detail

inline void setLogFile(const std::string& path) {
    const std::lock_guard lock(detail::logMutex());
    detail::logFilePath() = path;
}

inline void write(const char* format, ...) {
    char buffer[768];
    va_list args;
    va_start(args, format);
    std::vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);

    const std::lock_guard lock(detail::logMutex());
#if defined(__ANDROID__)
    __android_log_print(ANDROID_LOG_INFO, "BetterF3", "%s", buffer);
#endif
    const auto& path = detail::logFilePath();
    if (path.empty()) return;
    detail::trimLogFileLocked(path);
    if (std::FILE* file = std::fopen(path.c_str(), "a")) {
        std::fprintf(file, "%s\n", buffer);
        std::fclose(file);
    }
}

} // namespace bettertools::log
