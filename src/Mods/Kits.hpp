#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace Hamburbur::ItemMods {
    struct Style;
}

namespace Hamburbur::Kits {
    std::vector<std::string> Names();
    std::vector<ItemMods::Style> Items();
    void AddHeld();
    void Spawn();
    void Remove(std::size_t index, const std::string& name);
    void Clear();
    void Register();
    void Tick();
}
