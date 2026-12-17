#pragma once

#include "system_watch/models/process.hpp"
#include <string>
#include <string_view>
#include <vector>

namespace system_watch
{
    enum class ThemeMode
    {
        Dark, Light, Mono
    };

    struct GeneralConfig
    {
        int refresh_interval_ms{1000};
        ThemeMode theme{ThemeMode::Dark};
        bool show_header{true};
        bool show_cpu{true};
        bool show_memory{true};
        bool show_gpu{true};
        bool show_network{true};
        bool show_disk{true};
    };

    struct ProcessConfig
    {
        models::ProcessSort default_sort{models::ProcessSort::Pid};
        int refresh_interval_ms{3000};
        bool show_threads{false};
        bool show_kernel_threads{true};
    };

    struct NetworkConfig
    {
        bool show_loopback{false};
        bool show_virtual_interfaces{true};
    };

    struct DiskConfig
    {
        bool show_partitions{false};
        bool show_virtual_devices{false};
    };

    struct GpuConfig
    {
        bool enabled{true};
        int preferred_device{0};
    };

    struct MemoryConfig
    {
        bool show_reclaimable_cache{false};
    };

    struct UiConfig
    {
        bool use_unicode{true};
        bool compact_mode{false};
        bool color{true};
    };

    struct AppConfig
    {
        GeneralConfig general;
        ProcessConfig processes;
        NetworkConfig network;
        DiskConfig disk;
        GpuConfig gpu;
        MemoryConfig memory;
        UiConfig ui;
    };

    struct ConfigLoadResult
    {
        AppConfig config;
        std::string path;
        std::vector<std::string> warnings;
        bool loaded_from_file{false};
        bool file_requested{false};
    };

    [[nodiscard]] ConfigLoadResult loadConfig(const std::string& explicit_path = {});
    [[nodiscard]] bool saveConfig(const AppConfig& config, const std::string& path, std::string& error);
    [[nodiscard]] std::string defaultConfigPath();
    [[nodiscard]] models::ProcessSort processSortFromString(std::string_view value, bool& ok) noexcept;
    [[nodiscard]] const char* processSortToString(models::ProcessSort sort) noexcept;
    [[nodiscard]] ThemeMode themeFromString(std::string_view value, bool& ok) noexcept;
    [[nodiscard]] const char* themeToString(ThemeMode theme) noexcept;
}
