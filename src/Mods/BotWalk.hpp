#pragma once

#include "Game.hpp"

#include <cstdint>

namespace Hamburbur::BotWalk {
    struct Reach {
        Game::Vector3 position;
        Game::Quaternion rotation;
        float weight = 0.0f;
    };

    bool Active();
    bool Arm(int side, Reach& reach);
    void Stiffen(std::uint8_t* data);
    void Register();
}
