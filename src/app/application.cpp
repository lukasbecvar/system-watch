#include "system_watch/app/application.hpp"
#include "system_watch/utils/format.hpp"
#include "system_watch/utils/logger.hpp"
#include "system_watch/utils/parse.hpp"
#include <ncurses.h>
#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <unistd.h>

namespace system_watch
{
    namespace
    {
        volatile std::sig_atomic_t g_quit_requested = 0;

        void handleSignal(int)
        {
            g_quit_requested = 1;
        }

        constexpr std::array<models::ProcessSort, 11> kSortFields =
        {
            models::ProcessSort::Cpu,
            models::ProcessSort::Memory,
            models::ProcessSort::Res,
            models::ProcessSort::Virtual,
            models::ProcessSort::Pid,
            models::ProcessSort::User,
            models::ProcessSort::Priority,
            models::ProcessSort::Nice,
            models::ProcessSort::State,
            models::ProcessSort::CpuTime,
            models::ProcessSort::Command,
        };

        constexpr std::array<int, 11> kRefreshPresets =
        {
            250, 500, 750, 1000, 1500, 2000, 3000, 5000, 10000, 30000, 60000
        };

        int stepRefreshInterval(int current, int direction)
        {
            if (direction > 0)
            {
                for (int preset : kRefreshPresets)
                {
                    if (preset > current)
                    {
                        return preset;
                    }
                }
                return kRefreshPresets.back();
            }
            for (auto it = kRefreshPresets.rbegin(); it != kRefreshPresets.rend(); ++it)
            {
                if (*it < current)
                {
                    return *it;
                }
            }
            return kRefreshPresets.front();
        }

        std::string sortName(models::ProcessSort sort)
        {
            switch (sort)
            {
                case models::ProcessSort::Pid: return "PID";
                case models::ProcessSort::User: return "User";
                case models::ProcessSort::Priority: return "Priority";
                case models::ProcessSort::Nice: return "Nice";
                case models::ProcessSort::Cpu: return "CPU";
                case models::ProcessSort::Memory: return "Memory";
                case models::ProcessSort::Res: return "Resident memory";
                case models::ProcessSort::Virtual: return "Virtual memory";
                case models::ProcessSort::State: return "State";
                case models::ProcessSort::CpuTime: return "CPU time";
                case models::ProcessSort::Command: return "Command";
            }
            return "CPU";
        }

        int sortIndex(models::ProcessSort sort)
        {
            for (std::size_t index = 0; index < kSortFields.size(); ++index)
            {
                if (kSortFields[index] == sort)
                {
                    return static_cast<int>(index);
                }
            }
            return 0;
        }

        void eraseLastUtf8(std::string& text)
        {
            if (text.empty())
            {
                return;
            }
            std::size_t index = text.size() - 1;
            while (index > 0 && (static_cast<unsigned char>(text[index]) & 0xC0U) == 0x80U)
            {
                --index;
            }
            text.erase(index);
        }

        bool printableKey(int key)
        {
            return key >= 32 && key < 127;
        }

        std::string truncateFor(std::string value, std::size_t limit)
        {
            if (value.size() > limit)
            {
                value.resize(limit);
                value += "...";
            }
            return value;
        }
    }

    Application::Application(AppConfig config, std::string config_path, std::vector<std::string> warnings): config_(std::move(config)), config_path_(std::move(config_path)), warnings_(std::move(warnings)), system_info_(utils::gatherSystemInfo())
    {
        if (!warnings_.empty())
        {
            setStatus("Configuration: " + warnings_.front() + (warnings_.size() > 1 ? " (+" + std::to_string(warnings_.size() - 1) + " more)" : ""), true);
        }
    }

    Application::~Application()
    {
        if (sampler_)
        {
            sampler_->stop();
        }
        renderer_.reset();
        terminal_.shutdown();
    }

    int Application::run()
    {
        if (!terminal_.initialize())
        {
            std::cerr << "system-watch: cannot initialize the terminal (TERM is not set?)\n";
            return 1;
        }
        theme_.initialize(config_.general.theme, config_.ui.color && terminal_.color());
        renderer_ = std::make_unique<Renderer>(terminal_, theme_);
        applyUnicodeSetting();
        process_list_.setSortField(config_.processes.default_sort);
        dashboard_.selectGpu(config_.gpu.preferred_device);
        snapshot_ = state_.latest();
        if (snapshot_ && snapshot_->processes && snapshot_->processes->available)
        {
            process_list_.setSnapshot(snapshot_->processes);
        }
        std::signal(SIGINT, handleSignal);
        std::signal(SIGTERM, handleSignal);
        g_quit_requested = 0;
        sampler_ = std::make_unique<Sampler>(config_, state_);
        sampler_->start();
        ::timeout(100);
        while (running_ && g_quit_requested == 0)
        {
            const int key = ::getch();
            if (key != ERR)
            {
                dirty_ = true;
                if (overlay_ == Overlay::None && activeFocus() == Panel::Processes)
                {
                    last_process_input_ = std::chrono::steady_clock::now();
                }
                if (!handleKey(key))
                {
                    running_ = false;
                }
            }
            if (g_quit_requested != 0)
            {
                running_ = false;
                break;
            }

            auto latest = state_.latest();
            if (latest && (!snapshot_ || latest->sequence != snapshot_->sequence))
            {
                if (!paused_)
                {
                    snapshot_ = std::move(latest);
                    const auto now = std::chrono::steady_clock::now();
                    const bool due = now - last_process_refresh_ >= std::chrono::milliseconds(config_.processes.refresh_interval_ms);
                    const bool browsing = now - last_process_input_ < kProcessBrowseHold;
                    if (force_process_refresh_ || (due && !browsing))
                    {
                        process_list_.setSnapshot(snapshot_->processes);
                        last_process_refresh_ = now;
                        force_process_refresh_ = false;
                    }
                    if (overlay_ == Overlay::Details)
                    {
                        refreshDetails();
                    }
                    dirty_ = true;
                }
            }

            if (!status_message_.empty() && std::chrono::steady_clock::now() >= status_expiry_)
            {
                status_message_.clear();
                status_warning_ = false;
                dirty_ = true;
            }

            if (dirty_)
            {
                draw();
                dirty_ = false;
            }
        }

        if (sampler_)
        {
            sampler_->stop();
        }
        renderer_.reset();
        terminal_.shutdown();
        return 0;
    }

    std::vector<Panel> Application::focusOrder() const
    {
        std::vector<Panel> order;
        order.push_back(Panel::Processes);
        if (config_.general.show_cpu)
        {
            order.push_back(Panel::Cpu);
        }
        if (config_.general.show_memory)
        {
            order.push_back(Panel::Memory);
        }
        if (config_.general.show_gpu)
        {
            order.push_back(Panel::Gpu);
        }
        if (config_.general.show_network)
        {
            order.push_back(Panel::Network);
        }
        if (config_.general.show_disk)
        {
            order.push_back(Panel::Disk);
        }
        return order;
    }

    Panel Application::activeFocus() const
    {
        for (Panel panel : focusOrder())
        {
            if (panel == focus_)
            {
                return focus_;
            }
        }
        return Panel::Processes;
    }

    void Application::cycleFocus(int direction)
    {
        const auto order = focusOrder();
        if (order.empty())
        {
            focus_ = Panel::Processes;
            return;
        }
        const Panel current = activeFocus();
        const auto it = std::find(order.begin(), order.end(), current);
        int index = it == order.end() ? 0 : static_cast<int>(it - order.begin());
        index = (index + direction + static_cast<int>(order.size())) % static_cast<int>(order.size());
        focus_ = order[static_cast<std::size_t>(index)];
    }

    bool Application::isQuitKey(int key) const
    {
        return key == KEY_F(10) || key == 'q' || key == 'Q';
    }

    std::string Application::overlayFooter() const
    {
        switch (overlay_)
        {
            case Overlay::Help: return "Any key closes help";
            case Overlay::Settings:
                return "Up/Down select   Left/Right refresh   Enter toggle   s save   Esc close";
            case Overlay::SortMenu:
                return "Up/Down select   Enter apply   r reverse   Esc close";
            case Overlay::Details: return "Space/Esc/click close   details refresh every sample";
            case Overlay::ConfirmKill: return "y confirm SIGKILL   n/Esc cancel";
            case Overlay::Prompt: return "Enter apply   Esc cancel";
            case Overlay::None: break;
        }
        return {};
    }

    bool Application::handleKey(int key)
    {
        if (key == KEY_RESIZE)
        {
            terminal_.updateSize();
            return true;
        }
        if (key == KEY_MOUSE)
        {
            handleMouse();
            return true;
        }
        if (key == KEY_F(10))
        {
            return false;
        }

        switch (overlay_)
        {
            case Overlay::Prompt:
                return handlePrompt(key);
            case Overlay::Settings:
                return handleSettings(key);
            case Overlay::SortMenu:
                return handleSortMenu(key);
            case Overlay::ConfirmKill:
                return handleConfirmKill(key);
            case Overlay::Details:
                if (key == 27 || key == ' ' || key == '\n' || key == '\r' || key == KEY_ENTER || key == 'q')
                {
                    overlay_ = Overlay::None;
                }
                return true;
            case Overlay::Help:
                overlay_ = Overlay::None;
                return true;
            case Overlay::None:
                break;
        }

        if (key == KEY_F(1) || key == '?')
        {
            overlay_ = Overlay::Help;
            return true;
        }
        if (key == KEY_F(2) || key == 'o')
        {
            overlay_ = Overlay::Settings;
            settings_index_ = 0;
            return true;
        }
        if (key == KEY_F(3) || key == '/')
        {
            beginPrompt(PromptKind::Search);
            return true;
        }
        if (key == KEY_F(4) || key == 'u')
        {
            beginPrompt(PromptKind::UserFilter);
            return true;
        }
        if (key == KEY_F(5) || key == 't')
        {
            process_list_.setTree(!process_list_.tree());
            setStatus(process_list_.tree() ? "Process tree enabled" : "Process tree disabled");
            return true;
        }
        if (key == KEY_F(6) || key == 's')
        {
            overlay_ = Overlay::SortMenu;
            sort_index_ = sortIndex(process_list_.sortField());
            return true;
        }
        if (key == KEY_F(9) || key == 'k')
        {
            beginKill();
            return true;
        }
        if (key == 'q')
        {
            return false;
        }
        if (key == 'p' || key == 'P')
        {
            paused_ = !paused_;
            setStatus(paused_ ? "Display paused (p resumes)" : "Display resumed");
            return true;
        }
        if (key == ' ')
        {
            openDetails();
            return true;
        }
        if (key == '\n' || key == '\r' || key == KEY_ENTER)
        {
            if (activeFocus() == Panel::Processes)
            {
                openDetails();
                return true;
            }
        }
        if (key == '\t')
        {
            cycleFocus(1);
            return true;
        }
        if (key == KEY_BTAB)
        {
            cycleFocus(-1);
            return true;
        }
        if (key == 27)
        {
            if (!process_list_.search().empty() || !process_list_.userFilter().empty())
            {
                process_list_.clearFilters();
                setStatus("Filters cleared");
            }
            return true;
        }
        if (key == 'U')
        {
            dashboard_.unhideNetworks();
            setStatus("Network interfaces restored");
            return true;
        }
        return handleDashboardKey(key);
    }

    void Application::handleMouse()
    {
        MEVENT event{};
        if (::getmouse(&event) != OK)
        {
            return;
        }
        const bool click = (event.bstate & BUTTON1_PRESSED) != 0;
        if (overlay_ != Overlay::None)
        {
            if (click && (overlay_ == Overlay::Details || overlay_ == Overlay::Help))
            {
                overlay_ = Overlay::None;
            }
            return;
        }
        if (!process_area_.contains(event.x, event.y))
        {
            return;
        }
        last_process_input_ = std::chrono::steady_clock::now();
        if ((event.bstate & BUTTON4_PRESSED) != 0)
        {
            process_list_.scrollView(-kWheelRows);
        }
        else if ((event.bstate & BUTTON5_PRESSED) != 0)
        {
            process_list_.scrollView(kWheelRows);
        }
        else if (click)
        {
            focus_ = Panel::Processes;
            // The first process row follows the frame border and column header.
            if (process_list_.selectVisibleRow(event.y - process_area_.y - 2))
            {
                openDetails();
            }
        }
    }

    bool Application::handleDashboardKey(int key)
    {
        const Panel focus = activeFocus();
        switch (focus)
        {
            case Panel::Processes:
                if (key == KEY_UP)
                {
                    process_list_.moveSelection(-1);
                }
                else if (key == KEY_DOWN)
                {
                    process_list_.moveSelection(1);
                }
                else if (key == KEY_PPAGE)
                {
                    process_list_.pageSelection(-1);
                }
                else if (key == KEY_NPAGE)
                {
                    process_list_.pageSelection(1);
                }
                else if (key == KEY_HOME)
                {
                    process_list_.selectFirst();
                }
                else if (key == KEY_END)
                {
                    process_list_.selectLast();
                }
                break;
            case Panel::Cpu:
                break;
            case Panel::Gpu:
                if (key == KEY_UP || key == KEY_LEFT)
                {
                    dashboard_.cycleGpu(-1);
                }
                else if (key == KEY_DOWN || key == KEY_RIGHT)
                {
                    dashboard_.cycleGpu(1);
                }
                break;
            case Panel::Network:
                if (key == KEY_UP)
                {
                    dashboard_.moveNetwork(-1, *snapshot_, config_);
                }
                else if (key == KEY_DOWN)
                {
                    dashboard_.moveNetwork(1, *snapshot_, config_);
                }
                else if (key == KEY_LEFT)
                {
                    dashboard_.moveNetwork(-1, *snapshot_, config_);
                }
                else if (key == KEY_RIGHT)
                {
                    dashboard_.moveNetwork(1, *snapshot_, config_);
                }
                else if (key == 'h')
                {
                    dashboard_.hideSelectedNetwork(*snapshot_, config_);
                    setStatus("Interface hidden (U restores)");
                }
                break;
            case Panel::Disk:
                if (key == KEY_UP)
                {
                    dashboard_.moveDisk(-1, *snapshot_);
                }
                else if (key == KEY_DOWN)
                {
                    dashboard_.moveDisk(1, *snapshot_);
                }
                else if (key == KEY_LEFT)
                {
                    dashboard_.moveDisk(-1, *snapshot_);
                }
                else if (key == KEY_RIGHT)
                {
                    dashboard_.moveDisk(1, *snapshot_);
                }
                break;
            case Panel::Memory:
            case Panel::None:
                break;
        }
        return true;
    }

    void Application::beginPrompt(PromptKind kind)
    {
        prompt_kind_ = kind;
        prompt_text_ = kind == PromptKind::Search ? process_list_.search() : process_list_.userFilter();
        overlay_ = Overlay::Prompt;
    }

    bool Application::handlePrompt(int key)
    {
        if (key == 27)
        {
            overlay_ = Overlay::None;
            return true;
        }
        if (key == '\n' || key == '\r' || key == KEY_ENTER)
        {
            applyPrompt();
            return true;
        }
        if (key == KEY_BACKSPACE || key == 127 || key == 8)
        {
            eraseLastUtf8(prompt_text_);
            return true;
        }
        if (key == 21)
        {
            prompt_text_.clear();
            return true;
        }
        if (printableKey(key) || key >= 160)
        {
            if (prompt_text_.size() < 256)
            {
                prompt_text_.push_back(static_cast<char>(key));
            }
        }
        return true;
    }

    void Application::applyPrompt()
    {
        const std::string value(utils::trim(prompt_text_));
        if (prompt_kind_ == PromptKind::Search)
        {
            process_list_.setSearch(value);
            setStatus(value.empty() ? "Search cleared" : "Search: " + value);
        }
        else
        {
            process_list_.setUserFilter(value);
            setStatus(value.empty() ? "User filter cleared" : "User: " + value);
        }
        overlay_ = Overlay::None;
    }

    bool Application::handleSettings(int key)
    {
        constexpr int kSettingCount = 10;
        if (key == 27 || key == 'q')
        {
            overlay_ = Overlay::None;
            return true;
        }
        if (key == 's' || key == 'S')
        {
            std::string error;
            if (saveConfig(config_, config_path_, error))
            {
                setStatus("Configuration saved to " + config_path_);
            }
            else
            {
                setStatus("Cannot save configuration: " + error, true);
            }
            return true;
        }
        if (key == KEY_UP)
        {
            settings_index_ = (settings_index_ - 1 + kSettingCount) % kSettingCount;
            return true;
        }
        if (key == KEY_DOWN)
        {
            settings_index_ = (settings_index_ + 1) % kSettingCount;
            return true;
        }
        if (settings_index_ == 0 || settings_index_ == 1)
        {
            int direction = 0;
            if (key == KEY_LEFT || key == 'h' || key == '-')
            {
                direction = -1;
            }
            else if (key == KEY_RIGHT || key == 'l' || key == '+' || key == ' ' || key == '\n' || key == '\r' || key == KEY_ENTER)
            {
                direction = 1;
            }
            if (direction != 0 && settings_index_ == 0)
            {
                config_.general.refresh_interval_ms = stepRefreshInterval(config_.general.refresh_interval_ms, direction);
                updateSampler();
                setStatus("Refresh interval: " + std::to_string(config_.general.refresh_interval_ms) + " ms");
                return true;
            }
            if (direction != 0)
            {
                config_.processes.refresh_interval_ms = stepRefreshInterval(config_.processes.refresh_interval_ms, direction);
                setStatus("Process list refresh: " + std::to_string(config_.processes.refresh_interval_ms) + " ms");
                return true;
            }
        }
        if (key != ' ' && key != '\n' && key != '\r' && key != KEY_ENTER)
        {
            return true;
        }

        switch (settings_index_)
        {
            case 2:
                config_.processes.show_threads = !config_.processes.show_threads;
                setStatus(config_.processes.show_threads ? "Showing threads" : "Hiding threads");
                updateSampler();
                break;
            case 3:
                config_.processes.show_kernel_threads = !config_.processes.show_kernel_threads;
                setStatus(config_.processes.show_kernel_threads ? "Showing kernel threads" : "Hiding kernel threads");
                updateSampler();
                break;
            case 4:
                config_.gpu.enabled = !config_.gpu.enabled;
                config_.general.show_gpu = config_.gpu.enabled;
                setStatus(config_.gpu.enabled ? "GPU monitoring enabled" : "GPU monitoring disabled");
                updateSampler();
                break;
            case 5:
                config_.network.show_loopback = !config_.network.show_loopback;
                setStatus(config_.network.show_loopback ? "Showing loopback" : "Hiding loopback");
                break;
            case 6:
                config_.ui.use_unicode = !config_.ui.use_unicode;
                applyUnicodeSetting();
                break;
            case 7:
                config_.ui.color = !config_.ui.color;
                applyColorSetting();
                break;
            case 8:
                config_.ui.compact_mode = !config_.ui.compact_mode;
                setStatus(config_.ui.compact_mode ? "Compact dashboard enabled" : "Compact dashboard disabled");
                break;
            case 9:
                config_.memory.show_reclaimable_cache = !config_.memory.show_reclaimable_cache;
                setStatus(config_.memory.show_reclaimable_cache ? "Showing reclaimable cache" : "Hiding reclaimable cache");
                break;
            default:
                break;
        }
        return true;
    }

    bool Application::handleSortMenu(int key)
    {
        if (key == 27 || key == 'q')
        {
            overlay_ = Overlay::None;
            return true;
        }
        if (key == KEY_UP)
        {
            sort_index_ = (sort_index_ - 1 + static_cast<int>(kSortFields.size())) % static_cast<int>(kSortFields.size());
            return true;
        }
        if (key == KEY_DOWN)
        {
            sort_index_ = (sort_index_ + 1) % static_cast<int>(kSortFields.size());
            return true;
        }
        if (key == 'r')
        {
            const auto field = kSortFields[static_cast<std::size_t>(sort_index_)];
            const bool descending = process_list_.sortField() == field ? !process_list_.descending() : true;
            process_list_.setSort(field, descending);
            setStatus("Sort: " + sortName(field) + (descending ? " descending" : " ascending"));
            return true;
        }
        if (key == '\n' || key == '\r' || key == KEY_ENTER)
        {
            const auto field = kSortFields[static_cast<std::size_t>(sort_index_)];
            process_list_.setSortField(field);
            setStatus("Sort: " + sortName(field));
            overlay_ = Overlay::None;
            return true;
        }
        return true;
    }

    void Application::openDetails()
    {
        if (activeFocus() != Panel::Processes)
        {
            return;
        }
        const auto* process = process_list_.selected();
        if (process == nullptr)
        {
            setStatus("No process selected", true);
            return;
        }
        details_pid_ = process->pid;
        refreshDetails();
        overlay_ = Overlay::Details;
    }

    void Application::refreshDetails()
    {
        if (details_pid_ <= 0)
        {
            details_.reset();
            return;
        }
        details_ = detail_collector_.readDetails(details_pid_);
        details_loaded_ = std::chrono::steady_clock::now();
    }

    void Application::beginKill()
    {
        if (activeFocus() != Panel::Processes)
        {
            return;
        }
        const auto* process = process_list_.selected();
        if (process == nullptr)
        {
            setStatus("No process selected", true);
            return;
        }
        if (process->pid == static_cast<std::int32_t>(::getpid()))
        {
            setStatus("Refusing to kill system-watch itself", true);
            return;
        }
        if (process->pid <= 1)
        {
            setStatus("Refusing to kill PID 1", true);
            return;
        }
        kill_pid_ = process->pid;
        kill_command_ = process->command;
        overlay_ = Overlay::ConfirmKill;
    }

    bool Application::handleConfirmKill(int key)
    {
        if (key == 'y' || key == 'Y' || key == '\n' || key == '\r' || key == KEY_ENTER)
        {
            performKill();
            return true;
        }
        if (key == 'n' || key == 'N' || key == 27 || key == 'q')
        {
            overlay_ = Overlay::None;
            kill_pid_ = -1;
            kill_command_.clear();
            setStatus("Kill cancelled");
        }
        return true;
    }

    void Application::performKill()
    {
        const std::int32_t pid = kill_pid_;
        const std::string command = std::move(kill_command_);
        overlay_ = Overlay::None;
        kill_pid_ = -1;
        kill_command_.clear();
        if (pid <= 0)
        {
            return;
        }
        if (::kill(static_cast<pid_t>(pid), SIGKILL) == 0)
        {
            setStatus("Sent SIGKILL to " + std::to_string(pid) + (command.empty() ? "" : " (" + truncateFor(command, 40) + ")"));
        }
        else
        {
            setStatus("kill(" + std::to_string(pid) + ") failed: " + std::strerror(errno), true);
        }
    }

    void Application::setStatus(std::string message, bool warning)
    {
        status_message_ = std::move(message);
        status_warning_ = warning;
        status_expiry_ = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        dirty_ = true;
    }

    void Application::updateSampler()
    {
        if (sampler_)
        {
            sampler_->updateConfig(config_);
        }
        force_process_refresh_ = true;
    }

    void Application::applyUnicodeSetting()
    {
        if (renderer_)
        {
            renderer_->setUnicode(config_.ui.use_unicode && terminal_.utf8());
        }
        dirty_ = true;
    }

    void Application::applyColorSetting()
    {
        theme_.initialize(config_.general.theme, config_.ui.color && terminal_.color());
        dirty_ = true;
    }

    Rect Application::centered(int width, int height) const
    {
        const int screen_width = renderer_ ? renderer_->screenWidth() : 80;
        const int screen_height = renderer_ ? renderer_->screenHeight() : 24;
        width = std::clamp(width, 20, std::max(20, screen_width - 2));
        height = std::clamp(height, 5, std::max(5, screen_height - 2));
        return Rect{(screen_width - width) / 2, (screen_height - height) / 2, width, height};
    }

    void Application::draw()
    {
        if (!renderer_)
        {
            return;
        }
        renderer_->beginFrame();
        process_area_ = Rect{};
        const int width = renderer_->screenWidth();
        const int height = renderer_->screenHeight();

        if (width < 60 || height < 20)
        {
            renderer_->text(1, 0, std::max(0, width - 2), "system-watch", Role::Title, A_BOLD);
            renderer_->text(1, 2, std::max(0, width - 2), "Terminal too small", Role::Red, A_BOLD);
            renderer_->text(1, 3, std::max(0, width - 2), "Minimum: 60x20  Current: " + std::to_string(width) + "x" + std::to_string(height), Role::Dim);
            renderer_->text(1, height - 1, std::max(0, width - 2), "F10/q quit", Role::Dim);
            renderer_->endFrame();
            return;
        }

        std::optional<std::size_t> network_count;
        std::optional<std::size_t> disk_count;
        if (snapshot_)
        {
            network_count = static_cast<std::size_t>(dashboard_.visibleNetworkCount(*snapshot_, config_));
            disk_count = snapshot_->disk ? snapshot_->disk->devices.size() : std::size_t{0};
        }

        const Layout layout = Layout::compute(width, height, config_, network_count, disk_count);
        if (config_.general.show_header)
        {
            drawHeader(layout);
        }

        const Panel focus = activeFocus();
        if (snapshot_)
        {
            dashboard_.render(*renderer_, layout, *snapshot_, config_, focus == Panel::Processes ? Panel::None : focus);
            process_area_ = layout.processes;
            process_list_.render(*renderer_, layout.processes, focus == Panel::Processes);
        }

        drawFooter();
        if (overlay_ != Overlay::None)
        {
            drawOverlay();
        }
        renderer_->endFrame();
    }

    void Application::drawHeader(const Layout& layout)
    {
        if (!renderer_ || !layout.header.valid())
        {
            return;
        }
        const int width = renderer_->screenWidth();
        const int left_width = std::max(0, width - 2);
        std::string title = "system-watch";
        renderer_->text(1, layout.header.y, left_width, title, Role::Title, A_BOLD);
        int cursor = 1 + static_cast<int>(title.size()) + 2;
        if (cursor < width - 2)
        {
            std::string identity = system_info_.hostname;
            if (!system_info_.distro.empty())
            {
                identity += "  " + system_info_.distro;
            }
            renderer_->text(cursor, layout.header.y, width - 2 - cursor, identity, Role::Text);
        }

        std::string right;
        if (!system_info_.kernel.empty())
        {
            right = system_info_.kernel;
        }
        if (!system_info_.architecture.empty())
        {
            if (!right.empty())
            {
                right += "  ";
            }
            right += system_info_.architecture;
        }
        renderer_->textRight(1, layout.header.y, width - 2, right, Role::Dim);
        const int second = layout.header.y + 1;
        if (second >= renderer_->screenHeight())
        {
            return;
        }

        std::string info;
        if (snapshot_)
        {
            char buffer[256];
            const double uptime = snapshot_->uptime_seconds > 0.0 ? snapshot_->uptime_seconds : system_info_.uptime_seconds;
            std::snprintf(buffer, sizeof(buffer), "up %s", utils::formatUptime(uptime).c_str());
            info = buffer;
            if (snapshot_->cpu && snapshot_->cpu->available)
            {
                std::snprintf(buffer, sizeof(buffer), "   load %.2f %.2f %.2f", snapshot_->cpu->load_average[0], snapshot_->cpu->load_average[1], snapshot_->cpu->load_average[2]);
                info += buffer;
            }
            if (snapshot_->processes)
            {
                std::snprintf(buffer, sizeof(buffer), "   proc %d", static_cast<int>(snapshot_->processes->processes.size()));
                info += buffer;
            }
            std::snprintf(buffer, sizeof(buffer), "   sample %.1fms", snapshot_->sample_duration_ms);
            info += buffer;
        }
        else
        {
            info = "waiting for the first sample";
        }
        if (paused_)
        {
            info += "   PAUSED";
        }
        if (!process_list_.search().empty())
        {
            info += "   /" + truncateFor(process_list_.search(), 20);
        }
        if (!process_list_.userFilter().empty())
        {
            info += "   user:" + truncateFor(process_list_.userFilter(), 16);
        }
        renderer_->text(1, second, width - 2, info, Role::Dim);

        std::string status;
        Role status_role = Role::Dim;
        if (!status_message_.empty())
        {
            status = status_message_;
            status_role = status_warning_ ? Role::Yellow : Role::Cyan;
        }
        else if (snapshot_ && !snapshot_->errors.empty())
        {
            status = snapshot_->errors.front();
            status_role = Role::Yellow;
        }
        else if (paused_)
        {
            status = "display paused";
            status_role = Role::Yellow;
        }
        if (!status.empty())
        {
            renderer_->textRight(1, second, width - 2, status, status_role);
        }
    }

    void Application::drawFooter()
    {
        if (!renderer_)
        {
            return;
        }
        const int width = renderer_->screenWidth();
        const int height = renderer_->screenHeight();
        const int row = height - 1;
        std::string hints;
        if (overlay_ != Overlay::None)
        {
            hints = overlayFooter();
        }
        else
        {
            hints = "F1 Help  F2 Settings  F3 Search  F4 User  F5 Tree  F6 Sort  F9 Kill  Space Details  Tab Panel  F10 Quit";
            if (activeFocus() == Panel::Network)
            {
                hints += "   U Unhide";
            }
        }
        renderer_->text(1, row, width - 2, hints, Role::Dim);
        if (!status_message_.empty())
        {
            renderer_->textRight(1, row, width - 2, status_message_, status_warning_ ? Role::Yellow : Role::Cyan);
        }
    }

    void Application::drawOverlay()
    {
        switch (overlay_)
        {
            case Overlay::Help:
                drawHelp(centered(76, 23));
                break;
            case Overlay::Settings:
                drawSettings(centered(66, 14));
                break;
            case Overlay::SortMenu:
                drawSortMenu(centered(48, 16));
                break;
            case Overlay::Details:
                drawDetails(centered(88, 20));
                break;
            case Overlay::ConfirmKill:
                drawConfirmKill(centered(68, 10));
                break;
            case Overlay::Prompt:
                drawPrompt(centered(68, 7));
                break;
            case Overlay::None:
                break;
        }
    }

    void Application::drawHelp(const Rect& area)
    {
        renderer_->modal(area, "HELP - system-watch");
        const std::vector<std::pair<std::string, std::string>> entries =
        {
            {"Tab / Shift-Tab", "Switch between processes and dashboard panels"},
            {"Up / Down", "Move selection"},
            {"Left / Right", "Cycle GPU, network, or disk selection"},
            {"PgUp / PgDn", "Page through processes"},
            {"Mouse", "Click a process for details, wheel scrolls the list"},
            {"F1 or ?", "This help"},
            {"F2 or o", "Settings; s saves to the configuration file"},
            {"F3 or /", "Search app, command, user, PID, or PPID"},
            {"F4 or u", "Filter processes by user"},
            {"F5 or t", "Toggle process tree view"},
            {"F6 or s", "Sort menu; r reverses direction"},
            {"Space or Enter", "Show detailed process information"},
            {"F9 or k", "Send SIGKILL (asks for confirmation)"},
            {"p", "Pause or resume display updates"},
            {"U", "Unhide all network interfaces"},
            {"F10 or q", "Quit"},
        };
        int row = area.y + 1;
        const int bottom = area.y + area.h - 2;
        for (const auto& [key, description] : entries)
        {
            if (row > bottom)
            {
                break;
            }
            renderer_->text(area.x + 2, row, 18, key, Role::Cyan);
            renderer_->text(area.x + 21, row, area.w - 23, description, Role::Text);
            ++row;
        }
        if (row <= bottom)
        {
            renderer_->text(area.x + 2, row, area.w - 4, "Configuration: " + config_path_, Role::Dim);
        }
    }

    void Application::drawSettings(const Rect& area)
    {
        renderer_->modal(area, "SETTINGS");
        struct Item
        {
            std::string label;
            bool value;
        };
        const std::vector<Item> items =
        {
            {"Refresh interval", false},
            {"Process list refresh", false},
            {"Process threads", config_.processes.show_threads},
            {"Kernel threads", config_.processes.show_kernel_threads},
            {"GPU monitoring", config_.gpu.enabled},
            {"Loopback interfaces", config_.network.show_loopback},
            {"Unicode glyphs", config_.ui.use_unicode && terminal_.utf8()},
            {"Colors", config_.ui.color && terminal_.color()},
            {"Compact dashboard", config_.ui.compact_mode},
            {"Reclaimable cache", config_.memory.show_reclaimable_cache},
        };
        int row = area.y + 1;
        const int bottom = area.y + area.h - 2;
        for (std::size_t index = 0; index < items.size() && row <= bottom; ++index, ++row)
        {
            const bool selected = static_cast<int>(index) == settings_index_;
            const std::string marker = selected ? ">" : " ";
            std::string line;
            if (index == 0)
            {
                line = marker + " Refresh interval: " + std::to_string(config_.general.refresh_interval_ms) + " ms";
            }
            else if (index == 1)
            {
                line = marker + " Process list refresh: " + std::to_string(config_.processes.refresh_interval_ms) + " ms";
            }
            else
            {
                line = marker + " [" + (items[index].value ? "x" : " ") + "] " + items[index].label;
            }
            renderer_->text(area.x + 2, row, area.w - 4, line, selected ? Role::Focus : Role::Text, selected ? A_BOLD : 0);
        }
        if (row <= bottom)
        {
            renderer_->text(area.x + 2, row, area.w - 4, "Live. Left/Right: intervals. s saves, Esc closes.", Role::Dim);
        }
    }

    void Application::drawSortMenu(const Rect& area)
    {
        renderer_->modal(area, "SORT PROCESSES");
        int row = area.y + 1;
        const int bottom = area.y + area.h - 2;
        for (std::size_t index = 0; index < kSortFields.size() && row <= bottom; ++index, ++row)
        {
            const bool selected = static_cast<int>(index) == sort_index_;
            const bool current = kSortFields[index] == process_list_.sortField();
            std::string line = selected ? "> " : "  ";
            line += current ? "* " : "  ";
            line += sortName(kSortFields[index]);
            if (current)
            {
                line += process_list_.descending() ? " (descending)" : " (ascending)";
            }
            renderer_->text(area.x + 2, row, area.w - 4, line, selected ? Role::Focus : Role::Text, selected ? A_BOLD : 0);
        }
        if (row <= bottom)
        {
            renderer_->text(area.x + 2, row, area.w - 4, "Enter applies the highlighted field.", Role::Dim);
        }
    }

    void Application::drawDetails(const Rect& area)
    {
        renderer_->modal(area, "PROCESS DETAILS");
        if (!details_)
        {
            renderer_->text(area.x + 2, area.y + 2, area.w - 4, "Process details unavailable (it may have exited).", Role::Yellow);
            return;
        }

        const auto& details = *details_;
        int row = area.y + 1;
        const int bottom = area.y + area.h - 2;
        const auto line = [&](const std::string& label, const std::string& value, Role value_role = Role::Text)
        {
            if (row > bottom)
            {
                return;
            }
            renderer_->text(area.x + 2, row, 16, label, Role::Dim);
            renderer_->text(area.x + 18, row, area.w - 20, value, value_role);
            ++row;
        };

        char buffer[256];
        std::snprintf(buffer, sizeof(buffer), "%d   PPID %d   %s", details.pid, details.ppid, details.state.c_str());
        line("PID / state", buffer);
        line("User", details.user);
        line("Command", truncateFor(details.command, static_cast<std::size_t>(std::max(0, area.w - 22))));
        line("Executable", details.exe.empty() ? "N/A" : details.exe);
        line("Working dir", details.cwd.empty() ? "N/A" : details.cwd);
        std::snprintf(buffer, sizeof(buffer), "priority %d   nice %d   threads %u%s", details.priority, details.nice, details.threads, details.kernel_thread ? "   kernel thread" : "");
        line("Scheduling", buffer);
        line("CPU time", details.cpu_time);
        line("Started", details.start_time.empty() ? "N/A" : details.start_time);
        std::snprintf(buffer, sizeof(buffer), "RSS %s   VIRT %s   SWAP %s", utils::formatBytes(details.rss_kb * 1024ULL).c_str(), utils::formatBytes(details.virtual_kb * 1024ULL).c_str(), utils::formatBytes(details.swap_kb * 1024ULL).c_str());
        line("Memory", buffer);

        if (details.open_fds >= 0)
        {
            std::snprintf(buffer, sizeof(buffer), "%ld", details.open_fds);
            line("Open FDs", buffer);
        }
        else
        {
            line("Open FDs", "permission denied", Role::Dim);
        }
        if (details.io_available)
        {
            std::snprintf(buffer, sizeof(buffer), "read %s   write %s", utils::formatBytes(details.io_read_bytes).c_str(), utils::formatBytes(details.io_write_bytes).c_str());
            line("Disk I/O", buffer);
        }
        else
        {
            line("Disk I/O", "not available", Role::Dim);
        }
    }

    void Application::drawConfirmKill(const Rect& area)
    {
        renderer_->modal(area, "CONFIRM SIGKILL");
        int row = area.y + 2;
        const int bottom = area.y + area.h - 2;
        renderer_->text(area.x + 2, row++, area.w - 4, "Send SIGKILL to PID " + std::to_string(kill_pid_) + "?", Role::Red, A_BOLD);
        if (row <= bottom)
        {
            renderer_->text(area.x + 2, row++, area.w - 4, truncateFor(kill_command_, static_cast<std::size_t>(std::max(0, area.w - 6))), Role::Text);
        }
        if (row <= bottom)
        {
            renderer_->text(area.x + 2, row++, area.w - 4, "The process cannot be stopped or save data after this.", Role::Yellow);
        }
        if (row <= bottom)
        {
            renderer_->text(area.x + 2, row, area.w - 4, "Press y to confirm, n or Esc to cancel.", Role::Dim);
        }
    }

    void Application::drawPrompt(const Rect& area)
    {
        renderer_->modal(area, prompt_kind_ == PromptKind::Search ? "SEARCH PROCESSES" : "FILTER BY USER");
        const std::string label = prompt_kind_ == PromptKind::Search ? "Search: " : "User: ";
        renderer_->text(area.x + 2, area.y + 2, area.w - 4, label, Role::Dim);
        const int text_x = area.x + 2 + static_cast<int>(label.size());
        renderer_->text(text_x, area.y + 2, area.w - 4 - static_cast<int>(label.size()), prompt_text_, Role::Text);
        const int cursor_x = std::min(text_x + static_cast<int>(prompt_text_.size()), area.x + area.w - 3);
        renderer_->text(cursor_x, area.y + 2, 1, "_", Role::Focus, A_BLINK);
        renderer_->text(area.x + 2, area.y + 4, area.w - 4, "Enter applies. Esc cancels. Path/command substring match.", Role::Dim);
    }
}
