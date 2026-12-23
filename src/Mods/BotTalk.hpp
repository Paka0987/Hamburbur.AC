#pragma once

#include "BotBrain.hpp"

#include <string>
#include <vector>

namespace Hamburbur::BotTalk {
    std::string Pick(const std::vector<const char*>& lines);
    std::string Chat(const BotBrain::Request& request);
    std::string Count(int count, const std::string& name);
    std::string List(const std::vector<std::string>& names);
    std::string Clock(int hour, int minute);
    const std::vector<std::vector<const char*>>& Lines();
}
