#pragma once

#include <stdexcept>
#include <filesystem>
#include <string>
#include <string_view>

namespace xx {

    enum class LogSeverity : unsigned char { Trace, Debug, Info, Notice, Warning, Error, Critical };
    struct LogChannel { void* handle{}; };

    // Call once from the application's main entry point before engine startup.
    void LogInit(std::filesystem::path const& path = {}) noexcept;
    void LogShutdown() noexcept;
    LogChannel LogOpenChannel(std::string_view name, std::filesystem::path const& path) noexcept;
    void LogChannelWrite(LogChannel channel, LogSeverity severity, std::string_view message,
        bool flush = false) noexcept;
    void LogCloseChannel(LogChannel channel) noexcept;

    // Queue a diagnostic on the initialized asynchronous backend.
    void LogError(std::string_view message, char const* file = nullptr, int line = 0) noexcept;
    void LogMessage(LogSeverity severity, std::string_view message) noexcept;

    [[noreturn]] void ThrowLogged(std::string message, char const* file, int line);
    [[noreturn]] void ThrowLogged(std::string_view message, char const* file, int line);
    [[noreturn]] void ThrowLogged(char const* message, char const* file, int line);
    [[noreturn]] void ThrowLogged(std::logic_error exception, char const* file, int line);

}

#define XX_LOG_ERROR(message) ::xx::LogError((message), __FILE__, __LINE__)
#define XX_LOG_TRACE(message) ::xx::LogMessage(::xx::LogSeverity::Trace, (message))
#define XX_LOG_DEBUG(message) ::xx::LogMessage(::xx::LogSeverity::Debug, (message))
#define XX_LOG_INFO(message) ::xx::LogMessage(::xx::LogSeverity::Info, (message))
#define XX_LOG_NOTICE(message) ::xx::LogMessage(::xx::LogSeverity::Notice, (message))
#define XX_LOG_WARNING(message) ::xx::LogMessage(::xx::LogSeverity::Warning, (message))
#define XX_LOG_WARN(message) XX_LOG_WARNING(message)
#define XX_LOG_CRITICAL(message) ::xx::LogMessage(::xx::LogSeverity::Critical, (message))
#ifndef XX_ENABLE_ERROR_TRACE
#define XX_ENABLE_ERROR_TRACE 0
#endif
#if XX_ENABLE_ERROR_TRACE
#define XX_LOG_ERROR_TRACE(message) XX_LOG_ERROR(message)
#else
#define XX_LOG_ERROR_TRACE(message) ((void)0)
#endif
#define XX_THROW(message) ::xx::ThrowLogged((message), __FILE__, __LINE__)
#define XX_THROW_LOGIC(message) ::xx::ThrowLogged(std::logic_error((message)), __FILE__, __LINE__)
