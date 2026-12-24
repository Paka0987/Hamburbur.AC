#pragma once

#include "Game.hpp"

#include <functional>
#include <string>
#include <vector>

namespace Hamburbur {
    inline const std::vector<std::string> kGunNames = {
            "Blank Gun", "Teleport Gun", "Fly Towards Gun", "Item Gun", "Monster Gun", "Effect Gun", "Prefab Gun", "Prefab Delete Gun",
            "Random Item Gun", "Projectile Gun", "Builder Mode", "Air Strike", "Loot Gun", "Rig Gun",
    };

    class Gun {
    public:
        using Action = std::function<void(const Game::RaycastHit&)>;

        void Tick(float repeatDelay, const Action& action, bool needsHit = true);
        void Hide();
        const Game::RaycastHit* Target() const { return aimed ? &target : nullptr; }

    private:
        Game::Line line;
        Game::Ref<::GameObject> pointer;
        double nextShot = 0.0;
        bool wasFiring = false;
        bool aimed = false;
        Game::RaycastHit target;
    };
}
