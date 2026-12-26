#pragma once

#include <optional>
#include <string>
#include <vector>

namespace Hamburbur::GoopStore {
    inline constexpr int kMostPieces = 40;

    struct Build {
        std::string name;
        std::string code;
        std::string data;
        int pieces = 0;
    };

    std::optional<Build> Read(const std::string& name, const std::string& data);
    std::vector<Build> All();
    std::optional<Build> Picked();
    void Pick(const std::string& name);
    std::string NextName();
    bool Add(Build build);
    void SetCode(const std::string& name, const std::string& code);
    void Remove(const std::string& name);
}
