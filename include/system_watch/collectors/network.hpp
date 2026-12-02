#pragma once

#include <chrono>
#include <vector>
#include <string>
#include <string_view>
#include <unordered_map>
#include "system_watch/models/network.hpp"

namespace system_watch::collectors
{
    struct NetworkCollectorConfig
    {
        bool include_loopback{true};
        bool include_virtual{true};
    };

    class NetworkCollector
    {
        public:
            [[nodiscard]] models::NetworkSnapshot collect(const NetworkCollectorConfig& config);
            [[nodiscard]] static std::vector<models::NetCounters> parseProcNetDev(std::string_view content);

        private:
            std::unordered_map<std::string, models::NetCounters> previous_;
            std::chrono::steady_clock::time_point last_sample_{};
            bool has_previous_{false};
    };
}
