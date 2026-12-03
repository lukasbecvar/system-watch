#pragma once

#include "system_watch/app/config.hpp"

namespace system_watch::ui
{
    enum class Role
    {
        Text,
        Dim,
        Blue,
        Green,
        Purple,
        Yellow,
        Red,
        Cyan,
        Border,
        Focus,
        Selected,
        Modal,
        Track,
        Title,
        Orange
    };

    class Theme
    {
        public:
            void initialize(ThemeMode mode, bool allow_color);
            [[nodiscard]] int pair(Role role) const noexcept;
            [[nodiscard]] int modalPair(Role role) const noexcept;
            [[nodiscard]] int attributes(Role role) const noexcept;
            [[nodiscard]] bool colorEnabled() const noexcept { return color_; }
            [[nodiscard]] ThemeMode mode() const noexcept { return mode_; }

        private:
            static constexpr int kModalPairOffset = 16;
            ThemeMode mode_{ThemeMode::Dark};
            bool color_{false};
            bool rich_{false};
    };
}
