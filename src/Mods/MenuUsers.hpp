#pragma once

#include "Game.hpp"

#include <vector>

namespace Hamburbur::MenuUsers {
    void Register();
    void Update(const std::vector<Game::NetPlayer*>& others);
    bool Has(Game::NetPlayer* other);
}
