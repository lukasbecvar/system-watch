#include "system_watch/collectors/gpu/provider.hpp"
#include "system_watch/collectors/gpu/sysfs_gpu.hpp"
#include "system_watch/utils/fs.hpp"
#include <algorithm>
#include <memory>
#include <string>
#include <vector>

namespace system_watch::collectors::gpu
{
    namespace
    {
        class AmdProvider final : public GpuProvider
        {
            public:
                [[nodiscard]] std::string_view name() const noexcept override { return "sysfs"; }
                [[nodiscard]] std::string_view vendor() const noexcept override { return "AMD"; }
                [[nodiscard]] bool initialize() override { return !filteredCards().empty(); }
                void shutdown() noexcept override {}
                [[nodiscard]] std::vector<models::GpuInfo> collect() override
                {
                    std::vector<models::GpuInfo> devices;
                    const auto cards = filteredCards();
                    devices.reserve(cards.size());
                    int index = 0;
                    for (const auto& card : cards)
                    {
                        models::GpuInfo info;
                        info.index = index++;
                        info.provider = "sysfs";
                        info.vendor = "AMD";
                        info.pci_id = card.pci_id;
                        info.name = sysfs::readString(card.device_path + "/product_name").value_or(sysfs::cardLabel(card, "AMD Radeon GPU"));

                        if (auto busy = sysfs::readGpuBusyPercent(card.device_path);
                            busy.has_value())
                            {
                            info.utilization_percent = std::clamp(*busy, 0.0, 100.0);
                        }
                        constexpr double mib = 1024.0 * 1024.0;
                        if (auto total = sysfs::readDouble(card.device_path + "/mem_info_vram_total"); total.has_value() && *total > 0.0)
                        {
                            info.memory_total_mb = *total / mib;
                        }
                        if (auto used = sysfs::readDouble(card.device_path + "/mem_info_vram_used");
                            used.has_value())
                            {
                            info.memory_used_mb = *used / mib;
                        }
                        info.temperature_c = sysfs::readTemperatureC(card.device_path);
                        info.power_w = sysfs::readPowerW(card.device_path);
                        info.power_limit_w = sysfs::readHwmonScaled(card.device_path, {"power1_cap", "power1_max"}, 1'000'000.0);
                        info.core_clock_mhz = sysfs::readActiveDpmClockMhz(card.device_path + "/pp_dpm_sclk");
                        info.memory_clock_mhz = sysfs::readActiveDpmClockMhz(card.device_path + "/pp_dpm_mclk");
                        if (info.name.empty())
                        {
                            info.name = "AMD GPU";
                        }
                        devices.push_back(std::move(info));
                    }
                    return devices;
                }

            private:
                [[nodiscard]] static std::vector<sysfs::DrmCard> filteredCards()
                {
                    std::vector<sysfs::DrmCard> result;
                    for (auto& card : sysfs::scanDrmCards())
                    {
                        const std::string vendor = card.vendor_id;
                        if (vendor == "0x1002" || vendor == "0x10005")
                        {
                            result.push_back(std::move(card));
                        }
                    }
                    return result;
                }
        };
    }

    std::unique_ptr<GpuProvider> makeAmdProvider()
    {
        return std::make_unique<AmdProvider>();
    }
}
