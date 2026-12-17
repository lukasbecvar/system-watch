#include "system_watch/app/config.hpp"
#include "system_watch/utils/fs.hpp"
#include "system_watch/utils/parse.hpp"
#include <algorithm>
#include <cctype>
#include <charconv>
#include <sstream>
#include <unordered_map>

namespace system_watch
{
    namespace
    {
        enum class ValueKind
        {
            String, Integer, Boolean
        };

        struct Value
        {
            ValueKind kind{ValueKind::String};
            std::string text;
            std::int64_t integer{0};
            bool boolean{false};
        };

        using ValueMap = std::unordered_map<std::string, Value>;

        std::string lowerAscii(std::string_view value)
        {
            std::string result(value);
            std::transform(result.begin(), result.end(), result.begin(), [](unsigned char c)
            {
                return static_cast<char>(std::tolower(c));
            });
            return result;
        }

        std::string_view stripComment(std::string_view line)
        {
            bool in_single = false;
            bool in_double = false;
            bool escaped = false;
            for (std::size_t index = 0; index < line.size(); ++index)
            {
                const char c = line[index];
                if (escaped)
                {
                    escaped = false;
                    continue;
                }
                if (in_double && c == '\\')
                {
                    escaped = true;
                    continue;
                }
                if (!in_single && c == '"')
                {
                    in_double = !in_double;
                }
                else if (!in_double && c == '\'')
                {
                    in_single = !in_single;
                }
                else if (!in_single && !in_double && c == '#')
                {
                    return line.substr(0, index);
                }
            }
            return line;
        }

        std::size_t findUnquoted(std::string_view line, char needle)
        {
            bool in_single = false;
            bool in_double = false;
            bool escaped = false;
            for (std::size_t index = 0; index < line.size(); ++index)
            {
                const char c = line[index];
                if (escaped)
                {
                    escaped = false;
                    continue;
                }
                if (in_double && c == '\\')
                {
                    escaped = true;
                    continue;
                }
                if (!in_single && c == '"')
                {
                    in_double = !in_double;
                }
                else if (!in_double && c == '\'')
                {
                    in_single = !in_single;
                }
                else if (!in_single && !in_double && c == needle)
                {
                    return index;
                }
            }
            return std::string_view::npos;
        }

        bool decodeString(std::string_view raw, std::string& out)
        {
            raw = utils::trim(raw);
            if (raw.size() < 2)
            {
                return false;
            }
            const char quote = raw.front();
            if ((quote != '"' && quote != '\'') || raw.back() != quote)
            {
                return false;
            }
            raw.remove_prefix(1);
            raw.remove_suffix(1);
            out.clear();
            out.reserve(raw.size());
            for (std::size_t index = 0; index < raw.size(); ++index)
            {
                const char c = raw[index];
                if (quote == '\'' || c != '\\')
                {
                    out.push_back(c);
                    continue;
                }
                if (index + 1 >= raw.size())
                {
                    return false;
                }
                const char escaped = raw[++index];
                switch (escaped)
                {
                    case 'n': out.push_back('\n'); break;
                    case 't': out.push_back('\t'); break;
                    case 'r': out.push_back('\r'); break;
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    default: return false;
                }
            }
            return true;
        }

        bool parseIntegerToken(std::string_view raw, std::int64_t& out)
        {
            raw = utils::trim(raw);
            std::string cleaned;
            cleaned.reserve(raw.size());
            for (char c : raw)
            {
                if (c != '_')
                {
                    cleaned.push_back(c);
                }
            }
            if (cleaned.empty())
            {
                return false;
            }
            std::int64_t value = 0;
            const auto result = std::from_chars(cleaned.data(), cleaned.data() + cleaned.size(), value);
            if (result.ec != std::errc{} || result.ptr != cleaned.data() + cleaned.size())
            {
                return false;
            }
            out = value;
            return true;
        }

        bool parseValue(std::string_view raw, Value& value)
        {
            raw = utils::trim(raw);
            if (raw.empty())
            {
                return false;
            }
            if (raw.front() == '"' || raw.front() == '\'')
            {
                value.kind = ValueKind::String;
                return decodeString(raw, value.text);
            }
            if (raw == "true" || raw == "false")
            {
                value.kind = ValueKind::Boolean;
                value.boolean = raw == "true";
                return true;
            }
            if (auto integer = std::int64_t{}; parseIntegerToken(raw, integer))
            {
                value.kind = ValueKind::Integer;
                value.integer = integer;
                return true;
            }
            return false;
        }

        ValueMap parseToml(const std::string& content, std::vector<std::string>& warnings)
        {
            ValueMap values;
            std::string section;
            std::string_view text = content;
            int line_number = 0;

            while (!text.empty())
            {
                ++line_number;
                auto line = utils::nextLine(text);
                line = stripComment(line);
                line = utils::trim(line);
                if (line.empty())
                {
                    continue;
                }
                if (line.front() == '[')
                {
                    if (line.size() < 2 || line.back() != ']')
                    {
                        warnings.push_back("line " + std::to_string(line_number) + ": malformed section header");
                        continue;
                    }
                    auto name = utils::trim(line.substr(1, line.size() - 2));
                    if (name.empty() || name.find_first_of("[]=") != std::string_view::npos)
                    {
                        warnings.push_back("line " + std::to_string(line_number) + ": invalid section name");
                        continue;
                    }
                    section = std::string(name);
                    continue;
                }

                const auto equals = findUnquoted(line, '=');
                if (equals == std::string_view::npos)
                {
                    warnings.push_back("line " + std::to_string(line_number) + ": expected key = value");
                    continue;
                }
                auto key = utils::trim(line.substr(0, equals));
                auto raw_value = utils::trim(line.substr(equals + 1));
                if (key.empty())
                {
                    warnings.push_back("line " + std::to_string(line_number) + ": empty key");
                    continue;
                }
                Value value;
                if (!parseValue(raw_value, value))
                {
                    warnings.push_back("line " + std::to_string(line_number) + ": unsupported or malformed value for '" + std::string(key) + "'");
                    continue;
                }
                const std::string full_key = section.empty() ? std::string(key) : section + "." + std::string(key);
                values[full_key] = value;
            }
            return values;
        }

        void warnType(std::vector<std::string>& warnings, const std::string& key, const char* expected)
        {
            warnings.push_back("configuration key '" + key + "' must be " + expected + "; using default/previous value");
        }

        void applyBoolean(const ValueMap& values, const std::string& key, bool& target, std::vector<std::string>& warnings)
        {
            const auto it = values.find(key);
            if (it == values.end())
            {
                return;
            }
            if (it->second.kind != ValueKind::Boolean)
            {
                warnType(warnings, key, "a boolean");
                return;
            }
            target = it->second.boolean;
        }

        void applyInteger(const ValueMap& values, const std::string& key, int& target, int minimum, int maximum, std::vector<std::string>& warnings)
        {
            const auto it = values.find(key);
            if (it == values.end())
            {
                return;
            }
            if (it->second.kind != ValueKind::Integer)
            {
                warnType(warnings, key, "an integer");
                return;
            }
            const auto value = it->second.integer;
            if (value < minimum || value > maximum)
            {
                warnings.push_back("configuration key '" + key + "' is outside [" + std::to_string(minimum) + ", " + std::to_string(maximum) + "]; clamped");
                target = std::clamp(static_cast<int>(value), minimum, maximum);
                return;
            }
            target = static_cast<int>(value);
        }

        void applyString(const ValueMap& values, const std::string& key, std::string& target, std::vector<std::string>& warnings)
        {
            const auto it = values.find(key);
            if (it == values.end())
            {
                return;
            }
            if (it->second.kind != ValueKind::String)
            {
                warnType(warnings, key, "a string");
                return;
            }
            target = it->second.text;
        }

        bool isKnownKey(const std::string& key)
        {
            static const std::unordered_map<std::string, bool> known =
            {
                {"general.refresh_interval_ms", true},
                {"general.theme", true},
                {"general.show_header", true},
                {"general.show_cpu", true},
                {"general.show_memory", true},
                {"general.show_gpu", true},
                {"general.show_network", true},
                {"general.show_disk", true},
                {"processes.default_sort", true},
                {"processes.refresh_interval_ms", true},
                {"processes.show_threads", true},
                {"processes.show_kernel_threads", true},
                {"network.show_loopback", true},
                {"network.show_virtual_interfaces", true},
                {"disk.show_partitions", true},
                {"disk.show_virtual_devices", true},
                {"gpu.enabled", true},
                {"gpu.preferred_device", true},
                {"memory.show_reclaimable_cache", true},
                {"ui.use_unicode", true},
                {"ui.compact_mode", true},
                {"ui.color", true}
            };
            return known.contains(key);
        }
    }

    models::ProcessSort processSortFromString(std::string_view value, bool& ok) noexcept
    {
        const auto lowered = lowerAscii(value);
        ok = true;
        if (lowered == "cpu")
        {
            return models::ProcessSort::Cpu;
        }
        if (lowered == "memory" || lowered == "mem")
        {
            return models::ProcessSort::Memory;
        }
        if (lowered == "pid")
        {
            return models::ProcessSort::Pid;
        }
        if (lowered == "user")
        {
            return models::ProcessSort::User;
        }
        if (lowered == "priority" || lowered == "pri")
        {
            return models::ProcessSort::Priority;
        }
        if (lowered == "nice" || lowered == "ni")
        {
            return models::ProcessSort::Nice;
        }
        if (lowered == "res" || lowered == "rss")
        {
            return models::ProcessSort::Res;
        }
        if (lowered == "virt" || lowered == "virtual")
        {
            return models::ProcessSort::Virtual;
        }
        if (lowered == "state")
        {
            return models::ProcessSort::State;
        }
        if (lowered == "time" || lowered == "cpu_time")
        {
            return models::ProcessSort::CpuTime;
        }
        if (lowered == "command" || lowered == "cmd")
        {
            return models::ProcessSort::Command;
        }
        ok = false;
        return models::ProcessSort::Cpu;
    }

    const char* processSortToString(models::ProcessSort sort) noexcept
    {
        switch (sort)
        {
            case models::ProcessSort::Pid:
                return "pid";
            case models::ProcessSort::User:
                return "user";
            case models::ProcessSort::Priority:
                return "priority";
            case models::ProcessSort::Nice:
                return "nice";
            case models::ProcessSort::Cpu:
                return "cpu";
            case models::ProcessSort::Memory:
                return "memory";
            case models::ProcessSort::Res:
                return "res";
            case models::ProcessSort::Virtual:
                return "virtual";
            case models::ProcessSort::State:
                return "state";
            case models::ProcessSort::CpuTime:
                return "cpu_time";
            case models::ProcessSort::Command:
                return "command";
        }
        return "cpu";
    }

    ThemeMode themeFromString(std::string_view value, bool& ok) noexcept
    {
        const auto lowered = lowerAscii(value);
        ok = true;
        if (lowered == "dark")
        {
            return ThemeMode::Dark;
        }
        if (lowered == "light")
        {
            return ThemeMode::Light;
        }
        if (lowered == "mono" || lowered == "monochrome")
        {
            return ThemeMode::Mono;
        }
        ok = false;
        return ThemeMode::Dark;
    }

    const char* themeToString(ThemeMode theme) noexcept
    {
        switch (theme)
        {
            case ThemeMode::Dark:
                return "dark";
            case ThemeMode::Light:
                return "light";
            case ThemeMode::Mono:
                return "mono";
        }
        return "dark";
    }

    std::string defaultConfigPath()
    {
        return utils::xdgConfigDir() + "/config.toml";
    }

    ConfigLoadResult loadConfig(const std::string& explicit_path)
    {
        ConfigLoadResult result;
        result.file_requested = !explicit_path.empty();
        result.path = explicit_path.empty() ? defaultConfigPath() : explicit_path;
        auto content = utils::readFile(result.path, 1024U * 1024U);
        if (!content.has_value())
        {
            if (result.file_requested)
            {
                result.warnings.push_back("cannot read configuration file '" + result.path + "'; using defaults");
            }
            return result;
        }

        result.loaded_from_file = true;
        const auto values = parseToml(*content, result.warnings);
        AppConfig& config = result.config;
        applyInteger(values, "general.refresh_interval_ms", config.general.refresh_interval_ms, 250, 60000, result.warnings);
        std::string theme_name = themeToString(config.general.theme);
        applyString(values, "general.theme", theme_name, result.warnings);
        bool theme_ok = true;
        const auto theme = themeFromString(theme_name, theme_ok);
        if (!theme_ok)
        {
            result.warnings.push_back("unknown theme '" + theme_name + "'; using dark");
        }
        else
        {
            config.general.theme = theme;
        }
        applyBoolean(values, "general.show_header", config.general.show_header, result.warnings);
        applyBoolean(values, "general.show_cpu", config.general.show_cpu, result.warnings);
        applyBoolean(values, "general.show_memory", config.general.show_memory, result.warnings);
        applyBoolean(values, "general.show_gpu", config.general.show_gpu, result.warnings);
        applyBoolean(values, "general.show_network", config.general.show_network, result.warnings);
        applyBoolean(values, "general.show_disk", config.general.show_disk, result.warnings);
        std::string sort_name = processSortToString(config.processes.default_sort);
        applyString(values, "processes.default_sort", sort_name, result.warnings);
        bool sort_ok = true;
        const auto sort = processSortFromString(sort_name, sort_ok);
        if (!sort_ok)
        {
            result.warnings.push_back("unknown process sort '" + sort_name + "'; using pid");
        }
        else
        {
            config.processes.default_sort = sort;
        }
        applyInteger(values, "processes.refresh_interval_ms", config.processes.refresh_interval_ms, 250, 60000, result.warnings);
        applyBoolean(values, "processes.show_threads", config.processes.show_threads, result.warnings);
        applyBoolean(values, "processes.show_kernel_threads", config.processes.show_kernel_threads, result.warnings);
        applyBoolean(values, "network.show_loopback", config.network.show_loopback, result.warnings);
        applyBoolean(values, "network.show_virtual_interfaces", config.network.show_virtual_interfaces, result.warnings);
        applyBoolean(values, "disk.show_partitions", config.disk.show_partitions, result.warnings);
        applyBoolean(values, "disk.show_virtual_devices", config.disk.show_virtual_devices, result.warnings);
        applyBoolean(values, "gpu.enabled", config.gpu.enabled, result.warnings);
        applyInteger(values, "gpu.preferred_device", config.gpu.preferred_device, 0, 63, result.warnings);
        applyBoolean(values, "memory.show_reclaimable_cache", config.memory.show_reclaimable_cache, result.warnings);
        applyBoolean(values, "ui.use_unicode", config.ui.use_unicode, result.warnings);
        applyBoolean(values, "ui.compact_mode", config.ui.compact_mode, result.warnings);
        applyBoolean(values, "ui.color", config.ui.color, result.warnings);

        for (const auto& [key, value] : values)
        {
            (void)value;
            if (!isKnownKey(key))
            {
                result.warnings.push_back("unknown configuration key '" + key + "'");
            }
        }
        return result;
    }

    bool saveConfig(const AppConfig& config, const std::string& path, std::string& error)
    {
        std::ostringstream out;
        out << "# system-watch configuration\n";
        out << "# Generated by system-watch. Values are validated on startup.\n\n";
        out << "[general]\n";
        out << "refresh_interval_ms = " << config.general.refresh_interval_ms << '\n';
        out << "theme = \"" << themeToString(config.general.theme) << "\"\n";
        out << "show_header = " << (config.general.show_header ? "true" : "false") << '\n';
        out << "show_cpu = " << (config.general.show_cpu ? "true" : "false") << '\n';
        out << "show_memory = " << (config.general.show_memory ? "true" : "false") << '\n';
        out << "show_gpu = " << (config.general.show_gpu ? "true" : "false") << '\n';
        out << "show_network = " << (config.general.show_network ? "true" : "false") << '\n';
        out << "show_disk = " << (config.general.show_disk ? "true" : "false") << "\n\n";
        out << "[processes]\n";
        out << "default_sort = \"" << processSortToString(config.processes.default_sort) << "\"\n";
        out << "refresh_interval_ms = " << config.processes.refresh_interval_ms << '\n';
        out << "show_threads = " << (config.processes.show_threads ? "true" : "false") << '\n';
        out << "show_kernel_threads = " << (config.processes.show_kernel_threads ? "true" : "false") << "\n\n";
        out << "[network]\n";
        out << "show_loopback = " << (config.network.show_loopback ? "true" : "false") << '\n';
        out << "show_virtual_interfaces = " << (config.network.show_virtual_interfaces ? "true" : "false") << "\n\n";
        out << "[disk]\n";
        out << "show_partitions = " << (config.disk.show_partitions ? "true" : "false") << '\n';
        out << "show_virtual_devices = " << (config.disk.show_virtual_devices ? "true" : "false") << "\n\n";
        out << "[gpu]\n";
        out << "enabled = " << (config.gpu.enabled ? "true" : "false") << '\n';
        out << "preferred_device = " << config.gpu.preferred_device << "\n\n";
        out << "[memory]\n";
        out << "show_reclaimable_cache = " << (config.memory.show_reclaimable_cache ? "true" : "false") << "\n\n";
        out << "[ui]\n";
        out << "use_unicode = " << (config.ui.use_unicode ? "true" : "false") << '\n';
        out << "compact_mode = " << (config.ui.compact_mode ? "true" : "false") << '\n';
        out << "color = " << (config.ui.color ? "true" : "false") << '\n';
        return utils::writeFileAtomic(path, out.str(), error);
    }
}
