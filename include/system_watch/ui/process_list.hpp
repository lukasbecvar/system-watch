#pragma once

#include "system_watch/app/config.hpp"
#include "system_watch/models/process.hpp"
#include "system_watch/ui/renderer.hpp"
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace system_watch::ui
{
    class ProcessList
    {
        public:
            ProcessList();
            void setSnapshot(std::shared_ptr<const models::ProcessSnapshot> snapshot);
            void setSort(models::ProcessSort sort, bool descending);
            void setSortField(models::ProcessSort sort);
            void toggleSortDirection();
            void setTree(bool tree);
            void setSearch(std::string search);
            void setUserFilter(std::string user);
            void clearFilters();
            void moveSelection(int delta);
            void pageSelection(int direction);
            void selectFirst();
            void selectLast();
            void scrollView(int delta);
            [[nodiscard]] bool selectVisibleRow(int row);
            [[nodiscard]] const models::ProcessInfo* selected() const;
            [[nodiscard]] std::int32_t selectedPid() const;
            [[nodiscard]] std::size_t visibleCount() const noexcept { return view_.size(); }
            [[nodiscard]] std::size_t totalCount() const noexcept;
            [[nodiscard]] models::ProcessSort sortField() const noexcept { return sort_; }
            [[nodiscard]] bool descending() const noexcept { return descending_; }
            [[nodiscard]] bool tree() const noexcept { return tree_; }
            [[nodiscard]] const std::string& search() const noexcept { return search_; }
            [[nodiscard]] const std::string& userFilter() const noexcept { return user_filter_; }
            [[nodiscard]] std::int32_t selectedIndex() const noexcept { return selection_; }
            void render(Renderer& renderer, const Rect& rect, bool focused);

        private:
            struct Entry
            {
                std::size_t index{0};
                int depth{0};
                bool last{false};
            };
            void rebuild();
            void ensureVisible(int rows);
            [[nodiscard]] bool matches(const models::ProcessInfo& process) const;
            [[nodiscard]] bool less(const models::ProcessInfo& a, const models::ProcessInfo& b) const;
            void renderRow(Renderer& renderer, int x, int y, int width, const models::ProcessInfo& process, const Entry& entry, bool selected);
            [[nodiscard]] std::string treePrefix(const Entry& entry) const;
            std::shared_ptr<const models::ProcessSnapshot> snapshot_;
            std::vector<Entry> view_;
            models::ProcessSort sort_{models::ProcessSort::Pid};
            bool descending_{false};
            bool tree_{false};
            std::string search_;
            std::string user_filter_;
            int selection_{0};
            int scroll_{0};
            int last_rows_{1};
            bool unicode_{true};
    };
}
