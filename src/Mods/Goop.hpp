#pragma once

#include <string>

namespace Hamburbur::Goop {
    bool Supported();
    void SaveHeld(const std::string& name);
    void AddByCode(const std::string& code);
    void GetCode(const std::string& name);
    void Remove(const std::string& name);
    void Register();
}
