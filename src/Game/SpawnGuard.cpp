#include "SpawnGuard.hpp"
#include "Core.hpp"

#include <filesystem>
#include <fstream>
#include <map>
#include <set>

namespace Hamburbur::SpawnGuard {
    namespace {
        constexpr double kSafeAfter = 3.0;

        std::set<std::string> crashed;
        std::set<std::string> proven;
        std::map<std::string, double> trying;

        std::filesystem::path Current() { return Config::Folder() / "spawning.txt"; }
        std::filesystem::path Crashed() { return Config::Folder() / "crashed-spawns.txt"; }

        void Recover() {
            static bool done = false;
            if (done) return;
            done = true;
            std::string name;
            std::ifstream known(Crashed());
            while (std::getline(known, name)) if (!name.empty()) crashed.insert(name);
            std::ifstream last(Current());
            if (!std::getline(last, name) || name.empty()) return;
            last.close();
            std::error_code ignored;
            std::filesystem::remove(Current(), ignored);
            if (!crashed.insert(name).second) return;
            std::ofstream(Crashed(), std::ios::app) << name << "\n";
            Runtime::Notify("Crash found", name + " closed the game last time and is now blocked");
        }
    }

    bool Blocked(const std::string& name) {
        Recover();
        return crashed.contains(name);
    }

    bool Begin(const std::string& name) {
        if (Blocked(name)) {
            Runtime::Notify("Blocked", name + " crashed the game before");
            return false;
        }
        if (proven.contains(name)) return true;
        trying.try_emplace(name, Runtime::Now());
        std::ofstream(Current(), std::ios::trunc) << name << "\n";
        return true;
    }

    void Tick() {
        Recover();
        if (trying.empty()) return;
        const double now = Runtime::Now();
        std::erase_if(trying, [now](const auto& entry) {
            if (now - entry.second < kSafeAfter) return false;
            proven.insert(entry.first);
            return true;
        });
        std::error_code ignored;
        if (trying.empty()) std::filesystem::remove(Current(), ignored);
    }

    void Forgive() {
        Recover();
        crashed.clear();
        std::error_code ignored;
        std::filesystem::remove(Crashed(), ignored);
        Runtime::Notify("Blocked spawns", "Everything can be spawned again");
    }
}
