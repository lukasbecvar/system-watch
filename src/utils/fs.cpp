#include "system_watch/utils/fs.hpp"
#include "system_watch/utils/parse.hpp"
#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace system_watch::utils
{
    namespace
    {
        std::string envOr(const char* name, const std::string& fallback)
        {
            const char* value = std::getenv(name);
            if (value != nullptr && value[0] != '\0')
            {
                return value;
            }
            return fallback;
        }
    }

    std::optional<std::string> readFile(const std::string& path, std::size_t max_bytes)
    {
        const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
        if (fd < 0)
        {
            return std::nullopt;
        }

        struct stat info {};
        std::size_t reserve = 4096;
        if (::fstat(fd, &info) == 0 && info.st_size > 0)
        {
            if (static_cast<std::uint64_t>(info.st_size) > max_bytes)
            {
                ::close(fd);
                return std::nullopt;
            }
            reserve = static_cast<std::size_t>(info.st_size) + 1;
        }

        std::string result;
        result.reserve(reserve);
        char buffer[8192];
        while (result.size() < max_bytes)
        {
            const std::size_t wanted = std::min(sizeof(buffer), max_bytes - result.size());
            const ssize_t count = ::read(fd, buffer, wanted);
            if (count < 0)
            {
                if (errno == EINTR)
                {
                    continue;
                }
                ::close(fd);
                return std::nullopt;
            }
            if (count == 0)
            {
                break;
            }
            result.append(buffer, static_cast<std::size_t>(count));
        }
        ::close(fd);
        return result;
    }

    std::optional<std::string> readTrimmedFile(const std::string& path)
    {
        auto content = readFile(path, 64U * 1024U);
        if (!content.has_value())
        {
            return std::nullopt;
        }
        auto view = trim(*content);
        return std::string(view);
    }

    std::optional<std::uint64_t> readU64File(const std::string& path)
    {
        auto content = readTrimmedFile(path);
        if (!content.has_value())
        {
            return std::nullopt;
        }
        std::uint64_t value = 0;
        if (!parseU64(*content, value))
        {
            return std::nullopt;
        }
        return value;
    }

    std::optional<std::string> readSymlink(const std::string& path)
    {
        char buffer[4096];
        const ssize_t count = ::readlink(path.c_str(), buffer, sizeof(buffer) - 1);
        if (count < 0)
        {
            return std::nullopt;
        }
        return std::string(buffer, static_cast<std::size_t>(count));
    }

    bool pathExists(const std::string& path) noexcept
    {
        struct stat info {};
        return ::stat(path.c_str(), &info) == 0;
    }

    std::string homeDirectory()
    {
        return envOr("HOME", "/tmp");
    }

    std::string xdgConfigDir()
    {
        return envOr("XDG_CONFIG_HOME", homeDirectory() + "/.config") + "/system-watch";
    }

    std::string xdgStateDir()
    {
        const char* state = std::getenv("XDG_STATE_HOME");
        if (state != nullptr && state[0] != '\0')
        {
            return std::string(state) + "/system-watch";
        }
        const char* cache = std::getenv("XDG_CACHE_HOME");
        if (cache != nullptr && cache[0] != '\0')
        {
            return std::string(cache) + "/system-watch";
        }
        return homeDirectory() + "/.local/state/system-watch";
    }

    bool ensureDirectory(const std::string& path, std::string& error)
    {
        std::error_code ec;
        std::filesystem::create_directories(path, ec);
        if (ec)
        {
            error = "cannot create directory " + path + ": " + ec.message();
            return false;
        }
        return true;
    }

    bool writeFileAtomic(const std::string& path, std::string_view content, std::string& error)
    {
        const auto slash = path.find_last_of('/');
        if (slash != std::string::npos)
        {
            if (!ensureDirectory(path.substr(0, slash), error))
            {
                return false;
            }
        }

        const std::string temporary = path + ".tmp." + std::to_string(::getpid());
        const int fd = ::open(temporary.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
        if (fd < 0)
        {
            error = "cannot open " + temporary + ": " + std::strerror(errno);
            return false;
        }

        std::size_t written = 0;
        while (written < content.size())
        {
            const ssize_t count = ::write(fd, content.data() + written, content.size() - written);
            if (count < 0)
            {
                if (errno == EINTR)
                {
                    continue;
                }
                error = "cannot write " + temporary + ": " + std::strerror(errno);
                ::close(fd);
                ::unlink(temporary.c_str());
                return false;
            }
            written += static_cast<std::size_t>(count);
        }
        if (::fsync(fd) != 0)
        {
            error = "cannot sync " + temporary + ": " + std::strerror(errno);
            ::close(fd);
            ::unlink(temporary.c_str());
            return false;
        }
        ::close(fd);
        if (::rename(temporary.c_str(), path.c_str()) != 0)
        {
            error = "cannot replace " + path + ": " + std::strerror(errno);
            ::unlink(temporary.c_str());
            return false;
        }
        return true;
    }
}
