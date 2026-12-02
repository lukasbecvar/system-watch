#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace system_watch::models
{
    struct CpuTimes
    {
        std::uint64_t user{0};
        std::uint64_t nice{0};
        std::uint64_t system{0};
        std::uint64_t idle{0};
        std::uint64_t iowait{0};
        std::uint64_t irq{0};
        std::uint64_t softirq{0};
        std::uint64_t steal{0};
        std::uint64_t guest{0};
        std::uint64_t guest_nice{0};
        [[nodiscard]] std::uint64_t total() const noexcept;
        [[nodiscard]] std::uint64_t busy() const noexcept;
    };

    struct CpuUsage
    {
        double user{0.0};
        double nice{0.0};
        double system{0.0};
        double iowait{0.0};
        double irq{0.0};
        double softirq{0.0};
        double steal{0.0};
        double idle{0.0};
        double total{0.0};
        bool valid{false};
    };

    struct CpuCoreSnapshot
    {
        int index{0};
        CpuTimes times;
        CpuUsage usage;
        double frequency_mhz{0.0};
    };

    struct CpuSnapshot
    {
        CpuTimes aggregate;
        CpuUsage usage;
        std::vector<CpuCoreSnapshot> cores;
        double load_average[3]{0.0, 0.0, 0.0};
        int physical_cores{0};
        int logical_cores{0};
        double average_frequency_mhz{0.0};
        double temperature_c{0.0};
        bool temperature_available{false};
        bool available{false};
    };

    [[nodiscard]] CpuUsage calculateCpuUsage(const CpuTimes& previous, const CpuTimes& current) noexcept;
}
