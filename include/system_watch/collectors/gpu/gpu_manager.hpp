#pragma once

#include <memory>
#include <string>
#include <vector>
#include "system_watch/collectors/gpu/provider.hpp"
#include "system_watch/models/gpu.hpp"

namespace system_watch::collectors::gpu
{
    class GpuManager
    {
        public:
            GpuManager() = default;
            ~GpuManager();
            GpuManager(const GpuManager&) = delete;
            GpuManager& operator=(const GpuManager&) = delete;
            void initialize();
            [[nodiscard]] models::GpuSnapshot collect(int preferred_device);
            void shutdown() noexcept;
            [[nodiscard]] bool initialized() const noexcept;

        private:
            std::vector<std::unique_ptr<GpuProvider>> providers_;
            std::vector<std::string> status_;
            bool initialized_{false};
    };
}
