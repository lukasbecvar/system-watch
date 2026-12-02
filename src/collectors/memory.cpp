#include "system_watch/collectors/memory.hpp"
#include "system_watch/utils/fs.hpp"
#include "system_watch/utils/parse.hpp"
#include <algorithm>
#include <string>
#include <string_view>
#include <unordered_map>

namespace system_watch::collectors
{
    models::MemorySnapshot MemoryCollector::parse(std::string_view content)
    {
        std::unordered_map<std::string, std::uint64_t> values;
        std::string_view text = content;
        while (!text.empty())
        {
            const auto line = utils::nextLine(text);
            const auto colon = line.find(':');
            if (colon == std::string_view::npos)
            {
                continue;
            }
            const auto key = utils::trim(line.substr(0, colon));
            auto rest = utils::trim(line.substr(colon + 1));
            const auto space = rest.find(' ');
            auto number = rest;
            if (space != std::string_view::npos)
            {
                number = rest.substr(0, space);
            }
            std::uint64_t value = 0;
            if (!utils::parseU64(number, value))
            {
                continue;
            }
            values.emplace(std::string(key), value);
        }

        const auto get = [&values](const char* key) -> std::uint64_t
        {
            const auto it = values.find(key);
            return it == values.end() ? 0 : it->second;
        };

        models::MemorySnapshot snapshot;
        snapshot.total_kb = get("MemTotal");
        if (snapshot.total_kb == 0)
        {
            return snapshot;
        }
        snapshot.free_kb = get("MemFree");
        snapshot.buffers_kb = get("Buffers");
        snapshot.cached_kb = get("Cached");
        snapshot.sreclaimable_kb = get("SReclaimable");
        snapshot.active_kb = get("Active");
        snapshot.inactive_kb = get("Inactive");
        snapshot.swap_total_kb = get("SwapTotal");
        snapshot.swap_free_kb = get("SwapFree");
        snapshot.available_kb = get("MemAvailable");
        if (snapshot.available_kb == 0)
        {
            snapshot.available_kb = snapshot.free_kb + snapshot.buffers_kb + snapshot.cached_kb + snapshot.sreclaimable_kb;
        }
        snapshot.available_kb = std::min(snapshot.available_kb, snapshot.total_kb);
        snapshot.used_kb = snapshot.total_kb - snapshot.available_kb;
        snapshot.used_percent = 100.0 * static_cast<double>(snapshot.used_kb) / static_cast<double>(snapshot.total_kb);

        if (snapshot.swap_total_kb > 0)
        {
            const std::uint64_t swap_used = snapshot.swap_total_kb > snapshot.swap_free_kb ? snapshot.swap_total_kb - snapshot.swap_free_kb : 0;
            snapshot.swap_used_percent = 100.0 * static_cast<double>(swap_used) / static_cast<double>(snapshot.swap_total_kb);
        }
        snapshot.available = true;
        return snapshot;
    }

    models::MemorySnapshot MemoryCollector::collect() const
    {
        auto content = utils::readFile("/proc/meminfo", 256U * 1024U);
        if (!content.has_value())
        {
            return {};
        }
        return parse(*content);
    }
}
