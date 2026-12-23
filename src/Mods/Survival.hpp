#pragma once

#include <string>

struct Component;

namespace Hamburbur::Survival {
    void Register();
    std::string MobName(::Component* mob);
    std::string Closest();
}
