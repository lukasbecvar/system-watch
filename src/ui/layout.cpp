#include "system_watch/ui/layout.hpp"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <vector>

namespace system_watch::ui
{
    namespace
    {
        constexpr int kGap = 1;
        constexpr int kMargin = 1;
        constexpr int kMinProcessHeight = 6;

        struct Group
        {
            std::vector<Panel> panels;
            double weight{1.0};
        };

        std::vector<Rect> splitRow(int x, int y, int width, int height, const std::vector<Panel>& panels, const std::vector<double>& weights)
        {
            std::vector<Rect> result;
            if (panels.empty())
            {
                return result;
            }
            const int total_gap = kGap * (static_cast<int>(panels.size()) - 1);
            const int available = width - total_gap;
            if (available <= 0)
            {
                return result;
            }
            double total_weight = 0.0;
            for (double weight : weights)
            {
                total_weight += std::max(0.1, weight);
            }
            if (total_weight <= 0.0)
            {
                total_weight = static_cast<double>(weights.size());
            }
            int used = 0;
            for (std::size_t index = 0; index < panels.size(); ++index)
            {
                int cell_width = 0;
                if (index + 1 == panels.size())
                {
                    cell_width = available - used;
                }
                else
                {
                    const double weight = index < weights.size() ? weights[index] : 1.0;
                    cell_width = static_cast<int>(std::lround(static_cast<double>(available) * weight / total_weight));
                    cell_width = std::max(1, cell_width);
                    if (used + cell_width > available)
                    {
                        cell_width = available - used;
                    }
                }
                result.push_back(Rect{x + used, y, cell_width, height});
                used += cell_width + kGap;
            }
            return result;
        }

        void assign(Layout& layout, Panel panel, const Rect& rect)
        {
            switch (panel)
            {
                case Panel::Cpu: layout.cpu = rect; break;
                case Panel::Memory: layout.memory = rect; break;
                case Panel::Gpu: layout.gpu = rect; break;
                case Panel::Network: layout.network = rect; break;
                case Panel::Disk: layout.disk = rect; break;
                case Panel::Processes:
                case Panel::None: break;
            }
        }

        std::vector<Panel> panelsOf(const AppConfig& config)
        {
            std::vector<Panel> result;
            if (config.general.show_cpu)
            {
                result.push_back(Panel::Cpu);
            }
            if (config.general.show_memory)
            {
                result.push_back(Panel::Memory);
            }
            if (config.general.show_gpu)
            {
                result.push_back(Panel::Gpu);
            }
            if (config.general.show_network)
            {
                result.push_back(Panel::Network);
            }
            if (config.general.show_disk)
            {
                result.push_back(Panel::Disk);
            }
            return result;
        }

        bool onlyCompactPanels(const std::vector<Panel>& panels)
        {
            return !panels.empty() && std::all_of(panels.begin(), panels.end(), [](Panel panel)
            {
                return panel == Panel::Network || panel == Panel::Disk;
            });
        }

        std::optional<int> compactHeightFor(const std::vector<Panel>& panels, std::optional<std::size_t> network_count, std::optional<std::size_t> disk_count)
        {
            std::size_t content_rows = 0;
            for (Panel panel : panels)
            {
                if (panel == Panel::Network)
                {
                    if (!network_count.has_value())
                    {
                        return std::nullopt;
                    }
                    content_rows = std::max(content_rows, *network_count);
                }
                else if (panel == Panel::Disk)
                {
                    if (!disk_count.has_value())
                    {
                        return std::nullopt;
                    }
                    content_rows = std::max(content_rows, *disk_count);
                }
            }
            const int visible_rows = static_cast<int>(std::max<std::size_t>(1, content_rows));
            return 2 + visible_rows;
        }

        std::vector<Group> rowsFor(int width, int dash_height, const AppConfig& config)
        {
            std::vector<Group> rows;
            const auto add = [&rows](std::vector<Panel> panels)
            {
                if (!panels.empty())
                {
                    rows.push_back(Group{std::move(panels), 1.0});
                }
            };
            std::vector<Panel> top;
            if (config.general.show_cpu)
            {
                top.push_back(Panel::Cpu);
            }
            if (config.general.show_memory)
            {
                top.push_back(Panel::Memory);
            }
            if (config.general.show_gpu)
            {
                top.push_back(Panel::Gpu);
            }
            std::vector<Panel> bottom;
            if (config.general.show_network)
            {
                bottom.push_back(Panel::Network);
            }
            if (config.general.show_disk)
            {
                bottom.push_back(Panel::Disk);
            }

            if (width >= 78)
            {
                add(top);
                add(bottom);
                return rows;
            }

            if (dash_height >= 14)
            {
                std::vector<Panel> row1;
                if (config.general.show_cpu)
                {
                    row1.push_back(Panel::Cpu);
                }
                if (config.general.show_memory)
                {
                    row1.push_back(Panel::Memory);
                }
                add(row1);
                std::vector<Panel> row2;
                if (config.general.show_gpu)
                {
                    row2.push_back(Panel::Gpu);
                }
                if (config.general.show_network)
                {
                    row2.push_back(Panel::Network);
                }
                add(row2);
                std::vector<Panel> row3;
                if (config.general.show_disk)
                {
                    row3.push_back(Panel::Disk);
                }
                add(row3);
            }
            else
            {
                add(top);
                add(bottom);
            }
            return rows;
        }
    }

    Layout Layout::compute(int width, int height, const AppConfig& config, std::optional<std::size_t> network_count, std::optional<std::size_t> disk_count)
    {
        Layout layout;
        if (width < 60 || height < 20)
        {
            layout.too_small = true;
            layout.header = Rect{0, 0, width, config.general.show_header ? 2 : 0};
            layout.footer = Rect{0, height - 1, width, 1};
            return layout;
        }

        const int header_height = config.general.show_header ? 2 : 0;
        const int footer_height = 1;
        const int content_width = std::max(0, width - 2 * kMargin);
        const int content_x = kMargin;
        layout.header = Rect{0, 0, width, header_height};
        layout.footer = Rect{0, height - 1, width, footer_height};

        const auto panels = panelsOf(config);
        int dashboard_height = 0;
        if (!panels.empty())
        {
            int available = height - header_height - footer_height - kGap - kMinProcessHeight;
            available = std::max(0, available);
            const double dashboard_fraction = config.ui.compact_mode ? 0.32 : 0.46;
            const int minimum_dashboard = config.ui.compact_mode ? 7 : 8;
            dashboard_height = std::clamp(static_cast<int>(std::lround(static_cast<double>(height) * dashboard_fraction)), minimum_dashboard, 24);
            dashboard_height = std::min(dashboard_height, available);
            if (dashboard_height < 4)
            {
                dashboard_height = available > 0 ? available : 0;
            }
        }

        if (dashboard_height > 0)
        {
            const int dashboard_y = header_height;
            auto rows = rowsFor(width, dashboard_height, config);
            if (rows.empty())
            {
                dashboard_height = 0;
            }
            else
            {
                const int gaps = kGap * (static_cast<int>(rows.size()) - 1);
                int usable = dashboard_height - gaps;
                if (usable < static_cast<int>(rows.size()) * 3)
                {
                    layout.too_small = width < 60 || height < 22;
                }
                usable = std::max(usable, static_cast<int>(rows.size()) * 3);
                std::vector<int> heights(rows.size(), usable / static_cast<int>(rows.size()));
                int remainder = usable - heights[0] * static_cast<int>(rows.size());
                for (std::size_t index = 0; index < heights.size(); ++index)
                {
                    if (remainder > 0)
                    {
                        ++heights[index];
                        --remainder;
                    }
                }
                if (rows.size() == 2 && heights[0] > 6)
                {
                    const int shift = std::min(2, heights[0] - 6);
                    heights[0] -= shift;
                    heights[1] += shift;
                }

                for (std::size_t index = 0; index < rows.size(); ++index)
                {
                    if (!onlyCompactPanels(rows[index].panels))
                    {
                        continue;
                    }
                    const auto compact = compactHeightFor(rows[index].panels, network_count, disk_count);
                    if (compact.has_value())
                    {
                        heights[index] = std::min(heights[index], *compact);
                    }
                }

                int y = dashboard_y;
                int used_height = 0;
                for (std::size_t row_index = 0; row_index < rows.size(); ++row_index)
                {
                    std::vector<double> weights;
                    for (Panel panel : rows[row_index].panels)
                    {
                        switch (panel)
                        {
                            case Panel::Cpu: weights.push_back(40.0); break;
                            case Panel::Memory: weights.push_back(30.0); break;
                            case Panel::Gpu: weights.push_back(30.0); break;
                            case Panel::Network: weights.push_back(50.0); break;
                            case Panel::Disk: weights.push_back(50.0); break;
                            default: weights.push_back(1.0); break;
                        }
                    }
                    const auto rects = splitRow(content_x, y, content_width, heights[row_index], rows[row_index].panels, weights);
                    for (std::size_t index = 0; index < rects.size(); ++index)
                    {
                        assign(layout, rows[row_index].panels[index], rects[index]);
                    }
                    y += heights[row_index] + kGap;
                    used_height += heights[row_index] + kGap;
                }
                if (used_height > 0)
                {
                    dashboard_height = used_height - kGap;
                }
            }
        }

        const int process_y = header_height + (dashboard_height > 0 ? dashboard_height + kGap : 0);
        const int process_height = height - footer_height - process_y;
        if (process_height < 4)
        {
            layout.too_small = true;
        }
        layout.processes = Rect{content_x, process_y, content_width, std::max(0, process_height)};
        return layout;
    }
}
