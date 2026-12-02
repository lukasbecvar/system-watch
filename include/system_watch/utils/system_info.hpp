#pragma once

#include <cstdint>
#include <string>

namespace system_watch::utils
{
    struct SystemInfo
    {
        std::string hostname{"unknown"};
        std::string distro{"Linux"};
        std::string kernel{"unknown"};
        std::string architecture;
        double uptime_seconds{0.0};
        std::uint64_t boot_time_epoch{0};
    };
    [[nodiscard]] SystemInfo gatherSystemInfo();
    [[nodiscard]] double readUptimeSeconds();
    [[nodiscard]] std::uint64_t readBootTimeEpoch();
}
