#include "Rig.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"
#include "Gun.hpp"
#include "LinePool.hpp"
#include "Motion.hpp"
#include "Pose.hpp"
#include "Scene.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace Hamburbur::Rig {
    using namespace Game;

    namespace {
        constexpr const char* kGhost = "Ghost Monkey";
        constexpr const char* kInvisible = "Invisible";
        constexpr const char* kGun = "Rig Gun";
        constexpr const char* kCarry = "Grab Rig";
        constexpr const char* kLag = "Fake Lag";
        constexpr double kTap = 0.3;
        constexpr int kMenuButtons[] = {-1, 3, 2, 1};
        constexpr double kFresh = 1.0;
        constexpr float kHeadHeight = 0.8f;
        constexpr float kLowestHead = 0.3f;
        constexpr float kFloorReach = 3.0f;
        constexpr float kCarryHeight = 0.1f;
        constexpr std::size_t kParts = 6;
        const Vector3 kAway(0.0f, -99999.0f, 0.0f);

        enum Part { Head, Body, LeftHand, RightHand, LeftController, RightController };
        enum class Mode { Normal, Frozen, Away, Placed, Late };

        struct Pose {
            std::array<Vector3, kParts> positions;
            std::array<Quaternion, kParts> rotations;
        };

        struct Slot {
            int position;
            int rotation;
        };

        Mode mode = Mode::Normal;
        bool paused = false;
        bool spinning = false;
        bool trick = false;
        bool changed = false;
        std::optional<Pose> held;
        std::optional<Vector3> spot;
        double heldAt = 0.0;
        double sentAt = 0.0;
        double pressedAt = -1.0;
        Pose sent;
        Gun gun;
        LinePool outline;

        std::array<Slot, kParts> Slots() {
            const PoseOffsets& o = PoseLayout();
            return {{{o.headPosition, o.headRotation}, {o.bodyPosition, o.bodyRotation},
                     {o.handPositions[0], o.handRotations[0]}, {o.handPositions[1], o.handRotations[1]},
                     {o.controllerPositions[0], o.controllerRotations[0]}, {o.controllerPositions[1], o.controllerRotations[1]}}};
        }

        Pose Read(std::uint8_t* data) {
            Pose pose;
            const auto slots = Slots();
            for (std::size_t i = 0; i < kParts; ++i) {
                pose.positions[i] = slots[i].position >= 0 ? At<Vector3>(data, slots[i].position) : pose.positions[Head];
                pose.rotations[i] = slots[i].rotation >= 0 ? At<Quaternion>(data, slots[i].rotation) : pose.rotations[Head];
            }
            return pose;
        }

        void Write(std::uint8_t* data, const Pose& pose) {
            const auto slots = Slots();
            for (std::size_t i = 0; i < kParts; ++i) {
                if (slots[i].position >= 0) At<Vector3>(data, slots[i].position) = pose.positions[i];
                if (slots[i].rotation >= 0) At<Quaternion>(data, slots[i].rotation) = pose.rotations[i];
            }
        }

        bool Same(const Quaternion& a, const Quaternion& b) { return a.x == b.x && a.y == b.y && a.z == b.z && a.w == b.w; }

        void MoveHead(Pose& pose, Vector3 place) {
            const Vector3 offset = place - pose.positions[Head];
            for (Vector3& position : pose.positions) position += offset;
        }

        void Turn(Pose& pose, const Quaternion& turn) {
            const Vector3 head = pose.positions[Head];
            for (std::size_t i = 0; i < kParts; ++i) {
                pose.positions[i] = head + Scene::Turn(turn, pose.positions[i] - head);
                pose.rotations[i] = turn * pose.rotations[i];
            }
        }

        float Spin(double now) { return static_cast<float>(std::fmod(now * Options::spinSpeed.Float(), 360.0)); }

        Quaternion HeadTrick(double now) {
            const auto t = static_cast<float>(std::fmod(now, 1000.0));
            switch (Options::headTrick.Int()) {
                case 1: return Scene::Euler(0.0f, 180.0f, 0.0f);
                case 2: return Scene::Euler(0.0f, 0.0f, 180.0f);
                case 3: return Scene::Euler(std::sin(t * 41.0f) * 20.0f, std::sin(t * 53.0f) * 30.0f, std::sin(t * 37.0f) * 20.0f);
                default: return Scene::Euler(0.0f, Spin(now), 0.0f);
            }
        }

        bool Moved() { return mode != Mode::Normal && !paused && (mode != Mode::Placed || spot); }

        void Start(Mode next) {
            changed = false;
            mode = next;
            paused = false;
            pressedAt = -1.0;
            held.reset();
            spot.reset();
        }

        void Stop() {
            Start(Mode::Normal);
            outline.Clear();
        }

        bool Tapped() {
            constexpr bool Buttons::*kButtons[] = {nullptr, &Buttons::a, &Buttons::b, &Buttons::x};
            const auto button = kButtons[Options::ghostButton.Int()];
            if (!button) return false;
            const double now = Runtime::Now();
            if (input.Pressed(button)) pressedAt = now;
            if (input.now.*button || pressedAt < 0.0) return false;
            const bool quick = now - pressedAt < kTap;
            pressedAt = -1.0;
            return quick;
        }

        void Switch(const char* name, const char* on) {
            if (!Tapped()) return;
            paused = !paused;
            held.reset();
            Scene::Vibrate(false, 0.4f, 0.05f);
            Runtime::Notify(name, paused ? "Your body is back on you" : on);
        }

        void WarnAboutButton(const char* name) {
            if (Options::menuButton.Int() == kMenuButtons[Options::ghostButton.Int()]) Runtime::Notify(name, "The Ghost Button opens the menu, pick another in Yourself Settings");
        }

        void Outline() {
            outline.Begin();
            if (Moved() && changed && Runtime::Now() - sentAt < kFresh) {
                const Color colour = ThemeColour();
                outline.Draw({sent.positions[LeftHand], sent.positions[Head], sent.positions[RightHand]}, colour);
                outline.Draw({sent.positions[Head], sent.positions[Body]}, colour);
            }
            outline.End();
        }

        float HeadHeight() {
            RaycastHit floor;
            const bool found = FindWall(player->Head()->GetPosition(), kDown, floor, kFloorReach);
            return std::max(found ? floor.distance : kHeadHeight * player->Scale(), kLowestHead);
        }

        void Ghost() {
            Switch(kGhost, "Your body stays here");
            Outline();
        }

        void Aim() {
            gun.Tick(-1.0f, [](const RaycastHit& hit) { spot = hit.point + kUp * HeadHeight(); });
            Outline();
        }

        void Carry() {
            if (input.now.rightGrip) spot = player->RightHand()->GetPosition() + kUp * (kCarryHeight * player->Scale());
            Outline();
        }

        std::vector<std::string> Others(const char* name, std::vector<std::string> names = {}) {
            for (const char* other : {kGhost, kInvisible, kGun, kCarry, kLag}) if (std::string(other) != name) names.push_back(other);
            return names;
        }
    }

    bool Active() { return Moved() || spinning || trick; }

    bool Sent(std::uint8_t* data) {
        if (!changed || !Active()) return false;
        const PoseOffsets& offsets = PoseLayout();
        return At<Vector3>(data, offsets.headPosition) == sent.positions[Head] && Same(At<Quaternion>(data, offsets.headRotation), sent.rotations[Head]);
    }

    void Change(std::uint8_t* data) {
        if (!Active()) {
            changed = false;
            return;
        }
        const double now = Runtime::Now();
        Pose pose = Read(data);
        if (Moved()) {
            const bool late = mode == Mode::Late && now - heldAt >= Options::fakeLag.Float();
            if (!held || late) {
                held = pose;
                heldAt = now;
            }
            if (mode == Mode::Frozen || mode == Mode::Late) pose = *held;
            if (mode == Mode::Away) MoveHead(pose, kAway);
            if (mode == Mode::Placed) MoveHead(pose, *spot);
        }
        if (spinning) Turn(pose, Scene::Euler(0.0f, Spin(now), 0.0f));
        if (trick) pose.rotations[Head] = pose.rotations[Head] * HeadTrick(now);
        Write(data, pose);
        sent = pose;
        sentAt = now;
        changed = true;
    }

    void Register() {
        using namespace Registry;
        const auto supported = [] { return PoseLayout().Ready() && HasMethod("NetPlayer", "UpdateFromInput", 1); };
        const auto add = [&](const char* name, const char* description, std::function<void()> update, std::function<void()> on, std::function<void()> off,
                             std::vector<std::string> incompatible = {}) {
            AddToggle(Category::kRig, name, description, std::move(update), std::move(on), std::move(off), std::move(incompatible)).supported = supported;
        };
        add(kGhost, "Leaves your body frozen where you are while you walk out of it, tap A to switch", Ghost, [] {
            WarnAboutButton(kGhost);
            Start(Mode::Frozen);
        }, Stop, Others(kGhost));
        add(kInvisible, "Sends your body far away so nobody can see you, tap A to switch", [] { Switch(kInvisible, "Nobody can see you"); },
            [] {
                WarnAboutButton(kInvisible);
                Start(Mode::Away);
            }, Stop, Others(kInvisible));
        add(kGun, "Grip to aim, trigger puts your body there while you stay here", Aim, [] { Start(Mode::Placed); }, [] {
            gun.Hide();
            Stop();
        }, Others(kGun, kGunNames));
        add(kCarry, "Hold right grip to carry your body in your hand, let go to leave it there", Carry, [] { Start(Mode::Placed); }, Stop, Others(kCarry));
        add(kLag, "Your body only moves every now and then, like a bad connection", Outline, [] { Start(Mode::Late); }, Stop, Others(kLag));
        add("Spin Bot", "Your body spins around while you walk normally", [] {}, [] { spinning = true; }, [] { spinning = false; });
        add("Head Trick", "Others see your head spinning, backwards or upside down, pick one in Yourself Settings", [] {}, [] { trick = true; }, [] { trick = false; });
    }
}
