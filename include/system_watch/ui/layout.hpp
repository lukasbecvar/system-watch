#pragma once

#include <cstddef>
#include <optional>
#include "system_watch/app/config.hpp"
#include "system_watch/ui/renderer.hpp"

namespace system_watch::ui
{
    enum class Panel
    {
        None, Cpu, Memory, Gpu, Network, Disk, Processes
    };

    struct Layout
    {
        Rect header;
        Rect cpu;
        Rect memory;
        Rect gpu;
        Rect network;
        Rect disk;
        Rect processes;
        Rect footer;
        bool too_small{false};
        [[nodiscard]] static Layout compute(
            int width, int height, const AppConfig& config,
            std::optional<std::size_t> network_count = std::nullopt,
            std::optional<std::size_t> disk_count = std::nullopt);
    };
}
