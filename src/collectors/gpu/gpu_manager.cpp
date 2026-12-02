#include "system_watch/collectors/gpu/gpu_manager.hpp"
#include "system_watch/utils/logger.hpp"
#include <exception>
#include <string>
#include <utility>

namespace system_watch::collectors::gpu
{
    GpuManager::~GpuManager()
    {
        shutdown();
    }

    void GpuManager::initialize()
    {
        if (initialized_)
        {
            return;
        }
        initialized_ = true;
        status_.clear();
        providers_.clear();
        providers_.push_back(makeNvidiaProvider());
        providers_.push_back(makeAmdProvider());
        providers_.push_back(makeIntelProvider());

        std::vector<std::unique_ptr<GpuProvider>> active;
        for (auto& provider : providers_)
        {
            const std::string label = std::string(provider->vendor()) + " " + std::string(provider->name());
            try
            {
                if (provider->initialize())
                {
                    status_.push_back(label + ": ready");
                    active.push_back(std::move(provider));
                }
                else
                {
                    status_.push_back(label + ": unavailable");
                }
            }
            catch (const std::exception& error)
            {
                status_.push_back(label + ": error: " + error.what());
                utils::logWarn("GPU provider " + label + " failed: " + error.what());
            }
            catch (...)
            {
                status_.push_back(label + ": unknown error");
                utils::logWarn("GPU provider " + label + " failed");
            }
        }
        providers_ = std::move(active);
    }

    models::GpuSnapshot GpuManager::collect(int preferred_device)
    {
        (void)preferred_device;
        models::GpuSnapshot snapshot;
        snapshot.provider_status = status_;
        snapshot.enabled = initialized_;
        if (!initialized_)
        {
            return snapshot;
        }

        int global_index = 0;
        for (auto& provider : providers_)
        {
            try
            {
                auto devices = provider->collect();
                for (auto& device : devices)
                {
                    device.index = global_index++;
                    if (device.provider.empty())
                    {
                        device.provider = std::string(provider->name());
                    }
                    if (device.vendor.empty())
                    {
                        device.vendor = std::string(provider->vendor());
                    }
                    snapshot.devices.push_back(std::move(device));
                }
            }
            catch (const std::exception& error)
            {
                utils::logWarn(std::string("GPU provider ") + std::string(provider->name()) + " collect failed: " + error.what());
            }
            catch (...)
            {
                utils::logWarn("GPU provider collect failed");
            }
        }
        snapshot.available = !snapshot.devices.empty();
        return snapshot;
    }

    void GpuManager::shutdown() noexcept
    {
        for (auto& provider : providers_)
        {
            try
            {
                provider->shutdown();
            } catch (...) { }
        }
        providers_.clear();
        initialized_ = false;
    }

    bool GpuManager::initialized() const noexcept
    {
        return initialized_;
    }
}
