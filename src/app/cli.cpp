#include "system_watch/app/cli.hpp"
#include "system_watch/app/config.hpp"
#include "system_watch/utils/parse.hpp"
#include <cstdlib>
#include <string_view>

namespace system_watch
{
    namespace
    {
        bool parseInterval(std::string_view value, int& out)
        {
            std::int64_t parsed = 0;
            if (!utils::parseI64(value, parsed) || parsed < 250 || parsed > 60000)
            {
                return false;
            }
            out = static_cast<int>(parsed);
            return true;
        }
    }

    CliParseResult parseCommandLine(int argc, char** argv)
    {
        CliParseResult result;
        for (int index = 1; index < argc; ++index)
        {
            const std::string_view argument(argv[index]);
            auto requireValue = [&](const char* option, std::string& target)
            {
                if (index + 1 >= argc)
                {
                    result.ok = false;
                    result.error = std::string(option) + " requires a value";
                    return false;
                }
                target = argv[++index];
                return true;
            };

            if (argument == "-h" || argument == "--help")
            {
                result.options.show_help = true;
            }
            else if (argument == "-V" || argument == "--version")
            {
                result.options.show_version = true;
            }
            else if (argument == "-c" || argument == "--config")
            {
                if (!requireValue("--config", result.options.config_path))
                {
                    return result;
                }
            }
            else if (argument.starts_with("--config="))
            {
                result.options.config_path = std::string(argument.substr(9));
            }
            else if (argument == "-i" || argument == "--interval")
            {
                std::string value;
                if (!requireValue("--interval", value))
                {
                    return result;
                }
                int interval = 0;
                if (!parseInterval(value, interval))
                {
                    result.ok = false;
                    result.error = "invalid interval '" + value + "' (valid range: 250-60000 milliseconds)";
                    return result;
                }
                result.options.interval_ms = interval;
            }
            else if (argument.starts_with("--interval="))
            {
                int interval = 0;
                if (!parseInterval(argument.substr(11), interval))
                {
                    result.ok = false;
                    result.error = "invalid interval (valid range: 250-60000 milliseconds)";
                    return result;
                }
                result.options.interval_ms = interval;
            }
            else if (argument == "--no-gpu")
            {
                result.options.no_gpu = true;
            }
            else if (argument == "--no-network")
            {
                result.options.no_network = true;
            }
            else if (argument == "--no-disk")
            {
                result.options.no_disk = true;
            }
            else if (argument == "--no-color")
            {
                result.options.no_color = true;
            }
            else if (argument == "--ascii")
            {
                result.options.ascii = true;
            }
            else if (argument == "--unicode")
            {
                result.options.ascii = false;
            }
            else if (argument == "--log-level")
            {
                if (!requireValue("--log-level", result.options.log_level))
                {
                    return result;
                }
            }
            else if (argument.starts_with("--log-level="))
            {
                result.options.log_level = std::string(argument.substr(12));
            }
            else
            {
                result.ok = false;
                result.error = "unknown option '" + std::string(argument) + "'";
                return result;
            }
        }
        return result;
    }

    std::string helpText()
    {
        return
            "system-watch " SYSTEM_WATCH_VERSION
            " - Linux system monitor and process manager\n"
            "\n"
            "Usage:\n"
            "  system-watch [OPTIONS]\n"
            "\n"
            "Options:\n"
            "  -c, --config PATH       Load configuration from PATH\n"
            "  -i, --interval MS       Sampling interval, 250-60000 (default 1000)\n"
            "      --no-gpu            Disable GPU collection and panel\n"
            "      --no-network        Disable the network panel\n"
            "      --no-disk           Disable the disk I/O panel\n"
            "      --no-color          Disable colors\n"
            "      --ascii             Use ASCII instead of Unicode glyphs\n"
            "      --unicode           Force Unicode glyphs\n"
            "      --log-level LEVEL   debug, info, warn, or error\n"
            "  -h, --help              Show this help\n"
            "  -V, --version           Show version\n"
            "\n"
            "Keys:\n"
            "  Up/Down     Select process        Tab         Switch panel\n"
            "  F1/?        Help                 F2/o        Settings\n"
            "  F3//        Search               F4/u        Filter by user\n"
            "  F5/t        Toggle process tree  F6/s        Sort menu\n"
            "  F9/k        Kill process         Space       Process details\n"
            "  F10/q       Quit\n"
            "\n"
            "Configuration:\n"
            "  Default path: " + defaultConfigPath() + "\n"
            "  Example:      config/default.toml in the source tree\n";
    }
}
