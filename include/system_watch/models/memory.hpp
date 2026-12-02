#pragma once

#include <cstdint>

namespace system_watch::models
{
    struct MemorySnapshot
    {
        std::uint64_t total_kb{0};
        std::uint64_t free_kb{0};
        std::uint64_t available_kb{0};
        std::uint64_t buffers_kb{0};
        std::uint64_t cached_kb{0};
        std::uint64_t sreclaimable_kb{0};
        std::uint64_t active_kb{0};
        std::uint64_t inactive_kb{0};
        std::uint64_t swap_total_kb{0};
        std::uint64_t swap_free_kb{0};
        std::uint64_t used_kb{0};
        double used_percent{0.0};
        double swap_used_percent{0.0};
        bool available{false};
        [[nodiscard]] std::uint64_t reclaimable_kb() const noexcept;
    };
}
