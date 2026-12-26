#pragma once

namespace Hamburbur::Category {
    inline constexpr const char* kTop = "Main";

    inline constexpr const char* kMovement = "Movement";
    inline constexpr const char* kFlying = "Flying";
    inline constexpr const char* kSpeed = "Speed";
    inline constexpr const char* kClimbing = "Climbing";

    inline constexpr const char* kTeleport = "Teleport";
    inline constexpr const char* kWaypoints = "Waypoints";
    inline constexpr const char* kPlayers = "Players";

    inline constexpr const char* kOnline = "Online";

    inline constexpr const char* kSelf = "Yourself";
    inline constexpr const char* kRig = "Rig";

    inline constexpr const char* kVisual = "Visual";
    inline constexpr const char* kEsp = "ESP";

    inline constexpr const char* kItems = "Items";
    inline constexpr const char* kSpawnItems = "Spawn Items";
    inline constexpr const char* kItemList = "Item List";
    inline constexpr const char* kKit = "Item Kit";
    inline constexpr const char* kBags = "Bags";
    inline constexpr const char* kEditItems = "Edit Items";
    inline constexpr const char* kLoot = "Loot";
    inline constexpr const char* kBuilder = "Builder";
    inline constexpr const char* kGoop = "Goop Builds";
    inline constexpr const char* kPrefabs = "Prefabs";
    inline constexpr const char* kPrefabList = "Prefab List";

    inline constexpr const char* kMonsters = "Monsters";
    inline constexpr const char* kMonsterList = "Monster List";

    inline constexpr const char* kWeapons = "Weapons";
    inline constexpr const char* kHeldWeapons = "Held Weapons";
    inline constexpr const char* kPowers = "Powers";

    inline constexpr const char* kFun = "Fun";
    inline constexpr const char* kEmotes = "Emotes";
    inline constexpr const char* kSoundBoard = "Sound Board";

    inline constexpr const char* kBurgerBot = "Burger Bot";

    inline constexpr const char* kExperimental = "Experimental";

    struct Place {
        const char* name;
        const char* parent;
    };

    inline constexpr Place kLayout[] = {
            {kMovement, kTop},
            {kFlying, kMovement},
            {kSpeed, kMovement},
            {kClimbing, kMovement},
            {kTeleport, kTop},
            {kWaypoints, kTeleport},
            {kPlayers, kTeleport},
            {kSelf, kTop},
            {kRig, kSelf},
            {kVisual, kTop},
            {kEsp, kVisual},
            {kItems, kTop},
            {kSpawnItems, kItems},
            {kItemList, kSpawnItems},
            {kKit, kItems},
            {kBags, kItems},
            {kEditItems, kItems},
            {kLoot, kItems},
            {kBuilder, kItems},
            {kGoop, kItems},
            {kPrefabs, kItems},
            {kPrefabList, kPrefabs},
            {kMonsters, kTop},
            {kMonsterList, kMonsters},
            {kWeapons, kTop},
            {kHeldWeapons, kWeapons},
            {kPowers, kWeapons},
            {kFun, kTop},
            {kEmotes, kFun},
            {kSoundBoard, kFun},
            {kBurgerBot, kTop},
            {kOnline, kTop},
            {kExperimental, kTop},
    };

    inline constexpr const char* kOrder[] = {
            "Stick Walk", "Jump Button", "Glider", "Soft Landing", "Web Shooters", "Noclip", "Gravity Modifier",
            "Joystick Fly", "Head Fly", "Velo Fly", "Iron Man", "Up & Down", "Fly Towards Gun",
            "Speed Boost", "Grip Speed Boost", "No Item Weight", "Dash", "Pull Mod", "Slow Time", "Time Changer",
            "Climb Anywhere", "Platforms", "Frozone", "Spider Walk", "Wall Assist", "No Slip",
            "Teleport Gun", "Ender Pearl", "Home Trip", "Go Back", "Rewind", "Unstuck", "Void Rescue",
            "Show Waypoints", "Menu User Markers",
            "RPC Blocker", "Size Changer", "Voice Changer", "Long Arms", "Quick Wheel", "Punch Mod", "Give Self Money",
            "Ghost Monkey", "Invisible", "Rig Gun", "Grab Rig", "Fake Lag", "Spin Bot", "Head Trick",
            "Night Vision", "Head Lamp", "Wrist Info", "Performance Mode",
            "Radar", "Player Names", "Player Boxes", "Player Tracers", "Loot Names", "Monster Names", "Monster Boxes", "Monster Tracers", "Breadcrumb Trail",
            "Recall Item", "Bring My Items", "Item Finder",
            "Spawn Item", "Item Gun", "Item Launcher", "Picked Item Batch", "Item Rain",
            "Random Item", "Random Item Gun", "Random Item Launcher", "Random Item Batch",
            "Giveaway Bags", "Money Bags",
            "Resize Held Item", "Color Held Item", "Randomize Held Item", "Reset Held Item", "Duplicate Held Item",
            "Stick Item Editor", "Rainbow Held Item",
            "Resize Spawned Items", "Color Spawned Items", "Randomize Spawned Items", "Randomize My Items",
            "Loot Gun", "Gather Loot", "Send Nearby Loot", "Auto Send Loot",
            "Builder Mode", "Undo Block", "Clear Build", "Save Build", "Load Build",
            "Spawn Goop Build",
            "Spawn Prefab", "Prefab Gun", "Prefab Delete Gun", "Delete Last Prefab", "Delete All Prefabs", "Unblock Crashed Spawns",
            "Spawn Monster", "Monster Gun", "Monster Shield", "Monster Alarm", "Freeze Monsters", "Kill All Monsters", "Rainbow Monsters",
            "Projectile Gun", "Spawn Projectiles",
            "Infinite Ammo", "Rapid Fire", "No Gun Cooldown", "No Shotgun Cooldown", "No Recoil", "No Laser Overheat", "Infinite Laser Range",
            "Air Strike", "Hollow Purple", "Item Domain", "Item Black Hole",
            "Hand Effects", "Effect Gun", "Sound Button", "Blank Gun",
            "Emote Wheel", "Stop Emote",
            "Burger Bot", "Voice Control", "Test Voice",
            "Bot Movement", "Bag Of Held Item", "Item Kit Bag", "Increase Sell Value", "Sell From Anywhere", "Il2Cpp Dump",
    };

    inline constexpr const char* kMenuSettingGroups[] = {"Menu", "Color", "Animation", "Sound", "Notification", "Laser Panel"};

    inline constexpr Place kModSettingGroups[] = {
            {"Movement", ""},
            {"Platform", "Movement"},
            {"Teleport", ""},
            {"Yourself", ""},
            {"Visual", ""},
            {"Item", ""},
            {"Spawning", "Item"},
            {"Bag", "Item"},
            {"Builder", "Item"},
            {"Monster", ""},
            {"Gun", ""},
            {"Power", ""},
            {"Air Strike", "Power"},
            {"Domain", "Power"},
            {"Black Hole", "Power"},
            {"Emotes", ""},
            {"Burger Bot", ""},
            {"Experimental", ""},
    };

    inline constexpr Place kSettingsOf[] = {
            {kMovement, "Movement"},
            {kTeleport, "Teleport"},
            {kSelf, "Yourself"},
            {kRig, "Yourself"},
            {kVisual, "Visual"},
            {kEsp, "Visual"},
            {kItems, "Item"},
            {kSpawnItems, "Item"},
            {kBags, "Bag"},
            {kEditItems, "Item"},
            {kLoot, "Item"},
            {kBuilder, "Builder"},
            {kPrefabs, "Spawning"},
            {kMonsters, "Monster"},
            {kWeapons, "Spawning"},
            {kPowers, "Power"},
            {kEmotes, "Emotes"},
            {kExperimental, "Experimental"},
    };
}
