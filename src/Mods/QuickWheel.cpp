#include "QuickWheel.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "EmoteWheel.hpp"
#include "Game.hpp"
#include "Motion.hpp"
#include "Scene.hpp"
#include "Sound.hpp"

#include <array>
#include <cmath>
#include <exception>
#include <memory>
#include <string>
#include <vector>

namespace Hamburbur::QuickWheel {
    using namespace Game;

    namespace {
        constexpr float kStickReach = 0.6f;
        constexpr float kHandReach = 0.08f;
        constexpr float kDistance = 0.6f;
        constexpr float kDegrees = 57.29578f;
        constexpr float kTurnAway = 60.0f;
        constexpr double kPageDelay = 0.35;

        Mod* quick = nullptr;
        std::unique_ptr<EmoteWheel> wheel;
        int wheelTheme = -1;
        std::vector<Mod*> entries;
        bool open = false;
        int page = 0;
        int selected = -1;
        float facing = 0.0f;
        double nextPage = 0.0;
        Vector3 handStart;

        float Heading() {
            const Vector3 forward = player->Head()->GetForward();
            return std::atan2(forward.x, forward.z) * kDegrees;
        }

        int Pages() { return std::max((static_cast<int>(entries.size()) + EmoteWheel::kSlots - 1) / EmoteWheel::kSlots, 1); }

        Mod* Entry(int slot) {
            const int index = page * EmoteWheel::kSlots + slot;
            return slot >= 0 && index < static_cast<int>(entries.size()) ? entries[index] : nullptr;
        }

        void Collect() {
            entries.clear();
            const auto add = [](bool favourites) {
                for (const auto& mod : Registry::Mods()) {
                    if (mod.get() == quick || !mod->available.load() || mod->favourite.load() != favourites) continue;
                    if (favourites || mod->enabled.load()) entries.push_back(mod.get());
                }
            };
            add(true);
            add(false);
        }

        void ShowPage() {
            std::array<std::string, EmoteWheel::kSlots> names;
            for (int i = 0; i < EmoteWheel::kSlots; ++i) {
                if (const Mod* mod = Entry(i)) names[i] = mod->enabled.load() ? mod->name + " (On)" : mod->name;
            }
            const std::string title = Pages() > 1 ? "Quick Wheel " + std::to_string(page + 1) + "/" + std::to_string(Pages()) : "Quick Wheel";
            wheel->SetPage(title, names);
            selected = -1;
        }

        Vector3 HandOffset() {
            return Scene::Turn(Scene::Euler(0.0f, -facing, 0.0f), player->RightHand()->GetPosition() - player->Head()->GetPosition());
        }

        void Open() {
            Collect();
            if (entries.empty()) {
                Runtime::Notify("Quick Wheel", "Hold grip on your menu hand and touch a mod to add it here");
                return;
            }
            if (wheel && (!wheel->Alive() || wheelTheme != Options::theme.Int())) wheel.reset();
            if (!wheel) {
                const Color colour = ThemeColour();
                wheel = std::make_unique<EmoteWheel>(std::array<float, 3>{colour.r, colour.g, colour.b}, "Cancel");
                wheelTheme = Options::theme.Int();
            }
            open = true;
            page = std::min(page, Pages() - 1);
            nextPage = 0.0;
            facing = Heading();
            handStart = HandOffset();
            wheel->SetActive(true);
            ShowPage();
        }

        void Close() {
            open = false;
            if (wheel && wheel->Alive()) wheel->SetActive(false);
            else wheel.reset();
        }

        int Pointed() {
            float x = input.rightX;
            float y = input.rightY;
            if (std::hypot(x, y) < kStickReach) {
                const Vector3 moved = HandOffset() - handStart;
                x = moved.x;
                y = moved.y;
                if (std::hypot(x, y) < kHandReach) return -1;
            }
            const int slot = (static_cast<int>(std::lround(std::atan2(x, y) * kDegrees / 45.0f)) + EmoteWheel::kSlots) % EmoteWheel::kSlots;
            return Entry(slot) ? slot : -1;
        }

        void Move() {
            const double now = Runtime::Now();
            const float heading = Heading();
            if (std::fabs(std::remainder(heading - facing, 360.0f)) > kTurnAway) facing = heading;
            const Quaternion turn = Scene::Euler(0.0f, facing, 0.0f);
            wheel->SetPlace(player->Head()->GetPosition() + Scene::Turn(turn, {0.0f, -0.05f, kDistance}), turn, 1.0f);
            if (std::fabs(input.leftX) > 0.7f && Pages() > 1 && now >= nextPage) {
                page = (page + (input.leftX > 0.0f ? 1 : Pages() - 1)) % Pages();
                nextPage = now + kPageDelay;
                ShowPage();
            }
            const int slot = Pointed();
            if (slot == selected) return;
            selected = slot;
            wheel->Select(slot);
            Scene::Vibrate(false, 0.15f, 0.02f);
        }

        void Run() {
            bool Buttons::*buttons[] = {&Buttons::leftStick, &Buttons::rightStick, &Buttons::x, &Buttons::a};
            bool Buttons::*picked = buttons[Options::quickButton.Int()];
            const bool held = input.now.*picked && quick->enabled.load();
            if (input.Pressed(picked) && held && !open) Open();
            if (!open) return;
            if (!wheel || !wheel->Alive()) {
                Close();
                return;
            }
            if (held) {
                Move();
            } else {
                if (Mod* mod = Entry(selected)) Runtime::Press(*mod);
                Sound::Pressed();
                Close();
            }
            input.now.*picked = false;
            input.leftX = 0.0f;
            input.leftY = 0.0f;
            input.rightX = 0.0f;
            input.rightY = 0.0f;
        }

        void WarnAboutButton() {
            constexpr const char* kUsers[] = {"Rewind", "Home Trip", "Dash", "Jump Button"};
            const char* user = kUsers[Options::quickButton.Int()];
            for (const auto& mod : Registry::Mods()) {
                if (mod->name == user && mod->enabled.load()) Runtime::Notify("Quick Wheel", std::string(user) + " uses the same button, pick another in Mod Settings");
            }
        }
    }

    void Tick() {
        try {
            Run();
        } catch (const std::exception& error) {
            Close();
            quick->enabled = false;
            Runtime::Notify("Quick Wheel stopped", error.what());
        }
    }

    void Register() {
        quick = &Registry::AddToggle(Category::kSelf, "Quick Wheel", "Hold the left stick in, point at a favorite mod and let go to switch it", [] {}, WarnAboutButton);
    }
}
