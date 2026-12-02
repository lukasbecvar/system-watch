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
        class IntelProvider final : public GpuProvider
        {
            public:
                [[nodiscard]] std::string_view name() const noexcept override { return "sysfs"; }
                [[nodiscard]] std::string_view vendor() const noexcept override { return "Intel"; }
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
                        info.vendor = "Intel";
                        info.pci_id = card.pci_id;
                        info.name = sysfs::readString(card.device_path + "/product_name")   .value_or(sysfs::cardLabel(card, "Intel Graphics"));

                        if (auto busy = sysfs::readGpuBusyPercent(card.device_path); busy.has_value())
                        {
                            info.utilization_percent = std::clamp(*busy, 0.0, 100.0);
                        }
                        info.temperature_c = sysfs::readTemperatureC(card.device_path);
                        info.power_w = sysfs::readPowerW(card.device_path);

                        const std::vector<std::string> clock_paths =
                        {
                            card.device_path + "/tile0/gt0/freq0/cur_freq",
                            card.device_path + "/gt/gt0/rps_cur_freq_mhz",
                            card.device_path + "/gt_cur_freq_mhz",
                            card.card_path + "/gt/gt0/rps_cur_freq_mhz",
                            card.card_path + "/gt_cur_freq_mhz",
                        };
                        for (const auto& path : clock_paths)
                        {
                            if (auto clock = sysfs::readClockMhz(path); clock.has_value())
                            {
                                info.core_clock_mhz = clock;
                                break;
                            }
                        }
                        if (info.name.empty())
                        {
                            info.name = "Intel GPU";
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
                        if (vendor == "0x8086")
                        {
                            result.push_back(std::move(card));
                        }
                    }
                    return result;
                }
        };
    }

    std::unique_ptr<GpuProvider> makeIntelProvider()
    {
        return std::make_unique<IntelProvider>();
    }
}
