#include "GoopStore.hpp"
#include "Core.hpp"

#include <json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <mutex>
#include <stdexcept>

namespace Hamburbur::GoopStore {
    using nlohmann::json;

    namespace {
        constexpr std::size_t kMostBuilds = 100;
        constexpr std::size_t kLongestName = 24;
        constexpr std::size_t kLongestText = 4096;
        constexpr std::size_t kLargest = 48000;
        constexpr int kMostNodes = 200;
        constexpr int kDeepest = 40;
        constexpr double kFarthest = 20.0;

        std::mutex lock;
        std::vector<Build> builds;
        std::string picked;
        bool loaded = false;

        struct Cleaner {
            int pieces = 0;
            int nodes = 0;

            static const json& Part(const json& from, const char* key) {
                static const json none;
                const auto found = from.find(key);
                return found == from.end() ? none : *found;
            }

            static int Whole(const json& from, const char* key, double low, double high) {
                const json& value = Part(from, key);
                return value.is_number() ? static_cast<int>(std::clamp(value.get<double>(), low, high)) : 0;
            }

            static bool Flag(const json& from, const char* key) {
                const json& value = Part(from, key);
                return value.is_boolean() && value.get<bool>();
            }

            static std::string Text(const json& from, const char* key) {
                const json& value = Part(from, key);
                return value.is_string() && value.get_ref<const std::string&>().size() <= kLongestText ? value.get<std::string>() : "";
            }

            static json Numbers(const json& from, const char* key, std::size_t count) {
                const json& value = Part(from, key);
                if (!value.is_array() || value.size() != count) throw std::runtime_error("a position is missing");
                json result = json::array();
                for (const json& number : value) {
                    if (!number.is_number()) throw std::runtime_error("a position is broken");
                    result.push_back(std::round(std::clamp(number.get<double>(), -kFarthest, kFarthest) * 100000.0) / 100000.0);
                }
                return result;
            }

            static std::string Id(const json& from) {
                const std::string id = Text(from, "itemID");
                const bool plain = std::all_of(id.begin(), id.end(), [](char letter) {
                    return (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z') || (letter >= '0' && letter <= '9') || letter == '_' || letter == '-' || letter == '.';
                });
                if (id.empty() || id.size() > 64 || !plain) throw std::runtime_error("an item has no name");
                return id;
            }

            json Item(const json& from, int depth) {
                if (!from.is_object() || depth > kDeepest || ++nodes > kMostNodes) throw std::runtime_error("it is too big");
                json children = json::array();
                json stuck = json::array();
                if (const json& list = Part(from, "children"); list.is_array()) for (const json& child : list) children.push_back(Item(child, depth + 1));
                if (const json& list = Part(from, "stuckChildren"); list.is_array()) for (const json& child : list) stuck.push_back(Stuck(child, depth + 1));
                return {{"itemID", Id(from)},
                        {"jsonData", Text(from, "jsonData")},
                        {"stashPos", 0},
                        {"children", children},
                        {"stuckChildren", stuck},
                        {"grabPos", json::array()},
                        {"grabRot", json::array()},
                        {"state", Whole(from, "state", -2147483648.0, 2147483647.0)},
                        {"ammo", Whole(from, "ammo", 0.0, 100000.0)},
                        {"isBlueprint", Flag(from, "isBlueprint")},
                        {"scaleModifier", Whole(from, "scaleModifier", -127.0, 127.0)},
                        {"colorHue", Whole(from, "colorHue", 0.0, 255.0)},
                        {"colorSaturation", Whole(from, "colorSaturation", -127.0, 127.0)},
                        {"jellyStrength", Whole(from, "jellyStrength", 0.0, 255.0)},
                        {"customState", Text(from, "customState")}};
            }

            json Stuck(const json& from, int depth) {
                if (++pieces > kMostPieces) throw std::runtime_error("it has more than " + std::to_string(kMostPieces) + " pieces");
                return {{"item", Item(Part(from, "item"), depth)},
                        {"subParentID", Whole(from, "subParentID", 0.0, 255.0)},
                        {"pos", Numbers(from, "pos", 3)},
                        {"rot", Numbers(from, "rot", 4)},
                        {"posePos", Numbers(from, "posePos", 3)},
                        {"poseRot", Numbers(from, "poseRot", 4)},
                        {"wasDynamicStuck", Flag(from, "wasDynamicStuck")}};
            }
        };

        std::string Tidy(const std::string& name) {
            std::string result;
            for (const char letter : name.substr(0, kLongestName)) {
                const bool plain = (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z') || (letter >= '0' && letter <= '9') || letter == '-' || letter == '_';
                result += plain ? letter : ' ';
            }
            const std::size_t first = result.find_first_not_of(' ');
            return first == std::string::npos ? "" : result.substr(first, result.find_last_not_of(' ') + 1 - first);
        }

        std::filesystem::path Folder() { return Config::Folder() / "goop"; }
        std::filesystem::path File(const std::string& name) { return Folder() / (name + ".json"); }

        std::string Lower(std::string text) {
            for (char& letter : text) letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
            return text;
        }

        auto Find(const std::string& name) {
            return std::find_if(builds.begin(), builds.end(), [wanted = Lower(name)](const Build& build) { return Lower(build.name) == wanted; });
        }

        std::string Free(const std::string& wanted) {
            const std::string base = wanted.empty() ? "Build" : wanted;
            std::string name = base;
            for (int i = 2; Find(name) != builds.end(); ++i) name = base.substr(0, kLongestName - 4) + " " + std::to_string(i);
            return name;
        }

        bool Write(const Build& build) {
            std::error_code ignored;
            std::filesystem::create_directories(Folder(), ignored);
            std::ofstream stream(File(build.name), std::ios::trunc);
            stream << json({{"name", build.name}, {"code", build.code}, {"build", json::parse(build.data)}}).dump();
            stream.close();
            return static_cast<bool>(stream);
        }

        void Load() {
            if (loaded) return;
            loaded = true;
            std::error_code ignored;
            for (const auto& entry : std::filesystem::directory_iterator(Folder(), ignored)) {
                if (entry.path().extension() != ".json" || builds.size() >= kMostBuilds) continue;
                std::ifstream stream(entry.path());
                const json root = json::parse(stream, nullptr, false);
                if (!root.is_object()) continue;
                auto build = Read(Tidy(entry.path().stem().string()), Cleaner::Part(root, "build").dump());
                if (!build || build->name.empty() || Find(build->name) != builds.end()) continue;
                build->code = Cleaner::Text(root, "code");
                builds.push_back(std::move(*build));
            }
            std::sort(builds.begin(), builds.end(), [](const Build& left, const Build& right) { return left.name < right.name; });
        }
    }

    std::optional<Build> Read(const std::string& name, const std::string& data) {
        const json root = json::parse(data, nullptr, false);
        if (!root.is_object()) return std::nullopt;
        try {
            Cleaner cleaner;
            cleaner.pieces = 1;
            Build build{name, "", cleaner.Item(root, 0).dump(-1, ' ', false, json::error_handler_t::replace), 0};
            build.pieces = cleaner.pieces;
            if (build.data.size() > kLargest) return std::nullopt;
            return build;
        } catch (const std::exception&) {
            return std::nullopt;
        }
    }

    std::vector<Build> All() {
        std::scoped_lock guard(lock);
        Load();
        return builds;
    }

    std::optional<Build> Picked() {
        std::scoped_lock guard(lock);
        Load();
        if (builds.empty()) return std::nullopt;
        const auto found = Find(picked);
        return found == builds.end() ? builds.front() : *found;
    }

    void Pick(const std::string& name) {
        std::scoped_lock guard(lock);
        picked = name;
    }

    std::string NextName() {
        std::scoped_lock guard(lock);
        Load();
        return Free("Build " + std::to_string(builds.size() + 1));
    }

    bool Add(Build build) {
        std::scoped_lock guard(lock);
        Load();
        if (builds.size() >= kMostBuilds) return false;
        build.name = Free(Tidy(build.name));
        if (!Write(build)) return false;
        picked = build.name;
        builds.push_back(std::move(build));
        std::sort(builds.begin(), builds.end(), [](const Build& left, const Build& right) { return left.name < right.name; });
        return true;
    }

    void SetCode(const std::string& name, const std::string& code) {
        std::scoped_lock guard(lock);
        const auto found = Find(name);
        if (found == builds.end()) return;
        found->code = code;
        Write(*found);
    }

    void Remove(const std::string& name) {
        std::scoped_lock guard(lock);
        const auto found = Find(name);
        if (found == builds.end()) return;
        std::error_code ignored;
        std::filesystem::remove(File(name), ignored);
        builds.erase(found);
    }
}
