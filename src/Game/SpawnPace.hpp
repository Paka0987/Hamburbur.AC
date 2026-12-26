#pragma once

#include "Core.hpp"

#include <cstddef>
#include <deque>

namespace Hamburbur::SpawnPace {
    inline constexpr std::size_t kMostPerSecond = 20;
    inline std::deque<double> recent;

    inline bool Ready() {
        const double now = Runtime::Now();
        while (!recent.empty() && now - recent.front() >= 1.0) recent.pop_front();
        return recent.size() < kMostPerSecond;
    }

    inline bool Quiet() {
        Ready();
        return recent.size() <= 5;
    }

    inline void Count() { recent.push_back(Runtime::Now()); }
}
