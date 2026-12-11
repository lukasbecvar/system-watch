#pragma once

#include "system_watch/models/disk.hpp"
#include <chrono>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace system_watch::collectors
{
    struct DiskCollectorConfig
    {
        bool show_partitions{false};
        bool show_virtual_devices{false};
    };

    struct MountEntry
    {
        std::string device;
        std::string mountpoint;
        std::string fs_type;
    };

    class DiskCollector
    {
        public:
            [[nodiscard]] models::DiskSnapshot collect(const DiskCollectorConfig& config);
            [[nodiscard]] static std::vector<models::DiskCounters> parseDiskStats(std::string_view content);
            [[nodiscard]] static std::vector<MountEntry> parseMounts(std::string_view content);
            [[nodiscard]] static std::vector<models::DiskCounters> selectDevices(const std::vector<models::DiskCounters>& all, const DiskCollectorConfig& config, const std::unordered_set<std::string>& virtual_names,
                const std::unordered_set<std::string>& partition_names);

        private:
            struct Meta
            {
                bool virtual_device{false};
                bool partition{false};
                std::string parent;
                std::vector<std::string> slaves;
            };
            [[nodiscard]] static std::unordered_map<std::string, Meta> discoverMetadata();
            [[nodiscard]] static std::unordered_set<std::string> findDescendants(const std::unordered_map<std::string, Meta>& metadata, const std::vector<std::string>& roots);
            std::unordered_map<std::string, models::DiskCounters> previous_;
            std::unordered_map<std::string, Meta> metadata_;
            std::chrono::steady_clock::time_point last_sample_{};
            bool has_previous_{false};
            int metadata_age_{0};
    };
}
