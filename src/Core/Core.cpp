#include "Core.hpp"
#include "Data.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <deque>

namespace Hamburbur {
    namespace {
        struct Store {
            std::vector<std::unique_ptr<Setting>> settings;
            std::vector<std::unique_ptr<Mod>> mods;
            std::vector<std::string> categories;
            std::vector<std::string> groups;
        };

        Store& Storage() {
            static Store store;
            return store;
        }

        void AddUnique(std::vector<std::string>& list, const std::string& value) {
            if (std::find(list.begin(), list.end(), value) == list.end()) list.push_back(value);
        }

        Setting& Add(std::unique_ptr<Setting> setting) {
            Store& store = Storage();
            if (!setting->group.empty()) AddUnique(store.groups, setting->group);
            store.settings.push_back(std::move(setting));
            return *store.settings.back();
        }

        Setting& Toggle(const char* group, const char* key, const char* label, bool on) {
            return Add(std::make_unique<Setting>(key, label, group, SettingKind::Toggle, on ? 1.0f : 0.0f, 0.0f, 1.0f, 1.0f));
        }

        Setting& Integer(const char* group, const char* key, const char* label, int value, int low, int high, int step = 1) {
            return Add(std::make_unique<Setting>(key, label, group, SettingKind::Integer, value, low, high, step));
        }

        Setting& Decimal(const char* group, const char* key, const char* label, float value, float low, float high, float step) {
            return Add(std::make_unique<Setting>(key, label, group, SettingKind::Decimal, value, low, high, step));
        }

        Setting& Choice(const char* group, const char* key, const char* label, int value, std::vector<std::string> options) {
            const float last = static_cast<float>(options.size()) - 1.0f;
            return Add(std::make_unique<Setting>(key, label, group, SettingKind::Choice, value, 0.0f, last, 1.0f, std::move(options)));
        }

        std::vector<std::string> ThemeNames() {
            std::vector<std::string> names;
            for (const auto& theme : Data::themes) names.emplace_back(theme.name);
            return names;
        }

        std::vector<std::string> VfxNames() {
            std::vector<std::string> names;
            for (int id : Data::vfx) names.push_back("VFX " + std::to_string(id));
            return names;
        }

        std::mutex taskLock;
        std::vector<std::function<void()>> tasks;
        std::mutex toastLock;
        std::deque<Toast> toasts;
        std::mutex playerLock;
        std::vector<PlayerEntry> players;

        bool Guard(const std::string& name, const std::function<void()>& action) {
            if (!action) return true;
            try {
                action();
                return true;
            } catch (...) {
                Runtime::Notify("Mod error", name + " was stopped");
                return false;
            }
        }
    }

    Setting::Setting(std::string key, std::string label, std::string group, SettingKind kind,
                     float fallback, float minimum, float maximum, float step,
                     std::vector<std::string> options)
            : key(std::move(key)), label(std::move(label)), group(std::move(group)), kind(kind),
              minimum(minimum), maximum(maximum), step(step), fallback(fallback),
              options(std::move(options)), value(fallback) {}

    void Setting::Set(float next) {
        if (!std::isfinite(next)) return;
        next = std::clamp(next, minimum, maximum);
        if (kind != SettingKind::Decimal) next = std::round(next);
        if (value.exchange(next) != next) Config::MarkDirty();
    }

    void Setting::Step(int direction) {
        const double now = Runtime::Now();
        streak = kind == SettingKind::Integer && now - lastStep < 0.2 && direction == lastDirection ? streak + 1 : 0;
        lastStep = now;
        lastDirection = direction;
        const float fast = (maximum - minimum) / step > 100.0f ? (streak > 30 ? 10.0f : streak > 10 ? 5.0f : 1.0f) : 1.0f;
        const float current = value.load();
        float next = current + step * fast * static_cast<float>(direction);
        const float slack = step * 0.01f;
        if (next > maximum + slack) next = current < maximum - slack ? maximum : minimum;
        if (next < minimum - slack) next = current > minimum + slack ? minimum : maximum;
        Set(next);
    }

    std::string Setting::Text() const {
        if (kind == SettingKind::Toggle) return On() ? "On" : "Off";
        if (kind == SettingKind::Choice) return options[std::clamp(Int(), 0, static_cast<int>(options.size()) - 1)];
        if (kind == SettingKind::Integer) return std::to_string(Int());
        char text[32];
        std::snprintf(text, sizeof text, step < 0.01f ? "%.3f" : "%.2f", Float());
        return text;
    }

    namespace Options {
        Setting& theme = Choice("", "theme", "Theme", 0, ThemeNames());

        Setting& customColours = Toggle("Color", "custom_colours", "Custom Colors", false);
        Setting& mainRed = Decimal("Color", "main_r", "Main Red", 0.17f, 0, 1, 0.05f);
        Setting& mainGreen = Decimal("Color", "main_g", "Main Green", 0.15f, 0, 1, 0.05f);
        Setting& mainBlue = Decimal("Color", "main_b", "Main Blue", 0.36f, 0, 1, 0.05f);
        Setting& secondRed = Decimal("Color", "second_r", "Secondary Red", 0.04f, 0, 1, 0.05f);
        Setting& secondGreen = Decimal("Color", "second_g", "Secondary Green", 0.03f, 0, 1, 0.05f);
        Setting& secondBlue = Decimal("Color", "second_b", "Secondary Blue", 0.20f, 0, 1, 0.05f);
        Setting& rainbow = Toggle("Color", "rainbow", "Rainbow Accent", false);
        Setting& rainbowSpeed = Decimal("Color", "rainbow_speed", "Rainbow Speed", 0.2f, 0.05f, 2, 0.05f);
        Setting& menuStyle = Choice("Menu", "menu_style", "Menu Style", 0, {"Hamburbur (Hand)", "Laser Panel"});
        Setting& menuSize = Decimal("Menu", "menu_size", "Menu Size", 1, 0.5f, 3, 0.1f);
        Setting& pointerSize = Integer("Menu", "pointer_size", "Pointer Size", 5, 1, 20);
        Setting& pointerPosition = Choice("Menu", "pointer_position", "Pointer Position", 0, {"Default", "Bottom", "Index Finger"});
        Setting& menuButton = Choice("Menu", "menu_button", "Menu Button", 0, {"Left Secondary (Y)", "Left Primary (X)", "Right Secondary (B)", "Right Primary (A)"});
        Setting& rightHanded = Toggle("Menu", "right_handed", "Menu On Right Hand", false);
        Setting& toggleMenu = Toggle("Menu", "toggle_menu", "Toggle Menu (Off = Hold)", true);
        Setting& holdRepeat = Toggle("Menu", "hold_repeat", "Hold Incremental Buttons", true);
        Setting& rememberCategory = Toggle("Menu", "remember_category", "Remember Last Category", true);
        Setting& themeNameTitle = Toggle("Menu", "theme_title", "Theme Name As Title", false);
        Setting& handX = Decimal("Menu", "hand_x", "Move Menu X", 0, -0.3f, 0.3f, 0.01f);
        Setting& handY = Decimal("Menu", "hand_y", "Move Menu Y", 0, -0.3f, 0.3f, 0.01f);
        Setting& handZ = Decimal("Menu", "hand_z", "Move Menu Z", 0, -0.3f, 0.3f, 0.01f);
        Setting& handTilt = Integer("Menu", "hand_tilt", "Tilt Menu", 0, -180, 180, 5);
        Setting& handTurn = Integer("Menu", "hand_turn", "Turn Menu", 0, -180, 180, 5);
        Setting& handRoll = Integer("Menu", "hand_roll", "Roll Menu", 0, -180, 180, 5);

        Setting& titleAnimation = Choice("Animation", "title_animation", "Title Animation", 1, {"None", "Typewriter", "Fade", "Reveal", "Pulse"});
        Setting& animateButtons = Toggle("Animation", "animate_buttons", "Animate Buttons", true);
        Setting& pressAnimation = Choice("Animation", "press_animation", "Button Press Animation", 0, {"Grow", "Shrink", "Bounce", "Pulse"});
        Setting& transition = Choice("Animation", "transition", "Button Transition", 0, {"Top To Bottom", "Slide", "Shrink", "Slide + Shrink", "None"});
        Setting& transitionSpeed = Choice("Animation", "transition_speed", "Transition Speed", 1, {"Slow", "Normal", "Fast"});
        Setting& openAnimation = Choice("Animation", "open_animation", "Menu Animation", 1, {"None", "Scale", "Pop", "Book", "Expand", "Squeeze", "Stretch"});
        Setting& haptics = Decimal("Animation", "haptics", "Button Haptics", 0.3f, 0, 1, 0.1f);

        Setting& menuSound = Choice("Sound", "menu_sound", "Menu Sound", 0, {"Default", "ZlothY", "Untitled", "Seralyth", "Minimal", "UI", "MacOS", "Qubit", "Silent"});
        Setting& pressSound = Choice("Sound", "press_sound", "Button Sound", 0, {"Default", "KeyboardClick", "Pop", "Discord", "SmoothClick", "HardClick", "UiEnter", "Wii", "Minecraft", "Untitled", "Vivid", "Destiny", "Watch", "Creamy", "Minimal", "Boop", "Qubit", "Silent"});
        Setting& soundVolume = Decimal("Sound", "sound_volume", "Menu Volume", 0.5f, 0, 1, 0.05f);
        Setting& boardVolume = Decimal("Sound", "board_volume", "Sound Board Volume", 0.7f, 0.05f, 2, 0.05f);
        Setting& boardMic = Toggle("Sound", "board_mic", "Play Through Mic", true);
        Setting& boardHear = Toggle("Sound", "board_hear", "Hear Sounds Yourself", true);

        Setting& notifications = Toggle("Notification", "notifications", "Mod Notifications", true);
        Setting& notificationTime = Decimal("Notification", "notification_time", "Notification Time", 3, 1, 10, 0.5f);
        Setting& restoreMods = Toggle("Notification", "restore_mods", "Restore Enabled Mods", true);
        Setting& arrayList = Toggle("Notification", "array_list", "Enabled Mods Overlay", true);

        Setting& flySpeed = Integer("Movement", "fly_speed", "Fly Speed", 10, 1, 40);
        Setting& flyBob = Toggle("Movement", "fly_bob", "Fly Bob", false);
        Setting& speedMultiplier = Decimal("Movement", "speed_multiplier", "Speed Boost Multiplier", 1.2f, 1.05f, 2, 0.05f);
        Setting& gravityType = Choice("Movement", "gravity_type", "Gravity Modifier", 1, {"Zero", "Low", "High", "Reverse"});
        Setting& wallStrength = Integer("Movement", "wall_strength", "Wall Assist Strength", 5, 1, 20);
        Setting& pullStrength = Integer("Movement", "pull_strength", "Pull Strength", 3, 1, 10);
        Setting& armLength = Decimal("Yourself", "arm_length", "Arm Length", 1.25f, 1, 2.5f, 0.05f);
        Setting& playerSize = Decimal("Yourself", "player_size", "Player Size", 1, 0.3f, 3, 0.1f);
        Setting& timeScale = Decimal("Movement", "time_scale", "Time Scale", 0.5f, 0.2f, 2, 0.1f);
        Setting& dashStrength = Integer("Movement", "dash_strength", "Dash Strength", 8, 1, 30);
        Setting& walkSpeed = Integer("Movement", "walk_speed", "Walk Speed", 4, 1, 15);
        Setting& jumpStrength = Integer("Movement", "jump_strength", "Jump Strength", 6, 2, 20);
        Setting& airJumps = Integer("Movement", "air_jumps", "Extra Air Jumps", 1, 0, 5);
        Setting& glideSpeed = Integer("Movement", "glide_speed", "Glide Speed", 8, 3, 25);
        Setting& glideSpan = Decimal("Movement", "glide_span", "Glide Arm Width (m)", 1.0f, 0.6f, 1.6f, 0.1f);

        Setting& homeTarget = Choice("Teleport", "home_target", "Home Trip Goes To", 1, {"My Saved Home", "Selling Machine", "Stash", "Spawn"});
        Setting& rewindSpeed = Integer("Teleport", "rewind_speed", "Rewind Speed", 12, 4, 30, 2);

        Setting& platformShape = Choice("Platform", "platform_shape", "Platform Shape", 0, {"Cube", "Sphere", "Cylinder"});
        Setting& platformSize = Decimal("Platform", "platform_size", "Platform Size", 0.3f, 0.1f, 1, 0.05f);
        Setting& platformInvisible = Toggle("Platform", "platform_invisible", "Invisible Platforms", false);
        Setting& platformSticky = Toggle("Platform", "platform_sticky", "Sticky Platforms", false);

        Setting& gunHand = Choice("Gun", "gun_hand", "Gun Hand", 0, {"Right", "Left"});
        Setting& gunOrigin = Choice("Gun", "gun_origin", "Gun Origin", 0, {"Hand", "Head", "Body Bottom"});
        Setting& gunDirection = Choice("Gun", "gun_direction", "Gun Direction", 0, {"BUNI", "Forward", "Palm", "Knuckles", "Forward Slight Up", "Forward Up", "Forward Steep Up", "Forward Slight Down", "Forward Down", "Forward Steep Down"});
        Setting& gunStyle = Choice("Gun", "gun_style", "Gun Type", 0, {"Straight", "Rope", "Static", "Bezier", "Wave", "Helix", "Zigzag", "Lightning", "Arc", "Ribbon", "Sawtooth", "Square Wave", "Pulse", "Petals", "Heartbeat"});
        Setting& gunWidth = Decimal("Gun", "gun_width", "Line Width", 0.02f, 0.005f, 0.1f, 0.005f);
        Setting& gunPointer = Decimal("Gun", "gun_pointer", "Pointer Size", 0.1f, 0.02f, 0.5f, 0.02f);
        Setting& gunOffset = Decimal("Gun", "gun_offset", "Origin Offset", 0, 0, 0.5f, 0.05f);
        Setting& gunColour = Choice("Gun", "gun_colour", "Gun Color", 0, {"Theme", "Theme Pulse", "Rainbow", "Fire", "Ocean", "Neon", "White", "Red", "Green", "Blue", "Purple", "Pink", "Black"});
        Setting& gunAnimate = Toggle("Gun", "gun_animate", "Always Animate Gun", true);

        Setting& espWidth = Decimal("Visual", "esp_width", "ESP Line Width", 0.015f, 0.005f, 0.1f, 0.005f);
        Setting& espRainbow = Toggle("Visual", "esp_rainbow", "Rainbow ESP", false);
        Setting& espRange = Integer("Visual", "esp_range", "ESP Range", 200, 20, 500, 20);
        Setting& nightBrightness = Decimal("Visual", "night_brightness", "Night Vision Brightness", 0.8f, 0.2f, 2, 0.1f);
        Setting& lampBrightness = Integer("Visual", "lamp_brightness", "Head Lamp Brightness", 10, 1, 50, 3);
        Setting& viewDistance = Integer("Visual", "view_distance", "Performance View Distance (m)", 100, 30, 500, 10);
        Setting& lootNameRange = Integer("Visual", "loot_name_range", "Loot Names Range (m)", 15, 5, 60, 5);
        Setting& radarRange = Integer("Visual", "radar_range", "Radar Range (m)", 30, 10, 100, 5);

        Setting& alarmRange = Integer("Monster", "alarm_range", "Alarm Range (m)", 20, 5, 60, 5);
        Setting& shieldRange = Integer("Monster", "shield_range", "Shield Range (m)", 5, 2, 20);

        Setting& lootRange = Integer("Item", "loot_range", "Nearby Loot Range (m)", 10, 3, 40);

        Setting& quickButton = Choice("Menu", "quick_button", "Quick Wheel Button", 0, {"Left Stick Click", "Right Stick Click", "Left X", "Right A"});

        Setting& item = Choice("Item", "item", "Item", 0, Data::items);
        Setting& mob = Choice("Item", "mob", "Monster", 11, Data::mobs);
        Setting& prefab = Choice("Item", "prefab", "Prefab", 0, Data::prefabs);
        Setting& vfx = Choice("Item", "vfx", "Effect", 1, VfxNames());
        Setting& itemHue = Integer("Item", "item_hue", "Item Hue", 128, 0, 255, 5);
        Setting& itemSaturation = Integer("Item", "item_saturation", "Item Color Strength %", 100, -100, 100, 10);
        Setting& itemSize = Integer("Item", "item_size", "Item Size % (0 = Normal)", 50, -100, 100, 10);
        Setting& randomSmallest = Integer("Item", "random_smallest", "Random Smallest Size %", -100, -100, 100, 10);
        Setting& randomLargest = Integer("Item", "random_largest", "Random Largest Size %", 100, -100, 100, 10);
        Setting& itemAmount = Integer("Item", "item_amount", "Items Per Batch", 5, 1, 250);
        Setting& launchSpeed = Integer("Item", "launch_speed", "Item Launch Speed", 25, 5, 60, 5);

        Setting& spawnSpeed = Integer("Spawning", "spawn_speed", "Spawns Per Second", 3, 1, 10);
        Setting& spawnAmount = Integer("Spawning", "spawn_amount", "Objects Per Spawn", 1, 1, 250);
        Setting& itemLimit = Integer("Spawning", "item_limit", "Most Objects At Once", 40, 10, 250, 10);
        Setting& projectileLimit = Integer("Spawning", "projectile_limit", "Most Projectiles At Once", 150, 50, 300, 50);
        Setting& projectileLife = Integer("Spawning", "projectile_life", "Projectile Lifetime (Seconds)", 5, 1, 30, 1);
        Setting& projectile = Choice("Spawning", "projectile", "Projectile", 0, {"Rocket", "Egg Rocket", "Shoe Rocket", "Spear Rocket", "Grenade", "Flare", "Rebar", "Explosive Egg", "Cluster Egg", "Random", "Snowball"});
        Setting& projectileSpeed = Integer("Spawning", "projectile_speed", "Projectile Speed", 30, 5, 100, 5);

        Setting& giveawayBags = Integer("Bag", "giveaway_bags", "Bags At Once", 1, 1, 250);
        Setting& giveawayItems = Integer("Bag", "giveaway_items", "Items In Each Bag", 30, 1, 30);
        Setting& giveawayKind = Choice("Bag", "giveaway_kind", "Giveaway Bags Hold", 0, {"Rare Items", "Random Items", "Picked Item"});
        Setting& moneyWorth = Choice("Bag", "money_worth", "Money Bag Worth", 4, {"10,000", "50,000", "100,000", "500,000", "1,000,000", "5,000,000"});

        Setting& sellValue = Integer("Experimental", "sell_value", "Sell Value (Times)", 10, 2, 100);

        Setting& ghostButton = Choice("Yourself", "ghost_button", "Ghost Button", 1, {"None", "Right A", "Right B", "Left X"});
        Setting& fakeLag = Decimal("Yourself", "fake_lag", "Fake Lag (Seconds)", 0.6f, 0.1f, 3.0f, 0.1f);
        Setting& spinSpeed = Integer("Yourself", "spin_speed", "Spin Speed", 720, 90, 1800, 90);
        Setting& headTrick = Choice("Yourself", "head_trick", "Head Trick", 0, {"Spin", "Backwards", "Upside Down", "Shake"});

        Setting& blockKills = Choice("Yourself", "block_kills", "Block Kills", 2, {"From Players", "And In Safe Zones", "Everywhere"});
        Setting& voiceKind = Choice("Yourself", "voice_kind", "My Voice", 0, {"Squeaky", "Muffled"});
        Setting& allowPushes = Toggle("Yourself", "allow_pushes", "Heart Guns Can Push Me", false);

        Setting& domainItem = Choice("Domain", "domain_item", "Domain Item", 0, {"Metal Ball", "Picked Item", "Random Items"});
        Setting& domainColour = Choice("Domain", "domain_colour", "Domain Color", 0, {"Purple", "Red", "Blue", "Rainbow", "Item Settings"});
        Setting& domainCount = Integer("Domain", "domain_count", "Domain Item Count", 60, 20, 100, 10);
        Setting& domainRadius = Integer("Domain", "domain_radius", "Domain Radius (m)", 5, 3, 10);
        Setting& domainSize = Integer("Domain", "domain_size", "Domain Item Size %", 100, -100, 100, 10);
        Setting& domainSpin = Integer("Domain", "domain_spin", "Domain Spin Speed (0 = Off)", 0, 0, 60, 5);
        Setting& domainBackdrop = Toggle("Domain", "domain_backdrop", "Dark Backdrop", true);
        Setting& builderItem = Choice("Builder", "builder_item", "Block", 0, {"Wood Pallet", "Crate", "Cardboard Box", "Plank", "Wood Log", "Wireframe Cube", "Cube Frame", "Picked Item"});
        Setting& builderColour = Choice("Builder", "builder_colour", "Block Color", 0, {"Normal", "Item Settings", "Rainbow"});
        Setting& builderSize = Integer("Builder", "builder_size", "Block Size % (0 = Normal)", 0, -100, 100, 10);
        Setting& builderGrid = Decimal("Builder", "builder_grid", "Grid Size (m, New Builds)", 0.5f, 0.2f, 2, 0.1f);
        Setting& builderLimit = Integer("Builder", "builder_limit", "Most Blocks", 60, 20, 100, 10);
        Setting& builderSlot = Integer("Builder", "builder_slot", "Save Slot (0 = Last Removed)", 1, 0, 5);
        Setting& builderRemove = Toggle("Builder", "builder_remove", "Remove Blocks When Turned Off", true);

        Setting& holeRadius = Integer("Black Hole", "hole_radius", "Pull Range (m)", 15, 5, 30, 5);
        Setting& holeCount = Integer("Black Hole", "hole_count", "Most Items", 25, 5, 40, 5);
        Setting& holeTime = Integer("Black Hole", "hole_time", "Pull Time (Seconds)", 5, 2, 10);
        Setting& holeBlast = Integer("Black Hole", "hole_blast", "Blast Speed", 15, 5, 30, 5);

        Setting& strikeAmmo = Choice("Air Strike", "strike_ammo", "Ammo", 0, {"Rocket", "Egg Rocket", "Shoe Rocket", "Spear Rocket", "Grenade", "Flare", "Rebar", "Explosive Egg", "Cluster Egg"});
        Setting& strikePattern = Choice("Air Strike", "strike_pattern", "Pattern", 0, {"Line", "Circle"});
        Setting& strikeCount = Integer("Air Strike", "strike_count", "Rockets", 8, 3, 15);
        Setting& strikeDelay = Integer("Air Strike", "strike_delay", "Countdown (Seconds)", 3, 1, 5);

        Setting& emoteButton = Choice("Emotes", "emote_button", "Emote Wheel Button", 0, {"Right B", "Right A", "Left X"});
        Setting& emoteHead = Toggle("Emotes", "emote_head", "Emotes Move Your Body", true);
        Setting& emoteTilt = Integer("Emotes", "emote_tilt", "Emote Hand Tilt", 0, -90, 90, 5);
        Setting& emoteSounds = Toggle("Emotes", "emote_sounds", "Emotes Play Your Sounds", true);
        Setting& emoteHover = Toggle("Emotes", "emote_hover", "Emotes Hover You", true);
        Setting& emoteHeight = Decimal("Emotes", "emote_height", "Emote Hover Height", 1.0f, 0.2f, 5.0f, 0.2f);

        Setting& showMenuUser = Toggle("Menu", "show_menu_user", "Show Others I Use This Menu", true);
        Setting& menuOnline = Toggle("Menu", "menu_online", "Connect To Menu Server", true);
        Setting& showMyCrown = Toggle("", "show_my_crown", "See My Crown", true);

        Setting& botVoice = Toggle("Burger Bot", "bot_voice", "Bot Answers Out Loud", true);
        Setting& botHearMe = Toggle("Burger Bot", "bot_hear_me", "Bot Listens To You Too", true);
        Setting& botTeleport = Toggle("Burger Bot", "bot_teleport", "Bot Can Teleport You", true);
        Setting& botMonsters = Toggle("Burger Bot", "bot_monsters", "Bot Can Spawn Monsters", false);
        Setting& botBeef = Toggle("Burger Bot", "bot_beef", "Bot Hates Blue Star", true);
        Setting& botMost = Integer("Burger Bot", "bot_most", "Most Items For Others", 5, 1, 250);
        Setting& botWait = Integer("Burger Bot", "bot_wait", "Seconds Between Requests", 3, 0, 30);

        Setting& layout = Choice("Laser Panel", "layout", "Layout", 0, {"Hamburbur Pages", "BUNI Tabs", "Sidebar"});
        Setting& buttonsPerPage = Integer("Laser Panel", "per_page", "Buttons Per Page", 8, 4, 10);
        Setting& docked = Toggle("Laser Panel", "docked", "Follow Hand", true);
        Setting& tooltips = Toggle("Laser Panel", "tooltips", "Tooltips", true);
        Setting& showFps = Toggle("Laser Panel", "show_fps", "Show FPS", true);
        Setting& background = Choice("Laser Panel", "background", "Background Effect", 0, {"None", "Spiral", "Snow", "Dots"});
        Setting& opacity = Decimal("Laser Panel", "opacity", "Background Opacity", 0.94f, 0.2f, 1, 0.05f);
        Setting& rounding = Integer("Laser Panel", "rounding", "Corner Rounding", 16, 0, 40, 2);
        Setting& border = Integer("Laser Panel", "border", "Border Width", 3, 0, 10);
        Setting& fontScale = Decimal("Laser Panel", "font_scale", "Font Scale", 1, 0.7f, 1.5f, 0.05f);

        Setting& lastCategory = Integer("", "last_category", "Last Page", -1, -1, 100);
    }

    namespace Registry {
        const std::vector<std::unique_ptr<Setting>>& Settings() { return Storage().settings; }
        const std::vector<std::unique_ptr<Mod>>& Mods() { return Storage().mods; }
        const std::vector<std::string>& Categories() { return Storage().categories; }
        const std::vector<std::string>& SettingGroups() { return Storage().groups; }

        Mod& AddToggle(std::string category, std::string name, std::string description,
                       std::function<void()> update, std::function<void()> onEnable,
                       std::function<void()> onDisable, std::vector<std::string> incompatible) {
            AddUnique(Storage().categories, category);
            auto mod = std::make_unique<Mod>();
            mod->name = std::move(name);
            mod->description = std::move(description);
            mod->category = std::move(category);
            mod->update = std::move(update);
            mod->onEnable = std::move(onEnable);
            mod->onDisable = std::move(onDisable);
            mod->incompatible = std::move(incompatible);
            Storage().mods.push_back(std::move(mod));
            return *Storage().mods.back();
        }

        Mod& AddButton(std::string category, std::string name, std::string description, std::function<void()> action) {
            Mod& mod = AddToggle(std::move(category), std::move(name), std::move(description), std::move(action));
            mod.type = ModType::Fixed;
            return mod;
        }
    }

    namespace Runtime {
        double Now() {
            using Clock = std::chrono::steady_clock;
            static const Clock::time_point start = Clock::now();
            return std::chrono::duration<double>(Clock::now() - start).count();
        }

        void Post(std::function<void()> task) {
            std::scoped_lock guard(taskLock);
            tasks.push_back(std::move(task));
        }

        void Notify(const std::string& title, const std::string& message) {
            if (!Options::notifications.On()) return;
            std::scoped_lock guard(toastLock);
            toasts.push_back({title, message, Now()});
            while (toasts.size() > 5) toasts.pop_front();
        }

        std::vector<Toast> Toasts() {
            std::scoped_lock guard(toastLock);
            const double oldest = Now() - Options::notificationTime.Float();
            while (!toasts.empty() && toasts.front().created < oldest) toasts.pop_front();
            return {toasts.begin(), toasts.end()};
        }

        void SetPlayers(std::vector<PlayerEntry> next) {
            std::scoped_lock guard(playerLock);
            players = std::move(next);
        }

        std::vector<PlayerEntry> Players() {
            std::scoped_lock guard(playerLock);
            return players;
        }

        void SetEnabled(Mod& mod, bool enabled, bool notify) {
            if (mod.type != ModType::Togglable || mod.enabled.load() == enabled) return;
            if (enabled) {
                if (!mod.available.load()) return;
                for (const auto& other : Registry::Mods()) {
                    if (other.get() == &mod || !other->enabled.load()) continue;
                    const auto lists = [](const Mod& owner, const std::string& name) {
                        return std::find(owner.incompatible.begin(), owner.incompatible.end(), name) != owner.incompatible.end();
                    };
                    if (lists(mod, other->name) || lists(*other, mod.name)) SetEnabled(*other, false, notify);
                }
                if (!Guard(mod.name, mod.onEnable)) return;
                mod.enabled = true;
            } else {
                mod.enabled = false;
                Guard(mod.name, mod.onDisable);
            }
            Config::MarkDirty();
            if (notify) Notify(enabled ? "Enabled" : "Disabled", mod.name);
        }

        void Press(Mod& mod) {
            Post([&mod] {
                if (!mod.available.load()) {
                    Notify("Not in this game version", mod.name);
                    return;
                }
                if (mod.type == ModType::Togglable) {
                    SetEnabled(mod, !mod.enabled.load(), true);
                } else if (Guard(mod.name, mod.update)) {
                    Notify("Pressed", mod.name);
                }
            });
        }

        void DisableAll() {
            Post([] {
                for (const auto& mod : Registry::Mods()) SetEnabled(*mod, false, false);
                Notify("Disabled", "All mods");
            });
        }

        void CheckSupport() {
            for (const auto& mod : Registry::Mods()) {
                if (mod->supported) mod->available = Guard(mod->name, [&mod] { mod->available = mod->supported(); }) && mod->available.load();
            }
        }

        void Tick() {
            std::vector<std::function<void()>> pending;
            {
                std::scoped_lock guard(taskLock);
                pending.swap(tasks);
            }
            for (const auto& task : pending) Guard("Menu action", task);
            for (const auto& mod : Registry::Mods()) {
                if (!mod->enabled.load()) continue;
                if (!Guard(mod->name, mod->update)) SetEnabled(*mod, false, false);
            }
            Config::Tick();
        }
    }
}
