#pragma once

#include "system_watch/models/process.hpp"
#include <chrono>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>

namespace system_watch::collectors
{
    struct ProcessCollectorConfig
    {
        bool show_threads{false};
        bool show_kernel_threads{true};
    };

    class ProcessCollector
    {
        public:
            ProcessCollector();
            [[nodiscard]] std::shared_ptr<models::ProcessSnapshot> collect(const ProcessCollectorConfig& config);
            struct RawStat
            {
                std::int32_t pid{0};
                std::string comm;
                char state{'?'};
                std::int32_t ppid{0};
                std::uint64_t utime{0};
                std::uint64_t stime{0};
                std::int64_t priority{0};
                std::int64_t nice{0};
                std::int64_t threads{0};
                std::uint64_t starttime{0};
                std::uint64_t vsize_bytes{0};
                std::int64_t rss_pages{0};
                std::uint64_t flags{0};
            };
            [[nodiscard]] static bool parseStat(std::string_view content, RawStat& out);
            [[nodiscard]] static std::shared_ptr<models::ProcessDetails> readDetails(std::int32_t pid);

        private:
            struct Previous
            {
                std::uint64_t ticks{0};
                std::uint64_t starttime{0};
            };
            [[nodiscard]] std::string lookupUser(std::uint32_t uid);
            [[nodiscard]] models::ProcessInfo buildProcess(const RawStat& stat, std::uint32_t uid, bool is_thread, const models::ProcessInfo* parent, std::uint64_t total_memory_kb, double elapsed_seconds,
                const std::unordered_map<std::int32_t, Previous>& old_previous, std::unordered_map<std::int32_t, Previous>& next_previous);
            void addThreads(std::int32_t pid, const models::ProcessInfo& parent, std::vector<models::ProcessInfo>& out, double elapsed_seconds, bool show_kernel_threads, bool have_previous, const std::unordered_map<std::int32_t, Previous>& old_previous,
                std::unordered_map<std::int32_t, Previous>& next_previous);
            std::unordered_map<std::int32_t, Previous> previous_;
            std::unordered_map<std::uint32_t, std::string> user_cache_;
            std::chrono::steady_clock::time_point last_collect_{};
            bool has_previous_{false};
            long clock_ticks_{0};
            long page_size_{4096};
    };
}
