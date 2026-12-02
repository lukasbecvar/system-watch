#include "system_watch/app/sampler.hpp"
#include "system_watch/collectors/cpu.hpp"
#include "system_watch/collectors/disk.hpp"
#include "system_watch/collectors/gpu/gpu_manager.hpp"
#include "system_watch/collectors/memory.hpp"
#include "system_watch/collectors/network.hpp"
#include "system_watch/collectors/processes.hpp"
#include "system_watch/utils/logger.hpp"
#include "system_watch/utils/system_info.hpp"
#include <chrono>
#include <exception>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace system_watch
{
    Sampler::Sampler(AppConfig config, SystemState& state): config_(std::move(config)), state_(state) {}
    Sampler::~Sampler()
    {
        stop();
    }

    void Sampler::start()
    {
        if (worker_.joinable())
        {
            return;
        }
        stop_.store(false);
        worker_ = std::thread([this] { run(); });
    }

    void Sampler::stop()
    {
        stop_.store(true);
        wake_.notify_all();
        if (worker_.joinable())
        {
            worker_.join();
        }
    }

    void Sampler::updateConfig(const AppConfig& config)
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            config_ = config;
            config_changed_ = true;
        }
        wake_.notify_all();
    }

    void Sampler::run()
    {
        collectors::CpuCollector cpu_collector;
        collectors::MemoryCollector memory_collector;
        collectors::NetworkCollector network_collector;
        collectors::DiskCollector disk_collector;
        collectors::ProcessCollector process_collector;
        collectors::gpu::GpuManager gpu_manager;
        std::string last_logged_error;

        while (!stop_.load())
        {
            AppConfig config;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                config = config_;
            }
            if (config.gpu.enabled && !gpu_manager.initialized())
            {
                gpu_manager.initialize();
            }

            const auto latest = state_.latest();
            auto snapshot = std::make_shared<SystemSnapshot>();
            snapshot->sequence = latest->sequence + 1;
            snapshot->cpu = latest->cpu;
            snapshot->memory = latest->memory;
            snapshot->network = latest->network;
            snapshot->disk = latest->disk;
            snapshot->processes = latest->processes;
            snapshot->gpu = latest->gpu;
            const auto started = std::chrono::steady_clock::now();
            std::vector<std::string> errors;

            try
            {
                auto cpu = std::make_shared<models::CpuSnapshot>(cpu_collector.collect());
                if (cpu->available)
                {
                    snapshot->cpu = std::move(cpu);
                }
                else
                {
                    errors.emplace_back("CPU statistics unavailable");
                }
            }
            catch (const std::exception& error)
            {
                errors.emplace_back(std::string("CPU collector: ") + error.what());
            }

            try
            {
                auto memory = std::make_shared<models::MemorySnapshot>(memory_collector.collect());
                if (memory->available)
                {
                    snapshot->memory = std::move(memory);
                }
                else
                {
                    errors.emplace_back("memory statistics unavailable");
                }
            }
            catch (const std::exception& error)
            {
                errors.emplace_back(std::string("Memory collector: ") + error.what());
            }

            if (config.general.show_network)
            {
                try
                {
                    collectors::NetworkCollectorConfig network_config;
                    network_config.include_loopback = true;
                    network_config.include_virtual = true;
                    auto network = std::make_shared<models::NetworkSnapshot>(network_collector.collect(network_config));
                    if (network->available)
                    {
                        snapshot->network = std::move(network);
                    }
                }
                catch (const std::exception& error)
                {
                    errors.emplace_back(std::string("Network collector: ") + error.what());
                }
            }
            else
            {
                snapshot->network = std::make_shared<models::NetworkSnapshot>();
            }

            if (config.general.show_disk)
            {
                try
                {
                    collectors::DiskCollectorConfig disk_config;
                    disk_config.show_partitions = config.disk.show_partitions;
                    disk_config.show_virtual_devices = config.disk.show_virtual_devices;
                    auto disk = std::make_shared<models::DiskSnapshot>(disk_collector.collect(disk_config));
                    if (disk->available)
                    {
                        snapshot->disk = std::move(disk);
                    }
                }
                catch (const std::exception& error)
                {
                    errors.emplace_back(std::string("Disk collector: ") + error.what());
                }
            }
            else
            {
                snapshot->disk = std::make_shared<models::DiskSnapshot>();
            }

            try
            {
                collectors::ProcessCollectorConfig process_config;
                process_config.show_threads = config.processes.show_threads;
                process_config.show_kernel_threads = config.processes.show_kernel_threads;
                auto processes = process_collector.collect(process_config);
                if (processes->available)
                {
                    snapshot->processes = std::move(processes);
                }
            }
            catch (const std::exception& error)
            {
                errors.emplace_back(std::string("Process collector: ") + error.what());
            }

            if (config.gpu.enabled)
            {
                try
                {
                    auto gpu = std::make_shared<models::GpuSnapshot>(gpu_manager.collect(config.gpu.preferred_device));
                    snapshot->gpu = std::move(gpu);
                }
                catch (const std::exception& error)
                {
                    errors.emplace_back(std::string("GPU collector: ") + error.what());
                }
            }
            else
            {
                auto gpu = std::make_shared<models::GpuSnapshot>();
                gpu->enabled = false;
                snapshot->gpu = std::move(gpu);
            }

            snapshot->sample_duration_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
            snapshot->uptime_seconds = utils::readUptimeSeconds();
            snapshot->errors = std::move(errors);

            std::string error_summary;
            for (const auto& error : snapshot->errors)
            {
                if (!error_summary.empty())
                {
                    error_summary += "; ";
                }
                error_summary += error;
            }
            if (!error_summary.empty() && error_summary != last_logged_error)
            {
                utils::logWarn("sampling: " + error_summary);
                last_logged_error = error_summary;
            }
            else if (error_summary.empty())
            {
                last_logged_error.clear();
            }

            state_.publish(std::move(snapshot));
            std::unique_lock<std::mutex> lock(mutex_);
            const auto interval = std::chrono::milliseconds(config.general.refresh_interval_ms);
            wake_.wait_for(lock, interval, [this]
            {
                return stop_.load() || config_changed_;
            });
            config_changed_ = false;
        }
        gpu_manager.shutdown();
    }
}
