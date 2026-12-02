#include "system_watch/collectors/gpu/sysfs_gpu.hpp"
#include "system_watch/utils/fs.hpp"
#include "system_watch/utils/parse.hpp"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <vector>

namespace system_watch::collectors::gpu::sysfs
{
    namespace
    {
        std::string ueventValue(const std::string& device_path, std::string_view key)
        {
            auto content = utils::readFile(device_path + "/uevent", 32U * 1024U);
            if (!content.has_value())
            {
                return {};
            }
            std::string_view text = *content;
            while (!text.empty())
            {
                const auto line = utils::nextLine(text);
                if (!line.starts_with(key))
                {
                    continue;
                }
                if (line.size() <= key.size() || line[key.size()] != '=')
                {
                    continue;
                }
                return std::string(line.substr(key.size() + 1));
            }
            return {};
        }

        bool isCardName(const std::string& name)
        {
            if (!name.starts_with("card") || name.size() <= 4)
            {
                return false;
            }
            return std::all_of(name.begin() + 4, name.end(), [](unsigned char c)
            {
                return std::isdigit(c) != 0;
            });
        }
    }

    std::vector<DrmCard> scanDrmCards()
    {
        std::vector<DrmCard> cards;
        std::error_code error;
        const std::filesystem::path base("/sys/class/drm");
        std::filesystem::directory_iterator iterator(base, error);
        if (error)
        {
            return cards;
        }
        const std::filesystem::directory_iterator end;
        for (; iterator != end; iterator.increment(error))
        {
            if (error)
            {
                break;
            }
            const std::string name = iterator->path().filename().string();
            if (!isCardName(name))
            {
                continue;
            }
            DrmCard card;
            card.card_name = name;
            card.card_path = iterator->path().string();
            card.device_path = card.card_path + "/device";
            if (!utils::pathExists(card.device_path))
            {
                continue;
            }
            card.vendor_id = readString(card.device_path + "/vendor").value_or("");
            card.device_id = readString(card.device_path + "/device").value_or("");
            card.driver = ueventValue(card.device_path, "DRIVER");
            card.pci_id = ueventValue(card.device_path, "PCI_ID");
            card.pci_slot = ueventValue(card.device_path, "PCI_SLOT_NAME");
            cards.push_back(std::move(card));
        }
        return cards;
    }

    std::optional<std::string> readString(const std::string& path)
    {
        return utils::readTrimmedFile(path);
    }

    std::optional<double> readDouble(const std::string& path)
    {
        auto value = utils::readTrimmedFile(path);
        if (!value.has_value())
        {
            return std::nullopt;
        }
        double parsed = 0.0;
        if (!utils::parseDouble(*value, parsed))
        {
            return std::nullopt;
        }
        return parsed;
    }

    std::optional<double> readHwmonScaled(const std::string& device_path, const std::vector<std::string>& names, double scale)
    {
        const std::filesystem::path hwmon_base = device_path + "/hwmon";
        std::error_code error;
        std::filesystem::directory_iterator iterator(hwmon_base, error);
        if (error)
        {
            return std::nullopt;
        }
        const std::filesystem::directory_iterator end;
        for (; iterator != end; iterator.increment(error))
        {
            if (error)
            {
                break;
            }
            for (const auto& name : names)
            {
                const auto path = iterator->path() / name;
                if (!utils::pathExists(path.string()))
                {
                    continue;
                }
                if (auto value = readDouble(path.string()); value.has_value())
                {
                    return *value / scale;
                }
            }
        }
        return std::nullopt;
    }

    std::optional<double> readTemperatureC(const std::string& device_path)
    {
        return readHwmonScaled(device_path, {"temp1_input", "temp2_input", "temp1_crit"}, 1000.0);
    }

    std::optional<double> readPowerW(const std::string& device_path)
    {
        return readHwmonScaled(device_path, {"power1_average", "power1_input", "power1_max"}, 1'000'000.0);
    }

    std::optional<double> readGpuBusyPercent(const std::string& device_path)
    {
        return readDouble(device_path + "/gpu_busy_percent");
    }

    std::optional<double> readActiveDpmClockMhz(const std::string& path)
    {
        auto content = utils::readFile(path, 32U * 1024U);
        if (!content.has_value())
        {
            return std::nullopt;
        }
        std::string_view text = *content;
        while (!text.empty())
        {
            auto line = utils::nextLine(text);
            if (line.find('*') == std::string_view::npos)
            {
                continue;
            }
            const auto colon = line.find(':');
            if (colon == std::string_view::npos)
            {
                continue;
            }
            auto value = utils::trim(line.substr(colon + 1));
            std::size_t end = 0;
            while (end < value.size() && (std::isdigit(static_cast<unsigned char>(value[end])) != 0 || value[end] == '.'))
            {
                ++end;
            }
            value = value.substr(0, end);
            double mhz = 0.0;
            if (utils::parseDouble(value, mhz))
            {
                return mhz;
            }
        }
        return std::nullopt;
    }

    std::optional<double> readClockMhz(const std::string& path)
    {
        auto value = readDouble(path);
        if (!value.has_value() || *value <= 0.0)
        {
            return std::nullopt;
        }
        return value;
    }

    std::string cardLabel(const DrmCard& card, const char* vendor)
    {
        std::string label = vendor;
        if (!card.pci_id.empty())
        {
            label += " [";
            label += card.pci_id;
            label += "]";
        }
        else if (!card.device_id.empty())
        {
            label += " [";
            label += card.device_id;
            label += "]";
        }
        return label;
    }
}
