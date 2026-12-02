#include "system_watch/utils/logger.hpp"
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <mutex>
#include <string>

namespace system_watch::utils
{
    struct Logger::Impl
    {
        std::mutex mutex;
        std::ofstream stream;
        LogLevel minimum{LogLevel::Warn};
        bool enabled{false};
    };

    Logger& Logger::instance()
    {
        static Logger logger;
        return logger;
    }

    Logger::Logger(): impl_(new Impl()) {}
    Logger::~Logger()
    {
        delete impl_;
    }

    void Logger::initialize(const std::string& path, LogLevel minimum)
    {
        std::lock_guard<std::mutex> lock(impl_->mutex);
        impl_->minimum = minimum;
        impl_->stream.open(path, std::ios::app);
        impl_->enabled = impl_->stream.is_open();
    }

    void Logger::setLevel(LogLevel level)
    {
        std::lock_guard<std::mutex> lock(impl_->mutex);
        impl_->minimum = level;
    }

    LogLevel Logger::level() const noexcept
    {
        return impl_->minimum;
    }

    void Logger::write(LogLevel level, std::string_view message)
    {
        std::lock_guard<std::mutex> lock(impl_->mutex);
        if (!impl_->enabled || level < impl_->minimum)
        {
            return;
        }
        const auto now = std::chrono::system_clock::now();
        const std::time_t time = std::chrono::system_clock::to_time_t(now);
        std::tm local{};
        localtime_r(&time, &local);
        char timestamp[32];
        std::strftime(timestamp, sizeof(timestamp), "%Y-%m-%d %H:%M:%S", &local);
        static constexpr const char* names[] = {"DEBUG", "INFO", "WARN", "ERROR"};
        const int index = static_cast<int>(level);
        impl_->stream << timestamp << " [" << names[(index >= 0 && index < 4) ? index : 3] << "] " << message << '\n';
        impl_->stream.flush();
    }

    void Logger::writef(LogLevel level, const char* format, ...)
    {
        char buffer[2048];
        std::va_list args;
        va_start(args, format);
        std::vsnprintf(buffer, sizeof(buffer), format, args);
        va_end(args);
        write(level, buffer);
    }

    LogLevel parseLogLevel(std::string_view value) noexcept
    {
        if (value == "debug")
        {
            return LogLevel::Debug;
        }
        if (value == "info")
        {
            return LogLevel::Info;
        }
        if (value == "warn" || value == "warning")
        {
            return LogLevel::Warn;
        }
        if (value == "error")
        {
            return LogLevel::Error;
        }
        return LogLevel::Warn;
    }
}
