#include "system_watch/app/cli.hpp"
#include "system_watch/app/config.hpp"
#include "system_watch/collectors/cpu.hpp"
#include "system_watch/collectors/disk.hpp"
#include "system_watch/collectors/gpu/gpu_manager.hpp"
#include "system_watch/collectors/memory.hpp"
#include "system_watch/collectors/network.hpp"
#include "system_watch/collectors/processes.hpp"
#include "system_watch/models/cpu.hpp"
#include "system_watch/models/disk.hpp"
#include "system_watch/models/memory.hpp"
#include "system_watch/models/network.hpp"
#include "system_watch/models/process.hpp"
#include "system_watch/ui/layout.hpp"
#include "system_watch/ui/process_list.hpp"
#include "system_watch/utils/format.hpp"
#include <gtest/gtest.h>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <vector>
#include <unistd.h>

namespace
{
    using system_watch::models::CpuTimes;

    CpuTimes makeTimes(std::uint64_t user, std::uint64_t nice, std::uint64_t system, std::uint64_t idle, std::uint64_t iowait = 0, std::uint64_t irq = 0, std::uint64_t softirq = 0, std::uint64_t steal = 0, std::uint64_t guest = 0,
        std::uint64_t guest_nice = 0)
    {
        CpuTimes times;
        times.user = user;
        times.nice = nice;
        times.system = system;
        times.idle = idle;
        times.iowait = iowait;
        times.irq = irq;
        times.softirq = softirq;
        times.steal = steal;
        times.guest = guest;
        times.guest_nice = guest_nice;
        return times;
    }

    std::string tempPath(const std::string& name)
    {
        return (std::filesystem::temp_directory_path() / ("system-watch-test-" + std::to_string(::getpid()) + "-" + name)).string();
    }

    void writeText(const std::string& path, const std::string& content)
    {
        std::ofstream stream(path, std::ios::trunc);
        stream << content;
    }
}

TEST(CpuMetrics, TotalAndBusyExcludeGuest)
{
    const auto times = makeTimes(10, 2, 3, 40, 5, 1, 1, 1, 100, 50);
    EXPECT_EQ(times.total(), 63U);
    EXPECT_EQ(times.busy(), 23U);
}

TEST(CpuMetrics, UsageBetweenSamples)
{
    const auto previous = makeTimes(100, 0, 0, 100);
    const auto current = makeTimes(200, 0, 0, 200);
    const auto usage = system_watch::models::calculateCpuUsage(previous, current);
    ASSERT_TRUE(usage.valid);
    EXPECT_NEAR(usage.user, 50.0, 1e-9);
    EXPECT_NEAR(usage.idle, 50.0, 1e-9);
    EXPECT_NEAR(usage.total, 50.0, 1e-9);
}

TEST(CpuMetrics, CounterResetIsInvalid)
{
    const auto previous = makeTimes(100, 0, 0, 100);
    const auto current = makeTimes(50, 0, 0, 150);
    const auto usage = system_watch::models::calculateCpuUsage(previous, current);
    EXPECT_FALSE(usage.valid);
    EXPECT_DOUBLE_EQ(usage.total, 0.0);
}

TEST(CpuMetrics, NoDeltaIsInvalid)
{
    const auto times = makeTimes(1, 2, 3, 4);
    const auto usage = system_watch::models::calculateCpuUsage(times, times);
    EXPECT_FALSE(usage.valid);
}

TEST(CpuCollector, ParsesAggregateAndCores)
{
    const std::string content =
        "cpu  100 20 30 400 50 5 6 7 8 9\n"
        "cpu0 50 10 15 200 25 2 3 4 5 6\n"
        "cpu1 50 10 15 200 25 3 3 3 3 3\n"
        "intr 123 4 5\n";
    system_watch::models::CpuTimes aggregate;
    std::vector<system_watch::models::CpuCoreSnapshot> cores;
    ASSERT_TRUE(system_watch::collectors::CpuCollector::parseProcStat(content, aggregate, cores));
    EXPECT_EQ(aggregate.user, 100U);
    EXPECT_EQ(aggregate.guest, 8U);
    EXPECT_EQ(aggregate.guest_nice, 9U);
    ASSERT_EQ(cores.size(), 2U);
    EXPECT_EQ(cores[0].index, 0);
    EXPECT_EQ(cores[1].index, 1);
    EXPECT_EQ(cores[1].times.softirq, 3U);
}

TEST(CpuCollector, RejectsMalformedInput)
{
    system_watch::models::CpuTimes aggregate;
    std::vector<system_watch::models::CpuCoreSnapshot> cores;
    EXPECT_FALSE(system_watch::collectors::CpuCollector::parseProcStat("not cpu data", aggregate, cores));
    EXPECT_FALSE(system_watch::collectors::CpuCollector::parseProcStat("cpu  1 2 3\n", aggregate, cores));
}

TEST(MemoryCollector, ParsesMeminfoAndComputesUsage)
{
    const std::string content =
        "MemTotal:       1000 kB\n"
        "MemFree:         100 kB\n"
        "MemAvailable:    400 kB\n"
        "Buffers:          50 kB\n"
        "Cached:          100 kB\n"
        "SReclaimable:     20 kB\n"
        "Active:          300 kB\n"
        "Inactive:        200 kB\n"
        "SwapTotal:       500 kB\n"
        "SwapFree:        200 kB\n";
    const auto snapshot = system_watch::collectors::MemoryCollector::parse(content);
    ASSERT_TRUE(snapshot.available);
    EXPECT_EQ(snapshot.total_kb, 1000U);
    EXPECT_EQ(snapshot.available_kb, 400U);
    EXPECT_EQ(snapshot.used_kb, 600U);
    EXPECT_NEAR(snapshot.used_percent, 60.0, 1e-9);
    EXPECT_EQ(snapshot.reclaimable_kb(), 300U);
    EXPECT_NEAR(snapshot.swap_used_percent, 60.0, 1e-9);
}

TEST(MemoryCollector, MissingTotalIsUnavailable)
{
    const auto snapshot = system_watch::collectors::MemoryCollector::parse("MemFree: 10 kB\n");
    EXPECT_FALSE(snapshot.available);
    EXPECT_EQ(snapshot.total_kb, 0U);
}

TEST(CounterMath, RatesAndResets)
{
    EXPECT_DOUBLE_EQ(system_watch::models::counterRate(100, 200, 2.0), 50.0);
    EXPECT_DOUBLE_EQ(system_watch::models::counterRate(200, 100, 2.0), 0.0);
    EXPECT_DOUBLE_EQ(system_watch::models::counterRate(100, 200, 0.0), 0.0);
    EXPECT_EQ(system_watch::models::counterDelta(200, 100), 0U);
    EXPECT_EQ(system_watch::models::counterDelta(100, 200), 100U);
}

TEST(ProcessMetrics, CpuPercent)
{
    EXPECT_DOUBLE_EQ(system_watch::models::calculateProcessCpuPercent(100, 200, 1.0, 100), 100.0);
    EXPECT_DOUBLE_EQ(system_watch::models::calculateProcessCpuPercent(100, 100, 1.0, 100), 0.0);
    EXPECT_DOUBLE_EQ(system_watch::models::calculateProcessCpuPercent(200, 100, 1.0, 100), 0.0);
    EXPECT_DOUBLE_EQ(system_watch::models::calculateProcessCpuPercent(100, 200, 0.0, 100), 0.0);
}

TEST(ProcessCollector, ParsesStatWithSpacesInCommand)
{
    const std::string line =
        "1234 (my proc) S 1 2 3 4 5 2097152 7 8 9 10 11 12 13 14 15 16 17 "
        "18 19 20 21";
    system_watch::collectors::ProcessCollector::RawStat stat;
    ASSERT_TRUE(system_watch::collectors::ProcessCollector::parseStat(line, stat));
    EXPECT_EQ(stat.pid, 1234);
    EXPECT_EQ(stat.comm, "my proc");
    EXPECT_EQ(stat.state, 'S');
    EXPECT_EQ(stat.ppid, 1);
    EXPECT_EQ(stat.flags, 2097152U);
    EXPECT_EQ(stat.utime, 11U);
    EXPECT_EQ(stat.stime, 12U);
    EXPECT_EQ(stat.priority, 15);
    EXPECT_EQ(stat.nice, 16);
    EXPECT_EQ(stat.threads, 17);
    EXPECT_EQ(stat.starttime, 19U);
    EXPECT_EQ(stat.vsize_bytes, 20U);
    EXPECT_EQ(stat.rss_pages, 21);
}

TEST(ProcessCollector, RejectsMalformedStat)
{
    system_watch::collectors::ProcessCollector::RawStat stat;
    EXPECT_FALSE(system_watch::collectors::ProcessCollector::parseStat("1234 bad", stat));
    EXPECT_FALSE(system_watch::collectors::ProcessCollector::parseStat("1234 (x) S 1 2", stat));
}

TEST(NetworkCollector, ParsesProcNetDev)
{
    const std::string content =
        "Inter-|   Receive                                                |  "
        "Transmit\n"
        " face |bytes    packets errs drop fifo frame compressed multicast|bytes "
        "   packets errs drop fifo colls carrier compressed\n"
        "    lo: 1000 10 1 2 0 0 0 0 500 5 3 4 0 0 0 0\n"
        "  eth0: 2000 20 5 6 0 0 0 0 1500 15 7 8 0 0 0 0\n";
    const auto counters = system_watch::collectors::NetworkCollector::parseProcNetDev(content);
    ASSERT_EQ(counters.size(), 2U);
    EXPECT_EQ(counters[0].name, "lo");
    EXPECT_EQ(counters[0].rx_bytes, 1000U);
    EXPECT_EQ(counters[1].name, "eth0");
    EXPECT_EQ(counters[1].tx_dropped, 8U);
}

TEST(NetworkCollector, IgnoresHeadersAndShortLines)
{
    const std::string content =
        "header\n"
        "face\n"
        "  eth0: 1 2 3\n";
    const auto counters = system_watch::collectors::NetworkCollector::parseProcNetDev(content);
    EXPECT_TRUE(counters.empty());
}

TEST(DiskCollector, ParsesDiskstats)
{
    const std::string content =
        "   8       0 sda 100 2 300 4 200 3 400 5 1 10 20\n"
        "   8       1 sda1 10 0 20 0 5 0 6 0 0 1 2\n"
        " 259       0 nvme0n1 1 2 3 4 5 6 7 8 9 10 11\n";
    const auto devices = system_watch::collectors::DiskCollector::parseDiskStats(content);
    ASSERT_EQ(devices.size(), 3U);
    EXPECT_EQ(devices[0].name, "sda");
    EXPECT_EQ(devices[0].reads_completed, 100U);
    EXPECT_EQ(devices[0].sectors_written, 400U);
    EXPECT_EQ(devices[0].io_ticks_ms, 10U);
    EXPECT_EQ(devices[2].name, "nvme0n1");
}

TEST(DiskCollector, FiltersPartitionsAndVirtualDevices)
{
    std::vector<system_watch::models::DiskCounters> all(4);
    all[0].name = "sda";
    all[1].name = "sda1";
    all[2].name = "dm-0";
    all[3].name = "nvme0n1p1";
    system_watch::collectors::DiskCollectorConfig config;
    auto selected = system_watch::collectors::DiskCollector::selectDevices(all, config, {}, {"sda1", "nvme0n1p1"});
    ASSERT_EQ(selected.size(), 1U);
    EXPECT_EQ(selected[0].name, "sda");
    config.show_partitions = true;
    selected = system_watch::collectors::DiskCollector::selectDevices(all, config, {}, {"sda1", "nvme0n1p1"});
    ASSERT_EQ(selected.size(), 3U);
}

TEST(DiskCollector, ParsesMountsAndUnescapesPaths)
{
    const std::string content =
        "/dev/nvme0n1p2 / ext4 rw,relatime 0 0\n"
        "/dev/sda1 /mnt/my\\040disk vfat defaults 0 0\n"
        "tmpfs /run tmpfs rw 0 0\n"
        "broken line\n";
    const auto mounts = system_watch::collectors::DiskCollector::parseMounts(content);
    ASSERT_EQ(mounts.size(), 3U);
    EXPECT_EQ(mounts[0].device, "/dev/nvme0n1p2");
    EXPECT_EQ(mounts[0].mountpoint, "/");
    EXPECT_EQ(mounts[0].fs_type, "ext4");
    EXPECT_EQ(mounts[1].mountpoint, "/mnt/my disk");
    EXPECT_EQ(mounts[2].device, "tmpfs");
}

TEST(DiskCollector, LivePartitionsReplaceTheirParentDisk)
{
    system_watch::collectors::DiskCollector collector;
    system_watch::collectors::DiskCollectorConfig config;
    config.show_partitions = true;
    config.show_virtual_devices = false;
    const auto snapshot = collector.collect(config);
    ASSERT_TRUE(snapshot.available);
    std::set<std::string> names;
    for (const auto& device : snapshot.devices)
    {
        names.insert(device.name);
    }
    int partitions = 0;
    for (const auto& device : snapshot.devices)
    {
        if (!device.partition)
        {
            continue;
        }
        ++partitions;
        std::error_code error;
        const auto resolved = std::filesystem::canonical(std::filesystem::path("/sys/class/block") / device.name, error);
        if (error)
        {
            continue;
        }
        const std::string parent = resolved.parent_path().filename().string();
        EXPECT_FALSE(parent.empty());
        EXPECT_FALSE(names.contains(parent)) << device.name << " and its parent " << parent << " must not both be reported";
    }
    if (partitions == 0)
    {
        GTEST_SKIP() << "host has no partitions to verify";
    }
}

TEST(DiskHelpers, NamesAndBytes)
{
    EXPECT_TRUE(system_watch::models::isVirtualDiskName("dm-0"));
    EXPECT_TRUE(system_watch::models::isVirtualDiskName("loop0"));
    EXPECT_FALSE(system_watch::models::isVirtualDiskName("sda"));
    EXPECT_TRUE(system_watch::models::isPartitionName("sda1"));
    EXPECT_TRUE(system_watch::models::isPartitionName("nvme0n1p1"));
    EXPECT_FALSE(system_watch::models::isPartitionName("nvme0n1"));
    system_watch::models::DiskCounters counters;
    counters.sectors_read = 2;
    counters.sectors_written = 3;
    EXPECT_EQ(counters.bytesRead(), 1024U);
    EXPECT_EQ(counters.bytesWritten(), 1536U);
}

TEST(Formatting, UnitsAndTime)
{
    EXPECT_EQ(system_watch::utils::formatBytes(1024), "1.0 KiB");
    EXPECT_EQ(system_watch::utils::formatBytes(10ULL * 1024 * 1024), "10.0 MiB");
    EXPECT_EQ(system_watch::utils::formatCpuTime(100, 100), "00:01");
    EXPECT_EQ(system_watch::utils::formatUptime(3661), "01:01:01");
}

TEST(Config, LoadsValuesAndReportsUnknownKeys)
{
    const std::string path = tempPath("config.toml");
    writeText(path,
        "[general]\n"
        "refresh_interval_ms = 500\n"
        "theme = \"light\"\n"
        "show_gpu = false\n"
        "[processes]\n"
        "default_sort = \"memory\"\n"
        "show_threads = true\n"
        "[disk]\n"
        "show_partitions = true\n"
        "unknown_key = 1\n"
    );
    const auto result = system_watch::loadConfig(path);
    EXPECT_TRUE(result.loaded_from_file);
    EXPECT_EQ(result.config.general.refresh_interval_ms, 500);
    EXPECT_EQ(result.config.general.theme, system_watch::ThemeMode::Light);
    EXPECT_FALSE(result.config.general.show_gpu);
    EXPECT_EQ(result.config.processes.default_sort, system_watch::models::ProcessSort::Memory);
    EXPECT_TRUE(result.config.processes.show_threads);
    EXPECT_TRUE(result.config.disk.show_partitions);
    EXPECT_FALSE(result.warnings.empty());
    std::filesystem::remove(path);
}

TEST(Config, ClampsInvalidIntervalAndFallsBackForBadValues)
{
    const std::string path = tempPath("invalid.toml");
    writeText(path,
        "[general]\n"
        "refresh_interval_ms = 1\n"
        "theme = \"neon\"\n"
        "show_cpu = \"yes\"\n"
        "[processes]\n"
        "default_sort = \"nonsense\"\n"
    );
    const auto result = system_watch::loadConfig(path);
    EXPECT_EQ(result.config.general.refresh_interval_ms, 250);
    EXPECT_EQ(result.config.general.theme, system_watch::ThemeMode::Dark);
    EXPECT_TRUE(result.config.general.show_cpu);
    EXPECT_EQ(result.config.processes.default_sort, system_watch::models::ProcessSort::Pid);
    EXPECT_GE(result.warnings.size(), 2U);
    std::filesystem::remove(path);
}

TEST(Config, MissingExplicitFileIsReported)
{
    const std::string path = tempPath("does-not-exist.toml");
    const auto result = system_watch::loadConfig(path);
    EXPECT_FALSE(result.loaded_from_file);
    EXPECT_TRUE(result.file_requested);
    EXPECT_FALSE(result.warnings.empty());
}

TEST(Config, RoundTripSave)
{
    system_watch::AppConfig config;
    config.general.refresh_interval_ms = 2000;
    config.general.theme = system_watch::ThemeMode::Mono;
    config.processes.default_sort = system_watch::models::ProcessSort::Pid;
    config.processes.refresh_interval_ms = 5000;
    config.processes.show_threads = true;
    config.disk.show_virtual_devices = true;
    config.gpu.enabled = false;
    const std::string path = tempPath("roundtrip.toml");
    std::string error;
    ASSERT_TRUE(system_watch::saveConfig(config, path, error)) << error;
    const auto loaded = system_watch::loadConfig(path);
    ASSERT_TRUE(loaded.loaded_from_file);
    EXPECT_EQ(loaded.config.general.refresh_interval_ms, 2000);
    EXPECT_EQ(loaded.config.general.theme, system_watch::ThemeMode::Mono);
    EXPECT_EQ(loaded.config.processes.default_sort, system_watch::models::ProcessSort::Pid);
    EXPECT_EQ(loaded.config.processes.refresh_interval_ms, 5000);
    EXPECT_TRUE(loaded.config.processes.show_threads);
    EXPECT_TRUE(loaded.config.disk.show_virtual_devices);
    EXPECT_FALSE(loaded.config.gpu.enabled);
    std::filesystem::remove(path);
}

TEST(Config, ShippedExampleIsValid)
{
    const std::string path = std::string(SYSTEM_WATCH_SOURCE_DIR) + "/config/default.toml";
    const auto loaded = system_watch::loadConfig(path);
    ASSERT_TRUE(loaded.loaded_from_file) << path;
    for (const auto& warning : loaded.warnings)
    {
        ADD_FAILURE() << "example config warning: " << warning;
    }
    EXPECT_EQ(loaded.config.general.refresh_interval_ms, 1000);
    EXPECT_EQ(loaded.config.general.theme, system_watch::ThemeMode::Dark);
    EXPECT_EQ(loaded.config.processes.default_sort, system_watch::models::ProcessSort::Pid);
    EXPECT_EQ(loaded.config.processes.refresh_interval_ms, 3000);
    EXPECT_TRUE(loaded.config.gpu.enabled);
    EXPECT_TRUE(loaded.config.ui.use_unicode);
    EXPECT_TRUE(loaded.config.ui.color);
}

TEST(Layout, FewNetworkAndDiskRowsGiveSpaceToProcesses)
{
    system_watch::AppConfig config;
    const auto many = system_watch::ui::Layout::compute(120, 40, config, 10, 10);
    const auto few = system_watch::ui::Layout::compute(120, 40, config, 1, 1);
    EXPECT_EQ(few.network.h, 3);
    EXPECT_EQ(few.disk.h, 3);
    EXPECT_GT(few.processes.h, many.processes.h);
    EXPECT_GT(few.processes.h, 20);
}

TEST(Layout, FewRowsOnStandardTerminalGrowProcessList)
{
    system_watch::AppConfig config;
    const auto many = system_watch::ui::Layout::compute(80, 24, config, 10, 10);
    const auto few = system_watch::ui::Layout::compute(80, 24, config, 1, 1);
    EXPECT_EQ(few.network.h, 3);
    EXPECT_EQ(few.disk.h, 3);
    EXPECT_GT(few.processes.h, many.processes.h);
}

TEST(Layout, DoesNotShrinkRowsSharedWithGpu)
{
    system_watch::AppConfig config;
    const auto many = system_watch::ui::Layout::compute(70, 40, config, 10, 10);
    const auto few = system_watch::ui::Layout::compute(70, 40, config, 1, 1);
    EXPECT_EQ(few.gpu.h, many.gpu.h);
    EXPECT_LT(few.disk.h, many.disk.h);
    EXPECT_GT(few.processes.h, many.processes.h);
}

TEST(Layout, UnknownCountsKeepTheDefaultDashboard)
{
    system_watch::AppConfig config;
    const auto unknown = system_watch::ui::Layout::compute(120, 40, config);
    const auto many = system_watch::ui::Layout::compute(120, 40, config, 10, 10);
    EXPECT_EQ(unknown.network.h, many.network.h);
    EXPECT_EQ(unknown.disk.h, many.disk.h);
    EXPECT_EQ(unknown.processes.h, many.processes.h);
}

TEST(Cli, ParsesOptionsAndErrors)
{
    const std::vector<std::string> arguments =
    {
        "system-watch", "--interval=750", "--no-gpu", "--ascii", "--log-level", "debug", "--config", "/tmp/test.toml"
    };
    std::vector<char*> argv;
    for (const auto& argument : arguments)
    {
        argv.push_back(const_cast<char*>(argument.c_str()));
    }
    const auto result = system_watch::parseCommandLine(static_cast<int>(argv.size()), argv.data());
    ASSERT_TRUE(result.ok) << result.error;
    ASSERT_TRUE(result.options.interval_ms.has_value());
    EXPECT_EQ(*result.options.interval_ms, 750);
    EXPECT_TRUE(result.options.no_gpu);
    ASSERT_TRUE(result.options.ascii.has_value());
    EXPECT_TRUE(*result.options.ascii);
    EXPECT_EQ(result.options.log_level, "debug");
    EXPECT_EQ(result.options.config_path, "/tmp/test.toml");
    const std::vector<std::string> bad_arguments = {"system-watch", "--bogus"};
    std::vector<char*> bad_argv;
    for (const auto& argument : bad_arguments)
    {
        bad_argv.push_back(const_cast<char*>(argument.c_str()));
    }
    const auto bad = system_watch::parseCommandLine(static_cast<int>(bad_argv.size()), bad_argv.data());
    EXPECT_FALSE(bad.ok);
    EXPECT_FALSE(bad.error.empty());
}

TEST(LiveCollectors, CpuMemoryNetworkDisk)
{
    system_watch::collectors::CpuCollector cpu;
    const auto first_cpu = cpu.collect();
    ASSERT_TRUE(first_cpu.available);
    EXPECT_FALSE(first_cpu.cores.empty());
    EXPECT_GE(first_cpu.logical_cores, 1);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    const auto second_cpu = cpu.collect();
    EXPECT_TRUE(second_cpu.available);
    EXPECT_TRUE(second_cpu.usage.valid);
    if (second_cpu.temperature_available)
    {
        EXPECT_GT(second_cpu.temperature_c, 0.0);
        EXPECT_LT(second_cpu.temperature_c, 200.0);
    }
    const auto memory = system_watch::collectors::MemoryCollector{}.collect();
    ASSERT_TRUE(memory.available);
    EXPECT_GT(memory.total_kb, 0U);
    EXPECT_LE(memory.available_kb, memory.total_kb);
    system_watch::collectors::NetworkCollector network;
    system_watch::collectors::NetworkCollectorConfig network_config;
    network_config.include_loopback = true;
    network_config.include_virtual = true;
    const auto first_network = network.collect(network_config);
    ASSERT_TRUE(first_network.available);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    const auto second_network = network.collect(network_config);
    EXPECT_TRUE(second_network.available);
    system_watch::collectors::DiskCollector disk;
    system_watch::collectors::DiskCollectorConfig disk_config;
    disk_config.show_partitions = false;
    disk_config.show_virtual_devices = false;
    const auto first_disk = disk.collect(disk_config);
    ASSERT_TRUE(first_disk.available);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    const auto second_disk = disk.collect(disk_config);
    EXPECT_TRUE(second_disk.available);
}

TEST(LiveCollectors, ProcessesAndDetails)
{
    system_watch::collectors::ProcessCollector collector;
    system_watch::collectors::ProcessCollectorConfig config;
    config.show_threads = false;
    config.show_kernel_threads = true;
    const auto first = collector.collect(config);
    ASSERT_TRUE(first->available);
    EXPECT_FALSE(first->processes.empty());
    bool found_self = false;
    for (const auto& process : first->processes)
    {
        if (process.pid == static_cast<std::int32_t>(::getpid()))
        {
            found_self = true;
            EXPECT_FALSE(process.command.empty());
            EXPECT_FALSE(process.app.empty());
            EXPECT_EQ(process.user.empty(), false);
            break;
        }
    }
    EXPECT_TRUE(found_self);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    const auto second = collector.collect(config);
    EXPECT_TRUE(second->available);
    const auto details = system_watch::collectors::ProcessCollector::readDetails(::getpid());
    ASSERT_NE(details, nullptr);
    EXPECT_EQ(details->pid, static_cast<std::int32_t>(::getpid()));
    EXPECT_FALSE(details->command.empty());
    EXPECT_FALSE(details->state.empty());
}

TEST(ProcessList, ScrollAndRowSelectionStayInBounds)
{
    system_watch::ui::ProcessList list;
    list.scrollView(3);
    EXPECT_FALSE(list.selectVisibleRow(0));

    auto snapshot = std::make_shared<system_watch::models::ProcessSnapshot>();
    for (int pid = 1; pid <= 10; ++pid)
    {
        system_watch::models::ProcessInfo process;
        process.pid = pid;
        snapshot->processes.push_back(process);
    }
    list.setSnapshot(snapshot);

    // Before the first render the viewport is a single row.
    list.scrollView(3);
    EXPECT_EQ(list.selectedPid(), 4);
    EXPECT_TRUE(list.selectVisibleRow(0));
    EXPECT_EQ(list.selectedPid(), 4);
    EXPECT_FALSE(list.selectVisibleRow(1));
    EXPECT_FALSE(list.selectVisibleRow(-1));
    list.scrollView(100);
    EXPECT_EQ(list.selectedPid(), 10);
    list.scrollView(-100);
    EXPECT_EQ(list.selectedPid(), 1);
}

TEST(LiveCollectors, GpuManagerNeverThrows)
{
    system_watch::collectors::gpu::GpuManager manager;
    EXPECT_NO_THROW(manager.initialize());
    EXPECT_TRUE(manager.initialized());
    EXPECT_NO_THROW({
        const auto snapshot = manager.collect(0);
        EXPECT_FALSE(snapshot.provider_status.empty());
    });
    EXPECT_NO_THROW(manager.shutdown());
}
