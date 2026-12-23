cmake_minimum_required(VERSION 3.18...3.31)

project(HamburburAC C CXX ASM)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_CXX_MODULE_STD OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
add_compile_options("-ffile-prefix-map=${CMAKE_SOURCE_DIR}/=")

set(DOBBY_DEBUG OFF CACHE INTERNAL "" FORCE)
set(DOBBY_GENERATE_SHARED OFF CACHE INTERNAL "" FORCE)
add_subdirectory(extern/Dobby dobby)

add_library(BNM STATIC
        extern/BNM-Android/src/Class.cpp
        extern/BNM-Android/src/ClassesManagement.cpp
        extern/BNM-Android/src/Coroutine.cpp
        extern/BNM-Android/src/Defaults.cpp
        extern/BNM-Android/src/Delegates.cpp
        extern/BNM-Android/src/EventBase.cpp
        extern/BNM-Android/src/Exceptions.cpp
        extern/BNM-Android/src/FieldBase.cpp
        extern/BNM-Android/src/Hooks.cpp
        extern/BNM-Android/src/Image.cpp
        extern/BNM-Android/src/Internals.cpp
        extern/BNM-Android/src/Loading.cpp
        extern/BNM-Android/src/MethodBase.cpp
        extern/BNM-Android/src/MonoStructures.cpp
        extern/BNM-Android/src/PropertyBase.cpp
        extern/BNM-Android/src/UnityStructures.cpp
        extern/BNM-Android/src/Utils.cpp
)

target_include_directories(BNM PUBLIC
        extern/BNM-Android/include
        extern/BNM-Android/external/include
        extern/BNM-Android/external
        extern/BNM-Android/external/utf8
        extern/BNM-Android/src/private
        extern/Dobby/include
)

add_library(HamburburAC SHARED
        src/Main.cpp
        src/Core/Config.cpp
        src/Core/Core.cpp
        src/Game/Frozen.cpp
        src/Game/Game.cpp
        src/Game/Gun.cpp
        src/Game/NameList.cpp
        src/Game/SpawnGuard.cpp
        src/Game/XRInput.cpp
        src/Menu/HandMenu.cpp
        src/Menu/Labels.cpp
        src/Menu/Model.cpp
        src/Menu/Pack.cpp
        src/Menu/Pages.cpp
        src/Menu/Scene.cpp
        src/Mods/AirStrike.cpp
        src/Mods/BlackHole.cpp
        src/Mods/BotBrain.cpp
        src/Mods/BotTalk.cpp
        src/Mods/Builder.cpp
        src/Mods/BurgerBot.cpp
        src/Mods/Domain.cpp
        src/Mods/EmoteWheel.cpp
        src/Mods/Emotes.cpp
        src/Mods/HollowPurple.cpp
        src/Mods/ItemMods.cpp
        src/Mods/Kits.cpp
        src/Mods/Loot.cpp
        src/Mods/MenuUsers.cpp
        src/Mods/Mods.cpp
        src/Mods/Monsters.cpp
        src/Mods/Movement.cpp
        src/Mods/Prefabs.cpp
        src/Mods/Projectiles.cpp
        src/Mods/Protection.cpp
        src/Mods/QuickWheel.cpp
        src/Mods/RobotVoice.cpp
        src/Mods/Sound.cpp
        src/Mods/Speech.cpp
        src/Mods/Survival.cpp
        src/Mods/Tags.cpp
        src/Mods/Travel.cpp
        src/Mods/Vision.cpp
        src/Mods/Weapons.cpp
        src/Overlay/XrHands.cpp
        src/Overlay/XrHook.cpp
        src/Overlay/XrMenuBridge.cpp
        src/Overlay/XrOverlay.cpp
        assets/Assets.S
        extern/imgui/imgui.cpp
        extern/imgui/imgui_draw.cpp
        extern/imgui/imgui_tables.cpp
        extern/imgui/imgui_widgets.cpp
        extern/imgui/backends/imgui_impl_opengl3.cpp
        extern/imgui/backends/imgui_impl_vulkan.cpp
)

set_source_files_properties(assets/Assets.S PROPERTIES
        INCLUDE_DIRECTORIES ${CMAKE_CURRENT_SOURCE_DIR}/assets
        OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/menu.pack;${CMAKE_CURRENT_SOURCE_DIR}/assets/emotes.pack;${CMAKE_CURRENT_SOURCE_DIR}/assets/voice.pack"
)

target_include_directories(HamburburAC PRIVATE
        src/Core
        src/Game
        src/Menu
        src/Mods
        src/Overlay
        extern/json
        extern/imgui
        extern/imgui/backends
        extern/openxr/include
)

target_compile_definitions(HamburburAC PRIVATE
        IMGUI_ENABLE_STB_TRUETYPE
        IMGUI_DISABLE_DEFAULT_SHELL_FUNCTIONS
        XR_USE_PLATFORM_ANDROID=1
        XR_USE_GRAPHICS_API_OPENGL_ES=1
        XR_USE_GRAPHICS_API_VULKAN=1
)

target_link_libraries(HamburburAC PRIVATE android log EGL GLESv3 vulkan aaudio mediandk z BNM dobby)
target_link_options(HamburburAC PRIVATE -Wl,--no-undefined -Wl,--gc-sections -Wl,-z,max-page-size=16384)
