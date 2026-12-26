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

add_library(flite STATIC
        extern/flite/lang/cmu_us_rms/cmu_us_rms.c
        extern/flite/lang/cmu_us_rms/cmu_us_rms_cg.c
        extern/flite/lang/cmu_us_rms/cmu_us_rms_cg_durmodel.c
        extern/flite/lang/cmu_us_rms/cmu_us_rms_cg_f0_trees.c
        extern/flite/lang/cmu_us_rms/cmu_us_rms_cg_phonestate.c
        extern/flite/lang/cmu_us_rms/cmu_us_rms_cg_single_mcep_trees.c
        extern/flite/lang/cmu_us_rms/cmu_us_rms_cg_single_params.c
        extern/flite/lang/cmu_us_rms/cmu_us_rms_spamf0_accent.c
        extern/flite/lang/cmu_us_rms/cmu_us_rms_spamf0_accent_params.c
        extern/flite/lang/cmu_us_rms/cmu_us_rms_spamf0_phrase.c
        extern/flite/lang/cmulex/cmu_lex.c
        extern/flite/lang/cmulex/cmu_lex_data.c
        extern/flite/lang/cmulex/cmu_lex_entries.c
        extern/flite/lang/cmulex/cmu_lts_model.c
        extern/flite/lang/cmulex/cmu_lts_rules.c
        extern/flite/lang/cmulex/cmu_postlex.c
        extern/flite/lang/usenglish/us_aswd.c
        extern/flite/lang/usenglish/us_dur_stats.c
        extern/flite/lang/usenglish/us_durz_cart.c
        extern/flite/lang/usenglish/us_expand.c
        extern/flite/lang/usenglish/us_f0_model.c
        extern/flite/lang/usenglish/us_f0lr.c
        extern/flite/lang/usenglish/us_ffeatures.c
        extern/flite/lang/usenglish/us_gpos.c
        extern/flite/lang/usenglish/us_int_accent_cart.c
        extern/flite/lang/usenglish/us_int_tone_cart.c
        extern/flite/lang/usenglish/us_nums_cart.c
        extern/flite/lang/usenglish/us_phoneset.c
        extern/flite/lang/usenglish/us_phrasing_cart.c
        extern/flite/lang/usenglish/us_pos_cart.c
        extern/flite/lang/usenglish/us_text.c
        extern/flite/lang/usenglish/usenglish.c
        extern/flite/src/audio/au_none.c
        extern/flite/src/audio/au_streaming.c
        extern/flite/src/audio/audio.c
        extern/flite/src/cg/cst_cg.c
        extern/flite/src/cg/cst_cg_dump_voice.c
        extern/flite/src/cg/cst_cg_load_voice.c
        extern/flite/src/cg/cst_cg_map.c
        extern/flite/src/cg/cst_mlpg.c
        extern/flite/src/cg/cst_mlsa.c
        extern/flite/src/cg/cst_spamf0.c
        extern/flite/src/cg/cst_vc.c
        extern/flite/src/hrg/cst_ffeature.c
        extern/flite/src/hrg/cst_item.c
        extern/flite/src/hrg/cst_relation.c
        extern/flite/src/hrg/cst_utterance.c
        extern/flite/src/lexicon/cst_lexicon.c
        extern/flite/src/lexicon/cst_lts.c
        extern/flite/src/regex/cst_regex.c
        extern/flite/src/regex/regexp.c
        extern/flite/src/speech/cst_lpcres.c
        extern/flite/src/speech/cst_track.c
        extern/flite/src/speech/cst_wave.c
        extern/flite/src/speech/cst_wave_io.c
        extern/flite/src/speech/cst_wave_utils.c
        extern/flite/src/speech/g721.c
        extern/flite/src/speech/g72x.c
        extern/flite/src/speech/rateconv.c
        extern/flite/src/stats/cst_cart.c
        extern/flite/src/stats/cst_viterbi.c
        extern/flite/src/synth/cst_ffeatures.c
        extern/flite/src/synth/cst_phoneset.c
        extern/flite/src/synth/cst_synth.c
        extern/flite/src/synth/cst_utt_utils.c
        extern/flite/src/synth/cst_voice.c
        extern/flite/src/synth/flite.c
        extern/flite/src/utils/cst_alloc.c
        extern/flite/src/utils/cst_endian.c
        extern/flite/src/utils/cst_error.c
        extern/flite/src/utils/cst_features.c
        extern/flite/src/utils/cst_file_stdio.c
        extern/flite/src/utils/cst_mmap_none.c
        extern/flite/src/utils/cst_string.c
        extern/flite/src/utils/cst_tokenstream.c
        extern/flite/src/utils/cst_url.c
        extern/flite/src/utils/cst_val.c
        extern/flite/src/utils/cst_val_const.c
        extern/flite/src/utils/cst_val_user.c
        extern/flite/src/wavesynth/cst_clunits.c
        extern/flite/src/wavesynth/cst_sigpr.c
        extern/flite/src/wavesynth/cst_sts.c
        extern/flite/src/wavesynth/cst_units.c
)

target_include_directories(flite PUBLIC extern/flite/include PRIVATE extern/flite/lang/usenglish extern/flite/lang/cmulex)
target_compile_definitions(flite PRIVATE CST_NO_SOCKETS CST_AUDIO_NONE)
target_compile_options(flite PRIVATE -w -O2 -ffunction-sections -fdata-sections)

add_library(HamburburAC SHARED
        src/Main.cpp
        src/Core/Config.cpp
        src/Core/Core.cpp
        src/Game/Frozen.cpp
        src/Game/Game.cpp
        src/Game/Gun.cpp
        src/Game/NameList.cpp
        src/Game/Pose.cpp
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
        src/Mods/BotWalk.cpp
        src/Mods/Builder.cpp
        src/Mods/BurgerBot.cpp
        src/Mods/Domain.cpp
        src/Mods/Dumper.cpp
        src/Mods/EmoteWheel.cpp
        src/Mods/Emotes.cpp
        src/Mods/Experimental.cpp
        src/Mods/Giveaway.cpp
        src/Mods/Goop.cpp
        src/Mods/GoopStore.cpp
        src/Mods/HollowPurple.cpp
        src/Mods/ItemMods.cpp
        src/Mods/ItemWeight.cpp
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
        src/Mods/Rig.cpp
        src/Mods/RobotVoice.cpp
        src/Mods/Size.cpp
        src/Mods/Sound.cpp
        src/Mods/Ear.cpp
        src/Mods/Speech.cpp
        src/Mods/Survival.cpp
        src/Mods/Tags.cpp
        src/Mods/Travel.cpp
        src/Mods/Vision.cpp
        src/Mods/VoiceChanger.cpp
        src/Mods/Weapons.cpp
        src/Net/Link.cpp
        src/Net/Online.cpp
        src/Net/Socket.cpp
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

set(HAMBURBUR_BUILD 0 CACHE STRING "Release number, 0 turns the update message off")
set_source_files_properties(src/Net/Online.cpp PROPERTIES COMPILE_DEFINITIONS HAMBURBUR_BUILD=${HAMBURBUR_BUILD})

set_source_files_properties(assets/Assets.S PROPERTIES
        INCLUDE_DIRECTORIES ${CMAKE_CURRENT_SOURCE_DIR}/assets
        OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/menu.pack;${CMAKE_CURRENT_SOURCE_DIR}/assets/emotes.pack;${CMAKE_CURRENT_SOURCE_DIR}/assets/voice.pack"
)

target_include_directories(HamburburAC PRIVATE
        src/Core
        src/Game
        src/Menu
        src/Mods
        src/Net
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

target_link_libraries(HamburburAC PRIVATE android log EGL GLESv3 vulkan aaudio mediandk z BNM dobby flite)
target_link_options(HamburburAC PRIVATE -Wl,--no-undefined -Wl,--gc-sections -Wl,-z,max-page-size=16384)
