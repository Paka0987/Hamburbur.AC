#pragma once

#include <BNM/UserSettings/GlobalSettings.hpp>
#include <BNM/UnityStructures/Vector3.hpp>

#include <array>
#include <cstdint>
#include <string>

namespace Hamburbur::Labels {
    void Draw(std::uintptr_t key, const std::string& text, BNM::Structures::Unity::Vector3 position, float size, const std::array<float, 3>& colour);
    void Tick();
}
