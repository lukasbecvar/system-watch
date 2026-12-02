#include "system_watch/collectors/cpu.hpp"
#include "system_watch/utils/fs.hpp"
#include "system_watch/utils/parse.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <filesystem>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <unistd.h>

namespace system_watch::collectors
{
    namespace
    {
        bool parseCpuTimes(std::string_view line, models::CpuTimes& times)
        {
            std::vector<std::string_view> fields = utils::splitWhitespace(line);
            if (fields.size() < 5)
            {
                return false;
            }
            std::uint64_t values[10]{};
            const std::size_t count = std::min<std::size_t>(fields.size() - 1, 10);
            for (std::size_t index = 0; index < count; ++index)
            {
                if (!utils::parseU64(fields[index + 1], values[index]))
                {
                    return false;
                }
            }
            times.user = values[0];
            times.nice = values[1];
            times.system = values[2];
            times.idle = values[3];
            times.iowait = values[4];
            times.irq = values[5];
            times.softirq = values[6];
            times.steal = values[7];
            times.guest = values[8];
            times.guest_nice = values[9];
            return true;
        }

        bool readMillidegrees(const std::filesystem::path& path, double& celsius)
        {
            const auto content = utils::readTrimmedFile(path.string());
            if (!content.has_value())
            {
                return false;
            }
            double millidegrees = 0.0;
            if (!utils::parseDouble(*content, millidegrees))
            {
                return false;
            }
            const double value = millidegrees / 1000.0;
            if (!std::isfinite(value) || value <= 0.0 || value > 200.0)
            {
                return false;
            }
            celsius = value;
            return true;
        }

        bool readHwmonTemperature(const std::filesystem::path& directory, double& celsius)
        {
            for (int index = 1; index <= 8; ++index)
            {
                if (readMillidegrees(directory / ("temp" + std::to_string(index) + "_input"), celsius))
                {
                    return true;
                }
            }
            return false;
        }
    }

    CpuCollector::CpuCollector()
    {
        const long logical = ::sysconf(_SC_NPROCESSORS_ONLN);
        physical_cores_ = countPhysicalCores(logical > 0 ? static_cast<int>(logical) : 1);
    }

    bool CpuCollector::parseProcStat(std::string_view content, models::CpuTimes& aggregate, std::vector<models::CpuCoreSnapshot>& cores)
    {
        bool found_aggregate = false;
        cores.clear();
        std::string_view text = content;
        while (!text.empty())
        {
            const auto line = utils::nextLine(text);
            if (!line.starts_with("cpu"))
            {
                continue;
            }
            const auto after = line.substr(3);
            if (after.empty())
            {
                continue;
            }
            if (after.front() == ' ')
            {
                models::CpuTimes parsed;
                if (parseCpuTimes(line, parsed))
                {
                    aggregate = parsed;
                    found_aggregate = true;
                }
                continue;
            }
            const auto space = after.find(' ');
            if (space == std::string_view::npos)
            {
                continue;
            }
            int index = 0;
            const auto number = after.substr(0, space);
            const auto result = std::from_chars(number.data(), number.data() + number.size(), index);
            if (result.ec != std::errc{} || result.ptr != number.data() + number.size())
            {
                continue;
            }
            models::CpuTimes parsed;
            if (!parseCpuTimes(line, parsed))
            {
                continue;
            }
            models::CpuCoreSnapshot core;
            core.index = index;
            core.times = parsed;
            cores.push_back(core);
        }
        std::sort(cores.begin(), cores.end(), [](const models::CpuCoreSnapshot& a, const models::CpuCoreSnapshot& b) { return a.index < b.index; });
        return found_aggregate;
    }

    std::unordered_map<int, models::CpuTimes> CpuCollector::readCoreTimes()
    {
        std::unordered_map<int, models::CpuTimes> result;
        auto content = utils::readFile("/proc/stat", 512U * 1024U);
        if (!content.has_value())
        {
            return result;
        }
        models::CpuTimes aggregate;
        std::vector<models::CpuCoreSnapshot> cores;
        if (!parseProcStat(*content, aggregate, cores))
        {
            return result;
        }
        for (const auto& core : cores)
        {
            result.emplace(core.index, core.times);
        }
        return result;
    }

    void CpuCollector::readFrequencies(std::vector<models::CpuCoreSnapshot>& cores)
    {
        bool missing = false;
        for (auto& core : cores)
        {
            const std::string base = "/sys/devices/system/cpu/cpu" + std::to_string(core.index) + "/cpufreq/";
            std::uint64_t khz = 0;
            if (auto value = utils::readU64File(base + "scaling_cur_freq"); value.has_value() && *value > 0)
            {
                khz = *value;
            }
            else if (auto value2 = utils::readU64File(base + "cpuinfo_cur_freq"); value2.has_value() && *value2 > 0)
            {
                khz = *value2;
            }
            if (khz > 0)
            {
                core.frequency_mhz = static_cast<double>(khz) / 1000.0;
            }
            else
            {
                missing = true;
            }
        }

        if (!missing)
        {
            return;
        }
        auto content = utils::readFile("/proc/cpuinfo", 2U * 1024U * 1024U);
        if (!content.has_value())
        {
            return;
        }
        std::unordered_map<int, double> frequencies;
        int current_cpu = -1;
        std::string_view text = *content;
        while (!text.empty())
        {
            const auto line = utils::nextLine(text);
            if (line.starts_with("processor"))
            {
                const auto colon = line.find(':');
                if (colon != std::string_view::npos)
                {
                    std::uint64_t index = 0;
                    if (utils::parseU64(utils::trim(line.substr(colon + 1)), index))
                    {
                        current_cpu = static_cast<int>(index);
                    }
                }
            }
            else if (line.starts_with("cpu MHz") && current_cpu >= 0)
            {
                const auto colon = line.find(':');
                if (colon != std::string_view::npos)
                {
                    double mhz = 0.0;
                    if (utils::parseDouble(utils::trim(line.substr(colon + 1)), mhz))
                    {
                        frequencies[current_cpu] = mhz;
                    }
                }
            }
        }
        for (auto& core : cores)
        {
            if (core.frequency_mhz <= 0.0)
            {
                if (const auto it = frequencies.find(core.index); it != frequencies.end())
                {
                    core.frequency_mhz = it->second;
                }
            }
        }
    }

    int CpuCollector::countPhysicalCores(int fallback)
    {
        using std::filesystem::directory_iterator;
        std::error_code error;
        std::set<std::pair<std::string, std::string>> cores;
        const std::filesystem::path base("/sys/devices/system/cpu");
        directory_iterator iterator(base, error);
        if (error)
        {
            return std::max(1, fallback);
        }
        const directory_iterator end;
        for (; iterator != end; iterator.increment(error))
        {
            if (error)
            {
                break;
            }
            const std::string name = iterator->path().filename().string();
            if (!name.starts_with("cpu") || name.size() <= 3)
            {
                continue;
            }
            bool numeric = true;
            for (std::size_t index = 3; index < name.size(); ++index)
            {
                if (!std::isdigit(static_cast<unsigned char>(name[index])))
                {
                    numeric = false;
                    break;
                }
            }
            if (!numeric)
            {
                continue;
            }
            const auto topology = iterator->path() / "topology";
            auto package = utils::readTrimmedFile((topology / "physical_package_id").string());
            auto core = utils::readTrimmedFile((topology / "core_id").string());
            if (package.has_value() && core.has_value())
            {
                cores.emplace(*package, *core);
            }
        }
        if (cores.empty())
        {
            return std::max(1, fallback);
        }
        return static_cast<int>(cores.size());
    }

    void CpuCollector::readLoadAverage(double (&out)[3])
    {
        auto content = utils::readFile("/proc/loadavg", 4096);
        if (!content.has_value())
        {
            out[0] = out[1] = out[2] = 0.0;
            return;
        }
        const auto fields = utils::splitWhitespace(*content);
        for (std::size_t index = 0; index < 3; ++index)
        {
            double value = 0.0;
            if (index < fields.size())
            {
                if (!utils::parseDouble(fields[index], value))
                {
                    value = 0.0;
                }
            }
            out[index] = value;
        }
    }

    bool CpuCollector::readTemperature(double& celsius)
    {
        constexpr std::array<std::string_view, 5> drivers =
        {
            "k10temp", "coretemp", "zenpower", "cpu_thermal", "soc_thermal",
        };
        std::error_code hwmon_error;
        const std::filesystem::path hwmon_base("/sys/class/hwmon");
        std::filesystem::directory_iterator hwmon(hwmon_base, hwmon_error);
        if (!hwmon_error)
        {
            const std::filesystem::directory_iterator end;
            for (; hwmon != end; hwmon.increment(hwmon_error))
            {
                if (hwmon_error)
                {
                    break;
                }
                const auto name = utils::readTrimmedFile((hwmon->path() / "name").string());
                if (!name.has_value())
                {
                    continue;
                }
                const bool is_cpu = std::any_of(drivers.begin(), drivers.end(), [&name](std::string_view driver)
                {
                    return *name == driver;
                });
                if (is_cpu && readHwmonTemperature(hwmon->path(), celsius))
                {
                    return true;
                }
            }
        }

        constexpr std::array<std::string_view, 4> thermal_types =
        {
            "x86_pkg_temp", "cpu_thermal", "soc_thermal", "acpitz",
        };
        std::error_code thermal_error;
        const std::filesystem::path thermal_base("/sys/class/thermal");
        std::filesystem::directory_iterator zone(thermal_base, thermal_error);
        if (thermal_error)
        {
            return false;
        }
        std::vector<std::pair<int, std::filesystem::path>> zones;
        const std::filesystem::directory_iterator zone_end;
        for (; zone != zone_end; zone.increment(thermal_error))
        {
            if (thermal_error)
            {
                break;
            }
            const auto type = utils::readTrimmedFile((zone->path() / "type").string());
            if (!type.has_value())
            {
                continue;
            }
            const auto it = std::find(thermal_types.begin(), thermal_types.end(), *type);
            if (it == thermal_types.end())
            {
                continue;
            }
            zones.emplace_back(static_cast<int>(it - thermal_types.begin()), zone->path());
        }
        std::sort(zones.begin(), zones.end(), [](const auto& left, const auto& right)
        {
            return left.first < right.first;
        });
        for (const auto& entry : zones)
        {
            if (readMillidegrees(entry.second / "temp", celsius))
            {
                return true;
            }
        }
        return false;
    }

    models::CpuSnapshot CpuCollector::collect()
    {
        models::CpuSnapshot snapshot;
        auto content = utils::readFile("/proc/stat", 512U * 1024U);
        if (!content.has_value())
        {
            return snapshot;
        }

        std::vector<models::CpuCoreSnapshot> cores;
        models::CpuTimes aggregate;
        if (!parseProcStat(*content, aggregate, cores))
        {
            return snapshot;
        }
        snapshot.available = true;
        snapshot.aggregate = aggregate;
        snapshot.cores = std::move(cores);

        if (has_previous_)
        {
            snapshot.usage = models::calculateCpuUsage(previous_aggregate_, aggregate);
            std::unordered_map<int, models::CpuTimes> current_cores;
            current_cores.reserve(snapshot.cores.size());
            for (auto& core : snapshot.cores)
            {
                const auto it = previous_cores_.find(core.index);
                if (it != previous_cores_.end())
                {
                    core.usage = models::calculateCpuUsage(it->second, core.times);
                }
                current_cores.emplace(core.index, core.times);
            }
            previous_cores_ = std::move(current_cores);
        }
        else
        {
            previous_cores_.clear();
            previous_cores_.reserve(snapshot.cores.size());
            for (const auto& core : snapshot.cores)
            {
                previous_cores_.emplace(core.index, core.times);
            }
        }
        previous_aggregate_ = aggregate;
        has_previous_ = true;

        readFrequencies(snapshot.cores);
        double total_freq = 0.0;
        int freq_count = 0;
        for (const auto& core : snapshot.cores)
        {
            if (core.frequency_mhz > 0.0)
            {
                total_freq += core.frequency_mhz;
                ++freq_count;
            }
        }
        if (freq_count > 0)
        {
            snapshot.average_frequency_mhz = total_freq / freq_count;
        }

        const long logical = ::sysconf(_SC_NPROCESSORS_ONLN);
        snapshot.logical_cores = static_cast<int>(snapshot.cores.size() > 0 ? snapshot.cores.size() : (logical > 0 ? logical : 1));
        snapshot.physical_cores = physical_cores_ > 0 ? physical_cores_ : 1;
        readLoadAverage(snapshot.load_average);
        snapshot.temperature_available = readTemperature(snapshot.temperature_c);
        return snapshot;
    }
}
