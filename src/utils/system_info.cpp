#include "system_watch/utils/system_info.hpp"
#include "system_watch/utils/fs.hpp"
#include "system_watch/utils/parse.hpp"
#include <sys/utsname.h>
#include <unistd.h>
#include <array>
#include <cstring>

namespace system_watch::utils
{
    double readUptimeSeconds()
    {
        auto content = readFile("/proc/uptime", 4096);
        if (!content.has_value())
        {
            return 0.0;
        }
        const auto token = firstToken(*content);
        double value = 0.0;
        if (!parseDouble(token, value))
        {
            return 0.0;
        }
        return value;
    }

    std::uint64_t readBootTimeEpoch()
    {
        auto content = readFile("/proc/stat", 512U * 1024U);
        if (!content.has_value())
        {
            return 0;
        }
        std::string_view text = *content;
        while (!text.empty())
        {
            const auto line = utils::nextLine(text);
            if (line.starts_with("btime "))
            {
                std::uint64_t value = 0;
                if (parseU64(trim(line.substr(6)), value))
                {
                    return value;
                }
            }
        }
        return 0;
    }

    SystemInfo gatherSystemInfo()
    {
        SystemInfo info;
        std::array<char, 256> hostname{};
        if (::gethostname(hostname.data(), hostname.size() - 1) == 0)
        {
            info.hostname = hostname.data();
        }

        struct utsname kernel {};
        if (::uname(&kernel) == 0)
        {
            info.kernel = kernel.release;
            info.architecture = kernel.machine;
        }

        if (auto os_release = readFile("/etc/os-release", 64U * 1024U); os_release.has_value())
        {
            std::string_view text = *os_release;
            while (!text.empty())
            {
                const auto line = utils::nextLine(text);
                if (line.starts_with("PRETTY_NAME="))
                {
                    auto value = trim(line.substr(12));
                    if (value.size() >= 2 && (value.front() == '"' || value.front() == '\'') && value.back() == value.front())
                    {
                        value.remove_prefix(1);
                        value.remove_suffix(1);
                    }
                    if (!value.empty())
                    {
                        info.distro = std::string(value);
                    }
                    break;
                }
            }
        }

        info.uptime_seconds = readUptimeSeconds();
        info.boot_time_epoch = readBootTimeEpoch();
        return info;
    }
}
