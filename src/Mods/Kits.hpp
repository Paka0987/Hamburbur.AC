#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace Hamburbur::Kits {
    std::vector<std::string> Names();
    void AddHeld();
    void Spawn();
    void Remove(std::size_t index, const std::string& name);
    void Clear();
    void Register();
    void Tick();
}
