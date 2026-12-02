#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace system_watch::utils
{
    [[nodiscard]] std::string_view trim(std::string_view value) noexcept;
    [[nodiscard]] std::string_view nextLine(std::string_view& text) noexcept;
    [[nodiscard]] std::string_view firstToken(std::string_view value) noexcept;
    [[nodiscard]] bool parseU64(std::string_view text, std::uint64_t& out) noexcept;
    [[nodiscard]] bool parseI64(std::string_view text, std::int64_t& out) noexcept;
    [[nodiscard]] bool parseDouble(std::string_view text, double& out) noexcept;
    [[nodiscard]] std::vector<std::string_view> splitWhitespace(std::string_view text);
    [[nodiscard]] bool containsCaseInsensitive(std::string_view haystack, std::string_view needle) noexcept;
    [[nodiscard]] std::string commandLineToString(std::string_view raw);
}
