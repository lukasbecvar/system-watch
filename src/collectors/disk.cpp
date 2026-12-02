#include "system_watch/collectors/disk.hpp"
#include "system_watch/models/network.hpp"
#include "system_watch/utils/fs.hpp"
#include "system_watch/utils/parse.hpp"
#include <algorithm>
#include <filesystem>
#include <stack>
#include <string>
#include <sys/statvfs.h>
#include <unordered_set>
#include <vector>

namespace system_watch::collectors
{
    namespace
    {
        constexpr double kSectorBytes = 512.0;

        std::string unescapeMountField(std::string_view value)
        {
            std::string result;
            result.reserve(value.size());
            for (std::size_t index = 0; index < value.size(); ++index)
            {
                if (value[index] == '\\' && index + 3 < value.size() && value[index + 1] >= '0' && value[index + 1] <= '7' && value[index + 2] >= '0' && value[index + 2] <= '7' && value[index + 3] >= '0' && value[index + 3] <= '7')
                {
                    const int code = (value[index + 1] - '0') * 64 + (value[index + 2] - '0') * 8 + (value[index + 3] - '0');
                    result.push_back(static_cast<char>(code));
                    index += 3;
                    continue;
                }
                result.push_back(value[index]);
            }
            return result;
        }

        bool isPseudoFilesystem(std::string_view fs_type)
        {
            static const std::unordered_set<std::string_view> excluded = {
                "proc", "sysfs", "devtmpfs", "devpts", "tmpfs", "cgroup", "cgroup2",
                "pstore", "securityfs", "debugfs", "tracefs", "bpf", "mqueue",
                "hugetlbfs", "configfs", "fusectl", "autofs", "binfmt_misc",
                "rpc_pipefs", "nsfs", "overlay", "efivarfs", "ramfs", "rootfs",
                "selinuxfs"};
            return excluded.contains(fs_type);
        }

        std::string normalizedDeviceName(const std::string& device)
        {
            std::string name = std::filesystem::path(device).filename().string();
            std::error_code error;
            const auto resolved = std::filesystem::canonical(device, error);
            if (!error && resolved.has_filename())
            {
                name = resolved.filename().string();
            }
            return name;
        }
    }

    std::vector<models::DiskCounters> DiskCollector::parseDiskStats(std::string_view content)
    {
        std::vector<models::DiskCounters> result;
        std::string_view text = content;
        while (!text.empty())
        {
            const auto line = utils::nextLine(text);
            const auto fields = utils::splitWhitespace(line);
            if (fields.size() < 14)
            {
                continue;
            }
            models::DiskCounters counters;
            counters.name = std::string(fields[2]);
            if (counters.name.empty())
            {
                continue;
            }
            bool ok = true;
            const auto parse = [&fields, &ok](std::size_t index, std::uint64_t& target)
            {
                if (!utils::parseU64(fields[index], target))
                {
                    ok = false;
                }
            };
            parse(3, counters.reads_completed);
            parse(4, counters.reads_merged);
            parse(5, counters.sectors_read);
            parse(6, counters.read_ms);
            parse(7, counters.writes_completed);
            parse(8, counters.writes_merged);
            parse(9, counters.sectors_written);
            parse(10, counters.write_ms);
            parse(11, counters.io_in_progress);
            parse(12, counters.io_ticks_ms);
            parse(13, counters.weighted_io_ms);
            if (ok)
            {
                result.push_back(std::move(counters));
            }
        }
        return result;
    }

    std::vector<MountEntry> DiskCollector::parseMounts(std::string_view content)
    {
        std::vector<MountEntry> result;
        std::string_view text = content;
        while (!text.empty())
        {
            const auto line = utils::nextLine(text);
            const auto fields = utils::splitWhitespace(line);
            if (fields.size() < 3)
            {
                continue;
            }
            MountEntry entry;
            entry.device = unescapeMountField(fields[0]);
            entry.mountpoint = unescapeMountField(fields[1]);
            entry.fs_type = std::string(fields[2]);
            if (!entry.device.empty() && !entry.mountpoint.empty())
            {
                result.push_back(std::move(entry));
            }
        }
        return result;
    }

    std::vector<models::DiskCounters> DiskCollector::selectDevices(const std::vector<models::DiskCounters>& all, const DiskCollectorConfig& config, const std::unordered_set<std::string>& virtual_names, const std::unordered_set<std::string>& partition_names)
    {
        std::vector<models::DiskCounters> result;
        for (const auto& device : all)
        {
            const bool is_virtual = virtual_names.contains(device.name) || models::isVirtualDiskName(device.name);
            const bool is_partition = partition_names.contains(device.name) || models::isPartitionName(device.name);
            if (is_partition && !config.show_partitions)
            {
                continue;
            }
            if (is_virtual && !config.show_virtual_devices)
            {
                continue;
            }
            result.push_back(device);
        }
        return result;
    }

    std::unordered_set<std::string> DiskCollector::findDescendants(const std::unordered_map<std::string, Meta>& metadata, const std::vector<std::string>& roots)
    {
        std::unordered_set<std::string> descendants;
        std::vector<std::string> stack = roots;
        while (!stack.empty())
        {
            const std::string current = stack.back();
            stack.pop_back();
            const auto it = metadata.find(current);
            if (it == metadata.end())
            {
                continue;
            }
            for (const auto& slave : it->second.slaves)
            {
                if (descendants.insert(slave).second)
                {
                    stack.push_back(slave);
                }
            }
        }
        return descendants;
    }

    std::unordered_map<std::string, DiskCollector::Meta>DiskCollector::discoverMetadata()
    {
        std::unordered_map<std::string, Meta> metadata;
        std::error_code error;
        const std::filesystem::path base("/sys/class/block");
        std::filesystem::directory_iterator iterator(base, error);
        if (error)
        {
            return metadata;
        }
        const std::filesystem::directory_iterator end;
        for (; iterator != end; iterator.increment(error))
        {
            if (error)
            {
                break;
            }
            const std::string name = iterator->path().filename().string();
            Meta meta;
            meta.partition = utils::pathExists(iterator->path() / "partition");
            meta.virtual_device = models::isVirtualDiskName(name);
            if (!meta.virtual_device)
            {
                meta.virtual_device = utils::pathExists(iterator->path() / "dm") || utils::pathExists(iterator->path() / "md");
            }
            if (!meta.virtual_device && !meta.partition && !utils::pathExists(iterator->path() / "device"))
            {
                meta.virtual_device = true;
            }
            if (meta.partition)
            {
                std::error_code canonical_error;
                const auto resolved = std::filesystem::canonical(iterator->path(), canonical_error);
                if (!canonical_error)
                {
                    meta.parent = resolved.parent_path().filename().string();
                }
                else if (auto link = utils::readSymlink(iterator->path().string()); link.has_value())
                {
                    const auto target = std::filesystem::path(*link).lexically_normal();
                    meta.parent = target.parent_path().filename().string();
                }
            }
            const auto slaves_path = iterator->path() / "slaves";
            std::error_code slaves_error;
            std::filesystem::directory_iterator slaves(slaves_path, slaves_error);
            if (!slaves_error)
            {
                const std::filesystem::directory_iterator slaves_end;
                for (; slaves != slaves_end; slaves.increment(slaves_error))
                {
                    if (slaves_error)
                    {
                        break;
                    }
                    meta.slaves.push_back(slaves->path().filename().string());
                }
            }
            metadata.emplace(name, std::move(meta));
        }
        for (auto& [name, meta] : metadata)
        {
            (void)name;
            if (meta.partition && !meta.parent.empty())
            {
                const auto parent = metadata.find(meta.parent);
                if (parent != metadata.end() && parent->second.virtual_device)
                {
                    meta.virtual_device = true;
                }
            }
        }
        return metadata;
    }

    models::DiskSnapshot DiskCollector::collect(const DiskCollectorConfig& config)
    {
        models::DiskSnapshot snapshot;
        auto content = utils::readFile("/proc/diskstats", 1024U * 1024U);
        if (!content.has_value())
        {
            return snapshot;
        }
        const auto current = parseDiskStats(*content);

        if (metadata_.empty() || ++metadata_age_ >= 5)
        {
            metadata_ = discoverMetadata();
            metadata_age_ = 0;
        }

        const auto now = std::chrono::steady_clock::now();
        double elapsed = 0.0;
        if (has_previous_)
        {
            elapsed = std::chrono::duration<double>(now - last_sample_).count();
        }

        const auto isVirtual = [this](const std::string& name)
        {
            const auto it = metadata_.find(name);
            return (it != metadata_.end() && it->second.virtual_device) || models::isVirtualDiskName(name);
        };
        const auto isPartition = [this](const std::string& name)
        {
            const auto it = metadata_.find(name);
            return (it != metadata_.end() && it->second.partition) || models::isPartitionName(name);
        };
        const auto parentOf = [this](const std::string& name) -> std::string
        {
            const auto it = metadata_.find(name);
            return it != metadata_.end() ? it->second.parent : std::string();
        };

        std::unordered_map<std::string, models::DiskCounters> by_name;
        by_name.reserve(current.size());
        std::unordered_set<std::string> selected;
        for (const auto& counters : current)
        {
            by_name.emplace(counters.name, counters);
            selected.insert(counters.name);
        }

        for (const auto& [name, counters] : by_name)
        {
            (void)counters;
            if (!isPartition(name))
            {
                continue;
            }
            if (!config.show_partitions)
            {
                selected.erase(name);
                continue;
            }
            const std::string parent = parentOf(name);
            if (!parent.empty())
            {
                if (isVirtual(parent) && !config.show_virtual_devices)
                {
                    selected.erase(name);
                }
                else
                {
                    selected.erase(parent);
                }
            }
        }

        if (!config.show_virtual_devices)
        {
            for (const auto& [name, counters] : by_name)
            {
                (void)counters;
                if (isVirtual(name))
                {
                    selected.erase(name);
                }
            }
        }
        else
        {
            std::vector<std::string> virtual_roots;
            for (const auto& name : selected)
            {
                if (isVirtual(name))
                {
                    virtual_roots.push_back(name);
                }
            }
            const auto descendants = findDescendants(metadata_, virtual_roots);
            for (const auto& descendant : descendants)
            {
                selected.erase(descendant);
                const std::string parent = parentOf(descendant);
                if (!parent.empty())
                {
                    selected.erase(parent);
                }
            }
        }

        std::unordered_map<std::string, models::DiskCounters> current_map;
        current_map.reserve(current.size());

        struct SpaceUsage
        {
            std::uint64_t total{0};
            std::uint64_t used{0};
        };
        std::unordered_map<std::string, SpaceUsage> space_by_device;

        const auto resolveSelected = [this, &selected](const std::string& name) -> std::string
        {
            const auto climb = [this, &selected](std::string candidate) -> std::string
            {
                for (int depth = 0; depth < 8; ++depth)
                {
                    if (selected.contains(candidate))
                    {
                        return candidate;
                    }
                    const auto it = metadata_.find(candidate);
                    if (it == metadata_.end() || it->second.parent.empty())
                    {
                        break;
                    }
                    candidate = it->second.parent;
                }
                return {};
            };
            const std::string direct = climb(name);
            if (!direct.empty())
            {
                return direct;
            }
            for (const auto& descendant : findDescendants(metadata_, {name}))
            {
                const std::string resolved = climb(descendant);
                if (!resolved.empty())
                {
                    return resolved;
                }
            }
            return {};
        };

        if (const auto mounts = utils::readFile("/proc/self/mounts", 1024U * 1024U); mounts.has_value())
        {
            std::unordered_set<std::string> seen_devices;
            for (const auto& mount : parseMounts(*mounts))
            {
                if (isPseudoFilesystem(mount.fs_type))
                {
                    continue;
                }
                if (mount.device.rfind(std::string_view("/dev/"), 0) != 0)
                {
                    continue;
                }
                const std::string name = normalizedDeviceName(mount.device);
                if (name.empty() || !seen_devices.insert(name).second)
                {
                    continue;
                }
                const std::string target = resolveSelected(name);
                if (target.empty())
                {
                    continue;
                }
                struct statvfs stats{};
                if (::statvfs(mount.mountpoint.c_str(), &stats) != 0)
                {
                    continue;
                }
                const std::uint64_t fragment = stats.f_frsize > 0 ? stats.f_frsize : stats.f_bsize;
                const std::uint64_t total = static_cast<std::uint64_t>(stats.f_blocks) * fragment;
                const std::uint64_t free_bytes = static_cast<std::uint64_t>(stats.f_bfree) * fragment;
                if (total == 0)
                {
                    continue;
                }
                auto& usage = space_by_device[target];
                usage.total += total;
                usage.used += total > free_bytes ? total - free_bytes : 0;
            }
        }

        for (const auto& counters : current)
        {
            current_map.emplace(counters.name, counters);
            if (!selected.contains(counters.name))
            {
                continue;
            }

            models::DiskDevice device;
            device.name = counters.name;
            device.counters = counters;
            device.virtual_device = isVirtual(counters.name);
            device.partition = isPartition(counters.name);

            const auto space = space_by_device.find(counters.name);
            if (space != space_by_device.end() && space->second.total > 0)
            {
                device.space_total_bytes = space->second.total;
                device.space_used_bytes = space->second.used;
                device.space_percent = std::clamp(static_cast<double>(space->second.used) / static_cast<double>(space->second.total) * 100.0, 0.0, 100.0);
                device.space_available = true;
            }

            if (has_previous_ && elapsed > 0.0)
            {
                const auto previous = previous_.find(counters.name);
                if (previous != previous_.end())
                {
                    const auto& old = previous->second;
                    if (counters.sectors_read < old.sectors_read || counters.sectors_written < old.sectors_written || counters.reads_completed < old.reads_completed || counters.writes_completed < old.writes_completed)
                    {
                        device.counters_valid = false;
                    }
                    else
                    {
                        device.read_rate = static_cast<double>(models::counterDelta(old.sectors_read, counters.sectors_read)) * kSectorBytes / elapsed;
                        device.write_rate = static_cast<double>(models::counterDelta(old.sectors_written, counters.sectors_written)) * kSectorBytes / elapsed;
                        device.read_iops = models::counterRate(old.reads_completed, counters.reads_completed, elapsed);
                        device.write_iops = models::counterRate(old.writes_completed, counters.writes_completed, elapsed);
                        if (counters.io_ticks_ms >= old.io_ticks_ms)
                        {
                            device.busy_available = true;
                            device.busy_percent = std::clamp(static_cast<double>(counters.io_ticks_ms - old.io_ticks_ms) / (elapsed * 1000.0) * 100.0, 0.0, 100.0);
                        }
                    }
                }
            }
            snapshot.devices.push_back(std::move(device));
        }

        previous_ = std::move(current_map);
        last_sample_ = now;
        has_previous_ = true;
        snapshot.elapsed_seconds = elapsed > 0.0 ? elapsed : 0.0;
        snapshot.available = true;
        std::sort(snapshot.devices.begin(), snapshot.devices.end(), [](const models::DiskDevice& a, const models::DiskDevice& b) { return a.name < b.name; });
        return snapshot;
    }
}
