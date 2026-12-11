#include "system_watch/models/cpu.hpp"
#include "system_watch/models/disk.hpp"
#include "system_watch/models/memory.hpp"
#include "system_watch/models/network.hpp"
#include "system_watch/models/process.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace system_watch::models
{
    std::uint64_t CpuTimes::total() const noexcept
    {
        return user + nice + system + idle + iowait + irq + softirq + steal;
    }

    std::uint64_t CpuTimes::busy() const noexcept
    {
        return user + nice + system + iowait + irq + softirq + steal;
    }

    CpuUsage calculateCpuUsage(const CpuTimes& previous, const CpuTimes& current) noexcept
    {
        const bool reset = current.user < previous.user || current.nice < previous.nice || current.system < previous.system || current.idle < previous.idle || current.iowait < previous.iowait || current.irq < previous.irq
            || current.softirq < previous.softirq || current.steal < previous.steal;
        if (reset)
        {
            return {};
        }

        const std::uint64_t total_delta = current.total() - previous.total();
        if (total_delta == 0)
        {
            return {};
        }
        const auto percent = [total_delta](std::uint64_t delta)
        {
            return 100.0 * static_cast<double>(delta) / static_cast<double>(total_delta);
        };

        CpuUsage usage;
        usage.user = percent(current.user - previous.user);
        usage.nice = percent(current.nice - previous.nice);
        usage.system = percent(current.system - previous.system);
        usage.iowait = percent(current.iowait - previous.iowait);
        usage.irq = percent(current.irq - previous.irq);
        usage.softirq = percent(current.softirq - previous.softirq);
        usage.steal = percent(current.steal - previous.steal);
        usage.idle = percent(current.idle - previous.idle);
        usage.total = std::clamp(100.0 - usage.idle, 0.0, 100.0);
        usage.valid = true;
        return usage;
    }

    std::uint64_t MemorySnapshot::reclaimable_kb() const noexcept
    {
        return available_kb > free_kb ? available_kb - free_kb : 0;
    }

    double counterRate(std::uint64_t previous, std::uint64_t current, double elapsed_seconds) noexcept
    {
        if (elapsed_seconds <= 0.0 || current < previous)
        {
            return 0.0;
        }
        return static_cast<double>(current - previous) / elapsed_seconds;
    }

    std::uint64_t counterDelta(std::uint64_t previous, std::uint64_t current) noexcept
    {
        return current >= previous ? current - previous : 0;
    }

    std::uint64_t DiskCounters::bytesRead() const noexcept
    {
        return sectors_read * 512U;
    }

    std::uint64_t DiskCounters::bytesWritten() const noexcept
    {
        return sectors_written * 512U;
    }

    bool isVirtualDiskName(const std::string& name) noexcept
    {
        constexpr std::string_view prefixes[] = { "dm-", "md", "loop", "ram", "zram", "nbd", "rbd", "drbd", "fd", "sr", "bcache", "crypt", "vd"};
        for (const auto prefix : prefixes)
        {
            if (name.starts_with(prefix))
            {
                if (prefix == "sr" || prefix == "vd")
                {
                    return false;
                }
                return true;
            }
        }
        return false;
    }

    bool isPartitionName(const std::string& name) noexcept
    {
        if (name.empty())
        {
            return false;
        }
        if (name.starts_with("nvme") || name.starts_with("mmcblk"))
        {
            return name.find('p') != std::string::npos;
        }
        if (name.starts_with("hd") || name.starts_with("sd") || name.starts_with("vd") || name.starts_with("xvd"))
        {
            return std::isdigit(static_cast<unsigned char>(name.back())) != 0;
        }
        return false;
    }

    double calculateProcessCpuPercent(std::uint64_t previous_ticks, std::uint64_t current_ticks, double elapsed_seconds, long clock_ticks) noexcept
    {
        if (elapsed_seconds <= 0.0 || clock_ticks <= 0 || current_ticks < previous_ticks)
        {
            return 0.0;
        }
        const double delta = static_cast<double>(current_ticks - previous_ticks);
        const double available = elapsed_seconds * static_cast<double>(clock_ticks);
        if (available <= 0.0)
        {
            return 0.0;
        }
        return std::max(0.0, delta / available * 100.0);
    }
}
