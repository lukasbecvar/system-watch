#include "system_watch/collectors/network.hpp"
#include "system_watch/utils/fs.hpp"
#include "system_watch/utils/parse.hpp"
#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

namespace system_watch::collectors
{
    namespace
    {
        constexpr unsigned int kIffUp = 0x1U;
        bool readInterfaceFlags(const std::string& name, unsigned int& flags)
        {
            auto value = utils::readTrimmedFile("/sys/class/net/" + name + "/flags");
            if (!value.has_value())
            {
                return false;
            }
            char* end = nullptr;
            const unsigned long parsed = std::strtoul(value->c_str(), &end, 0);
            if (end == value->c_str())
            {
                return false;
            }
            flags = static_cast<unsigned int>(parsed);
            return true;
        }

        bool isVirtualInterface(const std::string& name)
        {
            if (name == "lo")
            {
                return false;
            }
            if (name.starts_with("veth") || name.starts_with("docker") || name.starts_with("br-") || name.starts_with("virbr") || name.starts_with("tun") || name.starts_with("tap") || name.starts_with("wg") || name.starts_with("tailscale")
                || name.starts_with("zt") || name.starts_with("vxlan") || name.starts_with("dummy") || name.starts_with("ifb") || name.starts_with("bond"))
            {
                return true;
            }
            return !utils::pathExists("/sys/class/net/" + name + "/device");
        }
    }

    std::vector<models::NetCounters> NetworkCollector::parseProcNetDev(std::string_view content)
    {
        std::vector<models::NetCounters> result;
        std::string_view text = content;
        int line_number = 0;
        while (!text.empty())
        {
            auto line = utils::nextLine(text);
            ++line_number;
            if (line_number <= 2)
            {
                continue;
            }
            const auto colon = line.find(':');
            if (colon == std::string_view::npos)
            {
                continue;
            }
            models::NetCounters counters;
            counters.name = std::string(utils::trim(line.substr(0, colon)));
            if (counters.name.empty())
            {
                continue;
            }
            const auto fields = utils::splitWhitespace(line.substr(colon + 1));
            if (fields.size() < 16)
            {
                continue;
            }
            const auto parse = [&fields](std::size_t index, std::uint64_t& target)
            {
                return utils::parseU64(fields[index], target);
            };
            if (!parse(0, counters.rx_bytes) || !parse(1, counters.rx_packets) || !parse(2, counters.rx_errors) || !parse(3, counters.rx_dropped) || !parse(8, counters.tx_bytes) || !parse(9, counters.tx_packets) || !parse(10, counters.tx_errors)
                || !parse(11, counters.tx_dropped))
            {
                continue;
            }
            result.push_back(std::move(counters));
        }
        return result;
    }

    models::NetworkSnapshot NetworkCollector::collect(const NetworkCollectorConfig& config)
    {
        models::NetworkSnapshot snapshot;
        auto content = utils::readFile("/proc/net/dev", 512U * 1024U);
        if (!content.has_value())
        {
            return snapshot;
        }
        auto current = parseProcNetDev(*content);
        if (current.empty())
        {
            return snapshot;
        }

        const auto now = std::chrono::steady_clock::now();
        double elapsed = 0.0;
        if (has_previous_)
        {
            elapsed = std::chrono::duration<double>(now - last_sample_).count();
        }
        snapshot.elapsed_seconds = elapsed > 0.0 ? elapsed : 0.0;
        std::unordered_map<std::string, models::NetCounters> current_map;
        current_map.reserve(current.size());

        for (const auto& counters : current)
        {
            current_map.emplace(counters.name, counters);
            const bool loopback = counters.name == "lo";
            if (loopback && !config.include_loopback)
            {
                continue;
            }
            const bool virtual_device = isVirtualInterface(counters.name);
            if (virtual_device && !config.include_virtual)
            {
                continue;
            }

            models::NetInterface interface;
            interface.name = counters.name;
            interface.counters = counters;
            interface.loopback = loopback;
            interface.virtual_device = virtual_device;

            auto state = utils::readTrimmedFile("/sys/class/net/" + counters.name + "/operstate");
            interface.operstate = state.value_or("unknown");
            unsigned int flags = 0;
            if (readInterfaceFlags(counters.name, flags))
            {
                interface.up = (flags & kIffUp) != 0;
            }
            else
            {
                interface.up = interface.operstate == "up";
            }
            if (interface.operstate == "down")
            {
                interface.up = false;
            }

            if (has_previous_ && elapsed > 0.0)
            {
                const auto previous = previous_.find(counters.name);
                if (previous != previous_.end())
                {
                    const auto& old = previous->second;
                    if (counters.rx_bytes < old.rx_bytes || counters.tx_bytes < old.tx_bytes || counters.rx_packets < old.rx_packets || counters.tx_packets < old.tx_packets)
                    {
                        interface.counters_valid = false;
                    }
                    else
                    {
                        interface.rx_rate = models::counterRate(old.rx_bytes, counters.rx_bytes, elapsed);
                        interface.tx_rate = models::counterRate(old.tx_bytes, counters.tx_bytes, elapsed);
                        interface.rx_pps = models::counterRate(old.rx_packets, counters.rx_packets, elapsed);
                        interface.tx_pps = models::counterRate(old.tx_packets, counters.tx_packets, elapsed);
                    }
                }
            }
            snapshot.interfaces.push_back(std::move(interface));
        }

        previous_ = std::move(current_map);
        last_sample_ = now;
        has_previous_ = true;
        snapshot.available = true;

        std::sort(snapshot.interfaces.begin(), snapshot.interfaces.end(), [](const models::NetInterface& a, const models::NetInterface& b)
        {
            if (a.virtual_device != b.virtual_device)
            {
                return !a.virtual_device;
            }
            if (a.up != b.up)
            {
                return a.up;
            }
            return a.name < b.name;
        });
        return snapshot;
    }
}
