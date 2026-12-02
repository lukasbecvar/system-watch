#pragma once

#include <memory>
#include <string>
#include <vector>
#include <unordered_set>
#include "system_watch/app/config.hpp"
#include "system_watch/app/state.hpp"
#include "system_watch/ui/layout.hpp"
#include "system_watch/ui/renderer.hpp"

namespace system_watch::ui
{
    class Dashboard
    {
        public:
            void render(Renderer& renderer, const Layout& layout, const SystemSnapshot& snapshot, const AppConfig& config, Panel focus);
            void scrollCores(int delta);
            void cycleGpu(int delta);
            void selectGpu(int index) noexcept { gpu_index_ = index < 0 ? 0 : index; }
            void moveNetwork(int delta, const SystemSnapshot& snapshot, const AppConfig& config);
            void moveDisk(int delta, const SystemSnapshot& snapshot);
            void hideSelectedNetwork(const SystemSnapshot& snapshot, const AppConfig& config);
            void unhideNetworks();
            [[nodiscard]] int visibleNetworkCount(const SystemSnapshot& snapshot, const AppConfig& config) const;
            [[nodiscard]] int hiddenNetworkCount() const noexcept;
            [[nodiscard]] int selectedGpu() const noexcept { return gpu_index_; }
            [[nodiscard]] int selectedNetwork() const noexcept { return network_index_; }
            [[nodiscard]] int selectedDisk() const noexcept { return disk_index_; }

        private:
            void renderCpu(Renderer& renderer, const Rect& rect, const SystemSnapshot& snapshot, bool focused);
            void renderMemory(Renderer& renderer, const Rect& rect, const SystemSnapshot& snapshot, bool focused);
            void renderGpu(Renderer& renderer, const Rect& rect, const SystemSnapshot& snapshot, const AppConfig& config, bool focused);
            void renderNetwork(Renderer& renderer, const Rect& rect, const SystemSnapshot& snapshot, const AppConfig& config, bool focused);
            void renderDisk(Renderer& renderer, const Rect& rect, const SystemSnapshot& snapshot, bool focused);
            struct NetView{ const models::NetInterface* interface{nullptr}; };
            [[nodiscard]] std::vector<const models::NetInterface*> visibleNetworks(const SystemSnapshot& snapshot, const AppConfig& config) const;
            int cpu_core_offset_{0};
            int gpu_index_{0};
            int network_index_{0};
            int disk_index_{0};
            int net_scroll_{0};
            int disk_scroll_{0};
            std::unordered_set<std::string> hidden_networks_;
    };
}
