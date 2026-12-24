#pragma once

#include "Game.hpp"

#include <string>
#include <vector>

namespace Hamburbur::Loot {
    void Register();
    void Tick();
    bool Supported();
    bool Attached(::Component* item);
    bool Busy();
    void Bring(::Component* item, Game::Vector3 spot);
    int SendTo(Game::Vector3 spot);
    std::string Readable(std::string id);
    std::string Name(::Component* item);
    std::vector<::Component*> Loose(Game::Vector3 centre, float range);
}
