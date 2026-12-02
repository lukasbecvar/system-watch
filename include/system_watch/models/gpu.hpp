#pragma once

#include <optional>
#include <string>
#include <vector>

namespace system_watch::models
{
    struct GpuInfo
    {
        int index{0};
        std::string name;
        std::string vendor;
        std::string provider;
        std::string pci_id;
        std::optional<double> utilization_percent;
        std::optional<double> memory_total_mb;
        std::optional<double> memory_used_mb;
        std::optional<double> temperature_c;
        std::optional<double> power_w;
        std::optional<double> power_limit_w;
        std::optional<double> core_clock_mhz;
        std::optional<double> memory_clock_mhz;
    };

    struct GpuSnapshot
    {
        std::vector<GpuInfo> devices;
        std::vector<std::string> provider_status;
        bool enabled{false};
        bool available{false};
    };
}
