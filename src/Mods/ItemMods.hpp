#pragma once

#include "Game.hpp"

#include <functional>
#include <optional>
#include <string>

namespace Hamburbur::ItemMods {
    struct Style {
        std::string id;
        int hue = 0;
        int strength = 0;
        float size = 0.0f;
    };

    std::optional<Style> Describe(::Component* held);
    float SpawnDelay();
    Game::Vector3 Pile(int index);
    void SpawnInTurn(int count, const std::function<bool(int)>& spawn, float perSecond = 40.0f, int atOnce = 10);
    void StopSpawning();
    void SpawnMany(float spacing, const std::function<::Component*(Game::Vector3)>& spawn, bool projectiles = false);
    void Hold(::Component* object, bool many = false);
    void Despawn(::Component* object);
    void HoldShot(::Component* object);
    void Push(::Component* object, Game::Vector3 velocity);
    void Register();
    void Tick();
    bool CanSpawn();
    bool CanEdit();
    ::Component* SpawnStyled(const std::string& id, Game::Vector3 position, Game::Quaternion rotation, int hue, int strength, float size);
    ::Component* Spawn(const std::string& id, Game::Vector3 position, Game::Quaternion rotation);
}
