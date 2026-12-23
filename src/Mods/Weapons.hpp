#pragma once

#include "Game.hpp"

namespace Hamburbur::Weapons {
    void Register();
    void InstallHooks();
    ::Component* HeldItem(bool left);
    bool CanSeeHeldItems();
}
