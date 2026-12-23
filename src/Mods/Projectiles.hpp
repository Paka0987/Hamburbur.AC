#pragma once

#include "Game.hpp"

namespace Hamburbur::Projectiles {
    ::Component* Launch(int kind, Game::Vector3 position, Game::Vector3 direction, float speed);
    void Register();
}
