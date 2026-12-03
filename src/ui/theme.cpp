#include "system_watch/ui/theme.hpp"
#include <ncurses.h>
#include <algorithm>

namespace system_watch::ui
{
    void Theme::initialize(ThemeMode mode, bool allow_color)
    {
        mode_ = mode;
        color_ = allow_color && ::has_colors() && mode != ThemeMode::Mono;
        if (!color_)
        {
            return;
        }
        const bool rich = COLORS >= 256;
        rich_ = rich;
        const bool light = mode == ThemeMode::Light;
        const short modal_bg = light ? (rich ? 254 : COLOR_WHITE) : (rich ? 236 : COLOR_BLACK);
        const auto configure = [&](Role role, short fg256, short fg8, short bg)
        {
            const short fg = rich ? fg256 : fg8;
            const short normal_bg = bg == -1 ? static_cast<short>(-1) : bg;
            ::init_pair(static_cast<short>(static_cast<int>(role) + 1), fg, normal_bg);
            const bool has_own_background = bg != -1 || role == Role::Selected || role == Role::Modal;
            const short modal_pair_bg = has_own_background ? normal_bg : modal_bg;
            ::init_pair(static_cast<short>(kModalPairOffset + static_cast<int>(role) + 1), fg, modal_pair_bg);
        };

        if (light)
        {
            configure(Role::Text, 236, COLOR_BLACK, -1);
            configure(Role::Dim, 244, COLOR_BLACK, -1);
            configure(Role::Blue, 25, COLOR_BLUE, -1);
            configure(Role::Green, 28, COLOR_GREEN, -1);
            configure(Role::Purple, 90, COLOR_MAGENTA, -1);
            configure(Role::Yellow, 136, COLOR_YELLOW, -1);
            configure(Role::Red, 160, COLOR_RED, -1);
            configure(Role::Cyan, 30, COLOR_CYAN, -1);
            configure(Role::Border, 250, COLOR_BLACK, -1);
            configure(Role::Focus, 25, COLOR_BLUE, -1);
            configure(Role::Selected, 231, COLOR_WHITE, rich ? 25 : COLOR_BLUE);
            configure(Role::Modal, 235, COLOR_BLACK, modal_bg);
            configure(Role::Track, 252, COLOR_BLACK, -1);
            configure(Role::Title, 25, COLOR_BLUE, -1);
            configure(Role::Orange, 166, COLOR_YELLOW, -1);
        }
        else
        {
            configure(Role::Text, 252, COLOR_WHITE, -1);
            configure(Role::Dim, 244, COLOR_WHITE, -1);
            configure(Role::Blue, 39, COLOR_BLUE, -1);
            configure(Role::Green, 42, COLOR_GREEN, -1);
            configure(Role::Purple, 141, COLOR_MAGENTA, -1);
            configure(Role::Yellow, 220, COLOR_YELLOW, -1);
            configure(Role::Red, 196, COLOR_RED, -1);
            configure(Role::Cyan, 51, COLOR_CYAN, -1);
            configure(Role::Border, 240, COLOR_WHITE, -1);
            configure(Role::Focus, 45, COLOR_CYAN, -1);
            configure(Role::Selected, 255, COLOR_BLACK, rich ? 24 : COLOR_BLUE);
            configure(Role::Modal, 250, COLOR_WHITE, modal_bg);
            configure(Role::Track, 238, COLOR_WHITE, -1);
            configure(Role::Title, 45, COLOR_CYAN, -1);
            configure(Role::Orange, 214, COLOR_YELLOW, -1);
        }
    }

    int Theme::pair(Role role) const noexcept
    {
        if (!color_)
        {
            return 0;
        }
        return static_cast<int>(role) + 1;
    }

    int Theme::modalPair(Role role) const noexcept
    {
        if (!color_)
        {
            return 0;
        }
        return kModalPairOffset + static_cast<int>(role) + 1;
    }

    int Theme::attributes(Role role) const noexcept
    {
        switch (role)
        {
            case Role::Title:
            case Role::Focus:
            case Role::Selected:
                return color_ ? A_BOLD : (A_BOLD | A_REVERSE);
            case Role::Dim:
                // With 256 colors the gray foreground already dims the text.
                // Adding A_DIM on top darkens it twice in terminals such as
                // xterm.js (VS Code), which render A_DIM at half opacity.
                return color_ && rich_ ? 0 : A_DIM;
            default:
                if (!color_)
                {
                    switch (role)
                    {
                        case Role::Blue:
                        case Role::Green:
                        case Role::Purple:
                        case Role::Yellow:
                        case Role::Red:
                        case Role::Cyan:
                        case Role::Orange:
                            return A_BOLD;
                        default:
                            return 0;
                    }
                }
                return 0;
        }
    }
}
