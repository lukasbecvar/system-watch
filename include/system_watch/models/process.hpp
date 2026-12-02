#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace system_watch::models
{
    enum class ProcessSort
    {
        Pid,
        User,
        Priority,
        Nice,
        Cpu,
        Memory,
        Res,
        Virtual,
        State,
        CpuTime,
        Command
    };

    struct ProcessInfo
    {
        std::int32_t pid{0};
        std::int32_t ppid{0};
        std::string user{"?"};
        std::string app;
        std::string command;
        char state{'?'};
        int priority{0};
        int nice{0};
        unsigned int threads{0};
        std::uint64_t cpu_ticks{0};
        double cpu_percent{0.0};
        double memory_percent{0.0};
        std::uint64_t rss_kb{0};
        std::uint64_t virtual_kb{0};
        std::uint64_t start_ticks{0};
        bool kernel_thread{false};
        bool is_thread{false};
        bool accessible{true};
    };

    struct ProcessSnapshot
    {
        std::vector<ProcessInfo> processes;
        std::uint64_t total_memory_kb{0};
        double elapsed_seconds{0.0};
        long clock_ticks{0};
        int scanned{0};
        int hidden{0};
        bool available{false};
    };

    [[nodiscard]] double calculateProcessCpuPercent(std::uint64_t previous_ticks, std::uint64_t current_ticks, double elapsed_seconds, long clock_ticks) noexcept;

    struct ProcessDetails
    {
        std::int32_t pid{0};
        std::int32_t ppid{0};
        std::string user{"?"};
        std::string command;
        std::string exe;
        std::string cwd;
        std::string state;
        int priority{0};
        int nice{0};
        unsigned int threads{0};
        std::uint64_t rss_kb{0};
        std::uint64_t virtual_kb{0};
        std::uint64_t swap_kb{0};
        std::uint64_t cpu_ticks{0};
        std::uint64_t start_ticks{0};
        std::string start_time;
        std::string cpu_time;
        long open_fds{-1};
        std::uint64_t io_read_bytes{0};
        std::uint64_t io_write_bytes{0};
        bool io_available{false};
        bool kernel_thread{false};
    };
}
