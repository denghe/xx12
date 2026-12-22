#include "xx_log.h"
#include "xx_string.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "quill/Backend.h"
#include "quill/Frontend.h"
#include "quill/LogMacros.h"
#include "quill/Logger.h"
#include "quill/core/PatternFormatterOptions.h"
#include "quill/sinks/FileSink.h"

namespace xx::detail {
namespace {
quill::Logger* gLogger{};

class LazyFileSink final : public quill::FileSink {
public:
    LazyFileSink(std::filesystem::path const& path, quill::FileSinkConfig const& config)
        : quill::FileSink(path, config, {}, false) {}

    void write_log(quill::LogRecord const& record) override {
        if (!is_open() && !open_file(get_filename(), config().open_mode())) return;
        quill::FileSink::write_log(record);
    }

    void write_binary(quill::BinaryRecord const& record) override {
        if (!is_open() && !open_file(get_filename(), config().open_mode())) return;
        quill::FileSink::write_binary(record);
    }
};

std::filesystem::path ErrorPath(std::filesystem::path const& requested) {
    if (!requested.empty()) return requested;
#if defined(_WIN32)
    wchar_t buffer[32768]{};
    auto length = GetModuleFileNameW(nullptr, buffer, static_cast<DWORD>(std::size(buffer)));
    if (length && length < std::size(buffer)) {
        auto module = std::filesystem::path(buffer, buffer + length);
        return module.parent_path() / (module.filename().wstring() + L".log");
    }
#endif
    return std::filesystem::current_path() / "xx_error.log";
}

void EnsureBackend() noexcept {
    try {
        if (!quill::Backend::is_running()) quill::Backend::start();
    } catch (...) {
        // Logging must never prevent the application from showing startup
        // diagnostics.
    }
}

void* OpenLogger(std::string_view name, std::filesystem::path const& path) noexcept {
    try {
        EnsureBackend();
        if (!quill::Backend::is_running()) return nullptr;
        if (!path.parent_path().empty()) {
            std::error_code ec;
            std::filesystem::create_directories(path.parent_path(), ec);
        }
        // A previous version opened the sink eagerly and could leave an empty
        // file behind. Remove that stale artifact before using the lazy sink.
        {
            std::error_code ec;
            if (std::filesystem::exists(path, ec) && !ec
                && std::filesystem::file_size(path, ec) == 0 && !ec)
                std::filesystem::remove(path, ec);
        }
        auto sink = quill::Frontend::create_or_get_sink<LazyFileSink>(
            path, [] {
                quill::FileSinkConfig config;
                config.set_open_mode('a');
                return config;
            }());
        quill::PatternFormatterOptions format;
        format.format_pattern = "%(message)";
        return quill::Frontend::create_or_get_logger(std::string(name), std::move(sink), format);
    } catch (...) {
        return nullptr;
    }
}
}

void QuillLogInit(std::filesystem::path const& path) noexcept {
    if (gLogger) return;
    try {
        gLogger = static_cast<quill::Logger*>(OpenLogger("xx-error", ErrorPath(path)));
    } catch (...) {
        gLogger = nullptr;
    }
}

void QuillLogWrite(void* handle, LogSeverity severity, std::string_view message, bool flush) noexcept {
    auto* logger = static_cast<quill::Logger*>(handle);
    if (!logger) return;
    if (!message.empty() && message.back() == '\n') message.remove_suffix(1);
    auto text = std::string(message);
    switch (severity) {
    case LogSeverity::Trace: QUILL_LOG_TRACE_L1(logger, "{}", text); break;
    case LogSeverity::Debug: QUILL_LOG_DEBUG(logger, "{}", text); break;
    case LogSeverity::Info: QUILL_LOG_INFO(logger, "{}", text); break;
    case LogSeverity::Notice: QUILL_LOG_NOTICE(logger, "{}", text); break;
    case LogSeverity::Warning: QUILL_LOG_WARNING(logger, "{}", text); break;
    case LogSeverity::Error: QUILL_LOG_ERROR(logger, "{}", text); break;
    case LogSeverity::Critical: QUILL_LOG_CRITICAL(logger, "{}", text); break;
    }
    if (flush) logger->flush_log();
}

void* QuillLogDefaultHandle() noexcept {
    return gLogger;
}

void* QuillLogOpenChannel(std::string_view name, std::filesystem::path const& path) noexcept {
    return OpenLogger(name, path);
}

void QuillLogCloseChannel(void* handle) noexcept {
    if (handle) static_cast<quill::Logger*>(handle)->flush_log();
}

void QuillLogShutdown() noexcept {
    if (gLogger) gLogger->flush_log();
    if (quill::Backend::is_running()) quill::Backend::stop();
    gLogger = nullptr;
}
}

namespace xx {
namespace {

    std::string ErrorLogLine(std::string_view message, char const* file, int line) {
        using namespace std::chrono;
        auto now = system_clock::now();
        auto time = system_clock::to_time_t(now);
        auto millis = duration_cast<milliseconds>(now.time_since_epoch()) % 1000;
        std::tm local{};
#if defined(_WIN32)
        localtime_s(&local, &time);
#else
        localtime_r(&time, &local);
#endif

        char timestamp[64]{};
        std::snprintf(timestamp, sizeof(timestamp), "%04d-%02d-%02d %02d:%02d:%02d.%03lld",
            local.tm_year + 1900, local.tm_mon + 1, local.tm_mday,
            local.tm_hour, local.tm_min, local.tm_sec,
            static_cast<long long>(millis.count()));

        std::string result;
        result.reserve(message.size() + 128);
        result += '[';
        result += timestamp;
        result += "] ERROR";
        if (file && *file) {
            result += " [";
            result += file;
            if (line > 0) {
                result += ':';
                result += std::to_string(line);
            }
            result += ']';
        }
        result += ' ';
        result.append(message.data(), message.size());
        result += '\n';
        return result;
    }

}

void LogInit(std::filesystem::path const& path) noexcept {
    detail::QuillLogInit(path);
}

void LogShutdown() noexcept {
    detail::QuillLogShutdown();
}

LogChannel LogOpenChannel(std::string_view name, std::filesystem::path const& path) noexcept {
    return { detail::QuillLogOpenChannel(name, path) };
}

void LogChannelWrite(LogChannel channel, LogSeverity severity, std::string_view message, bool flush) noexcept {
    detail::QuillLogWrite(channel.handle, severity, message, flush);
}

void LogCloseChannel(LogChannel channel) noexcept {
    detail::QuillLogCloseChannel(channel.handle);
}

void LogMessage(LogSeverity severity, std::string_view message) noexcept {
    detail::QuillLogWrite(detail::QuillLogDefaultHandle(), severity, message, false);
}

void LogError(std::string_view message, char const* file, int line) noexcept {
    try {
        auto text = ErrorLogLine(message, file, line);
        detail::QuillLogWrite(detail::QuillLogDefaultHandle(), LogSeverity::Error, text, true);
#if defined(_WIN32)
        OutputDebugStringA(text.c_str());
#endif
        std::fwrite(text.data(), 1, text.size(), stderr);
        std::fflush(stderr);
        ConsoleWriteError(text);      // in-game console, when a GameBase console exists
    }
    catch (...) {
        // Error reporting must never replace the original exception.
    }
}

[[noreturn]] void ThrowLogged(std::string message, char const* file, int line) {
    LogError(message, file, line);
    throw std::move(message);
}

[[noreturn]] void ThrowLogged(std::string_view message, char const* file, int line) {
    LogError(message, file, line);
    throw message;
}

[[noreturn]] void ThrowLogged(char const* message, char const* file, int line) {
    LogError(message ? std::string_view(message) : std::string_view{}, file, line);
    throw std::string(message ? message : "");
}

[[noreturn]] void ThrowLogged(std::logic_error exception, char const* file, int line) {
    LogError(exception.what(), file, line);
    throw std::move(exception);
}

}


