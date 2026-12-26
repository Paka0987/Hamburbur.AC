#pragma once

#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace Hamburbur {
    enum class SettingKind { Toggle, Integer, Decimal, Choice };

    struct Setting {
        std::string key;
        std::string label;
        std::string group;
        SettingKind kind;
        float minimum;
        float maximum;
        float step;
        float fallback;
        std::vector<std::string> options;
        std::atomic<float> value;
        double lastStep = 0.0;
        int lastDirection = 0;
        int streak = 0;

        Setting(std::string key, std::string label, std::string group, SettingKind kind,
                float fallback, float minimum, float maximum, float step,
                std::vector<std::string> options = {});

        bool On() const { return value.load() > 0.5f; }
        int Int() const { return static_cast<int>(value.load()); }
        float Float() const { return value.load(); }
        void Set(float next);
        void Step(int direction);
        std::string Text() const;
    };

    enum class ModType { Togglable, Fixed };

    struct Mod {
        std::string name;
        std::string description;
        std::string category;
        ModType type = ModType::Togglable;
        std::function<void()> update;
        std::function<void()> onEnable;
        std::function<void()> onDisable;
        std::vector<std::string> incompatible;
        std::function<bool()> supported;
        std::atomic<bool> available{true};
        std::atomic<bool> enabled{false};
        std::atomic<bool> favourite{false};
    };

    struct PlayerEntry {
        std::string name;
        float distance;
        float position[3];
        int menuRole = -1;
    };

    struct Toast {
        std::string title;
        std::string message;
        double created;
    };

    namespace Registry {
        const std::vector<std::unique_ptr<Setting>>& Settings();
        const std::vector<std::unique_ptr<Mod>>& Mods();
        const std::vector<std::string>& Categories();
        const std::vector<std::string>& SettingGroups();
        Mod& AddToggle(std::string category, std::string name, std::string description,
                       std::function<void()> update,
                       std::function<void()> onEnable = {},
                       std::function<void()> onDisable = {},
                       std::vector<std::string> incompatible = {});
        Mod& AddButton(std::string category, std::string name, std::string description,
                       std::function<void()> action);
    }

    namespace Runtime {
        void Post(std::function<void()> task);
        void Press(Mod& mod);
        void SetEnabled(Mod& mod, bool enabled, bool notify);
        void DisableAll();
        void CheckSupport();
        void Tick();
        void Notify(const std::string& title, const std::string& message);
        std::vector<Toast> Toasts();
        void SetPlayers(std::vector<PlayerEntry> players);
        std::vector<PlayerEntry> Players();
        double Now();
    }

    namespace Config {
        const std::filesystem::path& Folder();
        void MarkDirty();
        void Load(int preset);
        void Save(int preset);
        void Tick();
        void ResetLook();
        std::string MenuName();
        void SetMenuName(const std::string& name);
        std::string BotName();
        void SetBotName(const std::string& name);
    }

    namespace Options {
        extern Setting& theme;
        extern Setting& menuStyle;
        extern Setting& pointerSize;
        extern Setting& pointerPosition;
        extern Setting& handX;
        extern Setting& handY;
        extern Setting& handZ;
        extern Setting& handTilt;
        extern Setting& handTurn;
        extern Setting& handRoll;
        extern Setting& animateButtons;
        extern Setting& menuSound;
        extern Setting& pressSound;
        extern Setting& soundVolume;
        extern Setting& boardVolume;
        extern Setting& boardMic;
        extern Setting& boardHear;
        extern Setting& customColours;
        extern Setting& mainRed;
        extern Setting& mainGreen;
        extern Setting& mainBlue;
        extern Setting& secondRed;
        extern Setting& secondGreen;
        extern Setting& secondBlue;
        extern Setting& rainbow;
        extern Setting& rainbowSpeed;
        extern Setting& opacity;
        extern Setting& rounding;
        extern Setting& border;
        extern Setting& fontScale;

        extern Setting& layout;
        extern Setting& menuSize;
        extern Setting& buttonsPerPage;
        extern Setting& menuButton;
        extern Setting& rightHanded;
        extern Setting& docked;
        extern Setting& tooltips;
        extern Setting& rememberCategory;
        extern Setting& themeNameTitle;
        extern Setting& showFps;
        extern Setting& toggleMenu;
        extern Setting& holdRepeat;

        extern Setting& background;
        extern Setting& titleAnimation;
        extern Setting& pressAnimation;
        extern Setting& transition;
        extern Setting& transitionSpeed;
        extern Setting& openAnimation;
        extern Setting& haptics;

        extern Setting& notifications;
        extern Setting& notificationTime;
        extern Setting& restoreMods;
        extern Setting& arrayList;

        extern Setting& flySpeed;
        extern Setting& flyBob;
        extern Setting& speedMultiplier;
        extern Setting& gravityType;
        extern Setting& wallStrength;
        extern Setting& pullStrength;
        extern Setting& armLength;
        extern Setting& playerSize;
        extern Setting& timeScale;
        extern Setting& dashStrength;
        extern Setting& walkSpeed;
        extern Setting& jumpStrength;
        extern Setting& airJumps;
        extern Setting& glideSpeed;
        extern Setting& glideSpan;

        extern Setting& homeTarget;
        extern Setting& rewindSpeed;

        extern Setting& platformShape;
        extern Setting& platformSize;
        extern Setting& platformInvisible;
        extern Setting& platformSticky;

        extern Setting& gunHand;
        extern Setting& gunOrigin;
        extern Setting& gunDirection;
        extern Setting& gunStyle;
        extern Setting& gunWidth;
        extern Setting& gunPointer;
        extern Setting& gunOffset;
        extern Setting& gunColour;
        extern Setting& gunAnimate;

        extern Setting& espWidth;
        extern Setting& espRainbow;
        extern Setting& espRange;
        extern Setting& nightBrightness;
        extern Setting& lampBrightness;
        extern Setting& viewDistance;

        extern Setting& alarmRange;
        extern Setting& shieldRange;
        extern Setting& lootNameRange;
        extern Setting& radarRange;
        extern Setting& lootRange;
        extern Setting& quickButton;

        extern Setting& item;
        extern Setting& mob;
        extern Setting& prefab;
        extern Setting& vfx;
        extern Setting& itemHue;
        extern Setting& itemSaturation;
        extern Setting& itemSize;
        extern Setting& randomSmallest;
        extern Setting& randomLargest;
        extern Setting& itemAmount;
        extern Setting& launchSpeed;
        extern Setting& itemLimit;
        extern Setting& spawnSpeed;
        extern Setting& spawnAmount;
        extern Setting& projectile;
        extern Setting& projectileLimit;
        extern Setting& projectileLife;
        extern Setting& projectileSpeed;
        extern Setting& giveawayBags;
        extern Setting& giveawayItems;
        extern Setting& giveawayKind;
        extern Setting& moneyWorth;

        extern Setting& sellValue;

        extern Setting& ghostButton;
        extern Setting& fakeLag;
        extern Setting& spinSpeed;
        extern Setting& headTrick;
        extern Setting& blockKills;
        extern Setting& voiceKind;
        extern Setting& allowPushes;
        extern Setting& domainItem;
        extern Setting& domainColour;
        extern Setting& domainCount;
        extern Setting& domainRadius;
        extern Setting& domainSize;
        extern Setting& domainSpin;
        extern Setting& domainBackdrop;
        extern Setting& builderItem;
        extern Setting& builderColour;
        extern Setting& builderSize;
        extern Setting& builderGrid;
        extern Setting& builderLimit;
        extern Setting& builderSlot;
        extern Setting& builderRemove;
        extern Setting& holeRadius;
        extern Setting& holeCount;
        extern Setting& holeTime;
        extern Setting& holeBlast;
        extern Setting& strikeAmmo;
        extern Setting& strikePattern;
        extern Setting& strikeCount;
        extern Setting& strikeDelay;
        extern Setting& emoteButton;
        extern Setting& emoteHead;
        extern Setting& emoteTilt;
        extern Setting& emoteSounds;
        extern Setting& emoteHover;
        extern Setting& emoteHeight;
        extern Setting& showMenuUser;
        extern Setting& menuOnline;
        extern Setting& showMyCrown;
        extern Setting& botVoice;
        extern Setting& botHearMe;
        extern Setting& botTeleport;
        extern Setting& botMonsters;
        extern Setting& botBeef;
        extern Setting& botMost;
        extern Setting& botWait;

        extern Setting& lastCategory;
    }
}
