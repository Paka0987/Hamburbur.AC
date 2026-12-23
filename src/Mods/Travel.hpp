#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace Hamburbur::Travel {
    struct Waypoint {
        std::string name;
        std::array<float, 3> position{};
        float distance = 0.0f;
    };

    void Register();
    void Tick();
    std::vector<Waypoint> Waypoints();
    std::optional<std::array<float, 3>> HomeSpot();
    void GoTo(const Waypoint& waypoint);
    void SaveHere();
    void SaveHome();
    void RemoveNearest();
    void RemoveAll();
}
