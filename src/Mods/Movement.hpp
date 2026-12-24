#pragma once

#include "Game.hpp"

namespace Hamburbur::Movement {
    bool LedgeAhead(Game::Vector3 way, float low, float high, float reach);
    void Register();
}
