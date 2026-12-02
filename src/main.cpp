#include "system_watch/app/application.hpp"
#include "system_watch/utils/logger.hpp"
#include "system_watch/app/config.hpp"
#include "system_watch/utils/fs.hpp"
#include "system_watch/app/cli.hpp"
#include <clocale>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

int main(int argc, char** argv)
{
    std::setlocale(LC_ALL, "");

    const auto parsed = system_watch::parseCommandLine(argc, argv);
    if (!parsed.ok)
    {
        std::cerr << "system-watch: " << parsed.error << "\n\n" << system_watch::helpText();
        return 2;
    }
    if (parsed.options.show_help)
    {
        std::cout << system_watch::helpText();
        return 0;
    }
    if (parsed.options.show_version)
    {
        std::cout << "system-watch " SYSTEM_WATCH_VERSION << '\n';
        return 0;
    }

    auto loaded = system_watch::loadConfig(parsed.options.config_path);
    system_watch::AppConfig config = loaded.config;
    std::vector<std::string> warnings = std::move(loaded.warnings);

    if (parsed.options.interval_ms.has_value())
    {
        config.general.refresh_interval_ms = *parsed.options.interval_ms;
    }
    if (parsed.options.no_gpu)
    {
        config.gpu.enabled = false;
        config.general.show_gpu = false;
    }
    if (parsed.options.no_network)
    {
        config.general.show_network = false;
    }
    if (parsed.options.no_disk)
    {
        config.general.show_disk = false;
    }
    if (parsed.options.no_color)
    {
        config.ui.color = false;
    }
    if (parsed.options.ascii.has_value())
    {
        config.ui.use_unicode = !*parsed.options.ascii;
    }

    std::string log_error;
    const std::string log_directory = system_watch::utils::xdgStateDir();
    if (system_watch::utils::ensureDirectory(log_directory, log_error))
    {
        system_watch::utils::Logger::instance().initialize(log_directory + "/system-watch.log", system_watch::utils::parseLogLevel(parsed.options.log_level));
    }
    for (const auto& warning : warnings)
    {
        system_watch::utils::logWarn("configuration: " + warning);
    }

    system_watch::Application application(std::move(config), loaded.path, std::move(warnings));
    return application.run();
}
