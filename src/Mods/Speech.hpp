#pragma once

#include "BotBrain.hpp"
#include "Game.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Hamburbur::Speech {
    struct Heard {
        std::vector<BotBrain::Request> requests;
        std::string text;
        std::shared_ptr<Game::Pin> source;
        bool mine = false;
    };

    void InstallHooks();
    bool CanHear();
    void Hear(bool others, bool me);
    bool HearsMe();
    void SetPlayers(const std::vector<std::string>& names);
    void SetMods(const std::vector<std::string>& names);
    void SetName(const std::string& name);
    std::string WakeWords();
    void Own(const void* source, const float* data, int count, int channels, int rate);
    void Own(const void* source, const std::int16_t* data, int count, int channels, int rate);
    void Deafen(double seconds);
    std::vector<Heard> Take();
    std::string Status();
}
