#pragma once

#include <string_view>
#include "system_watch/models/memory.hpp"

namespace system_watch::collectors
{
    class MemoryCollector
    {
        public:
            [[nodiscard]] models::MemorySnapshot collect() const;
            [[nodiscard]] static models::MemorySnapshot parse(std::string_view content);
    };
}
