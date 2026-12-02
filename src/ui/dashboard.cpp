#include "system_watch/ui/dashboard.hpp"
#include "system_watch/utils/format.hpp"
#include <ncurses.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace system_watch::ui
{
    namespace
    {
        std::string percentLabel(bool valid, double value)
        {
            return valid ? utils::formatPercent(value, 1) : "sampling";
        }

        Role thresholdRole(double value, Role normal)
        {
            if (value >= 90.0)
            {
                return Role::Red;
            }
            if (value >= 70.0)
            {
                return Role::Yellow;
            }
            return normal;
        }

        Role memoryUsageRole(double value)
        {
            if (value >= 90.0)
            {
                return Role::Red;
            }
            if (value >= 70.0)
            {
                return Role::Orange;
            }
            return Role::Green;
        }

        Role temperatureRole(double value)
        {
            if (value >= 90.0)
            {
                return Role::Red;
            }
            if (value >= 80.0)
            {
                return Role::Yellow;
            }
            return Role::Green;
        }

        void emphasizeSubtitleTemperature(Renderer& renderer, const Rect& rect, std::string_view subtitle, double temperature_c)
        {
            char buffer[32];
            std::snprintf(buffer, sizeof(buffer), "%.0fC", temperature_c);
            const std::string temperature = buffer;
            const auto position = subtitle.find(temperature);
            if (position == std::string_view::npos || static_cast<int>(subtitle.size()) + 4 >= rect.w)
            {
                return;
            }
            const int start = rect.x + rect.w - 2 - static_cast<int>(subtitle.size());
            renderer.text(start + static_cast<int>(position), rect.y, static_cast<int>(temperature.size()), temperature, temperatureRole(temperature_c), A_BOLD);
        }

        std::string compactBytes(std::uint64_t bytes)
        {
            std::string text = utils::formatBytes(bytes);
            const auto replace_all = [&text](const std::string& from, const std::string& to)
            {
                std::size_t position = 0;
                while ((position = text.find(from, position)) != std::string::npos)
                {
                    text.replace(position, from.size(), to);
                    position += to.size();
                }
            };
            replace_all(" KiB", "K");
            replace_all(" MiB", "M");
            replace_all(" GiB", "G");
            replace_all(" TiB", "T");
            replace_all(" PiB", "P");
            replace_all(" B", "B");
            return text;
        }

        std::string compactRate(double bytes_per_second)
        {
            std::string text = utils::formatRate(bytes_per_second);
            const auto replace_all = [&text](const std::string& from, const std::string& to)
            {
                std::size_t position = 0;
                while ((position = text.find(from, position)) != std::string::npos)
                {
                    text.replace(position, from.size(), to);
                    position += to.size();
                }
            };
            replace_all(" KiB/s", "K/s");
            replace_all(" MiB/s", "M/s");
            replace_all(" GiB/s", "G/s");
            replace_all(" TiB/s", "T/s");
            replace_all(" B/s", "B/s");
            return text;
        }

        std::string optionalValue(const std::optional<double>& value, int precision, const char* suffix)
        {
            if (!value.has_value())
            {
                return "N/A";
            }
            char buffer[64];
            std::snprintf(buffer, sizeof(buffer), "%.*f%s", precision, *value, suffix);
            return buffer;
        }

        std::string gbFromKb(std::uint64_t kb)
        {
            return utils::formatBytes(kb * 1024ULL);
        }

        std::string diskBusyLabel(const models::DiskDevice& device)
        {
            return device.busy_available ? utils::formatPercent(device.busy_percent, 0) : "N/A";
        }

        std::string diskSpaceLabel(const models::DiskDevice& device)
        {
            return device.space_available ? utils::formatPercent(device.space_percent, 0) : "N/A";
        }

        Role diskSpaceRole(const models::DiskDevice& device)
        {
            return device.space_available ? thresholdRole(device.space_percent, Role::Green) : Role::Dim;
        }

        bool useTwoLineEntries(int item_count, int inner_height)
        {
            if (item_count <= 0 || inner_height < 4)
            {
                return false;
            }
            if (inner_height >= item_count * 2)
            {
                return true;
            }
            if (inner_height >= item_count)
            {
                return false;
            }
            return true;
        }
    }

    std::vector<const models::NetInterface*> Dashboard::visibleNetworks(const SystemSnapshot& snapshot, const AppConfig& config) const
    {
        std::vector<const models::NetInterface*> result;
        if (!snapshot.network)
        {
            return result;
        }
        for (const auto& interface : snapshot.network->interfaces)
        {
            if (interface.loopback && !config.network.show_loopback)
            {
                continue;
            }
            if (interface.virtual_device && !config.network.show_virtual_interfaces)
            {
                continue;
            }
            if (hidden_networks_.contains(interface.name))
            {
                continue;
            }
            result.push_back(&interface);
        }
        return result;
    }

    int Dashboard::visibleNetworkCount(const SystemSnapshot& snapshot, const AppConfig& config) const
    {
        return static_cast<int>(visibleNetworks(snapshot, config).size());
    }

    void Dashboard::render(Renderer& renderer, const Layout& layout, const SystemSnapshot& snapshot, const AppConfig& config, Panel focus)
    {
        if (layout.cpu.valid())
        {
            renderCpu(renderer, layout.cpu, snapshot, focus == Panel::Cpu);
        }
        if (layout.memory.valid())
        {
            renderMemory(renderer, layout.memory, snapshot, config, focus == Panel::Memory);
        }
        if (layout.gpu.valid())
        {
            renderGpu(renderer, layout.gpu, snapshot, config, focus == Panel::Gpu);
        }
        if (layout.network.valid())
        {
            renderNetwork(renderer, layout.network, snapshot, config, focus == Panel::Network);
        }
        if (layout.disk.valid())
        {
            renderDisk(renderer, layout.disk, snapshot, focus == Panel::Disk);
        }
    }

    void Dashboard::renderCpu(Renderer& renderer, const Rect& rect, const SystemSnapshot& snapshot, bool focused)
    {
        const auto& cpu = snapshot.cpu;
        std::string subtitle = "unavailable";
        if (cpu && cpu->available)
        {
            char buffer[128];
            std::snprintf(buffer, sizeof(buffer), "%dC/%dT", cpu->physical_cores, cpu->logical_cores);
            const std::string base = buffer;
            std::string frequency;
            if (cpu->average_frequency_mhz > 0.0)
            {
                std::snprintf(buffer, sizeof(buffer), "%.2fGHz", cpu->average_frequency_mhz / 1000.0);
                frequency = buffer;
            }
            std::string temperature;
            if (cpu->temperature_available)
            {
                std::snprintf(buffer, sizeof(buffer), "%.0fC", cpu->temperature_c);
                temperature = buffer;
            }
            const std::string details = frequency.empty() ? base : base + " " + frequency;
            const std::string details_with_temperature = temperature.empty() ? details : details + " " + temperature;
            const std::string base_with_temperature = temperature.empty() ? base : base + " " + temperature;
            const auto fits = [&rect](const std::string& candidate)
            {
                return static_cast<int>(candidate.size()) + 4 < rect.w;
            };
            subtitle = base;
            if (fits(details_with_temperature))
            {
                subtitle = details_with_temperature;
            }
            else if (fits(base_with_temperature))
            {
                subtitle = base_with_temperature;
            }
            else if (!temperature.empty() && fits(temperature))
            {
                subtitle = temperature;
            }
        }
        renderer.frame(rect, "CPU", subtitle, Role::Blue, focused);
        if (cpu && cpu->available && cpu->temperature_available)
        {
            emphasizeSubtitleTemperature(renderer, rect, subtitle, cpu->temperature_c);
        }
        if (!cpu || !cpu->available)
        {
            renderer.text(rect.x + 2, rect.y + 1, rect.w - 4, "CPU statistics unavailable", Role::Dim);
            return;
        }

        const int x = rect.x + 2;
        const int width = rect.w - 4;
        const int bottom = rect.y + rect.h - 2;
        const double total = cpu->usage.valid ? cpu->usage.total : 0.0;
        const Role bar_role = cpu->usage.valid ? thresholdRole(total, Role::Blue) : Role::Blue;
        renderer.bar(x, rect.y + 1, width, total, bar_role, percentLabel(cpu->usage.valid, total), Role::Text);

        const int first_row = rect.y + 2;
        if (first_row > bottom)
        {
            return;
        }
        if (!cpu->usage.valid)
        {
            renderer.text(x, first_row, width, "Waiting for the next /proc/stat sample...", Role::Dim);
            return;
        }

        int row = first_row;
        int cursor = x;
        char buffer[192];
        if (cpu->temperature_available)
        {
            std::snprintf(buffer, sizeof(buffer), "%.0fC", cpu->temperature_c);
            const std::string temperature = buffer;
            renderer.text(cursor, row, 5, "TEMP ", Role::Dim);
            cursor += 5;
            renderer.text(cursor, row, std::max(0, x + width - cursor), temperature, temperatureRole(cpu->temperature_c), A_BOLD);
            cursor += static_cast<int>(temperature.size()) + 3;
        }
        std::snprintf(buffer, sizeof(buffer), "LOAD %.2f %.2f %.2f", cpu->load_average[0], cpu->load_average[1], cpu->load_average[2]);
        if (cursor < x + width)
        {
            renderer.text(cursor, row, x + width - cursor, buffer, Role::Text);
        }

        if (++row <= bottom)
        {
            const double frequency = cpu->average_frequency_mhz / 1000.0;
            if (frequency > 0.0)
            {
                std::snprintf(buffer, sizeof(buffer), "FREQ %.2fGHz   CORES %d phys / %d virt", frequency, cpu->physical_cores, cpu->logical_cores);
            }
            else
            {
                std::snprintf(buffer, sizeof(buffer), "FREQ N/A   CORES %d phys / %d virt", cpu->physical_cores, cpu->logical_cores);
            }
            renderer.text(x, row, width, buffer, Role::Text);
        }

        if (++row <= bottom)
        {
            std::snprintf(buffer, sizeof(buffer), "USR %s SYS %s NICE %s IO %s",
                utils::formatPercent(cpu->usage.user, 1).c_str(),
                utils::formatPercent(cpu->usage.system, 1).c_str(),
                utils::formatPercent(cpu->usage.nice, 1).c_str(),
                utils::formatPercent(cpu->usage.iowait, 1).c_str());
            renderer.text(x, row, width, buffer, Role::Text);
        }

        if (++row <= bottom)
        {
            std::snprintf(buffer, sizeof(buffer), "IRQ %s SIRQ %s IDLE %s",
                utils::formatPercent(cpu->usage.irq, 1).c_str(),
                utils::formatPercent(cpu->usage.softirq, 1).c_str(),
                utils::formatPercent(cpu->usage.idle, 1).c_str());
            renderer.text(x, row, width, buffer, Role::Text);
        }
    }

    void Dashboard::renderMemory(Renderer& renderer, const Rect& rect, const SystemSnapshot& snapshot, const AppConfig& config, bool focused)
    {
        const auto& memory = snapshot.memory;
        renderer.frame(rect, "MEMORY", {}, Role::Green, focused);
        if (!memory || !memory->available)
        {
            renderer.text(rect.x + 2, rect.y + 1, rect.w - 4, "Memory statistics unavailable", Role::Dim);
            return;
        }

        const int x = rect.x + 2;
        const int width = rect.w - 4;
        const Role used_role = memoryUsageRole(memory->used_percent);
        const double free_kb = static_cast<double>(memory->free_kb);
        const double cache_kb = static_cast<double>(memory->reclaimable_kb());
        const double used_kb = static_cast<double>(memory->used_kb);
        if (config.memory.show_reclaimable_cache)
        {
            renderer.segmentedBar(x, rect.y + 1, width, {{used_kb, used_role}, {cache_kb, Role::Cyan}, {free_kb, Role::Track}});
        }
        else
        {
            renderer.bar(x, rect.y + 1, width, memory->used_percent, used_role, {}, Role::Text);
        }

        char buffer[192];
        std::snprintf(buffer, sizeof(buffer), "%s / %s  (%.1f%%)", utils::formatBytes(memory->used_kb * 1024ULL).c_str(), utils::formatBytes(memory->total_kb * 1024ULL).c_str(), memory->used_percent);
        renderer.text(x, rect.y + 2, width, buffer, Role::Text);

        struct Item
        {
            const char* label;
            std::string value;
        };
        const std::uint64_t cached_total = memory->cached_kb + memory->sreclaimable_kb;
        std::vector<Item> items =
        {
            {"Used", gbFromKb(memory->used_kb)},
            {"Available", gbFromKb(memory->available_kb)},
            {"Free", gbFromKb(memory->free_kb)},
            {"Cached", gbFromKb(cached_total)},
            {"Buffers", gbFromKb(memory->buffers_kb)},
            {"Active", gbFromKb(memory->active_kb)},
            {"Inactive", gbFromKb(memory->inactive_kb)}
        };
        std::string swap_value;
        if (memory->swap_total_kb > 0)
        {
            const auto used = memory->swap_total_kb - memory->swap_free_kb;
            swap_value = gbFromKb(used) + " / " + gbFromKb(memory->swap_total_kb) + " (" + utils::formatPercent(memory->swap_used_percent, 0) + ")";
        }
        else
        {
            swap_value = "none";
        }
        items.push_back({"Swap", swap_value});

        const int first_row = rect.y + 3;
        const int rows = std::max(0, rect.y + rect.h - 2 - first_row + 1);
        if (rows <= 0)
        {
            return;
        }
        const bool two_columns = width >= 46;
        const int columns = two_columns ? 2 : 1;
        const int column_width = width / columns;
        const int label_width = 10;
        const int capacity = rows * columns;
        for (int index = 0; index < capacity && index < static_cast<int>(items.size()); ++index)
        {
            const int row = index / columns;
            const int column = index % columns;
            const int cell_x = x + column * column_width;
            renderer.text(cell_x, first_row + row, label_width, items[index].label, Role::Dim);
            const int value_width = std::max(1, column_width - label_width - 1);
            renderer.text(cell_x + label_width, first_row + row, value_width, items[index].value, Role::Text);
        }
    }

    void Dashboard::renderGpu(Renderer& renderer, const Rect& rect, const SystemSnapshot& snapshot, const AppConfig& config, bool focused)
    {
        std::string subtitle;
        const auto& gpu = snapshot.gpu;
        if (gpu && !gpu->devices.empty())
        {
            const auto subtitle_index = static_cast<std::size_t>(std::clamp(gpu_index_, 0, static_cast<int>(gpu->devices.size()) - 1));
            subtitle = std::to_string(subtitle_index + 1) + "/" + std::to_string(gpu->devices.size());
            if (gpu->devices.size() > 1)
            {
                subtitle += " arrows";
            }
            if (gpu->devices[subtitle_index].temperature_c.has_value())
            {
                subtitle += " " + optionalValue(gpu->devices[subtitle_index].temperature_c, 0, "C");
            }
        }
        renderer.frame(rect, "GPU", subtitle, Role::Purple, focused);
        if (gpu && !gpu->devices.empty())
        {
            const auto subtitle_index = static_cast<std::size_t>(std::clamp(gpu_index_, 0, static_cast<int>(gpu->devices.size()) - 1));
            if (gpu->devices[subtitle_index].temperature_c.has_value())
            {
                emphasizeSubtitleTemperature(renderer, rect, subtitle, *gpu->devices[subtitle_index].temperature_c);
            }
        }
        const int x = rect.x + 2;
        const int width = rect.w - 4;
        if (!config.gpu.enabled || !gpu || !gpu->enabled)
        {
            renderer.text(x, rect.y + 1, width, "GPU monitoring disabled", Role::Dim);
            renderer.text(x, rect.y + 2, width, "Enable [gpu] enabled in the configuration", Role::Dim);
            return;
        }
        if (gpu->devices.empty())
        {
            renderer.text(x, rect.y + 1, width, "No supported GPU detected", Role::Dim);
            int row = rect.y + 2;
            const int bottom = rect.y + rect.h - 2;
            for (const auto& status : gpu->provider_status)
            {
                if (row > bottom)
                {
                    break;
                }
                renderer.text(x, row++, width, status, Role::Dim);
            }
            return;
        }

        gpu_index_ = std::clamp(gpu_index_, 0, static_cast<int>(gpu->devices.size()) - 1);
        const auto& device = gpu->devices[static_cast<std::size_t>(gpu_index_)];
        const int bottom = rect.y + rect.h - 2;
        int row = rect.y + 1;
        const double utilization = device.utilization_percent.value_or(0.0);
        renderer.bar(x, row++, width, utilization, Role::Purple, device.utilization_percent.has_value() ? utils::formatPercent(utilization, 0) : "N/A", device.utilization_percent.has_value() ? Role::Text : Role::Dim);

        if (row <= bottom)
        {
            const std::string utilization_text = device.utilization_percent.has_value() ? utils::formatPercent(utilization, 0) : "N/A";
            const std::string temperature = optionalValue(device.temperature_c, 0, "C");
            std::string power = optionalValue(device.power_w, 1, "W");
            if (device.power_limit_w.has_value() && device.power_w.has_value())
            {
                char power_buffer[64];
                std::snprintf(power_buffer, sizeof(power_buffer), "%.1f/%.0fW", *device.power_w, *device.power_limit_w);
                power = power_buffer;
            }
            int cursor = x;
            const auto append = [&](std::string_view value, Role role, int attributes = 0, int gap = 0)
            {
                renderer.text(cursor, row, std::max(0, x + width - cursor), value, role, attributes);
                cursor += static_cast<int>(value.size()) + gap;
            };
            append("UTIL ", Role::Dim);
            append(utilization_text, Role::Text, 0, 3);
            append("TEMP ", Role::Dim);
            if (device.temperature_c.has_value())
            {
                append(temperature, temperatureRole(*device.temperature_c), A_BOLD, 3);
            }
            else
            {
                append(temperature, Role::Dim, 0, 3);
            }
            append("PWR ", Role::Dim);
            append(power, Role::Text);
            ++row;
        }

        if (row <= bottom)
        {
            const bool has_vram = device.memory_total_mb.has_value();
            const double used = device.memory_used_mb.value_or(0.0);
            const double total = device.memory_total_mb.value_or(0.0);
            const double percent = total > 0.0 ? used / total * 100.0 : 0.0;
            char label[96];
            if (has_vram)
            {
                std::snprintf(label, sizeof(label), "VRAM %.0f/%.0f MiB", used, total);
            }
            else
            {
                std::snprintf(label, sizeof(label), "VRAM N/A");
            }
            renderer.bar(x, row++, width, percent, Role::Purple, label, has_vram ? Role::Text : Role::Dim);
        }

        if (row <= bottom)
        {
            char buffer[192];
            const std::string core = optionalValue(device.core_clock_mhz, 0, "MHz");
            const std::string mem = optionalValue(device.memory_clock_mhz, 0, "MHz");
            std::snprintf(buffer, sizeof(buffer), "CORE %s   MEM %s", core.c_str(), mem.c_str());
            renderer.text(x, row++, width, buffer, Role::Dim);
        }
        if (row <= bottom)
        {
            std::string name = device.name;
            if (!device.pci_id.empty())
            {
                name += "  " + device.pci_id;
            }
            renderer.text(x, row++, width, name, focused ? Role::Text : Role::Dim);
        }
        if (row <= bottom)
        {
            renderer.text(x, row, width, device.vendor + " via " + device.provider, Role::Dim);
        }
    }

    void Dashboard::renderNetwork(Renderer& renderer, const Rect& rect, const SystemSnapshot& snapshot, const AppConfig& config, bool focused)
    {
        auto networks = visibleNetworks(snapshot, config);
        std::string subtitle;
        if (!networks.empty())
        {
            network_index_ = std::clamp(network_index_, 0, static_cast<int>(networks.size()) - 1);
            subtitle = std::to_string(network_index_ + 1) + "/" + std::to_string(networks.size());
            if (!hidden_networks_.empty())
            {
                subtitle += " hidden " + std::to_string(hidden_networks_.size());
            }
        }
        renderer.frame(rect, "NETWORK", subtitle, Role::Green, focused);
        const int x = rect.x + 2;
        const int width = rect.w - 4;
        if (!snapshot.network || !snapshot.network->available)
        {
            renderer.text(x, rect.y + 1, width, "Network statistics unavailable", Role::Dim);
            return;
        }
        if (networks.empty())
        {
            renderer.text(x, rect.y + 1, width, hidden_networks_.empty() ? "No network interfaces" : "All interfaces hidden (U to unhide)", Role::Dim);
            return;
        }

        network_index_ = std::clamp(network_index_, 0, static_cast<int>(networks.size()) - 1);
        const int inner_height = rect.h - 2;
        const bool two_lines = useTwoLineEntries(static_cast<int>(networks.size()), inner_height);
        const int lines_per = two_lines ? 2 : 1;
        const int per_page = std::max(1, inner_height / lines_per);
        if (network_index_ < net_scroll_)
        {
            net_scroll_ = network_index_;
        }
        else if (network_index_ >= net_scroll_ + per_page)
        {
            net_scroll_ = network_index_ - per_page + 1;
        }
        const int maximum_scroll = std::max(0, static_cast<int>(networks.size()) - per_page);
        net_scroll_ = std::clamp(net_scroll_, 0, maximum_scroll);
        const std::string down_glyph = renderer.unicode() ? "\u25cf" : "*";
        const std::string up_glyph = renderer.unicode() ? "\u25cb" : "o";
        int row = rect.y + 1;
        const int bottom = rect.y + rect.h - 2;
        for (int index = net_scroll_; index < static_cast<int>(networks.size()) && row <= bottom; ++index)
        {
            const auto& interface = *networks[static_cast<std::size_t>(index)];
            const bool selected = focused && index == network_index_;
            const Role name_role = selected ? Role::Focus : (interface.up ? Role::Text : Role::Dim);
            const Role state_role = interface.up ? Role::Green : Role::Red;
            const std::string rx = compactRate(interface.rx_rate);
            const std::string tx = compactRate(interface.tx_rate);
            renderer.text(x, row, 2, interface.up ? down_glyph : up_glyph, state_role);
            const int name_width = std::min(14, std::max(6, width / 4));
            renderer.text(x + 2, row, name_width, interface.name, name_role, selected ? A_BOLD : 0);
            int cursor = x + 2 + name_width + 1;
            if (width >= 44)
            {
                renderer.text(cursor, row, 5, interface.up ? "UP" : "DOWN", state_role);
                cursor += 6;
            }
            renderer.text(cursor, row, 1, renderer.unicode() ? "\u2193" : "R", Role::Green);
            renderer.text(cursor + 1, row, std::max(0, x + width - cursor - 1), rx, Role::Green);
            cursor += 1 + static_cast<int>(rx.size());
            if (cursor < x + width)
            {
                renderer.text(cursor + 1, row, 1, renderer.unicode() ? "\u2191" : "T", Role::Blue);
                renderer.text(cursor + 2, row, std::max(0, x + width - cursor - 2), tx, Role::Blue);
            }
            ++row;

            if (two_lines && row <= bottom)
            {
                char buffer[192];
                std::snprintf(buffer, sizeof(buffer), "%s/%s  %s/%s pps  e%llu/%llu  d%llu/%llu%s", compactBytes(interface.counters.rx_bytes).c_str(), compactBytes(interface.counters.tx_bytes).c_str(), utils::formatCount(interface.rx_pps).c_str(), utils::formatCount(interface.tx_pps).c_str(), static_cast<unsigned long long>(interface.counters.rx_errors), static_cast<unsigned long long>(interface.counters.tx_errors), static_cast<unsigned long long>(interface.counters.rx_dropped), static_cast<unsigned long long>(interface.counters.tx_dropped), !renderer.unicode() && !interface.up ? " DOWN" : "");
                renderer.text(x + 2, row, width - 2, buffer, Role::Dim, selected ? A_BOLD : 0);
                ++row;
            }
        }
    }

    void Dashboard::renderDisk(Renderer& renderer, const Rect& rect, const SystemSnapshot& snapshot, bool focused)
    {
        std::string subtitle;
        if (snapshot.disk)
        {
            subtitle = std::to_string(snapshot.disk->devices.size()) + " dev";
        }
        renderer.frame(rect, "DISK I/O", subtitle, Role::Green, focused);

        const int x = rect.x + 2;
        const int width = rect.w - 4;
        if (!snapshot.disk || !snapshot.disk->available)
        {
            renderer.text(x, rect.y + 1, width, "Disk statistics unavailable", Role::Dim);
            return;
        }
        if (snapshot.disk->devices.empty())
        {
            renderer.text(x, rect.y + 1, width, "No physical disks detected", Role::Dim);
            return;
        }

        disk_index_ = std::clamp(disk_index_, 0, static_cast<int>(snapshot.disk->devices.size()) - 1);
        const int inner_height = rect.h - 2;
        const bool two_lines = useTwoLineEntries(static_cast<int>(snapshot.disk->devices.size()), inner_height);
        const int lines_per = two_lines ? 2 : 1;
        const int per_page = std::max(1, inner_height / lines_per);
        if (disk_index_ < disk_scroll_)
        {
            disk_scroll_ = disk_index_;
        }
        else if (disk_index_ >= disk_scroll_ + per_page)
        {
            disk_scroll_ = disk_index_ - per_page + 1;
        }
        const int maximum_scroll = std::max(0, static_cast<int>(snapshot.disk->devices.size()) - per_page);
        disk_scroll_ = std::clamp(disk_scroll_, 0, maximum_scroll);
        const std::string glyph = renderer.unicode() ? "\u25cf" : "*";
        int row = rect.y + 1;
        const int bottom = rect.y + rect.h - 2;
        for (int index = disk_scroll_; index < static_cast<int>(snapshot.disk->devices.size()) && row <= bottom; ++index)
        {
            const auto& device = snapshot.disk->devices[static_cast<std::size_t>(index)];
            const bool selected = focused && index == disk_index_;
            const std::string space = diskSpaceLabel(device);
            const Role space_role = diskSpaceRole(device);
            const int space_width = std::max(4, static_cast<int>(space.size()));
            const int space_x = x + width - space_width;
            const int rate_right = space_x - 1;
            renderer.text(x, row, 2, glyph, selected ? Role::Focus : Role::Green);
            const int name_width = std::min(16, std::max(7, width / 4));
            renderer.text(x + 2, row, name_width, device.name, selected ? Role::Focus : Role::Text, selected ? A_BOLD : 0);
            int cursor = x + 2 + name_width + 1;
            renderer.text(cursor, row, 1, renderer.unicode() ? "\u2193" : "R", Role::Green);
            const std::string read = compactRate(device.read_rate);
            const int read_space = std::max(0, rate_right - (cursor + 1));
            renderer.text(cursor + 1, row, read_space, read, Role::Green);
            cursor += 1 + std::min(static_cast<int>(read.size()), read_space);
            if (cursor < rate_right - 1)
            {
                renderer.text(cursor + 1, row, 1, renderer.unicode() ? "\u2191" : "W", Role::Blue);
                const std::string write = compactRate(device.write_rate);
                renderer.text(cursor + 2, row, std::max(0, rate_right - (cursor + 2)), write, Role::Blue);
            }
            renderer.textRight(space_x, row, space_width, space, space_role, selected ? A_BOLD : 0);
            ++row;
            if (two_lines && row <= bottom)
            {
                char buffer[192];
                std::snprintf(buffer, sizeof(buffer), "%s/%s IOPS  busy %s  %s/%s", utils::formatCount(device.read_iops).c_str(), utils::formatCount(device.write_iops).c_str(), diskBusyLabel(device).c_str(), compactBytes(device.counters.bytesRead()).c_str(), compactBytes(device.counters.bytesWritten()).c_str());
                renderer.text(x + 2, row, width - 2, buffer, Role::Dim, selected ? A_BOLD : 0);
                ++row;
            }
        }
    }

    void Dashboard::cycleGpu(int delta)
    {
        gpu_index_ = std::max(0, gpu_index_ + delta);
    }

    void Dashboard::moveNetwork(int delta, const SystemSnapshot& snapshot, const AppConfig& config)
    {
        const auto networks = visibleNetworks(snapshot, config);
        if (networks.empty())
        {
            network_index_ = 0;
            return;
        }
        network_index_ = std::clamp(network_index_ + delta, 0, static_cast<int>(networks.size()) - 1);
    }

    void Dashboard::moveDisk(int delta, const SystemSnapshot& snapshot)
    {
        if (!snapshot.disk || snapshot.disk->devices.empty())
        {
            disk_index_ = 0;
            return;
        }
        disk_index_ = std::clamp(disk_index_ + delta, 0, static_cast<int>(snapshot.disk->devices.size()) - 1);
    }

    void Dashboard::hideSelectedNetwork(const SystemSnapshot& snapshot, const AppConfig& config)
    {
        const auto networks = visibleNetworks(snapshot, config);
        if (networks.empty())
        {
            return;
        }
        network_index_ = std::clamp(network_index_, 0, static_cast<int>(networks.size()) - 1);
        hidden_networks_.insert(networks[static_cast<std::size_t>(network_index_)]->name);
        network_index_ = std::max(0, network_index_ - 1);
        net_scroll_ = 0;
    }

    void Dashboard::unhideNetworks()
    {
        hidden_networks_.clear();
        network_index_ = 0;
        net_scroll_ = 0;
    }

    int Dashboard::hiddenNetworkCount() const noexcept
    {
        return static_cast<int>(hidden_networks_.size());
    }
}
