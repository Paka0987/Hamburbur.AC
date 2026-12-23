#pragma once

#include "Game.hpp"

#include <string>
#include <vector>

namespace Hamburbur::Prefabs {
    bool CanSpawn();
    bool CanDelete();
    ::Component* Spawn(const std::string& name, Game::Vector3 position, Game::Quaternion rotation);
    void Track(Game::Il2CppObject* object);
    std::vector<::Component*> Tracked();
    bool Exists(::Component* object);
    bool Mine(::Component* object);
    void Reclaim(::Component* object);
    void Remove(::Component* object);
    void Register();
}
