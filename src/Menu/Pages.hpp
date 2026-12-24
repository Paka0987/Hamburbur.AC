#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "Core.hpp"

namespace Hamburbur::Pages {
    inline const std::string kMain = "Main";
    inline const std::string kSettings = "Settings";
    inline const std::string kThemes = "Themes";
    inline const std::string kFavourites = "Favorite Mods";
    inline const std::string kSoundBoard = "Sound Board";

    struct Ask {
        std::string title;
        std::string text;
        std::function<void(const std::string&)> done;
    };

    struct Row {
        std::string label;
        std::string tooltip;
        std::string target;
        bool active = false;
        bool fixed = true;
        bool aside = false;
        std::optional<Ask> ask;
        Mod* mod = nullptr;
        Setting* setting = nullptr;
        std::function<void()> click;

        bool Steps() const { return setting && setting->kind != SettingKind::Toggle; }
    };

    std::vector<std::string> Categories();
    std::vector<Row> Rows(const std::string& category);
    std::vector<Row> Search(const std::string& query);
    std::string Parent(const std::string& category);
    std::string Label(const std::string& category);
    std::string Top(std::string category);
    void Remember(const std::string& category);
    std::string Remembered();
}
