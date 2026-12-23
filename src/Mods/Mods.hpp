#pragma once

#include <vector>

struct Component;

namespace Hamburbur::Game {
    struct NetPlayer;
}

namespace Hamburbur::Mods {
    void Register();
    void UpdatePlayers();
    void TeleportTo(float x, float y, float z);
    std::vector<::Component*> Creatures();
    std::vector<Game::NetPlayer*> OtherPlayers();
    void HitMonster(::Component* mob);
    bool NoclipActive();
}
