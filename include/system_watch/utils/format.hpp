#pragma once

#include <cstdint>
#include <string>

namespace system_watch::utils
{
    std::string formatBytes(std::uint64_t bytes);
    std::string formatRate(double bytes_per_second);
    std::string formatPercent(double value, int precision = 1);
    std::string formatCount(double value);
    std::string formatUptime(double seconds);
    std::string formatCpuTime(std::uint64_t ticks, long clock_ticks);
    std::string padLeft(const std::string& value, int width);
    std::string padRight(const std::string& value, int width);
}
