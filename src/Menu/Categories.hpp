#pragma once

namespace Hamburbur::Category {
    inline constexpr const char* kTop = "Main";

    inline constexpr const char* kMovement = "Movement";
    inline constexpr const char* kFlying = "Flying";
    inline constexpr const char* kSpeed = "Speed";
    inline constexpr const char* kClimbing = "Climbing";

    inline constexpr const char* kTeleport = "Teleport";
    inline constexpr const char* kWaypoints = "Waypoints";
    inline constexpr const char* kPlaces = "Places";
    inline constexpr const char* kPlayers = "Players";

    inline constexpr const char* kSelf = "Yourself";
    inline constexpr const char* kRig = "Rig";
    inline constexpr const char* kVisual = "Visual";

    inline constexpr const char* kItems = "Items";
    inline constexpr const char* kItemList = "Item List";
    inline constexpr const char* kKit = "Item Kit";
    inline constexpr const char* kSpawnItems = "Spawn Items";
    inline constexpr const char* kEditItems = "Edit Items";
    inline constexpr const char* kBuilder = "Builder";

    inline constexpr const char* kMonsters = "Monsters";
    inline constexpr const char* kMonsterList = "Monster List";

    inline constexpr const char* kPrefabs = "Prefabs";
    inline constexpr const char* kPrefabList = "Prefab List";

    inline constexpr const char* kWeapons = "Weapons";
    inline constexpr const char* kHeldWeapons = "Held Weapons";
    inline constexpr const char* kProjectiles = "Projectiles";

    inline constexpr const char* kFun = "Fun";
    inline constexpr const char* kEmotes = "Emotes";
    inline constexpr const char* kSoundBoard = "Sound Board";

    inline constexpr const char* kBurgerBot = "Burger Bot";

    inline constexpr const char* kExperimental = "Experimental";

    inline constexpr const char* kMenuUsers = "Menu Users";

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
            {kPlaces, kTeleport},
            {kPlayers, kTeleport},
            {kSelf, kTop},
            {kRig, kTop},
            {kVisual, kTop},
            {kItems, kTop},
            {kItemList, kItems},
            {kKit, kItems},
            {kSpawnItems, kItems},
            {kEditItems, kItems},
            {kBuilder, kItems},
            {kMonsters, kTop},
            {kMonsterList, kMonsters},
            {kPrefabs, kTop},
            {kPrefabList, kPrefabs},
            {kWeapons, kTop},
            {kHeldWeapons, kWeapons},
            {kProjectiles, kWeapons},
            {kFun, kTop},
            {kEmotes, kTop},
            {kSoundBoard, kTop},
            {kBurgerBot, kTop},
            {kExperimental, kTop},
            {kMenuUsers, kTop},
    };

    inline constexpr const char* kMenuSettingGroups[] = {"Menu", "Color", "Animation", "Sound", "Notification", "Laser Panel"};
}
