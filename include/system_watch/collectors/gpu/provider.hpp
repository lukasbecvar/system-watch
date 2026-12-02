#pragma once

#include <memory>
#include <string>
#include <vector>
#include "system_watch/models/gpu.hpp"

namespace system_watch::collectors::gpu
{
    class GpuProvider
    {
        public:
            virtual ~GpuProvider() = default;
            [[nodiscard]] virtual std::string_view name() const noexcept = 0;
            [[nodiscard]] virtual std::string_view vendor() const noexcept = 0;
            [[nodiscard]] virtual bool initialize() = 0;
            virtual void shutdown() noexcept = 0;
            [[nodiscard]] virtual std::vector<models::GpuInfo> collect() = 0;
    };

    [[nodiscard]] std::unique_ptr<GpuProvider> makeNvidiaProvider();
    [[nodiscard]] std::unique_ptr<GpuProvider> makeAmdProvider();
    [[nodiscard]] std::unique_ptr<GpuProvider> makeIntelProvider();
} 
