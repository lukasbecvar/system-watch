#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include "system_watch/models/cpu.hpp"
#include "system_watch/models/disk.hpp"
#include "system_watch/models/gpu.hpp"
#include "system_watch/models/memory.hpp"
#include "system_watch/models/network.hpp"
#include "system_watch/models/process.hpp"

namespace system_watch
{
    struct SystemSnapshot
    {
        std::shared_ptr<const models::CpuSnapshot> cpu;
        std::shared_ptr<const models::MemorySnapshot> memory;
        std::shared_ptr<const models::NetworkSnapshot> network;
        std::shared_ptr<const models::DiskSnapshot> disk;
        std::shared_ptr<const models::ProcessSnapshot> processes;
        std::shared_ptr<const models::GpuSnapshot> gpu;
        std::uint64_t sequence{0};
        double sample_duration_ms{0.0};
        double uptime_seconds{0.0};
        std::vector<std::string> errors;
    };

    class SystemState
    {
        public:
            SystemState();
            void publish(std::shared_ptr<const SystemSnapshot> snapshot);
            [[nodiscard]] std::shared_ptr<const SystemSnapshot> latest() const;

        private:
            mutable std::mutex mutex_;
            std::shared_ptr<const SystemSnapshot> snapshot_;
    };
}
