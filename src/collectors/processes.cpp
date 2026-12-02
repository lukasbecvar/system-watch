#include "system_watch/collectors/processes.hpp"
#include "system_watch/utils/format.hpp"
#include "system_watch/utils/fs.hpp"
#include "system_watch/utils/parse.hpp"
#include "system_watch/utils/system_info.hpp"
#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <filesystem>
#include <grp.h>
#include <limits>
#include <optional>
#include <pwd.h>
#include <string>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <unordered_map>
#include <vector>

namespace system_watch::collectors
{
    namespace
    {
        constexpr std::uint64_t kPfKernelThread = 0x00200000U;
        constexpr std::uint32_t kUnknownUid = std::numeric_limits<std::uint32_t>::max();
        bool parsePidName(const char* name, std::int32_t& pid)
        {
            if (name == nullptr || name[0] == '\0')
            {
                return false;
            }
            std::uint64_t value = 0;
            if (!utils::parseU64(name, value) || value == 0 || value > static_cast<std::uint64_t>(std::numeric_limits<std::int32_t>::max()))
            {
                return false;
            }
            pid = static_cast<std::int32_t>(value);
            return true;
        }

        std::string stateToString(char state)
        {
            switch (state)
            {
                case 'R': return "running";
                case 'S': return "sleeping";
                case 'D': return "disk sleep";
                case 'Z': return "zombie";
                case 'T': return "stopped";
                case 't': return "tracing stop";
                case 'X':
                case 'x': return "dead";
                case 'I': return "idle";
                case 'W': return "paging";
                case 'P': return "parked";
                default: return "unknown";
            }
        }

        std::string userForUid(std::uint32_t uid)
        {
            if (uid == kUnknownUid)
            {
                return "?";
            }
            struct passwd entry {};
            struct passwd* result = nullptr;
            char buffer[16384];
            if (::getpwuid_r(static_cast<uid_t>(uid), &entry, buffer, sizeof(buffer), &result) == 0 && result != nullptr && result->pw_name != nullptr)
            {
                return result->pw_name;
            }
            return std::to_string(uid);
        }

        std::uint64_t readMemTotalKb()
        {
            auto content = utils::readFile("/proc/meminfo", 256U * 1024U);
            if (!content.has_value())
            {
                return 0;
            }
            std::string_view text = *content;
            while (!text.empty())
            {
                const auto line = utils::nextLine(text);
                if (!line.starts_with("MemTotal:"))
                {
                    continue;
                }
                const auto fields = utils::splitWhitespace(line.substr(9));
                std::uint64_t value = 0;
                if (!fields.empty() && utils::parseU64(fields[0], value))
                {
                    return value;
                }
            }
            return 0;
        }

        std::optional<std::uint32_t> readOwnerUid(std::int32_t pid)
        {
            struct stat info {};
            const std::string path = "/proc/" + std::to_string(pid);
            if (::stat(path.c_str(), &info) != 0)
            {
                return std::nullopt;
            }
            return static_cast<std::uint32_t>(info.st_uid);
        }
    }

    ProcessCollector::ProcessCollector()
    {
        clock_ticks_ = ::sysconf(_SC_CLK_TCK);
        if (clock_ticks_ <= 0)
        {
            clock_ticks_ = 100;
        }
        page_size_ = ::sysconf(_SC_PAGESIZE);
        if (page_size_ <= 0)
        {
            page_size_ = 4096;
        }
    }

    bool ProcessCollector::parseStat(std::string_view content, RawStat& out)
    {
        const auto open = content.find('(');
        const auto close = content.rfind(')');
        if (open == std::string_view::npos || close == std::string_view::npos || close <= open)
        {
            return false;
        }
        std::uint64_t pid_value = 0;
        if (!utils::parseU64(utils::trim(content.substr(0, open)), pid_value))
        {
            return false;
        }
        out.pid = static_cast<std::int32_t>(pid_value);
        out.comm = std::string(content.substr(open + 1, close - open - 1));
        const auto fields = utils::splitWhitespace(content.substr(close + 1));
        if (fields.size() < 22)
        {
            return false;
        }
        std::int64_t signed_value = 0;
        std::uint64_t unsigned_value = 0;
        if (fields[0].empty())
        {
            return false;
        }
        out.state = fields[0][0];
        if (!utils::parseI64(fields[1], signed_value))
        {
            return false;
        }
        out.ppid = static_cast<std::int32_t>(signed_value);
        if (!utils::parseU64(fields[11], unsigned_value))
        {
            return false;
        }
        out.utime = unsigned_value;
        if (!utils::parseU64(fields[12], unsigned_value))
        {
            return false;
        }
        out.stime = unsigned_value;
        if (utils::parseI64(fields[6], signed_value))
        {
            out.flags = static_cast<std::uint64_t>(signed_value);
        }
        if (!utils::parseI64(fields[15], signed_value))
        {
            return false;
        }
        out.priority = signed_value;
        if (!utils::parseI64(fields[16], signed_value))
        {
            return false;
        }
        out.nice = signed_value;
        if (!utils::parseI64(fields[17], signed_value))
        {
            return false;
        }
        out.threads = signed_value;
        if (!utils::parseU64(fields[19], unsigned_value))
        {
            return false;
        }
        out.starttime = unsigned_value;
        if (!utils::parseU64(fields[20], unsigned_value))
        {
            return false;
        }
        out.vsize_bytes = unsigned_value;
        if (!utils::parseI64(fields[21], signed_value))
        {
            return false;
        }
        out.rss_pages = signed_value;
        return true;
    }

    std::string ProcessCollector::lookupUser(std::uint32_t uid)
    {
        const auto cached = user_cache_.find(uid);
        if (cached != user_cache_.end())
        {
            return cached->second;
        }
        std::string name = userForUid(uid);
        user_cache_.emplace(uid, name);
        return name;
    }

    models::ProcessInfo ProcessCollector::buildProcess(const RawStat& stat, std::uint32_t uid, bool is_thread, const models::ProcessInfo* parent, std::uint64_t total_memory_kb, double elapsed_seconds, const std::unordered_map<std::int32_t, Previous>& old_previous, std::unordered_map<std::int32_t, Previous>& next_previous)
    {
        models::ProcessInfo info;
        info.pid = stat.pid;
        info.ppid = stat.ppid;
        info.user = is_thread && parent != nullptr ? parent->user : lookupUser(uid);
        info.state = stat.state;
        info.priority = static_cast<int>(stat.priority);
        info.nice = static_cast<int>(stat.nice);
        info.threads = stat.threads > 0 ? static_cast<unsigned int>(stat.threads) : 0;
        info.cpu_ticks = stat.utime + stat.stime;
        info.start_ticks = stat.starttime;
        info.kernel_thread = (stat.flags & kPfKernelThread) != 0;
        info.is_thread = is_thread;
        info.accessible = uid != kUnknownUid;
        info.rss_kb = static_cast<std::uint64_t>(std::max<std::int64_t>(0, stat.rss_pages) * static_cast<std::int64_t>(page_size_) / 1024);
        info.virtual_kb = stat.vsize_bytes / 1024;
        if (is_thread && parent != nullptr)
        {
            info.rss_kb = parent->rss_kb;
            info.virtual_kb = parent->virtual_kb;
        }
        if (total_memory_kb > 0)
        {
            info.memory_percent = 100.0 * static_cast<double>(info.rss_kb) / static_cast<double>(total_memory_kb);
        }

        std::string command;
        if (!is_thread)
        {
            if (auto raw = utils::readFile("/proc/" + std::to_string(stat.pid) + "/cmdline", 64U * 1024U); raw.has_value())
            {
                command = utils::commandLineToString(*raw);
            }
        }
        if (command.empty())
        {
            command = "[" + stat.comm + "]";
        }
        info.command = std::move(command);
        info.app = stat.comm.empty() ? "?" : stat.comm;

        if (elapsed_seconds > 0.0)
        {
            const auto previous = old_previous.find(stat.pid);
            if (previous != old_previous.end() && previous->second.starttime == stat.starttime)
            {
                info.cpu_percent = models::calculateProcessCpuPercent(previous->second.ticks, info.cpu_ticks, elapsed_seconds, clock_ticks_);
            }
        }
        next_previous[stat.pid] = Previous{info.cpu_ticks, stat.starttime};
        return info;
    }

    void ProcessCollector::addThreads(std::int32_t pid, const models::ProcessInfo& parent, std::vector<models::ProcessInfo>& out, double elapsed_seconds, bool show_kernel_threads, bool have_previous, const std::unordered_map<std::int32_t, Previous>& old_previous, std::unordered_map<std::int32_t, Previous>& next_previous)
    {
        const std::string task_path = "/proc/" + std::to_string(pid) + "/task";
        DIR* directory = ::opendir(task_path.c_str());
        if (directory == nullptr)
        {
            return;
        }
        while (true)
        {
            errno = 0;
            struct dirent* entry = ::readdir(directory);
            if (entry == nullptr)
            {
                break;
            }
            std::int32_t tid = 0;
            if (!parsePidName(entry->d_name, tid) || tid == pid)
            {
                continue;
            }
            auto content = utils::readFile(task_path + "/" + std::to_string(tid) + "/stat", 64U * 1024U);
            if (!content.has_value())
            {
                continue;
            }
            RawStat stat;
            if (!parseStat(*content, stat) || stat.pid != tid)
            {
                continue;
            }
            const bool kernel = (stat.flags & kPfKernelThread) != 0;
            if (kernel && !show_kernel_threads)
            {
                continue;
            }

            models::ProcessInfo info;
            info.pid = tid;
            info.ppid = pid;
            info.user = parent.user;
            info.state = stat.state;
            info.priority = static_cast<int>(stat.priority);
            info.nice = static_cast<int>(stat.nice);
            info.threads = 1;
            info.cpu_ticks = stat.utime + stat.stime;
            info.start_ticks = stat.starttime;
            info.kernel_thread = kernel;
            info.is_thread = true;
            info.accessible = parent.accessible;
            info.rss_kb = parent.rss_kb;
            info.virtual_kb = parent.virtual_kb;
            info.memory_percent = parent.memory_percent;
            info.command = "{" + stat.comm + "}";
            info.app = stat.comm.empty() ? "?" : stat.comm;
            if (have_previous && elapsed_seconds > 0.0)
            {
                const auto previous = old_previous.find(tid);
                if (previous != old_previous.end() && previous->second.starttime == stat.starttime)
                {
                    info.cpu_percent = models::calculateProcessCpuPercent(previous->second.ticks, info.cpu_ticks, elapsed_seconds, clock_ticks_);
                }
            }
            next_previous[tid] = Previous{info.cpu_ticks, stat.starttime};
            out.push_back(std::move(info));
        }
        ::closedir(directory);
    }

    std::shared_ptr<models::ProcessSnapshot> ProcessCollector::collect(const ProcessCollectorConfig& config)
    {
        auto snapshot = std::make_shared<models::ProcessSnapshot>();
        snapshot->clock_ticks = clock_ticks_;
        snapshot->total_memory_kb = readMemTotalKb();

        DIR* directory = ::opendir("/proc");
        if (directory == nullptr)
        {
            return snapshot;
        }

        const auto now = std::chrono::steady_clock::now();
        double elapsed = 0.0;
        if (has_previous_)
        {
            elapsed = std::chrono::duration<double>(now - last_collect_).count();
        }
        snapshot->elapsed_seconds = elapsed > 0.0 ? elapsed : 0.0;
        const bool have_previous = has_previous_;
        auto old_previous = std::move(previous_);
        previous_.clear();
        std::unordered_map<std::int32_t, Previous> next_previous;
        next_previous.reserve(old_previous.size() + 64);

        int scanned = 0;
        int hidden = 0;
        while (true)
        {
            errno = 0;
            struct dirent* entry = ::readdir(directory);
            if (entry == nullptr)
            {
                break;
            }
            std::int32_t pid = 0;
            if (!parsePidName(entry->d_name, pid))
            {
                continue;
            }
            auto content = utils::readFile("/proc/" + std::to_string(pid) + "/stat", 64U * 1024U);
            if (!content.has_value())
            {
                continue;
            }
            RawStat stat;
            if (!parseStat(*content, stat) || stat.pid != pid)
            {
                continue;
            }
            ++scanned;
            const bool kernel = (stat.flags & kPfKernelThread) != 0;
            if (kernel && !config.show_kernel_threads)
            {
                ++hidden;
                continue;
            }
            const auto uid = readOwnerUid(pid);
            const auto info = buildProcess(stat, uid.value_or(kUnknownUid), false, nullptr, snapshot->total_memory_kb, elapsed, old_previous, next_previous);
            if (config.show_threads)
            {
                addThreads(pid, info, snapshot->processes, elapsed, config.show_kernel_threads, have_previous, old_previous, next_previous);
            }
            snapshot->processes.push_back(info);
        }
        ::closedir(directory);

        previous_ = std::move(next_previous);
        last_collect_ = now;
        has_previous_ = true;
        snapshot->scanned = scanned;
        snapshot->hidden = hidden;
        snapshot->available = true;
        return snapshot;
    }

    std::shared_ptr<models::ProcessDetails> ProcessCollector::readDetails(std::int32_t pid)
    {
        auto content = utils::readFile("/proc/" + std::to_string(pid) + "/stat", 64U * 1024U);
        if (!content.has_value())
        {
            return nullptr;
        }
        RawStat stat;
        if (!parseStat(*content, stat))
        {
            return nullptr;
        }

        long clock_ticks = ::sysconf(_SC_CLK_TCK);
        if (clock_ticks <= 0)
        {
            clock_ticks = 100;
        }
        long page_size = ::sysconf(_SC_PAGESIZE);
        if (page_size <= 0)
        {
            page_size = 4096;
        }

        auto details = std::make_shared<models::ProcessDetails>();
        details->pid = stat.pid;
        details->ppid = stat.ppid;
        details->priority = static_cast<int>(stat.priority);
        details->nice = static_cast<int>(stat.nice);
        details->threads = stat.threads > 0 ? static_cast<unsigned int>(stat.threads) : 0;
        details->cpu_ticks = stat.utime + stat.stime;
        details->rss_kb = static_cast<std::uint64_t>(std::max<std::int64_t>(0, stat.rss_pages) * static_cast<std::int64_t>(page_size) / 1024);
        details->virtual_kb = stat.vsize_bytes / 1024;
        details->start_ticks = stat.starttime;
        details->kernel_thread = (stat.flags & kPfKernelThread) != 0;
        details->state = stateToString(stat.state);
        if (auto uid = readOwnerUid(pid); uid.has_value())
        {
            details->user = userForUid(*uid);
        }

        if (auto raw = utils::readFile("/proc/" + std::to_string(pid) + "/cmdline", 64U * 1024U); raw.has_value())
        {
            details->command = utils::commandLineToString(*raw);
        }
        if (details->command.empty())
        {
            details->command = "[" + stat.comm + "]";
        }
        if (auto exe = utils::readSymlink("/proc/" + std::to_string(pid) + "/exe"); exe.has_value())
        {
            details->exe = *exe;
        }
        if (auto cwd = utils::readSymlink("/proc/" + std::to_string(pid) + "/cwd"); cwd.has_value())
        {
            details->cwd = *cwd;
        }

        if (auto status = utils::readFile("/proc/" + std::to_string(pid) + "/status", 256U * 1024U);
            status.has_value())
            {
            std::string_view text = *status;
            while (!text.empty())
            {
                const auto line = utils::nextLine(text);
                const auto colon = line.find(':');
                if (colon == std::string_view::npos)
                {
                    continue;
                }
                const auto key = utils::trim(line.substr(0, colon));
                const auto value = utils::trim(line.substr(colon + 1));
                if (key == "VmRSS")
                {
                    const auto fields = utils::splitWhitespace(value);
                    std::uint64_t parsed = 0;
                    if (!fields.empty() && utils::parseU64(fields[0], parsed))
                    {
                        details->rss_kb = parsed;
                    }
                }
                else if (key == "VmSwap")
                {
                    const auto fields = utils::splitWhitespace(value);
                    std::uint64_t parsed = 0;
                    if (!fields.empty() && utils::parseU64(fields[0], parsed))
                    {
                        details->swap_kb = parsed;
                    }
                }
                else if (key == "Threads")
                {
                    std::uint64_t parsed = 0;
                    if (utils::parseU64(value, parsed))
                    {
                        details->threads = static_cast<unsigned int>(parsed);
                    }
                }
            }
        }

        details->cpu_time = utils::formatCpuTime(details->cpu_ticks, clock_ticks);

        const std::uint64_t boot_time = utils::readBootTimeEpoch();
        if (boot_time > 0 && clock_ticks > 0)
        {
            const auto started = static_cast<std::time_t>(boot_time + static_cast<std::uint64_t>(details->start_ticks) / static_cast<std::uint64_t>(clock_ticks));
            std::tm local{};
            localtime_r(&started, &local);
            char buffer[64];
            std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &local);
            details->start_time = buffer;
        }

        std::error_code error;
        const std::filesystem::path fd_path = "/proc/" + std::to_string(pid) + "/fd";
        std::filesystem::directory_iterator iterator(fd_path, error);
        if (!error)
        {
            const std::filesystem::directory_iterator end;
            long count = 0;
            for (; iterator != end; iterator.increment(error))
            {
                if (error)
                {
                    count = -1;
                    break;
                }
                ++count;
            }
            details->open_fds = count;
        }

        if (auto io = utils::readFile("/proc/" + std::to_string(pid) + "/io", 64U * 1024U); io.has_value())
        {
            std::string_view text = *io;
            while (!text.empty())
            {
                const auto line = utils::nextLine(text);
                const auto space = line.find(' ');
                if (space == std::string_view::npos)
                {
                    continue;
                }
                const auto key = line.substr(0, space);
                const auto value = utils::trim(line.substr(space + 1));
                std::uint64_t parsed = 0;
                if (key == "read_bytes" && utils::parseU64(value, parsed))
                {
                    details->io_read_bytes = parsed;
                    details->io_available = true;
                }
                else if (key == "write_bytes" && utils::parseU64(value, parsed))
                {
                    details->io_write_bytes = parsed;
                    details->io_available = true;
                }
            }
        }
        return details;
    }
}
