#pragma once

#include <optional>
#include <string>

namespace system_watch
{
    struct CliOptions
    {
        bool show_help{false};
        bool show_version{false};
        std::string config_path;
        std::optional<int> interval_ms;
        bool no_gpu{false};
        bool no_network{false};
        bool no_disk{false};
        bool no_color{false};
        std::optional<bool> ascii;
        std::string log_level{"warn"};
    };

    struct CliParseResult
    {
        CliOptions options;
        std::string error;
        bool ok{true};
    };

    [[nodiscard]] CliParseResult parseCommandLine(int argc, char** argv);
    [[nodiscard]] std::string helpText();
}
