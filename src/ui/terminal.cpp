#include "system_watch/ui/terminal.hpp"
#include <ncurses.h>
#include <cstring>
#include <langinfo.h>

namespace system_watch::ui
{
    Terminal::~Terminal()
    {
        shutdown();
    }

    bool Terminal::initialize()
    {
        if (::initscr() == nullptr)
        {
            return false;
        }
        initialized_ = true;
        ::cbreak();
        ::noecho();
        ::keypad(stdscr, TRUE);
        ::intrflush(stdscr, FALSE);
        ::curs_set(0);
        ::set_escdelay(25);
        // Report presses immediately instead of waiting to detect a full click.
        ::mouseinterval(0);
        ::mousemask(BUTTON1_PRESSED | BUTTON4_PRESSED | BUTTON5_PRESSED, nullptr);
        color_ = ::has_colors();
        if (color_)
        {
            ::start_color();
            ::use_default_colors();
        }
        const char* codeset = ::nl_langinfo(CODESET);
        utf8_ = codeset != nullptr && (std::strstr(codeset, "UTF-8") != nullptr || std::strstr(codeset, "utf8") != nullptr || std::strstr(codeset, "UTF8") != nullptr);
        updateSize();
        return true;
    }

    void Terminal::shutdown()
    {
        if (initialized_)
        {
            ::endwin();
            initialized_ = false;
        }
    }

    void Terminal::updateSize()
    {
        int rows = 0;
        int columns = 0;
        getmaxyx(stdscr, rows, columns);
        width_ = columns;
        height_ = rows;
    }

    void Terminal::handleResize()
    {
        updateSize();
        ::clearok(curscr, TRUE);
    }
}
