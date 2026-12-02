#pragma once

#include <string>
#include <string_view>

namespace system_watch::utils
{
    enum class LogLevel
    {
        Debug = 0, Info = 1, Warn = 2, Error = 3
    };

    class Logger
    {
        public:
            static Logger& instance();
            void initialize(const std::string& path, LogLevel minimum);
            void setLevel(LogLevel level);
            [[nodiscard]] LogLevel level() const noexcept;
            void write(LogLevel level, std::string_view message);
            void writef(LogLevel level, const char* format, ...) __attribute__((format(printf, 3, 4)));
            Logger(const Logger&) = delete;
            Logger& operator=(const Logger&) = delete;

        private:
            Logger();
            ~Logger();
            struct Impl;
            Impl* impl_;
    };

    inline void logDebug(std::string_view message)
    {
        Logger::instance().write(LogLevel::Debug, message);
    }

    inline void logInfo(std::string_view message)
    {
        Logger::instance().write(LogLevel::Info, message);
    }

    inline void logWarn(std::string_view message)
    {
        Logger::instance().write(LogLevel::Warn, message);
    }

    inline void logError(std::string_view message)
    {
        Logger::instance().write(LogLevel::Error, message);
    }

    [[nodiscard]] LogLevel parseLogLevel(std::string_view value) noexcept;
}
