#include <android/log.h>
#include <jni.h>

#include <BNM/Loading.hpp>

#include "Core.hpp"
#include "Game.hpp"
#include "Experimental.hpp"
#include "Giveaway.hpp"
#include "HandMenu.hpp"
#include "Kits.hpp"
#include "Labels.hpp"
#include "Loot.hpp"
#include "MenuUsers.hpp"
#include "MenuState.hpp"
#include "Mods.hpp"
#include "AirStrike.hpp"
#include "BlackHole.hpp"
#include "Builder.hpp"
#include "BurgerBot.hpp"
#include "Domain.hpp"
#include "Dumper.hpp"
#include "Emotes.hpp"
#include "HollowPurple.hpp"
#include "ItemMods.hpp"
#include "Monsters.hpp"
#include "NameList.hpp"
#include "QuickWheel.hpp"
#include "Protection.hpp"
#include "Socket.hpp"
#include "SpawnGuard.hpp"
#include "Travel.hpp"
#include "Weapons.hpp"
#include "Sound.hpp"
#include "Speech.hpp"
#include "XrControllerState.hpp"
#include "XrHook.hpp"

namespace {
    using namespace Hamburbur;

    void (*oldUpdate)(Game::Player*, void*) = nullptr;
    bool configLoaded = false;
    HandMenu::Buttons handButtons;

    bool UsesHandMenu() { return Options::menuStyle.Int() == 0; }

    bool Playable(Game::Player* instance) {
        const auto alive = [](auto* object) { return object && object->Alive(); };
        return alive(instance) && alive(instance->Rigid()) && alive(instance->Head()) && alive(instance->Body()) &&
               alive(instance->LeftHand()) && alive(instance->RightHand());
    }

    void ShareInput() {
        Game::Input& input = Game::input;
        input.Read(MenuState::cursorOnPanel.load());
        bool Game::Buttons::*buttons[] = {&Game::Buttons::y, &Game::Buttons::x, &Game::Buttons::b, &Game::Buttons::a};
        const auto menuButton = buttons[Options::menuButton.Int()];
        const bool hand = UsesHandMenu();
        handButtons.menu = input.now.*menuButton;
        handButtons.menuGrip = Options::rightHanded.On() ? input.now.rightGrip : input.now.leftGrip;
        GameInputState::a_button = !hand && handButtons.menu;
        input.now.*menuButton = false;
        GameInputState::left_trigger = input.rawLeftTrigger;
        GameInputState::right_trigger = input.rawRightTrigger;
        GameInputState::right_grip = input.rawRightGrip;
        GameInputState::right_stick_y = input.rightY;
    }

    void ShareMenuState() {
        MenuState::panelAllowed = !UsesHandMenu();
        MenuState::scale = Options::menuSize.Float();
        MenuState::rightHanded = Options::rightHanded.On();
        MenuState::holdToOpen = !Options::toggleMenu.On();
        bool wanted = !Runtime::Toasts().empty();
        if (!wanted && Options::arrayList.On()) {
            for (const auto& mod : Registry::Mods()) wanted = wanted || mod->enabled.load();
        }
        MenuState::hudWanted = wanted;
    }

    void TickHandMenu() {
        if (!UsesHandMenu()) {
            HandMenu::Close();
            return;
        }
        std::string reason = "unknown error";
        try {
            HandMenu::Tick(handButtons);
            return;
        } catch (const std::exception& error) {
            reason = error.what();
        } catch (...) {
        }
        HandMenu::Close();
        Options::menuStyle.Set(1.0f);
        Runtime::Notify("Hand menu failed, using the laser panel", reason);
    }

    void ReportCost(double start, double inputEnd, double menuStart, bool newFrame) {
        static double total = 0.0;
        static double input = 0.0;
        static double menu = 0.0;
        static double since = start;
        static int frames = 0;
        static int steps = 0;
        const double end = Runtime::Now();
        total += end - start;
        input += inputEnd - start;
        menu += end - menuStart;
        frames += newFrame;
        ++steps;
        if (end - since < 5.0 || frames == 0) return;
        __android_log_print(ANDROID_LOG_INFO, "Hamburbur", "mod cost: %.2f ms a frame, input %.2f ms, menu %.2f ms, %.1f steps a frame",
                            total * 1000.0 / frames, input * 1000.0 / frames, menu * 1000.0 / frames, static_cast<double>(steps) / frames);
        total = 0.0;
        input = 0.0;
        menu = 0.0;
        since = end;
        frames = 0;
        steps = 0;
    }

    void NewUpdate(Game::Player* instance, void* method) {
        oldUpdate(instance, method);
        static int lastFrame = -1;
        const int frame = ::Time::GetFrameCount();
        const bool newFrame = frame != lastFrame;
        lastFrame = frame;
        const double start = Runtime::Now();
        if (newFrame) {
            ShareInput();
            ShareMenuState();
        } else {
            Game::input.before = Game::input.now;
        }
        const double inputEnd = Runtime::Now();
        if (!Playable(instance)) return;
        Game::player = instance;
        if (!configLoaded) {
            configLoaded = true;
            Runtime::CheckSupport();
            Config::Load(0);
            Runtime::Notify("Hamburbur.AC", "Loaded, open with " + Options::menuButton.Text());
            Runtime::Notify("Credits", "Port by Silly, mods by Rain.lol, Hamburbur by ZlothY");
        }
        Travel::Tick();
        Emotes::Tick(handButtons.menu, newFrame);
        if (newFrame) QuickWheel::Tick();
        Runtime::Tick();
        HollowPurple::Tick();
        ItemMods::Tick();
        Giveaway::Tick();
        Monsters::Tick();
        SpawnGuard::Tick();
        Domain::Tick();
        Builder::Tick();
        BlackHole::Tick();
        AirStrike::Tick();
        BurgerBot::Tick();
        Loot::Tick();
        Kits::Tick();
        Experimental::Tick();
        MenuUsers::Tick();
        Labels::Tick();
        const double menuStart = Runtime::Now();
        if (newFrame) {
            TickHandMenu();
            Mods::UpdatePlayers();
            NameList::Tick();
            Dumper::Tick();
        }
        ReportCost(start, inputEnd, menuStart, newFrame);
    }

    void OnLoaded() {
        const BNM::Class locomotion = Game::Find("GorillaLocomotion");
        if (!locomotion.IsValid()) return;
        auto update = locomotion.GetMethod("FixedUpdate", 0);
        if (!update.IsValid()) update = locomotion.GetMethod("Update", 0);
        if (!update.IsValid()) return;
        BNM::InvokeHook(update, NewUpdate, oldUpdate);
        Weapons::InstallHooks();
        Protection::InstallHooks();
        Sound::InstallHooks();
        Speech::InstallHooks();
        Emotes::InstallHooks();
    }
}

extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void*) {
    JNIEnv* env = nullptr;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) return JNI_ERR;
    Net::UseJava(vm);
    Mods::Register();
    XrHook::EnsureInstalled();
    BNM::Loading::AddOnLoadedEvent(OnLoaded);
    BNM::Loading::TryLoadByJNI(env);
    return JNI_VERSION_1_6;
}
