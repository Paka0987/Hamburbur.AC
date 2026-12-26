#include "Pages.hpp"
#include "BurgerBot.hpp"
#include "Categories.hpp"
#include "Goop.hpp"
#include "GoopStore.hpp"
#include "Kits.hpp"
#include "Mods.hpp"
#include "NameList.hpp"
#include "Online.hpp"
#include "Sound.hpp"
#include "Travel.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <iterator>
#include <unordered_map>

namespace Hamburbur::Pages {
    namespace {
        const std::string kEnabled = "Enabled Mods";
        const std::string kModSettings = "Mod Settings";
        const std::string kConfig = "Config";
        const std::string kCredits = "Credits";
        const std::string kSuffix = " Settings";

        std::string Lower(std::string text) {
            for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return text;
        }

        bool Contains(const std::string& text, const std::string& wanted) { return Lower(text).find(wanted) != std::string::npos; }

        Row ModRow(Mod& mod) {
            Row row;
            row.label = mod.available.load() ? mod.name : mod.name + " (N/A)";
            row.tooltip = mod.available.load() ? mod.description : "Not in this game version";
            row.active = mod.enabled.load();
            row.fixed = mod.type == ModType::Fixed;
            row.mod = &mod;
            row.click = [&mod] { Runtime::Press(mod); };
            return row;
        }

        Row SettingRow(Setting& setting) {
            Row row;
            row.label = setting.label;
            row.setting = &setting;
            if (setting.kind == SettingKind::Toggle) {
                row.fixed = false;
                row.active = setting.On();
                row.click = [&setting] { setting.Set(setting.On() ? 0.0f : 1.0f); };
            }
            return row;
        }

        Row ActionRow(std::string label, std::string tooltip, std::function<void()> click) {
            Row row;
            row.label = std::move(label);
            row.tooltip = std::move(tooltip);
            row.click = std::move(click);
            return row;
        }

        Row AskRow(std::string label, std::string tooltip, Ask ask) {
            Row row = ActionRow(std::move(label), std::move(tooltip), {});
            row.ask = std::move(ask);
            return row;
        }

        std::string OnlineMark() {
            if (Online::Outdated()) return " (Update!)";
            const int online = Online::Count();
            return online > 0 ? " (" + std::to_string(online) + ")" : "";
        }

        Row LinkRow(const std::string& category, bool arrow) {
            Row row;
            row.label = Label(category) + (category == Category::kOnline ? OnlineMark() : "") + (arrow ? " >" : "");
            row.target = category;
            return row;
        }

        std::vector<Mod*> SortMods() {
            std::unordered_map<std::string, int> places;
            for (const char* name : Category::kOrder) places.emplace(name, static_cast<int>(places.size()));
            const auto place = [&](const Mod* mod) {
                const auto found = places.find(mod->name);
                return found != places.end() ? found->second : static_cast<int>(places.size());
            };
            std::vector<Mod*> mods;
            for (const auto& mod : Registry::Mods()) mods.push_back(mod.get());
            std::stable_sort(mods.begin(), mods.end(), [&](const Mod* left, const Mod* right) { return place(left) < place(right); });
            return mods;
        }

        const std::vector<Mod*>& Sorted() {
            static const std::vector<Mod*> mods = SortMods();
            return mods;
        }

        template <typename Test>
        std::vector<Row> ModsWhere(Test test) {
            std::vector<Row> rows;
            for (Mod* mod : Sorted()) if (test(*mod)) rows.push_back(ModRow(*mod));
            return rows;
        }

        void Append(std::vector<Row>& rows, std::vector<Row> more) {
            for (Row& row : more) rows.push_back(std::move(row));
        }

        std::vector<Row> PickRows(Setting& setting, const std::string& tooltip, const std::string& wanted = "") {
            std::vector<Row> rows;
            for (int i = 0; i < static_cast<int>(setting.options.size()); ++i) {
                if (!wanted.empty() && !Contains(setting.options[i], wanted)) continue;
                Row row = ActionRow(setting.options[i], tooltip, [&setting, i] { setting.Set(static_cast<float>(i)); });
                row.fixed = false;
                row.active = setting.Int() == i;
                rows.push_back(std::move(row));
            }
            return rows;
        }

        std::string RoleMark(int role) {
            if (role < 0) return "";
            return role == Online::kOwner ? " [Owner]" : role == Online::kAdmin ? " [Admin]" : " [Menu]";
        }

        std::vector<Row> PlayerRows(bool onlyMenuUsers) {
            std::vector<Row> rows;
            for (const PlayerEntry& entry : Runtime::Players()) {
                if (onlyMenuUsers && entry.menuRole < 0) continue;
                char distance[24];
                std::snprintf(distance, sizeof distance, " (%.0f m)", entry.distance);
                const float x = entry.position[0];
                const float y = entry.position[1];
                const float z = entry.position[2];
                const std::string mark = onlyMenuUsers && entry.menuRole < Online::kAdmin ? "" : RoleMark(entry.menuRole);
                rows.push_back(ActionRow(entry.name + mark + distance, "Teleport yourself to this player", [x, y, z] {
                    Runtime::Post([x, y, z] { Hamburbur::Mods::TeleportTo(x, y, z); });
                }));
            }
            return rows;
        }

        std::vector<Row> WaypointRows() {
            std::vector<Row> rows;
            rows.push_back(ActionRow("Save This Spot", "Adds a waypoint where you stand", [] { Runtime::Post(Travel::SaveHere); }));
            for (const Travel::Waypoint& spot : Travel::Waypoints()) {
                char distance[24];
                std::snprintf(distance, sizeof distance, " (%.0f m)", spot.distance);
                rows.push_back(ActionRow(spot.name + distance, "Teleports you to this waypoint", [spot] { Runtime::Post([spot] { Travel::GoTo(spot); }); }));
            }
            Append(rows, ModsWhere([](const Mod& mod) { return mod.category == Category::kWaypoints; }));
            rows.push_back(ActionRow("Save Home Here", "Home Trip can bring you here, pick it in Teleport Settings", [] { Runtime::Post(Travel::SaveHome); }));
            rows.push_back(ActionRow("Remove Nearest Waypoint", "Forgets the waypoint closest to you", [] { Runtime::Post(Travel::RemoveNearest); }));
            rows.push_back(ActionRow("Remove All Waypoints", "Forgets every waypoint, your home stays", [] { Runtime::Post(Travel::RemoveAll); }));
            return rows;
        }

        std::vector<Row> KitRows() {
            std::vector<Row> rows;
            rows.push_back(ActionRow("Spawn My Kit", "Spawns every item in your kit in front of you", [] { Runtime::Post(Kits::Spawn); }));
            rows.push_back(ActionRow("Add Held Item", "Adds what you hold to your kit, with its size and color", [] { Runtime::Post(Kits::AddHeld); }));
            const std::vector<std::string> names = Kits::Names();
            for (std::size_t i = 0; i < names.size(); ++i) {
                rows.push_back(ActionRow("Remove " + names[i], "Takes this item out of your kit", [i, name = names[i]] { Runtime::Post([i, name] { Kits::Remove(i, name); }); }));
            }
            if (!names.empty()) rows.push_back(ActionRow("Empty Kit", "Takes every item out of your kit", [] { Runtime::Post(Kits::Clear); }));
            return rows;
        }

        std::vector<Row> OnlineRows() {
            std::vector<Row> rows;
            if (Online::Outdated()) {
                rows.push_back(ActionRow("Update Available: Build " + std::to_string(Online::NewestBuild()),
                                         "You have build " + std::to_string(Online::Build()) + ". Open the Hamburbur Launcher and press Update", {}));
            }
            const int online = Online::Count();
            if (Online::Connected()) rows.push_back(ActionRow("Users Online: " + std::to_string(online), "Everyone who is playing with this menu right now", {}));
            else rows.push_back(ActionRow("Status: " + Online::Status(), "The menu keeps trying by itself", {}));
            if (Online::Role() == Online::kOwner) {
                rows.push_back(ActionRow("You Are The Owner", "Other menu users see a crown over your head. Look up to see it yourself", {}));
                rows.push_back(SettingRow(Options::showMyCrown));
            }
            Append(rows, PlayerRows(true));
            if (!Options::showMenuUser.On()) rows.push_back(ActionRow("You are hidden", "While you are hidden you don't see other menu users either", {}));
            else if (Online::Connected() && rows.back().label.find(" m)") == std::string::npos) rows.push_back(ActionRow("No menu users in your code", "People in your code with this menu show up here", {}));
            Append(rows, ModsWhere([](const Mod& mod) { return mod.category == Category::kOnline; }));
            rows.push_back(SettingRow(Options::showMenuUser));
            rows.push_back(SettingRow(Options::menuOnline));
            return rows;
        }

        std::vector<Row> GoopRows() {
            std::vector<Row> rows = ModsWhere([](const Mod& mod) { return mod.category == Category::kGoop; });
            const auto later = [](void (*task)(const std::string&)) {
                return [task](const std::string& text) { Runtime::Post([task, text] { task(text); }); };
            };
            rows.push_back(AskRow("Save Held Build", "Hold items you stuck together with goop, then type a name", {"Build name", GoopStore::NextName(), later(Goop::SaveHeld)}));
            rows.push_back(AskRow("Add Build By Code", "Type the code of a build somebody shared", {"Build code", "", later(Goop::AddByCode)}));
            const auto picked = GoopStore::Picked();
            for (const GoopStore::Build& build : GoopStore::All()) {
                Row row = ActionRow(build.name + " (" + std::to_string(build.pieces) + " pieces)", "Picks this for Spawn Goop Build", [name = build.name] { GoopStore::Pick(name); });
                row.fixed = false;
                row.active = picked && picked->name == build.name;
                rows.push_back(std::move(row));
            }
            if (!picked) return rows;
            const std::string name = picked->name;
            if (picked->code.empty()) rows.push_back(ActionRow("Get Code For " + name, "Puts the build online so others can add it with a code", [name, later] { later(Goop::GetCode)(name); }));
            else rows.push_back(ActionRow("Code: " + picked->code, "Others type this in Add Build By Code to get " + name, {}));
            rows.push_back(ActionRow("Delete " + name, "Deletes this build and its code", [name, later] { later(Goop::Remove)(name); }));
            return rows;
        }

        std::vector<Row> BurgerBotRows() {
            std::vector<Row> rows = ModsWhere([](const Mod& mod) { return mod.category == Category::kBurgerBot; });
            const std::string name = Config::BotName();
            for (Row& row : rows) {
                if (row.mod->name == "Voice Control" && row.mod->available.load()) row.tooltip = "Say \"" + name + ", turn on Noclip\" to switch mods. Listens only to you, also without " + name;
                if (row.mod->name != Category::kBurgerBot) continue;
                row.label = row.mod->available.load() ? name : name + " (N/A)";
                if (row.mod->available.load()) row.tooltip = "Say \"" + name + ", spawn a banana\" or \"" + name + ", TP to me\"";
            }
            rows.push_back(AskRow("Change Bot Name", "Type any name, the bot answers to it and says it", {"Bot name", name, Config::SetBotName}));
            if (name != Category::kBurgerBot) rows.push_back(ActionRow("Reset Bot Name", "Back to Burger Bot", [] { Config::SetBotName(""); }));
            rows.push_back(ActionRow("Status: " + BurgerBot::Status(), "What the bot is doing", {}));
            const std::string wake = BurgerBot::WakeWords();
            if (!wake.empty()) rows.push_back(ActionRow("Answers To: " + wake, "The words the bot listens for, say its name like this if it misses you", {}));
            const std::string heard = BurgerBot::LastHeard();
            if (!heard.empty()) rows.push_back(ActionRow("Heard: " + heard, "The last request it understood", {}));
            for (Setting* setting : {&Options::botVoice, &Options::botHearMe, &Options::botTeleport, &Options::botMonsters, &Options::botBeef, &Options::botMost, &Options::botWait}) rows.push_back(SettingRow(*setting));
            return rows;
        }

        std::vector<Row> ConfigRows() {
            std::vector<Row> rows;
            rows.push_back(AskRow("Set Menu Name", "Type your own menu title", {"Menu name", Config::MenuName(), Config::SetMenuName}));
            for (int preset = 1; preset <= 3; ++preset) {
                const std::string number = std::to_string(preset);
                rows.push_back(ActionRow("Save Preset " + number, "Stores every mod and setting", [preset] { Runtime::Post([preset] { Config::Save(preset); }); }));
                rows.push_back(ActionRow("Load Preset " + number, "Restores every mod and setting", [preset] { Runtime::Post([preset] { Config::Load(preset); }); }));
            }
            rows.push_back(ActionRow("Reset Look", "Theme, menu and animation back to default", [] { Runtime::Post([] { Config::ResetLook(); }); }));
            rows.push_back(ActionRow("Disable All Mods", "Turns every mod off", [] { Runtime::DisableAll(); }));
            rows.push_back(ActionRow("Save Game Names", "Writes the names of the game's classes to names.txt, for making mods", [] { Runtime::Post(NameList::Start); }));
            return rows;
        }

        std::vector<Row> SoundRows() {
            std::vector<Row> rows;
            for (const std::string& name : SoundBoard::Names()) {
                Row row = ActionRow(name, "Plays this sound", [name] { SoundBoard::Toggle(name); });
                row.fixed = false;
                row.active = SoundBoard::Playing(name);
                rows.push_back(std::move(row));
            }
            if (rows.empty()) rows.push_back(ActionRow("No sounds yet", "Copy sound files to the Sounds folder, then reload", [] { SoundBoard::ShowFolder(); }));
            rows.push_back(ActionRow("Stop Sound", "Stops the sound that is playing", [] { SoundBoard::Stop(); }));
            rows.push_back(ActionRow("Reload Sounds", "Looks for new files in the Sounds folder", [] { SoundBoard::Reload(); }));
            rows.push_back(SettingRow(Options::boardMic));
            rows.push_back(SettingRow(Options::boardHear));
            rows.push_back(SettingRow(Options::boardVolume));
            return rows;
        }

        std::vector<Row> CreditRows() {
            return {
                    ActionRow("Port by Silly", "Ported the menu to Animal Company", {}),
                    ActionRow("Mods by Rain.lol", "Made the mods", {}),
                    ActionRow("Hamburbur by ZlothY", "Made the original Hamburbur menu", {}),
            };
        }

        bool IsPage(const std::string& name) {
            for (const char* page : {Category::kItemList, Category::kMonsterList, Category::kPrefabList, Category::kWaypoints, Category::kKit, Category::kPlayers, Category::kSoundBoard, Category::kBurgerBot, Category::kOnline, Category::kGoop}) {
                if (name == page) return true;
            }
            return false;
        }

        bool HasContent(const std::string& name) {
            if (IsPage(name)) return true;
            const auto& mods = Registry::Mods();
            if (std::any_of(mods.begin(), mods.end(), [&](const auto& mod) { return mod->category == name; })) return true;
            return std::any_of(std::begin(Category::kLayout), std::end(Category::kLayout),
                               [&](const Category::Place& place) { return name == place.parent && HasContent(place.name); });
        }

        struct Page {
            std::string name;
            std::string parent;
        };

        std::vector<Page> BuildTree() {
            std::vector<Page> tree{{kSettings, kMain}, {kEnabled, kMain}, {kFavourites, kMain}};
            const auto listed = [&](const std::string& name) {
                return std::any_of(tree.begin(), tree.end(), [&](const Page& page) { return page.name == name; });
            };
            for (const Category::Place& place : Category::kLayout) {
                if (HasContent(place.name)) tree.push_back({place.name, place.parent});
            }
            for (const std::string& category : Registry::Categories()) {
                if (!listed(category)) tree.push_back({category, kMain});
            }
            tree.push_back({kModSettings, kSettings});
            tree.push_back({kThemes, kSettings});
            for (const char* group : Category::kMenuSettingGroups) tree.push_back({group + kSuffix, kSettings});
            tree.push_back({kConfig, kSettings});
            tree.push_back({kCredits, kSettings});
            for (const Category::Place& group : Category::kModSettingGroups) {
                tree.push_back({group.name + kSuffix, *group.parent ? group.parent + kSuffix : kModSettings});
            }
            for (const std::string& group : Registry::SettingGroups()) {
                if (!listed(group + kSuffix)) tree.push_back({group + kSuffix, kModSettings});
            }
            return tree;
        }

        const std::vector<Page>& Tree() {
            static const std::vector<Page> tree = BuildTree();
            return tree;
        }

        std::vector<std::string> Children(const std::string& parent) {
            const auto& mods = Registry::Mods();
            const bool favourites = std::any_of(mods.begin(), mods.end(), [](const auto& mod) { return mod->favourite.load(); });
            std::vector<std::string> names;
            for (const Page& page : Tree()) {
                if (page.parent == parent && (favourites || page.name != kFavourites)) names.push_back(page.name);
            }
            return names;
        }

        std::vector<Row> Content(const std::string& category) {
            if (category == kFavourites) return ModsWhere([](const Mod& mod) { return mod.favourite.load(); });
            if (category == kEnabled) return ModsWhere([](const Mod& mod) { return mod.enabled.load(); });
            if (category == Category::kItemList) return PickRows(Options::item, "Picks this for Spawn Item");
            if (category == Category::kMonsterList) return PickRows(Options::mob, "Picks this for Spawn Monster");
            if (category == Category::kPrefabList) return PickRows(Options::prefab, "Picks this for the prefab mods");
            if (category == kThemes) return PickRows(Options::theme, "Uses this theme");
            if (category == Category::kWaypoints) return WaypointRows();
            if (category == Category::kKit) return KitRows();
            if (category == Category::kPlayers) return PlayerRows(false);
            if (category == Category::kOnline) return OnlineRows();
            if (category == Category::kGoop) return GoopRows();
            if (category == Category::kBurgerBot) return BurgerBotRows();
            if (category == Category::kSoundBoard) return SoundRows();
            if (category == kConfig) return ConfigRows();
            if (category == kCredits) return CreditRows();
            std::vector<Row> rows;
            for (const auto& setting : Registry::Settings()) {
                if (!setting->group.empty() && setting->group + kSuffix == category) rows.push_back(SettingRow(*setting));
            }
            return rows.empty() ? ModsWhere([&](const Mod& mod) { return mod.category == category; }) : rows;
        }
    }

    std::vector<std::string> Categories() { return Children(kMain); }

    std::vector<Row> Rows(const std::string& category) {
        std::vector<Row> rows;
        const bool mixed = category != kMain && category != kSettings && category != kModSettings;
        for (const std::string& name : Children(category)) rows.push_back(LinkRow(name, mixed));
        Append(rows, Content(category));
        for (const Category::Place& page : Category::kSettingsOf) {
            if (category != page.name) continue;
            Row row = LinkRow(page.parent + kSuffix, true);
            row.label = "Settings >";
            row.aside = true;
            rows.push_back(std::move(row));
        }
        return rows;
    }

    std::string Label(const std::string& category) {
        if (category == Category::kBurgerBot) return Config::BotName();
        return category == Category::kBurgerBot + kSuffix ? Config::BotName() + kSuffix : category;
    }

    std::vector<Row> Search(const std::string& query) {
        const std::string wanted = Lower(query);
        std::vector<Row> rows = ModsWhere([&](const Mod& mod) { return Contains(mod.name, wanted) || Contains(mod.description, wanted); });
        for (const auto& setting : Registry::Settings()) {
            if (!setting->group.empty() && Contains(setting->label, wanted)) rows.push_back(SettingRow(*setting));
        }
        if (wanted.empty()) return rows;
        for (Row& row : PickRows(Options::theme, "Uses this theme", wanted)) rows.push_back(std::move(row));
        for (Row& row : PickRows(Options::item, "Picks this for Spawn Item", wanted)) rows.push_back(std::move(row));
        for (Row& row : PickRows(Options::prefab, "Picks this for the prefab mods", wanted)) rows.push_back(std::move(row));
        return rows;
    }

    std::string Parent(const std::string& category) {
        for (const Page& page : Tree()) if (page.name == category) return page.parent;
        return kMain;
    }

    std::string Top(std::string category) {
        while (category != kMain && Parent(category) != kMain) category = Parent(category);
        return category;
    }

    void Remember(const std::string& category) {
        const auto& tree = Tree();
        const auto found = std::find_if(tree.begin(), tree.end(), [&](const Page& page) { return page.name == category; });
        if (found != tree.end()) Options::lastCategory.Set(static_cast<float>(found - tree.begin()));
        else if (category == kMain) Options::lastCategory.Set(-1.0f);
    }

    std::string Remembered() {
        const int index = Options::lastCategory.Int();
        const auto& tree = Tree();
        return Options::rememberCategory.On() && index >= 0 && index < static_cast<int>(tree.size()) ? tree[index].name : kMain;
    }
}
