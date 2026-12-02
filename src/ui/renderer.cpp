#include "system_watch/ui/renderer.hpp"
#include <ncurses.h>
#include <algorithm>
#include <cmath>
#include <cwchar>
#include <cwctype>
#include <string>
#include <wchar.h>

namespace system_watch::ui
{
    namespace
    {
        std::size_t utf8Size(std::string_view value)
        {
            return value.size();
        }

        int displayWidth(std::string_view value)
        {
            std::mbstate_t state{};
            const char* pointer = value.data();
            std::size_t remaining = value.size();
            int width = 0;
            while (remaining > 0)
            {
                wchar_t character = 0;
                const std::size_t length = std::mbrtowc(&character, pointer, remaining, &state);
                if (length == static_cast<std::size_t>(-1) || length == static_cast<std::size_t>(-2))
                {
                    state = std::mbstate_t{};
                    ++pointer;
                    --remaining;
                    ++width;
                    continue;
                }
                if (length == 0)
                {
                    break;
                }
                const int character_width = ::wcwidth(character);
                width += character_width > 0 ? character_width : (character_width == 0 ? 0 : 1);
                pointer += length;
                remaining -= length;
            }
            return width;
        }

        std::string clipText(std::string_view value, int max_width, bool unicode)
        {
            if (max_width <= 0)
            {
                return {};
            }
            if (displayWidth(value) <= max_width)
            {
                return std::string(value);
            }
            if (max_width == 1)
            {
                return unicode ? "\u2026" : "~";
            }
            const int limit = max_width - 1;
            std::string result;
            result.reserve(value.size());
            std::mbstate_t state{};
            const char* pointer = value.data();
            std::size_t remaining = value.size();
            int used = 0;
            while (remaining > 0)
            {
                wchar_t character = 0;
                const std::size_t length = std::mbrtowc(&character, pointer, remaining, &state);
                if (length == static_cast<std::size_t>(-1) || length == static_cast<std::size_t>(-2))
                {
                    state = std::mbstate_t{};
                    if (used + 1 > limit)
                    {
                        break;
                    }
                    result.push_back(*pointer);
                    ++used;
                    ++pointer;
                    --remaining;
                    continue;
                }
                if (length == 0)
                {
                    break;
                }
                const int character_width = ::wcwidth(character);
                const int width = character_width > 0 ? character_width : (character_width == 0 ? 0 : 1);
                if (used + width > limit)
                {
                    break;
                }
                result.append(pointer, length);
                used += width;
                pointer += length;
                remaining -= length;
            }
            result += unicode ? "\u2026" : "~";
            return result;
        }

        std::string repeatGlyph(std::string_view glyph, int count)
        {
            std::string result;
            if (count <= 0)
            {
                return result;
            }
            result.reserve(glyph.size() * static_cast<std::size_t>(count));
            for (int index = 0; index < count; ++index)
            {
                result.append(glyph);
            }
            return result;
        }
    }

    Renderer::Renderer(Terminal& terminal, Theme& theme): terminal_(terminal), theme_(theme), unicode_(terminal.utf8()) {}

    void Renderer::beginFrame()
    {
        ::erase();
        in_modal_ = false;
    }

    void Renderer::endFrame()
    {
        ::wnoutrefresh(stdscr);
        ::doupdate();
    }

    void Renderer::applyRole(Role role, int extra_attributes)
    {
        const int pair = in_modal_ ? theme_.modalPair(role) : theme_.pair(role);
        const int attributes = theme_.attributes(role) | extra_attributes;
        ::attrset(COLOR_PAIR(pair) | attributes);
    }

    void Renderer::putRaw(int x, int y, std::string_view value, Role role, int extra_attributes)
    {
        if (x < 0 || y < 0 || x >= terminal_.width() || y >= terminal_.height() || value.empty())
        {
            return;
        }
        applyRole(role, extra_attributes);
        ::move(y, x);
        ::addnstr(value.data(), static_cast<int>(utf8Size(value)));
        ::attrset(A_NORMAL);
    }

    void Renderer::text(int x, int y, int max_width, std::string_view value, Role role, int extra_attributes)
    {
        if (max_width <= 0 || x >= terminal_.width() || y >= terminal_.height())
        {
            return;
        }
        const int available = std::min(max_width, terminal_.width() - x);
        if (available <= 0)
        {
            return;
        }
        const std::string clipped = clipText(value, available, unicode_);
        putRaw(x, y, clipped, role, extra_attributes);
    }

    void Renderer::textRight(int x, int y, int width, std::string_view value, Role role, int extra_attributes)
    {
        if (width <= 0)
        {
            return;
        }
        const int value_width = displayWidth(value);
        if (value_width >= width)
        {
            text(x, y, width, value, role, extra_attributes);
        }
        else
        {
            text(x + width - value_width, y, value_width, value, role, extra_attributes);
        }
    }

    void Renderer::horizontal(int x, int y, int width, Role role)
    {
        if (width <= 0)
        {
            return;
        }
        const std::string line = repeatGlyph(unicode_ ? "\u2500" : "-", width);
        putRaw(x, y, line, role, 0);
    }

    void Renderer::frame(const Rect& rect, std::string_view title, std::string_view subtitle, Role title_role, bool focused)
    {
        if (rect.w < 3 || rect.h < 2)
        {
            return;
        }
        const Role border = focused ? Role::Focus : Role::Border;
        const std::string top_left = unicode_ ? "\u256d" : "+";
        const std::string top_right = unicode_ ? "\u256e" : "+";
        const std::string bottom_left = unicode_ ? "\u2570" : "+";
        const std::string bottom_right = unicode_ ? "\u256f" : "+";
        const std::string vertical = unicode_ ? "\u2502" : "|";
        putRaw(rect.x, rect.y, top_left, border, 0);
        putRaw(rect.x + rect.w - 1, rect.y, top_right, border, 0);
        putRaw(rect.x, rect.y + rect.h - 1, bottom_left, border, 0);
        putRaw(rect.x + rect.w - 1, rect.y + rect.h - 1, bottom_right, border, 0);
        horizontal(rect.x + 1, rect.y, rect.w - 2, border);
        horizontal(rect.x + 1, rect.y + rect.h - 1, rect.w - 2, border);

        for (int row = rect.y + 1; row < rect.y + rect.h - 1; ++row)
        {
            putRaw(rect.x, row, vertical, border, 0);
            putRaw(rect.x + rect.w - 1, row, vertical, border, 0);
        }

        if (!title.empty() && rect.w > 5)
        {
            text(rect.x + 2, rect.y, rect.w - 4, title, title_role, focused ? A_BOLD : 0);
        }
        if (!subtitle.empty() && rect.w > 8)
        {
            const int subtitle_width = displayWidth(subtitle);
            if (subtitle_width + 4 < rect.w)
            {
                const int start = rect.x + rect.w - 2 - subtitle_width;
                text(start, rect.y, subtitle_width, subtitle, Role::Dim, 0);
            }
        }
    }

    void Renderer::fillRect(const Rect& rect, Role role)
    {
        if (rect.w <= 0 || rect.h <= 0)
        {
            return;
        }
        const std::string blank(static_cast<std::size_t>(rect.w), ' ');
        for (int row = 0; row < rect.h; ++row)
        {
            putRaw(rect.x, rect.y + row, blank, role, 0);
        }
    }

    void Renderer::modal(const Rect& rect, std::string_view title)
    {
        in_modal_ = true;
        fillRect(rect, Role::Modal);
        frame(rect, title, {}, Role::Title, true);
    }

    void Renderer::bar(int x, int y, int width, double percent, Role fill_role, std::string_view label, Role label_role)
    {
        if (width <= 0)
        {
            return;
        }
        const int label_width = label.empty() ? 0 : displayWidth(label);
        int bar_width = width;
        if (label_width > 0 && label_width + 2 <= width)
        {
            bar_width = width - label_width - 1;
        }
        else
        {
            label = {};
        }

        const std::string track = repeatGlyph(unicode_ ? "\u2591" : "-", bar_width);
        putRaw(x, y, track, Role::Track, 0);
        const double bounded = std::isfinite(percent) ? std::clamp(percent, 0.0, 100.0) : 0.0;
        const double cells = bounded / 100.0 * static_cast<double>(bar_width);
        const int full = static_cast<int>(std::floor(cells));
        const double fraction = cells - static_cast<double>(full);
        std::string fill;
        if (unicode_ && full > 0)
        {
            fill = repeatGlyph("\u2588", full);
        }
        else if (!unicode_ && full > 0)
        {
            fill = repeatGlyph("#", full);
        }
        if (unicode_ && full < bar_width && fraction > 0.05)
        {
            static constexpr const char* partials[] = {
                "\u258f", "\u258e", "\u258d", "\u258c", "\u258b", "\u258a", "\u2589"
            };
            int index = static_cast<int>(fraction * 8.0);
            index = std::clamp(index, 0, 6);
            fill += partials[index];
        }
        else if (!unicode_ && full < bar_width && fraction >= 0.5)
        {
            fill += "#";
        }
        if (!fill.empty())
        {
            putRaw(x, y, fill, fill_role, 0);
        }
        if (!label.empty())
        {
            textRight(x, y, width, label, label_role, 0);
        }
    }

    void Renderer::segmentedBar(int x, int y, int width, const std::vector<std::pair<double, Role>>& segments)
    {
        if (width <= 0)
        {
            return;
        }
        const std::string track = repeatGlyph(unicode_ ? "\u2591" : "-", width);
        putRaw(x, y, track, Role::Track, 0);

        double total = 0.0;
        for (const auto& [value, role] : segments)
        {
            (void)role;
            if (std::isfinite(value) && value > 0.0)
            {
                total += value;
            }
        }
        if (total <= 0.0)
        {
            return;
        }

        double cumulative = 0.0;
        int previous = 0;
        for (const auto& [value, role] : segments)
        {
            if (!std::isfinite(value) || value <= 0.0)
            {
                continue;
            }
            cumulative += value / total * static_cast<double>(width);
            int boundary = static_cast<int>(std::lround(cumulative));
            boundary = std::min(boundary, width);
            const int cells = boundary - previous;
            if (cells > 0)
            {
                const std::string fill = repeatGlyph(unicode_ ? "\u2588" : "#", cells);
                putRaw(x + previous, y, fill, role, 0);
                previous = boundary;
            }
        }
    }
}
