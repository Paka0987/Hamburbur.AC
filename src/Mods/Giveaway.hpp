#pragma once

#include "Game.hpp"

namespace Hamburbur::Giveaway {
    ::Component* Spawn(Game::Vector3 position, bool gift = false);
    void Tick();
    void Register();
}
