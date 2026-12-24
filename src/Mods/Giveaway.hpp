#pragma once

#include "Game.hpp"
#include "ItemMods.hpp"

#include <string>
#include <vector>

namespace Hamburbur::Giveaway {
    enum class Kind { Giveaway, Money };

    ::Component* Spawn(Game::Vector3 position, bool gift = false, Kind kind = Kind::Giveaway);
    ::Component* SpawnFilled(Game::Vector3 position, std::vector<ItemMods::Style> contents, int hue = -1, int worth = 0);
    bool CanPack(const std::string& id);
    Game::Vector3 Spot();
    void Tick();
    void Register();
}
