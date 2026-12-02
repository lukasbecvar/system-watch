#pragma once

#include <atomic>
#include <mutex>
#include <thread>
#include <condition_variable>
#include "system_watch/app/config.hpp"
#include "system_watch/app/state.hpp"

namespace system_watch
{
    class Sampler
        {
        public:
            Sampler(AppConfig config, SystemState& state);
            ~Sampler();
            Sampler(const Sampler&) = delete;
            Sampler& operator=(const Sampler&) = delete;
            void start();
            void stop();
            void updateConfig(const AppConfig& config);

        private:
            void run();
            mutable std::mutex mutex_;
            std::condition_variable wake_;
            AppConfig config_;
            SystemState& state_;
            std::thread worker_;
            std::atomic<bool> stop_{false};
            bool config_changed_{false};
    };
}
