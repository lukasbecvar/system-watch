#pragma once

#include <optional>
#include <string>
#include <vector>

namespace system_watch::collectors::gpu::sysfs
{
    struct DrmCard
    {
        std::string card_name;
        std::string card_path;
        std::string device_path;
        std::string vendor_id;
        std::string device_id;
        std::string driver;
        std::string pci_id;
        std::string pci_slot;
    };

    [[nodiscard]] std::vector<DrmCard> scanDrmCards();
    [[nodiscard]] std::optional<std::string> readString(const std::string& path);
    [[nodiscard]] std::optional<double> readDouble(const std::string& path);
    [[nodiscard]] std::optional<double> readHwmonScaled(const std::string& device_path, const std::vector<std::string>& names, double scale);
    [[nodiscard]] std::optional<double> readTemperatureC(const std::string& device_path);
    [[nodiscard]] std::optional<double> readPowerW(const std::string& device_path);
    [[nodiscard]] std::optional<double> readGpuBusyPercent(const std::string& device_path);
    [[nodiscard]] std::optional<double> readActiveDpmClockMhz(const std::string& path);
    [[nodiscard]] std::optional<double> readClockMhz(const std::string& path);
    [[nodiscard]] std::string cardLabel(const DrmCard& card, const char* vendor);
}
