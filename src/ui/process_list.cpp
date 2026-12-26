#include "system_watch/ui/process_list.hpp"
#include "system_watch/utils/format.hpp"
#include "system_watch/utils/parse.hpp"
#include <ncurses.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace system_watch::ui
{
    namespace
    {
        std::string sortLabel(models::ProcessSort sort)
        {
            switch (sort)
            {
                case models::ProcessSort::Pid: return "PID";
                case models::ProcessSort::User: return "USER";
                case models::ProcessSort::Priority: return "PRI";
                case models::ProcessSort::Nice: return "NI";
                case models::ProcessSort::Cpu: return "CPU";
                case models::ProcessSort::Memory: return "MEM";
                case models::ProcessSort::Res: return "RES";
                case models::ProcessSort::Virtual: return "VIRT";
                case models::ProcessSort::State: return "STATE";
                case models::ProcessSort::CpuTime: return "TIME";
                case models::ProcessSort::Command: return "COMMAND";
            }
            return "CPU";
        }

        Role stateRole(char state)
        {
            switch (state)
            {
                case 'R': return Role::Green;
                case 'D': return Role::Yellow;
                case 'Z': return Role::Red;
                case 'T':
                case 't': return Role::Yellow;
                default: return Role::Dim;
            }
        }

        Role loadRole(double percent)
        {
            if (percent >= 90.0)
            {
                return Role::Red;
            }
            if (percent >= 50.0)
            {
                return Role::Yellow;
            }
            return Role::Blue;
        }

        std::string compactMemory(std::uint64_t kb)
        {
            std::string text = utils::formatBytes(kb * 1024ULL);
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
            replace_all(" B", "B");
            return text;
        }

        struct Column
        {
            std::string header;
            int width{0};
            bool enabled{false};
        };
    }

    ProcessList::ProcessList() = default;

    void ProcessList::setSnapshot(std::shared_ptr<const models::ProcessSnapshot> snapshot)
    {
        snapshot_ = std::move(snapshot);
        rebuild();
    }

    void ProcessList::setSort(models::ProcessSort sort, bool descending)
    {
        sort_ = sort;
        descending_ = descending;
        rebuild();
    }

    void ProcessList::setSortField(models::ProcessSort sort)
    {
        sort_ = sort;
        switch (sort)
        {
            case models::ProcessSort::Cpu:
            case models::ProcessSort::Memory:
            case models::ProcessSort::Res:
            case models::ProcessSort::Virtual:
            case models::ProcessSort::CpuTime:
                descending_ = true;
                break;
            default:
                descending_ = false;
                break;
        }
        rebuild();
    }

    void ProcessList::toggleSortDirection()
    {
        descending_ = !descending_;
        rebuild();
    }

    void ProcessList::setTree(bool tree)
    {
        if (tree_ == tree)
        {
            return;
        }
        tree_ = tree;
        rebuild();
    }

    void ProcessList::setSearch(std::string search)
    {
        search_ = std::move(search);
        rebuild();
    }

    void ProcessList::setUserFilter(std::string user)
    {
        user_filter_ = std::move(user);
        rebuild();
    }

    void ProcessList::clearFilters()
    {
        search_.clear();
        user_filter_.clear();
        rebuild();
    }

    bool ProcessList::matches(const models::ProcessInfo& process) const
    {
        if (!user_filter_.empty() && !utils::containsCaseInsensitive(process.user, user_filter_))
        {
            return false;
        }
        if (!search_.empty())
        {
            if (utils::containsCaseInsensitive(process.command, search_) || utils::containsCaseInsensitive(process.user, search_) || utils::containsCaseInsensitive(process.app, search_))
            {
                return true;
            }
            const std::string pid = std::to_string(process.pid);
            if (utils::containsCaseInsensitive(pid, search_))
            {
                return true;
            }
            const std::string ppid = std::to_string(process.ppid);
            return utils::containsCaseInsensitive(ppid, search_);
        }
        return true;
    }

    bool ProcessList::less(const models::ProcessInfo& a, const models::ProcessInfo& b) const
    {
        int comparison = 0;
        switch (sort_)
        {
            case models::ProcessSort::Pid:
                comparison = (a.pid > b.pid) - (a.pid < b.pid);
                break;
            case models::ProcessSort::User:
                comparison = a.user.compare(b.user);
                break;
            case models::ProcessSort::Priority:
                comparison = (a.priority > b.priority) - (a.priority < b.priority);
                break;
            case models::ProcessSort::Nice:
                comparison = (a.nice > b.nice) - (a.nice < b.nice);
                break;
            case models::ProcessSort::Cpu:
                comparison = (a.cpu_percent > b.cpu_percent) - (a.cpu_percent < b.cpu_percent);
                break;
            case models::ProcessSort::Memory:
                comparison = (a.memory_percent > b.memory_percent) - (a.memory_percent < b.memory_percent);
                break;
            case models::ProcessSort::Res:
                comparison = (a.rss_kb > b.rss_kb) - (a.rss_kb < b.rss_kb);
                break;
            case models::ProcessSort::Virtual:
                comparison = (a.virtual_kb > b.virtual_kb) - (a.virtual_kb < b.virtual_kb);
                break;
            case models::ProcessSort::State:
                comparison = (a.state > b.state) - (a.state < b.state);
                break;
            case models::ProcessSort::CpuTime:
                comparison = (a.cpu_ticks > b.cpu_ticks) - (a.cpu_ticks < b.cpu_ticks);
                break;
            case models::ProcessSort::Command:
                comparison = a.command.compare(b.command);
                break;
        }
        if (comparison == 0)
        {
            return a.pid < b.pid;
        }
        return descending_ ? comparison > 0 : comparison < 0;
    }

    void ProcessList::rebuild()
    {
        const std::int32_t selected_pid = selectedPid();
        view_.clear();

        if (!snapshot_)
        {
            selection_ = 0;
            scroll_ = 0;
            return;
        }

        const auto& processes = snapshot_->processes;
        std::vector<std::size_t> visible;
        visible.reserve(processes.size());
        for (std::size_t index = 0; index < processes.size(); ++index)
        {
            if (matches(processes[index]))
            {
                visible.push_back(index);
            }
        }

        if (!tree_)
        {
            std::sort(visible.begin(), visible.end(), [this, &processes](std::size_t left, std::size_t right)
            {
                return less(processes[left], processes[right]);
            });
            view_.reserve(visible.size());
            for (std::size_t index : visible)
            {
                view_.push_back(Entry{index, 0, true});
            }
        }
        else
        {
            std::unordered_map<std::int32_t, std::size_t> by_pid;
            by_pid.reserve(processes.size());
            for (std::size_t index = 0; index < processes.size(); ++index)
            {
                by_pid.emplace(processes[index].pid, index);
            }
            std::vector<std::vector<std::size_t>> children(processes.size());
            std::vector<std::size_t> roots;
            std::vector<bool> allowed(processes.size(), false);
            for (std::size_t index : visible)
            {
                allowed[index] = true;
            }
            for (std::size_t index : visible)
            {
                const auto& process = processes[index];
                const auto parent = by_pid.find(process.ppid);
                if (process.ppid != 0 && process.ppid != process.pid && parent != by_pid.end() && allowed[parent->second])
                {
                    children[parent->second].push_back(index);
                }
                else
                {
                    roots.push_back(index);
                }
            }
            const auto compare = [this, &processes](std::size_t left, std::size_t right)
            {
                return less(processes[left], processes[right]);
            };
            std::sort(roots.begin(), roots.end(), compare);
            for (auto& list : children)
            {
                std::sort(list.begin(), list.end(), compare);
            }

            std::vector<bool> visited(processes.size(), false);
            std::function<void(std::size_t, int, bool)> visit = [&](std::size_t index, int depth, bool last)
            {
                if (visited[index])
                {
                    return;
                }
                visited[index] = true;
                view_.push_back(Entry{index, depth, last});
                const auto& list = children[index];
                for (std::size_t child = 0; child < list.size(); ++child)
                {
                    visit(list[child], depth + 1, child + 1 == list.size());
                }
            };
            for (std::size_t root = 0; root < roots.size(); ++root)
            {
                visit(roots[root], 0, root + 1 == roots.size());
            }
            for (std::size_t index : visible)
            {
                if (!visited[index])
                {
                    view_.push_back(Entry{index, 0, true});
                }
            }
        }

        int new_selection = -1;
        if (selected_pid > 0)
        {
            for (std::size_t index = 0; index < view_.size(); ++index)
            {
                if (processes[view_[index].index].pid == selected_pid)
                {
                    new_selection = static_cast<int>(index);
                    break;
                }
            }
        }
        if (new_selection >= 0)
        {
            selection_ = new_selection;
        }
        if (view_.empty())
        {
            selection_ = 0;
            scroll_ = 0;
        }
        else
        {
            selection_ = std::clamp(selection_, 0, static_cast<int>(view_.size()) - 1);
            ensureVisible(last_rows_);
        }
    }

    std::size_t ProcessList::totalCount() const noexcept
    {
        return snapshot_ ? snapshot_->processes.size() : 0;
    }

    const models::ProcessInfo* ProcessList::selected() const
    {
        if (!snapshot_ || view_.empty())
        {
            return nullptr;
        }
        const int index = std::clamp(selection_, 0, static_cast<int>(view_.size()) - 1);
        const auto& entry = view_[static_cast<std::size_t>(index)];
        if (entry.index >= snapshot_->processes.size())
        {
            return nullptr;
        }
        return &snapshot_->processes[entry.index];
    }

    std::int32_t ProcessList::selectedPid() const
    {
        if (const auto* process = selected(); process != nullptr)
        {
            return process->pid;
        }
        return -1;
    }

    void ProcessList::moveSelection(int delta)
    {
        if (view_.empty())
        {
            return;
        }
        selection_ = std::clamp(selection_ + delta, 0, static_cast<int>(view_.size()) - 1);
        ensureVisible(last_rows_);
    }

    void ProcessList::pageSelection(int direction)
    {
        if (view_.empty())
        {
            return;
        }
        const int amount = std::max(1, last_rows_ - 1);
        moveSelection(direction * amount);
    }

    void ProcessList::selectFirst()
    {
        selection_ = 0;
        ensureVisible(last_rows_);
    }

    void ProcessList::selectLast()
    {
        if (!view_.empty())
        {
            selection_ = static_cast<int>(view_.size()) - 1;
            ensureVisible(last_rows_);
        }
    }

    void ProcessList::scrollView(int delta)
    {
        if (view_.empty())
        {
            return;
        }
        const int count = static_cast<int>(view_.size());
        scroll_ = std::clamp(scroll_ + delta, 0, std::max(0, count - last_rows_));
        // Keep the selection on screen so the next render does not scroll back.
        selection_ = std::clamp(selection_, scroll_, std::min(count, scroll_ + last_rows_) - 1);
    }

    bool ProcessList::selectVisibleRow(int row)
    {
        const int index = scroll_ + row;
        if (row < 0 || row >= last_rows_ || index >= static_cast<int>(view_.size()))
        {
            return false;
        }
        selection_ = index;
        return true;
    }

    void ProcessList::ensureVisible(int rows)
    {
        last_rows_ = std::max(1, rows);
        if (view_.empty())
        {
            scroll_ = 0;
            selection_ = 0;
            return;
        }
        const int count = static_cast<int>(view_.size());
        scroll_ = std::clamp(scroll_, 0, std::max(0, count - last_rows_));
        if (selection_ < scroll_)
        {
            scroll_ = selection_;
        }
        else if (selection_ >= scroll_ + last_rows_)
        {
            scroll_ = selection_ - last_rows_ + 1;
        }
        scroll_ = std::clamp(scroll_, 0, std::max(0, count - last_rows_));
    }

    std::string ProcessList::treePrefix(const Entry& entry) const
    {
        if (entry.depth <= 0)
        {
            return {};
        }
        std::string prefix(static_cast<std::size_t>((entry.depth - 1) * 2), ' ');
        if (unicode_)
        {
            prefix += entry.last ? "\u2514\u2500 " : "\u251c\u2500 ";
        }
        else
        {
            prefix += entry.last ? "`- " : "|- ";
        }
        return prefix;
    }

    void ProcessList::renderRow(Renderer& renderer, int x, int y, int width, const models::ProcessInfo& process, const Entry& entry, bool selected)
    {
        const Role base = selected ? Role::Selected : Role::Text;
        const Role dim = selected ? Role::Selected : Role::Dim;
        std::vector<Column> columns;
        columns.push_back({"PID", 7, true});
        columns.push_back({"APP", 14, true});
        columns.push_back({"USER", 9, width >= 64});
        columns.push_back({"PRI", 4, width >= 100});
        columns.push_back({"NI", 3, width >= 100});
        columns.push_back({"VIRT", 8, width >= 88});
        columns.push_back({"RES", 8, width >= 88});
        columns.push_back({"CPU%", 6, true});
        columns.push_back({"MEM%", 6, width >= 72});
        columns.push_back({"TIME+", 9, width >= 104});
        columns.push_back({"S", 1, width >= 96});
        int used = 0;
        int shown = 0;
        for (const auto& column : columns)
        {
            if (!column.enabled)
            {
                continue;
            }
            used += column.width + (shown > 0 ? 1 : 0);
            ++shown;
        }
        int command_width = width - used - 1;
        if (command_width < 6)
        {
            for (int index = static_cast<int>(columns.size()) - 1; index >= 0 && command_width < 6; --index)
            {
                if (columns[static_cast<std::size_t>(index)].enabled && columns[static_cast<std::size_t>(index)].header != "PID" && columns[static_cast<std::size_t>(index)].header != "CPU%" && columns[static_cast<std::size_t>(index)].header != "USER"
                    && columns[static_cast<std::size_t>(index)].header != "APP")
                {
                    columns[static_cast<std::size_t>(index)].enabled = false;
                    used = 0;
                    shown = 0;
                    for (const auto& column : columns)
                    {
                        if (!column.enabled)
                        {
                            continue;
                        }
                        used += column.width + (shown > 0 ? 1 : 0);
                        ++shown;
                    }
                    command_width = width - used - 1;
                }
            }
        }
        command_width = std::max(1, command_width);

        if (selected)
        {
            renderer.fillRect(Rect{x, y, width, 1}, Role::Selected);
        }

        const std::string cpu = process.cpu_percent >= 999.95 ? " 999+" : utils::padLeft(utils::formatPercent(process.cpu_percent, 1), 6);
        const std::string mem = utils::padLeft(utils::formatPercent(process.memory_percent, 1), 6);
        const std::string time = utils::padLeft(utils::formatCpuTime(process.cpu_ticks, snapshot_ ? snapshot_->clock_ticks : 100), 9);

        int cursor = x;
        const auto put = [&](const std::string& value, int column_width, Role role)
        {
            renderer.text(cursor, y, column_width, value, role, selected ? A_BOLD : 0);
            cursor += column_width + 1;
        };

        for (const auto& column : columns)
        {
            if (!column.enabled)
            {
                continue;
            }
            if (column.header == "PID")
            {
                put(std::to_string(process.pid), column.width, dim);
            }
            else if (column.header == "APP")
            {
                put(process.app, column.width, base);
            }
            else if (column.header == "USER")
            {
                put(process.user, column.width, base);
            }
            else if (column.header == "PRI")
            {
                put(std::to_string(process.priority), column.width, dim);
            }
            else if (column.header == "NI")
            {
                put(std::to_string(process.nice), column.width, dim);
            }
            else if (column.header == "VIRT")
            {
                put(utils::padLeft(compactMemory(process.virtual_kb), column.width), column.width, base);
            }
            else if (column.header == "RES")
            {
                put(utils::padLeft(compactMemory(process.rss_kb), column.width), column.width, base);
            }
            else if (column.header == "CPU%")
            {
                const Role role = selected ? Role::Selected : loadRole(process.cpu_percent);
                put(cpu, column.width, role);
            }
            else if (column.header == "MEM%")
            {
                const Role role = selected ? Role::Selected : (process.memory_percent >= 50.0 ? Role::Yellow : Role::Green);
                put(mem, column.width, role);
            }
            else if (column.header == "TIME+")
            {
                put(time, column.width, dim);
            }
            else if (column.header == "S")
            {
                put(std::string(1, process.state), column.width, selected ? Role::Selected : stateRole(process.state));
            }
        }

        std::string command;
        if (tree_)
        {
            command = treePrefix(entry) + process.command;
        }
        else
        {
            command = process.command;
        }
        Role command_role = base;
        if (!selected)
        {
            if (process.is_thread)
            {
                command_role = Role::Dim;
            }
            else if (process.kernel_thread)
            {
                command_role = Role::Purple;
            }
            else if (!process.accessible)
            {
                command_role = Role::Dim;
            }
        }
        renderer.text(cursor, y, command_width, command, command_role, selected ? A_BOLD : 0);
    }

    void ProcessList::render(Renderer& renderer, const Rect& rect, bool focused)
    {
        unicode_ = renderer.unicode();
        if (rect.w < 8 || rect.h < 3)
        {
            return;
        }

        const std::string arrow = descending_ ? (unicode_ ? "\u2193" : "v") : (unicode_ ? "\u2191" : "^");
        std::string subtitle = sortLabel(sort_) + arrow;
        if (!search_.empty() || !user_filter_.empty())
        {
            subtitle += " filtered";
        }
        if (tree_)
        {
            subtitle += " tree";
        }
        renderer.frame(rect, "PROCESSES", subtitle, Role::Blue, focused);

        const int x = rect.x + 1;
        const int width = rect.w - 2;
        const int header_y = rect.y + 1;
        if (rect.h < 4)
        {
            return;
        }

        renderer.fillRect(Rect{x, header_y, width, 1}, Role::Dim);
        std::vector<Column> columns;
        columns.push_back({"PID", 7, true});
        columns.push_back({"APP", 14, true});
        columns.push_back({"USER", 9, width >= 64});
        columns.push_back({"PRI", 4, width >= 100});
        columns.push_back({"NI", 3, width >= 100});
        columns.push_back({"VIRT", 8, width >= 88});
        columns.push_back({"RES", 8, width >= 88});
        columns.push_back({"CPU%", 6, true});
        columns.push_back({"MEM%", 6, width >= 72});
        columns.push_back({"TIME+", 9, width >= 104});
        columns.push_back({"S", 1, width >= 96});
        int used = 0;
        int shown = 0;
        for (const auto& column : columns)
        {
            if (!column.enabled)
            {
                continue;
            }
            used += column.width + (shown > 0 ? 1 : 0);
            ++shown;
        }
        int command_width = width - used - 1;
        if (command_width < 6)
        {
            for (int index = static_cast<int>(columns.size()) - 1; index >= 0 && command_width < 6; --index)
            {
                if (columns[static_cast<std::size_t>(index)].enabled && columns[static_cast<std::size_t>(index)].header != "PID" && columns[static_cast<std::size_t>(index)].header != "CPU%" && columns[static_cast<std::size_t>(index)].header != "USER"
                    && columns[static_cast<std::size_t>(index)].header != "APP")
                {
                    columns[static_cast<std::size_t>(index)].enabled = false;
                    used = 0;
                    shown = 0;
                    for (const auto& column : columns)
                    {
                        if (!column.enabled)
                        {
                            continue;
                        }
                        used += column.width + (shown > 0 ? 1 : 0);
                        ++shown;
                    }
                    command_width = width - used - 1;
                }
            }
        }
        command_width = std::max(1, command_width);

        int cursor = x;
        for (const auto& column : columns)
        {
            if (!column.enabled)
            {
                continue;
            }
            const auto marker = column.header == sortLabel(sort_) ? column.header + arrow : column.header;
            renderer.text(cursor, header_y, column.width, marker, Role::Dim);
            cursor += column.width + 1;
        }
        renderer.text(cursor, header_y, command_width, "COMMAND", sort_ == models::ProcessSort::Command ? Role::Focus : Role::Dim);

        const int rows = rect.h - 3;
        last_rows_ = std::max(1, rows);
        ensureVisible(last_rows_);

        if (!snapshot_)
        {
            renderer.text(x + 1, rect.y + 2, width - 2, "Collecting processes...", Role::Dim);
            return;
        }
        if (view_.empty())
        {
            renderer.text(x + 1, rect.y + 2, width - 2, totalCount() == 0 ? "No processes visible" : "No process matches the filter", Role::Dim);
            return;
        }

        const auto& processes = snapshot_->processes;
        for (int row = 0; row < rows; ++row)
        {
            const int index = scroll_ + row;
            if (index >= static_cast<int>(view_.size()))
            {
                break;
            }
            const auto& entry = view_[static_cast<std::size_t>(index)];
            if (entry.index >= processes.size())
            {
                continue;
            }
            const bool selected = index == selection_;
            renderRow(renderer, x, rect.y + 2 + row, width, processes[entry.index], entry, selected);
        }

        if (static_cast<int>(view_.size()) > rows)
        {
            const int total = static_cast<int>(view_.size());
            int thumb = std::max(1, rows * rows / std::max(1, total));
            thumb = std::min(thumb, rows);
            int thumb_y = rect.y + 2;
            if (total > rows)
            {
                const int space = std::max(0, rows - thumb);
                thumb_y += scroll_ * space / std::max(1, total - rows);
            }
            for (int offset = 0; offset < thumb; ++offset)
            {
                renderer.text(rect.x + rect.w - 1, thumb_y + offset, 1, renderer.unicode() ? "\u2502" : "|", Role::Focus);
            }
        }
    }
}
