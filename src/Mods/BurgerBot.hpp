#pragma once

#include <string>
#include <vector>

namespace Hamburbur::Game {
    struct NetPlayer;
}

namespace Hamburbur::BurgerBot {
    void Register();
    void Tick();
    void Forget();
    void Update(const std::vector<Game::NetPlayer*>& others);
    std::string Status();
    std::string LastHeard();
    std::string WakeWords();
}
