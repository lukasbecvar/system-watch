#pragma once

#include <string>
#include <string_view>
#include <unordered_map>
#include "system_watch/models/cpu.hpp"

namespace system_watch::collectors
{
    class CpuCollector
    {
        public:
            CpuCollector();
            [[nodiscard]] models::CpuSnapshot collect();
            [[nodiscard]] static bool parseProcStat(std::string_view content, models::CpuTimes& aggregate, std::vector<models::CpuCoreSnapshot>& cores);

        private:
            [[nodiscard]] static std::unordered_map<int, models::CpuTimes> readCoreTimes();
            static void readFrequencies(std::vector<models::CpuCoreSnapshot>& cores);
            [[nodiscard]] static int countPhysicalCores(int fallback);
            static void readLoadAverage(double (&out)[3]);
            [[nodiscard]] static bool readTemperature(double& celsius);
            bool has_previous_{false};
            models::CpuTimes previous_aggregate_;
            std::unordered_map<int, models::CpuTimes> previous_cores_;
            int physical_cores_{0};
    };
}
