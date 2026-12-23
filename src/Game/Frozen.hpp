#pragma once

#include "Game.hpp"

namespace Hamburbur {
    void StopFalling(::Component* item);

    struct Frozen {
        Game::Ref<::Component> object;
        Game::Ref<::Rigidbody> body;
        double nextClaim = 0.0;

        void Catch(::Component* item);
        bool Hold(Game::Vector3 position);
        void Release();
    };
}
