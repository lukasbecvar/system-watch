#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace system_watch::models
{
    struct DiskCounters
    {
        std::string name;
        std::uint64_t reads_completed{0};
        std::uint64_t reads_merged{0};
        std::uint64_t sectors_read{0};
        std::uint64_t read_ms{0};
        std::uint64_t writes_completed{0};
        std::uint64_t writes_merged{0};
        std::uint64_t sectors_written{0};
        std::uint64_t write_ms{0};
        std::uint64_t io_in_progress{0};
        std::uint64_t io_ticks_ms{0};
        std::uint64_t weighted_io_ms{0};
        [[nodiscard]] std::uint64_t bytesRead() const noexcept;
        [[nodiscard]] std::uint64_t bytesWritten() const noexcept;
    };

    struct DiskDevice
    {
        std::string name;
        DiskCounters counters;
        bool virtual_device{false};
        bool partition{false};
        bool counters_valid{true};
        double read_rate{0.0};
        double write_rate{0.0};
        double read_iops{0.0};
        double write_iops{0.0};
        double busy_percent{0.0};
        bool busy_available{false};
        std::uint64_t space_total_bytes{0};
        std::uint64_t space_used_bytes{0};
        double space_percent{0.0};
        bool space_available{false};
    };

    struct DiskSnapshot
    {
        std::vector<DiskDevice> devices;
        double elapsed_seconds{0.0};
        bool available{false};
    };

    [[nodiscard]] bool isVirtualDiskName(const std::string& name) noexcept;
    [[nodiscard]] bool isPartitionName(const std::string& name) noexcept;
}
