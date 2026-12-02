#pragma once

#include <string>

namespace system_watch::ui
{
    class Terminal
    {
        public:
            Terminal() = default;
            ~Terminal();
            Terminal(const Terminal&) = delete;
            Terminal& operator=(const Terminal&) = delete;
            [[nodiscard]] bool initialize();
            void shutdown();
            void updateSize();
            void handleResize();
            [[nodiscard]] int width() const noexcept { return width_; }
            [[nodiscard]] int height() const noexcept { return height_; }
            [[nodiscard]] bool utf8() const noexcept { return utf8_; }
            [[nodiscard]] bool color() const noexcept { return color_; }

        private:
            bool initialized_{false};
            bool utf8_{false};
            bool color_{false};
            int width_{0};
            int height_{0};
    };
}
