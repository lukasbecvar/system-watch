#include "system_watch/utils/format.hpp"
#include <cmath>
#include <cstdio>
#include <limits>

namespace system_watch::utils
{
    namespace
    {
        struct Unit
        {
            double divisor;
            const char* label;
        };

        std::string formatWithUnit(std::uint64_t bytes, bool per_second)
        {
            constexpr Unit units[] =
            {
                {1.0, "B"},
                {1024.0, "KiB"},
                {1024.0 * 1024.0, "MiB"},
                {1024.0 * 1024.0 * 1024.0, "GiB"},
                {1024.0 * 1024.0 * 1024.0 * 1024.0, "TiB"},
                {1024.0 * 1024.0 * 1024.0 * 1024.0 * 1024.0, "PiB"},
            };
            const double value = static_cast<double>(bytes);
            std::size_t index = 0;
            while (index + 1 < std::size(units) && value >= units[index + 1].divisor)
            {
                ++index;
            }
            char buffer[64];
            const double scaled = value / units[index].divisor;
            if (index == 0)
            {
                std::snprintf(buffer, sizeof(buffer), "%.0f %s%s", scaled, units[index].label, per_second ? "/s" : "");
            }
            else if (scaled >= 100.0)
            {
                std::snprintf(buffer, sizeof(buffer), "%.0f %s%s", scaled, units[index].label, per_second ? "/s" : "");
            }
            else
            {
                std::snprintf(buffer, sizeof(buffer), "%.1f %s%s", scaled, units[index].label, per_second ? "/s" : "");
            }
            return buffer;
        }
    }

    std::string formatBytes(std::uint64_t bytes)
    {
        return formatWithUnit(bytes, false);
    }

    std::string formatRate(double bytes_per_second)
    {
        if (!std::isfinite(bytes_per_second) || bytes_per_second <= 0.0)
        {
            return "0 B/s";
        }
        const auto saturated = std::min(bytes_per_second, static_cast<double>(std::numeric_limits<std::uint64_t>::max()));
        return formatWithUnit(static_cast<std::uint64_t>(saturated), true);
    }

    std::string formatPercent(double value, int precision)
    {
        if (!std::isfinite(value))
        {
            return "N/A";
        }
        char buffer[32];
        precision = std::max(0, std::min(precision, 3));
        std::snprintf(buffer, sizeof(buffer), "%.*f%%", precision, value);
        return buffer;
    }

    std::string formatCount(double value)
    {
        if (!std::isfinite(value) || value < 0.0)
        {
            return "0";
        }
        char buffer[48];
        if (value >= 1.0e9)
        {
            std::snprintf(buffer, sizeof(buffer), "%.1fG", value / 1.0e9);
        }
        else if (value >= 1.0e6)
        {
            std::snprintf(buffer, sizeof(buffer), "%.1fM", value / 1.0e6);
        }
        else if (value >= 1.0e3)
        {
            std::snprintf(buffer, sizeof(buffer), "%.1fK", value / 1.0e3);
        }
        else
        {
            std::snprintf(buffer, sizeof(buffer), "%.0f", value);
        }
        return buffer;
    }

    std::string formatUptime(double seconds)
    {
        if (!std::isfinite(seconds) || seconds < 0.0)
        {
            seconds = 0.0;
        }
        const auto total = static_cast<std::uint64_t>(seconds);
        const std::uint64_t days = total / 86400U;
        const std::uint64_t hours = (total % 86400U) / 3600U;
        const std::uint64_t minutes = (total % 3600U) / 60U;
        const std::uint64_t secs = total % 60U;
        char buffer[64];
        if (days > 0)
        {
            std::snprintf(buffer, sizeof(buffer), "%llud %02llu:%02llu:%02llu", static_cast<unsigned long long>(days), static_cast<unsigned long long>(hours), static_cast<unsigned long long>(minutes), static_cast<unsigned long long>(secs));
        }
        else
        {
            std::snprintf(buffer, sizeof(buffer), "%02llu:%02llu:%02llu", static_cast<unsigned long long>(hours), static_cast<unsigned long long>(minutes), static_cast<unsigned long long>(secs));
        }
        return buffer;
    }

    std::string formatCpuTime(std::uint64_t ticks, long clock_ticks)
    {
        if (clock_ticks <= 0)
        {
            return "00:00";
        }
        const auto total = static_cast<std::uint64_t>(static_cast<double>(ticks) / static_cast<double>(clock_ticks));
        const std::uint64_t days = total / 86400U;
        const std::uint64_t hours = (total % 86400U) / 3600U;
        const std::uint64_t minutes = (total % 3600U) / 60U;
        const std::uint64_t seconds = total % 60U;
        char buffer[64];
        if (days > 0)
        {
            std::snprintf(buffer, sizeof(buffer), "%llud%02llu:%02llu", static_cast<unsigned long long>(days), static_cast<unsigned long long>(hours), static_cast<unsigned long long>(minutes));
        }
        else if (hours > 0)
        {
            std::snprintf(buffer, sizeof(buffer), "%02llu:%02llu:%02llu", static_cast<unsigned long long>(hours), static_cast<unsigned long long>(minutes), static_cast<unsigned long long>(seconds));
        }
        else
        {
            std::snprintf(buffer, sizeof(buffer), "%02llu:%02llu", static_cast<unsigned long long>(minutes), static_cast<unsigned long long>(seconds));
        }
        return buffer;
    }

    std::string padLeft(const std::string& value, int width)
    {
        if (width <= 0 || static_cast<int>(value.size()) >= width)
        {
            return value;
        }
        return std::string(static_cast<std::size_t>(width - static_cast<int>(value.size())), ' ') + value;
    }

    std::string padRight(const std::string& value, int width)
    {
        if (width <= 0 || static_cast<int>(value.size()) >= width)
        {
            return value;
        }
        return value + std::string(static_cast<std::size_t>(width - static_cast<int>(value.size())), ' ');
    }
}
