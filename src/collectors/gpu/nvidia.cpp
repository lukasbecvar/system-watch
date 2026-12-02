#include "system_watch/collectors/gpu/provider.hpp"
#include <dlfcn.h>
#include <algorithm>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

namespace system_watch::collectors::gpu
{
    namespace
    {
        using nvmlReturn_t = int;
        using nvmlDevice_t = void*;
        constexpr int kNvmlSuccess = 0;
        constexpr int kNvmlTemperatureGpu = 0;
        constexpr int kNvmlClockGraphics = 0;
        constexpr int kNvmlClockMemory = 2;

        struct NvmlUtilization
        {
            unsigned int gpu{0};
            unsigned int memory{0};
        };

        struct NvmlMemory
        {
            unsigned long long total{0};
            unsigned long long free{0};
            unsigned long long used{0};
        };

        class NvidiaProvider final : public GpuProvider
        {
            public:
                ~NvidiaProvider() override { shutdown(); }
                [[nodiscard]] std::string_view name() const noexcept override { return "NVML"; }
                [[nodiscard]] std::string_view vendor() const noexcept override { return "NVIDIA"; }
                [[nodiscard]] bool initialize() override
                {
                    if (library_ != nullptr)
                    {
                        return true;
                    }
                    constexpr const char* candidates[] =
                    {
                        "libnvidia-ml.so.1", "libnvidia-ml.so",
                        "/usr/lib/x86_64-linux-gnu/libnvidia-ml.so.1",
                        "/usr/lib64/libnvidia-ml.so.1", "/usr/lib/libnvidia-ml.so.1"
                    };
                    for (const char* candidate : candidates)
                    {
                        library_ = ::dlopen(candidate, RTLD_NOW | RTLD_LOCAL);
                        if (library_ != nullptr)
                        {
                            break;
                        }
                    }
                    if (library_ == nullptr)
                    {
                        return false;
                    }

                    if (!loadSymbol(init_, "nvmlInit_v2") && !loadSymbol(init_, "nvmlInit"))
                    {
                        shutdown();
                        return false;
                    }
                    loadSymbol(shutdown_fn_, "nvmlShutdown");
                    if (!loadSymbol(count_, "nvmlDeviceGetCount_v2") && !loadSymbol(count_, "nvmlDeviceGetCount"))
                    {
                        shutdown();
                        return false;
                    }
                    if (!loadSymbol(get_handle_, "nvmlDeviceGetHandleByIndex_v2") && !loadSymbol(get_handle_, "nvmlDeviceGetHandleByIndex"))
                    {
                        shutdown();
                        return false;
                    }
                    loadSymbol(get_name_, "nvmlDeviceGetName");
                    if (get_name_ == nullptr)
                    {
                        loadSymbol(get_name_, "nvmlDeviceGetName_v2");
                    }
                    loadSymbol(get_utilization_, "nvmlDeviceGetUtilizationRates");
                    loadSymbol(get_memory_, "nvmlDeviceGetMemoryInfo");
                    loadSymbol(get_temperature_, "nvmlDeviceGetTemperature");
                    loadSymbol(get_power_, "nvmlDeviceGetPowerUsage");
                    loadSymbol(get_power_limit_, "nvmlDeviceGetEnforcedPowerLimit");
                    loadSymbol(get_clock_, "nvmlDeviceGetClockInfo");

                    if (init_() != kNvmlSuccess)
                    {
                        shutdown();
                        return false;
                    }
                    initialized_ = true;
                    unsigned int count = 0;
                    if (count_(&count) != kNvmlSuccess || count == 0)
                    {
                        shutdown();
                        return false;
                    }
                    return true;
                }

                void shutdown() noexcept override
                {
                    if (initialized_ && shutdown_fn_ != nullptr)
                    {
                        shutdown_fn_();
                    }
                    initialized_ = false;
                    if (library_ != nullptr)
                    {
                        ::dlclose(library_);
                        library_ = nullptr;
                    }
                    init_ = nullptr;
                    shutdown_fn_ = nullptr;
                    count_ = nullptr;
                    get_handle_ = nullptr;
                    get_name_ = nullptr;
                    get_utilization_ = nullptr;
                    get_memory_ = nullptr;
                    get_temperature_ = nullptr;
                    get_power_ = nullptr;
                    get_power_limit_ = nullptr;
                    get_clock_ = nullptr;
                }

                [[nodiscard]] std::vector<models::GpuInfo> collect() override
                {
                    std::vector<models::GpuInfo> devices;
                    if (!initialized_ || count_ == nullptr)
                    {
                        return devices;
                    }
                    unsigned int count = 0;
                    if (count_(&count) != kNvmlSuccess)
                    {
                        return devices;
                    }
                    devices.reserve(count);
                    for (unsigned int index = 0; index < count; ++index)
                    {
                        nvmlDevice_t handle = nullptr;
                        if (get_handle_(index, &handle) != kNvmlSuccess || handle == nullptr)
                        {
                            continue;
                        }
                        models::GpuInfo info;
                        info.index = static_cast<int>(index);
                        info.provider = "NVML";
                        info.vendor = "NVIDIA";
                        info.name = "NVIDIA GPU";
                        if (get_name_ != nullptr)
                        {
                            char name[128]{};
                            if (get_name_(handle, name, sizeof(name)) == kNvmlSuccess && name[0] != '\0')
                            {
                                info.name = name;
                            }
                        }
                        if (get_utilization_ != nullptr)
                        {
                            NvmlUtilization utilization{};
                            if (get_utilization_(handle, &utilization) == kNvmlSuccess)
                            {
                                info.utilization_percent = static_cast<double>(std::min(utilization.gpu, 100U));
                            }
                        }
                        if (get_memory_ != nullptr)
                        {
                            NvmlMemory memory{};
                            if (get_memory_(handle, &memory) == kNvmlSuccess && memory.total > 0)
                            {
                                constexpr double mib = 1024.0 * 1024.0;
                                info.memory_total_mb = static_cast<double>(memory.total) / mib;
                                info.memory_used_mb = static_cast<double>(memory.used) / mib;
                            }
                        }
                        if (get_temperature_ != nullptr)
                        {
                            unsigned int temperature = 0;
                            if (get_temperature_(handle, kNvmlTemperatureGpu, &temperature) == kNvmlSuccess)
                            {
                                info.temperature_c = static_cast<double>(temperature);
                            }
                        }
                        if (get_power_ != nullptr)
                        {
                            unsigned int milliwatts = 0;
                            if (get_power_(handle, &milliwatts) == kNvmlSuccess)
                            {
                                info.power_w = static_cast<double>(milliwatts) / 1000.0;
                            }
                        }
                        if (get_power_limit_ != nullptr)
                        {
                            unsigned int milliwatts = 0;
                            if (get_power_limit_(handle, &milliwatts) == kNvmlSuccess)
                            {
                                info.power_limit_w = static_cast<double>(milliwatts) / 1000.0;
                            }
                        }
                        if (get_clock_ != nullptr)
                        {
                            unsigned int clock = 0;
                            if (get_clock_(handle, kNvmlClockGraphics, &clock) == kNvmlSuccess)
                            {
                                info.core_clock_mhz = static_cast<double>(clock);
                            }
                            clock = 0;
                            if (get_clock_(handle, kNvmlClockMemory, &clock) == kNvmlSuccess)
                            {
                                info.memory_clock_mhz = static_cast<double>(clock);
                            }
                        }
                        devices.push_back(std::move(info));
                    }
                    return devices;
                }

            private:
                template <typename Function>
                bool loadSymbol(Function& target, const char* symbol)
                {
                    target = reinterpret_cast<Function>(::dlsym(library_, symbol));
                    return target != nullptr;
                }
                void* library_{nullptr};
                bool initialized_{false};
                nvmlReturn_t (*init_)() = nullptr;
                nvmlReturn_t (*shutdown_fn_)() = nullptr;
                nvmlReturn_t (*count_)(unsigned int*) = nullptr;
                nvmlReturn_t (*get_handle_)(unsigned int, nvmlDevice_t*) = nullptr;
                nvmlReturn_t (*get_name_)(nvmlDevice_t, char*, unsigned int) = nullptr;
                nvmlReturn_t (*get_utilization_)(nvmlDevice_t, NvmlUtilization*) = nullptr;
                nvmlReturn_t (*get_memory_)(nvmlDevice_t, NvmlMemory*) = nullptr;
                nvmlReturn_t (*get_temperature_)(nvmlDevice_t, int, unsigned int*) = nullptr;
                nvmlReturn_t (*get_power_)(nvmlDevice_t, unsigned int*) = nullptr;
                nvmlReturn_t (*get_power_limit_)(nvmlDevice_t, unsigned int*) = nullptr;
                nvmlReturn_t (*get_clock_)(nvmlDevice_t, int, unsigned int*) = nullptr;
        };
    }

    std::unique_ptr<GpuProvider> makeNvidiaProvider()
    {
        return std::make_unique<NvidiaProvider>();
    }
}
