#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>

namespace Hamburbur::Online {
    inline constexpr int kAdmin = 3;
    inline constexpr int kOwner = 4;

    using Saved = std::function<void(bool worked, const std::string& codeOrProblem)>;
    using Found = std::function<void(bool worked, const std::string& nameOrProblem, const std::string& data)>;

    void Tick(const std::string& room, std::uint32_t id);
    bool Connected();
    int Count();
    int Role();
    std::string Status();
    int Build();
    int NewestBuild();
    bool Outdated();
    std::map<std::uint32_t, int> Room();
    void SaveBuild(const std::string& name, const std::string& data, Saved done);
    void FindBuild(const std::string& code, Found done);
    void DeleteBuild(const std::string& code);
}
