#include "system_watch/utils/parse.hpp"
#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdlib>

namespace system_watch::utils
{
    namespace
    {
        bool isSpace(char c) noexcept
        {
            return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
        }

        char asciiLower(char c) noexcept
        {
            return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
    }

    std::string_view trim(std::string_view value) noexcept
    {
        while (!value.empty() && isSpace(value.front()))
        {
            value.remove_prefix(1);
        }
        while (!value.empty() && isSpace(value.back()))
        {
            value.remove_suffix(1);
        }
        return value;
    }

    std::string_view nextLine(std::string_view& text) noexcept
    {
        if (text.empty())
        {
            return {};
        }
        const auto position = text.find('\n');
        std::string_view line;
        if (position == std::string_view::npos)
        {
            line = text;
            text = {};
        }
        else
        {
            line = text.substr(0, position);
            text.remove_prefix(position + 1);
        }
        if (!line.empty() && line.back() == '\r')
        {
            line.remove_suffix(1);
        }
        return line;
    }

    std::string_view firstToken(std::string_view value) noexcept
    {
        value = trim(value);
        const auto end = std::find_if(value.begin(), value.end(), isSpace);
        return value.substr(0, static_cast<std::size_t>(end - value.begin()));
    }

    bool parseU64(std::string_view text, std::uint64_t& out) noexcept
    {
        text = trim(text);
        if (text.empty())
        {
            return false;
        }
        const char* begin = text.data();
        const char* end = text.data() + text.size();
        const auto result = std::from_chars(begin, end, out);
        return result.ec == std::errc{} && result.ptr == end;
    }

    bool parseI64(std::string_view text, std::int64_t& out) noexcept
    {
        text = trim(text);
        if (text.empty())
        {
            return false;
        }
        const char* begin = text.data();
        const char* end = text.data() + text.size();
        const auto result = std::from_chars(begin, end, out);
        return result.ec == std::errc{} && result.ptr == end;
    }

    bool parseDouble(std::string_view text, double& out) noexcept
    {
        text = trim(text);
        if (text.empty())
        {
            return false;
        }
        if (text.front() == '+')
        {
            text.remove_prefix(1);
            if (text.empty())
            {
                return false;
            }
        }
        const char* begin = text.data();
        const char* end = text.data() + text.size();
        double value = 0.0;
        const auto result = std::from_chars(begin, end, value);
        if (result.ec != std::errc{} || result.ptr != end)
        {
            return false;
        }
        out = value;
        return true;
    }

    std::vector<std::string_view> splitWhitespace(std::string_view text)
    {
        std::vector<std::string_view> result;
        std::size_t position = 0;
        while (position < text.size())
        {
            while (position < text.size() && isSpace(text[position]))
            {
                ++position;
            }
            const std::size_t start = position;
            while (position < text.size() && !isSpace(text[position]))
            {
                ++position;
            }
            if (position > start)
            {
                result.push_back(text.substr(start, position - start));
            }
        }
        return result;
    }

    bool containsCaseInsensitive(std::string_view haystack, std::string_view needle) noexcept
    {
        if (needle.empty())
        {
            return true;
        }
        if (needle.size() > haystack.size())
        {
            return false;
        }
        const auto end = haystack.end() - static_cast<std::ptrdiff_t>(needle.size()) + 1;
        for (auto it = haystack.begin(); it != end; ++it)
        {
            bool matches = true;
            for (std::size_t index = 0; index < needle.size(); ++index)
            {
                if (asciiLower(*(it + static_cast<std::ptrdiff_t>(index))) != asciiLower(needle[index]))
                {
                    matches = false;
                    break;
                }
            }
            if (matches)
            {
                return true;
            }
        }
        return false;
    }

    std::string commandLineToString(std::string_view raw)
    {
        std::string result;
        result.reserve(raw.size());
        for (char c : raw)
        {
            const auto value = static_cast<unsigned char>(c);
            if (c == '\0')
            {
                if (!result.empty() && result.back() != ' ')
                {
                    result.push_back(' ');
                }
            }
            else if (value < 0x20U || value == 0x7fU)
            {
                result.push_back(' ');
            }
            else
            {
                result.push_back(c);
            }
        }
        const auto trimmed = trim(result);
        return std::string(trimmed);
    }
}
