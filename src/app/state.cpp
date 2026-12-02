#include "system_watch/app/state.hpp"
#include <utility>

namespace system_watch
{
    SystemState::SystemState()
    {
        auto snapshot = std::make_shared<SystemSnapshot>();
        snapshot->cpu = std::make_shared<const models::CpuSnapshot>();
        snapshot->memory = std::make_shared<const models::MemorySnapshot>();
        snapshot->network = std::make_shared<const models::NetworkSnapshot>();
        snapshot->disk = std::make_shared<const models::DiskSnapshot>();
        snapshot->processes = std::make_shared<const models::ProcessSnapshot>();
        snapshot->gpu = std::make_shared<const models::GpuSnapshot>();
        snapshot_ = std::move(snapshot);
    }

    void SystemState::publish(std::shared_ptr<const SystemSnapshot> snapshot)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        snapshot_ = std::move(snapshot);
    }

    std::shared_ptr<const SystemSnapshot> SystemState::latest() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return snapshot_;
    }
}
