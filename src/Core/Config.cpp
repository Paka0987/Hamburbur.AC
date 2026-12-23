#include "Core.hpp"

#include <json.hpp>

#include <filesystem>
#include <fstream>

namespace Hamburbur::Config {
    namespace {
        std::atomic<bool> dirty{false};
        double nextSave = 0.0;
        std::mutex nameLock;
        constexpr const char* kMenuName = "Hamburbur.AC";
        constexpr const char* kBotName = "Burger Bot";
        std::string menuName = kMenuName;
        std::string botName = kBotName;

        std::string Trimmed(const std::string& name, const char* fallback) {
            const std::string text = name.substr(0, 32);
            const auto first = text.find_first_not_of(' ');
            return first == std::string::npos ? fallback : text.substr(first, text.find_last_not_of(' ') + 1 - first);
        }

        std::filesystem::path File(int preset) {
            return Folder() / (preset == 0 ? std::string("config.json") : "preset" + std::to_string(preset) + ".json");
        }

        std::string OldSpelling(std::string name) {
            for (const auto& [now, old] : {std::pair{"Color", "Colour"}, std::pair{"Randomize", "Randomise"}}) {
                const auto at = name.find(now);
                if (at != std::string::npos) name.replace(at, std::char_traits<char>::length(now), old);
            }
            return name;
        }
    }

    const std::filesystem::path& Folder() {
        static const std::filesystem::path folder = [] {
            std::ifstream stream("/proc/self/cmdline", std::ios::binary);
            std::string package;
            std::getline(stream, package, '\0');
            package = package.substr(0, package.find(':'));
            return std::filesystem::path("/sdcard/Android/data") / package / "files" / "HamburburAC";
        }();
        return folder;
    }

    void MarkDirty() { dirty = true; }

    std::string MenuName() {
        std::scoped_lock guard(nameLock);
        return menuName;
    }

    void SetMenuName(const std::string& name) {
        {
            std::scoped_lock guard(nameLock);
            menuName = Trimmed(name, kMenuName);
        }
        MarkDirty();
    }

    std::string BotName() {
        std::scoped_lock guard(nameLock);
        return botName;
    }

    void SetBotName(const std::string& name) {
        {
            std::scoped_lock guard(nameLock);
            botName = Trimmed(name, kBotName);
        }
        MarkDirty();
    }

    void Save(int preset) {
        nlohmann::json root;
        root["menu_name"] = MenuName();
        root["bot_name"] = BotName();
        for (const auto& setting : Registry::Settings()) root["settings"][setting->key] = setting->value.load();
        for (const auto& mod : Registry::Mods()) {
            root["mods"][mod->name] = {{"enabled", mod->enabled.load()}, {"favourite", mod->favourite.load()}};
        }
        std::error_code error;
        std::filesystem::create_directories(Folder(), error);
        const auto target = File(preset);
        auto temporary = target;
        temporary += ".tmp";
        bool written = false;
        {
            std::ofstream stream(temporary, std::ios::trunc);
            stream << root.dump(2, ' ', false, nlohmann::json::error_handler_t::replace);
            stream.flush();
            written = stream.good();
        }
        error.clear();
        if (written) std::filesystem::rename(temporary, target, error);
        if (!written || error) {
            Runtime::Notify("Config", "Could not save");
        } else if (preset != 0) {
            Runtime::Notify("Config", "Saved preset " + std::to_string(preset));
        }
    }

    void Load(int preset) {
        std::ifstream stream(File(preset));
        if (!stream) {
            if (preset != 0) Runtime::Notify("Config", "Preset " + std::to_string(preset) + " is empty");
            return;
        }
        const auto root = nlohmann::json::parse(stream, nullptr, false);
        if (!root.is_object()) {
            Runtime::Notify("Config", "Config file is damaged");
            return;
        }
        if (root.contains("menu_name") && root["menu_name"].is_string()) SetMenuName(root["menu_name"].get<std::string>());
        if (root.contains("bot_name") && root["bot_name"].is_string()) SetBotName(root["bot_name"].get<std::string>());
        if (root.contains("settings") && root["settings"].is_object()) {
            const auto& values = root["settings"];
            for (const auto& setting : Registry::Settings()) {
                const auto found = values.find(setting->key);
                if (found != values.end() && found->is_number()) setting->Set(found->get<float>());
            }
        }
        if (root.contains("mods") && root["mods"].is_object()) {
            const auto& values = root["mods"];
            const bool restore = preset != 0 || Options::restoreMods.On();
            for (const auto& mod : Registry::Mods()) {
                auto found = values.find(mod->name);
                if (found == values.end()) found = values.find(OldSpelling(mod->name));
                if (found == values.end() || !found->is_object()) continue;
                const auto favourite = found->find("favourite");
                if (favourite != found->end() && favourite->is_boolean()) mod->favourite = favourite->get<bool>();
                const auto enabled = found->find("enabled");
                if (restore && enabled != found->end() && enabled->is_boolean()) {
                    Runtime::SetEnabled(*mod, enabled->get<bool>(), false);
                }
            }
        }
        if (preset != 0) Runtime::Notify("Config", "Loaded preset " + std::to_string(preset));
    }

    void ResetLook() {
        for (const auto& setting : Registry::Settings()) {
            const std::string& group = setting->group;
            if (setting->key == "theme" || group == "Color" || group == "Menu" || group == "Animation" || group == "Laser Panel") {
                setting->Set(setting->fallback);
            }
        }
        SetMenuName(kMenuName);
    }

    void Tick() {
        const double now = Runtime::Now();
        if (!dirty.load() || now < nextSave) return;
        dirty = false;
        nextSave = now + 2.0;
        Save(0);
    }
}
