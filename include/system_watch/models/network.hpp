#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace system_watch::models
{
    struct NetCounters
    {
        std::string name;
        std::uint64_t rx_bytes{0};
        std::uint64_t rx_packets{0};
        std::uint64_t rx_errors{0};
        std::uint64_t rx_dropped{0};
        std::uint64_t tx_bytes{0};
        std::uint64_t tx_packets{0};
        std::uint64_t tx_errors{0};
        std::uint64_t tx_dropped{0};
    };

    struct NetInterface
    {
        std::string name;
        NetCounters counters;
        std::string operstate{"unknown"};
        bool up{false};
        bool loopback{false};
        bool virtual_device{false};
        bool counters_valid{true};
        double rx_rate{0.0};
        double tx_rate{0.0};
        double rx_pps{0.0};
        double tx_pps{0.0};
    };

    struct NetworkSnapshot
    {
        std::vector<NetInterface> interfaces;
        double elapsed_seconds{0.0};
        bool available{false};
    };

    [[nodiscard]] double counterRate(std::uint64_t previous, std::uint64_t current, double elapsed_seconds) noexcept;
    [[nodiscard]] std::uint64_t counterDelta(std::uint64_t previous, std::uint64_t current) noexcept;
}
