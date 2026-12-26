#pragma once

#include "system_watch/app/config.hpp"
#include "system_watch/app/sampler.hpp"
#include "system_watch/app/state.hpp"
#include "system_watch/collectors/processes.hpp"
#include "system_watch/models/process.hpp"
#include "system_watch/ui/dashboard.hpp"
#include "system_watch/ui/layout.hpp"
#include "system_watch/ui/process_list.hpp"
#include "system_watch/ui/renderer.hpp"
#include "system_watch/ui/terminal.hpp"
#include "system_watch/ui/theme.hpp"
#include "system_watch/utils/system_info.hpp"
#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace system_watch
{
    using ui::Dashboard;
    using ui::Layout;
    using ui::Panel;
    using ui::ProcessList;
    using ui::Rect;
    using ui::Renderer;
    using ui::Role;
    using ui::Terminal;
    using ui::Theme;

    class Application
    {
        public:
            Application(AppConfig config, std::string config_path, std::vector<std::string> warnings);
            ~Application();
            Application(const Application&) = delete;
            Application& operator=(const Application&) = delete;
            int run();

        private:
            enum class Overlay
            {
                None,
                Help,
                Settings,
                SortMenu,
                Details,
                ConfirmKill,
                Prompt
            };

            enum class PromptKind
            {
                Search, UserFilter
            };

            void draw();
            void drawHeader(const Layout& layout);
            void drawFooter();
            void drawOverlay();
            void drawHelp(const Rect& area);
            void drawSettings(const Rect& area);
            void drawSortMenu(const Rect& area);
            void drawDetails(const Rect& area);
            void drawConfirmKill(const Rect& area);
            void drawPrompt(const Rect& area);
            [[nodiscard]] bool handleKey(int key);
            void handleMouse();
            [[nodiscard]] bool handlePrompt(int key);
            [[nodiscard]] bool handleSettings(int key);
            [[nodiscard]] bool handleSortMenu(int key);
            [[nodiscard]] bool handleConfirmKill(int key);
            [[nodiscard]] bool handleDashboardKey(int key);
            void beginPrompt(PromptKind kind);
            void applyPrompt();
            void openDetails();
            void refreshDetails();
            void beginKill();
            void performKill();
            void setStatus(std::string message, bool warning = false);
            void updateSampler();
            void applyUnicodeSetting();
            void applyColorSetting();
            [[nodiscard]] std::vector<Panel> focusOrder() const;
            void cycleFocus(int direction);
            [[nodiscard]] Panel activeFocus() const;
            [[nodiscard]] Rect centered(int width, int height) const;
            [[nodiscard]] bool isQuitKey(int key) const;
            [[nodiscard]] std::string overlayFooter() const;
            AppConfig config_;
            std::string config_path_;
            std::vector<std::string> warnings_;
            utils::SystemInfo system_info_;
            Terminal terminal_;
            Theme theme_;
            std::unique_ptr<Renderer> renderer_;
            Dashboard dashboard_;
            ProcessList process_list_;
            SystemState state_;
            std::unique_ptr<Sampler> sampler_;
            std::shared_ptr<const SystemSnapshot> snapshot_;
            collectors::ProcessCollector detail_collector_;
            std::shared_ptr<models::ProcessDetails> details_;
            std::int32_t details_pid_{-1};
            std::chrono::steady_clock::time_point details_loaded_{};
            Overlay overlay_{Overlay::None};
            PromptKind prompt_kind_{PromptKind::Search};
            std::string prompt_text_;
            int settings_index_{0};
            int sort_index_{0};
            std::int32_t kill_pid_{-1};
            std::string kill_command_;
            Panel focus_{Panel::Processes};
            Rect process_area_{};
            bool paused_{false};
            bool running_{true};
            bool dirty_{true};
            std::string status_message_;
            bool status_warning_{false};
            std::chrono::steady_clock::time_point status_expiry_{};
            static constexpr int kWheelRows{3};
            static constexpr std::chrono::milliseconds kProcessBrowseHold{2000};
            std::chrono::steady_clock::time_point last_process_refresh_{};
            std::chrono::steady_clock::time_point last_process_input_{};
            bool force_process_refresh_{false};
    };
}