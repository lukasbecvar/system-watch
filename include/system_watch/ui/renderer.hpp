#pragma once

#include "system_watch/ui/terminal.hpp"
#include "system_watch/ui/theme.hpp"
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace system_watch::ui
{
    struct Rect
    {
        int x{0};
        int y{0};
        int w{0};
        int h{0};
        [[nodiscard]] bool valid() const noexcept { return w > 0 && h > 0; }
        [[nodiscard]] bool contains(int px, int py) const noexcept { return px >= x && px < x + w && py >= y && py < y + h; }
        [[nodiscard]] int innerWidth() const noexcept { return w - 2; }
        [[nodiscard]] int innerHeight() const noexcept { return h - 2; }
    };

    class Renderer
    {
        public:
            Renderer(Terminal& terminal, Theme& theme);
            void beginFrame();
            void endFrame();
            void text(int x, int y, int max_width, std::string_view value, Role role, int extra_attributes = 0);
            void textRight(int x, int y, int width, std::string_view value, Role role, int extra_attributes = 0);
            void frame(const Rect& rect, std::string_view title, std::string_view subtitle, Role title_role, bool focused);
            void fillRect(const Rect& rect, Role role);
            void horizontal(int x, int y, int width, Role role);
            void modal(const Rect& rect, std::string_view title);
            void bar(int x, int y, int width, double percent, Role fill_role, std::string_view label, Role label_role);
            void segmentedBar(int x, int y, int width, const std::vector<std::pair<double, Role>>& segments);
            [[nodiscard]] bool unicode() const noexcept { return unicode_; }
            void setUnicode(bool enabled) noexcept { unicode_ = enabled; }
            [[nodiscard]] int screenWidth() const noexcept { return terminal_.width(); }
            [[nodiscard]] int screenHeight() const noexcept { return terminal_.height(); }

        private:
            void applyRole(Role role, int extra_attributes);
            void putRaw(int x, int y, std::string_view value, Role role, int extra_attributes);
            Terminal& terminal_;
            Theme& theme_;
            bool unicode_{false};
            bool in_modal_{false};
    };
}
