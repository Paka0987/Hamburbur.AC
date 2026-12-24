#include "BotWalk.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Emotes.hpp"
#include "HandMenu.hpp"
#include "MenuState.hpp"
#include "Motion.hpp"
#include "Movement.hpp"
#include "Pose.hpp"
#include "Scene.hpp"

#include <algorithm>
#include <cmath>
#include <mutex>

namespace Hamburbur::BotWalk {
    using namespace Game;

    namespace {
        constexpr float kDegrees = 180.0f / 3.14159265f;
        constexpr float kPi = 3.14159265f;
        constexpr float kStickDeadZone = 0.3f;
        constexpr float kSpacing = 0.28f;
        constexpr float kStepDistance = 0.3f;
        constexpr float kStepHeight = 0.22f;
        constexpr float kStepRate = 9.0f;
        constexpr float kSmallStep = 0.5f;
        constexpr float kTallStep = 1.2f;
        constexpr float kLift = 3.0f;
        constexpr float kArmLength = 1.4f;
        constexpr float kFloorReach = 1.8f;
        constexpr float kPalm = 0.05f;
        constexpr float kArmSpeed = 14.0f;
        constexpr float kWeightSpeed = 8.0f;
        constexpr float kHeadStep = 30.0f;
        constexpr float kNodStep = 20.0f;
        constexpr float kNeckSpeed = 260.0f;
        constexpr double kCrouchTime = 0.12;
        constexpr double kTakeOffTime = 0.2;
        constexpr double kLandTime = 0.15;
        constexpr double kStale = 0.5;

        enum class Jump { Ready, Crouch, Air, Land };

        struct Foot {
            Vector3 from;
            Vector3 to;
            Vector3 now;
            float step = 1.0f;
            float lifted = 0.0f;
            float weight = 0.0f;
        };

        bool running = false;
        bool placed = false;
        bool walking = false;
        Jump jump = Jump::Ready;
        double jumpStart = 0.0;
        Foot feet[2];
        float neckYaw = 0.0f;
        float neckPitch = 0.0f;
        bool neckSet = false;

        std::mutex reachLock;
        Reach reaches[2];
        double reachTime = -1.0;

        float Snap(float value, float step) { return std::round(value / step) * step; }

        float Toward(float from, float to, float most) {
            const float away = std::remainder(to - from, 360.0f);
            return from + std::clamp(away, -most, most);
        }

        float Heading(Vector3 forward) { return std::atan2(forward.x, forward.z) * kDegrees; }

        Vector3 Way(::Transform* body) {
            if (std::hypot(input.leftX, input.leftY) < kStickDeadZone) return {0.0f, 0.0f, 0.0f};
            const float turn = Snap(std::atan2(input.leftX, input.leftY) * kDegrees, 45.0f);
            return Scene::Turn(Scene::Euler(0.0f, turn, 0.0f), Flat(body->GetForward()));
        }

        void Enter(Jump next) {
            jump = next;
            jumpStart = Runtime::Now();
        }

        void Leap(Vector3 way, bool moving, bool ground, float speed) {
            const double spent = Runtime::Now() - jumpStart;
            switch (jump) {
                case Jump::Ready:
                    if (ground && (input.Pressed(&Buttons::a) || (moving && Movement::LedgeAhead(way, kSmallStep, kTallStep, 0.6f + speed * 0.1f)))) Enter(Jump::Crouch);
                    break;
                case Jump::Crouch: {
                    if (spent < kCrouchTime) break;
                    Vector3 velocity = Velocity();
                    velocity.y = std::max(velocity.y, Options::jumpStrength.Float());
                    SetVelocity(velocity);
                    for (const bool left : {true, false}) Scene::Vibrate(left, 0.5f, 0.05f);
                    Enter(Jump::Air);
                    break;
                }
                case Jump::Air:
                    if (spent > kTakeOffTime && ground) Enter(Jump::Land);
                    break;
                case Jump::Land:
                    if (spent > kLandTime) Enter(Jump::Ready);
                    break;
            }
        }

        void Drive(Vector3 way, bool moving, bool ground, float speed) {
            const Vector3 velocity = Velocity();
            if (!moving) {
                if (walking && ground) SetVelocity(Vector3(0.0f, velocity.y, 0.0f));
                walking = false;
                return;
            }
            walking = true;
            Vector3 next = Vector3::Lerp(velocity, way * speed, Follow(ground ? 30.0f : 8.0f));
            next.y = ground && Movement::LedgeAhead(way, 0.1f, kSmallStep, kSmallStep) ? std::max(velocity.y, kLift) : velocity.y;
            SetVelocity(next);
        }

        void MoveArms(::Transform* body, Vector3 way, bool moving, bool ground, float speed) {
            const float scale = player->Scale();
            const float dt = DeltaTime();
            const Vector3 head = player->Head()->GetPosition();
            const Vector3 forward = Flat(body->GetForward());
            const Vector3 right = Flat(body->GetRight());
            const bool flying = jump == Jump::Air || !ground;
            for (int side = 0; side < 2; ++side) {
                Foot& foot = feet[side];
                const Foot& other = feet[1 - side];
                const Vector3 out = right * ((side == 0 ? -kSpacing : kSpacing) * scale);
                RaycastHit floor;
                const bool found = !flying && FindWall(body->GetPosition() + out, kDown, floor, kFloorReach * scale);
                foot.lifted += ((found ? 0.0f : 1.0f) - foot.lifted) * Follow(kArmSpeed);
                if (!found) {
                    const Vector3 raised = head + out * 1.3f + kUp * (0.25f * scale) + forward * (0.15f * scale);
                    foot.now = placed ? Vector3::Lerp(foot.now, raised, Follow(kArmSpeed)) : raised;
                    foot.from = foot.to = foot.now;
                    foot.step = 1.0f;
                    continue;
                }
                const Vector3 home = floor.point + kUp * (kPalm * scale);
                if (!placed) {
                    foot.from = foot.to = foot.now = home;
                    foot.step = 1.0f;
                }
                const float away = Vector3::Distance(foot.to, home);
                const bool turn = other.step >= 1.0f && away >= Vector3::Distance(other.to, body->GetPosition() - out + kUp * (home.y - body->GetPosition().y)) - 0.01f;
                if (foot.step >= 1.0f && (jump == Jump::Crouch || jump == Jump::Land ? away > kPalm : away > kStepDistance * scale && turn)) {
                    foot.from = foot.now;
                    foot.to = home + (moving && jump == Jump::Ready ? way * std::clamp(speed * 0.13f, 0.15f, 0.55f) : Vector3(0.0f, 0.0f, 0.0f));
                    foot.step = 0.0f;
                }
                if (foot.step < 1.0f) {
                    foot.step = std::min(foot.step + dt * kStepRate * std::max(speed * 0.25f, 1.0f), 1.0f);
                    if (foot.step >= 1.0f && foot.weight > 0.5f) Scene::Vibrate(side == 0, 0.15f, 0.02f);
                }
                foot.now = Vector3::Lerp(foot.from, foot.to, foot.step) + kUp * (std::sin(foot.step * kPi) * kStepHeight * scale);
            }
            placed = true;
        }

        void Share(bool busy) {
            const Vector3 head = player->Head()->GetPosition();
            const float scale = player->Scale();
            const Quaternion back = Scene::Euler(0.0f, -Heading(player->Head()->GetForward()), 0.0f);
            std::scoped_lock guard(reachLock);
            for (int side = 0; side < 2; ++side) {
                Foot& foot = feet[side];
                const float change = kWeightSpeed * DeltaTime();
                foot.weight = std::clamp(foot.weight + (busy || Grip(side == 0) ? -change : change), 0.0f, 1.0f);
                Vector3 path = (foot.now - head) / scale;
                const float length = path.magnitude();
                if (length > kArmLength) path = path * (kArmLength / length);
                reaches[side].position = Scene::Turn(back, path);
                reaches[side].rotation = Scene::Euler(55.0f - 110.0f * foot.lifted, 0.0f, 0.0f);
                reaches[side].weight = foot.weight;
            }
            reachTime = Runtime::Now();
        }

        void TurnNeck() {
            const Vector3 look = player->Head()->GetForward();
            const float yaw = Snap(Heading(look), kHeadStep);
            const float pitch = Snap(-std::asin(std::clamp(look.y, -1.0f, 1.0f)) * kDegrees, kNodStep);
            const float most = neckSet ? kNeckSpeed * DeltaTime() : 360.0f;
            neckYaw = Toward(neckYaw, yaw, most);
            neckPitch = Toward(neckPitch, pitch, most);
            neckSet = true;
        }

        void Rest() {
            running = false;
            placed = false;
            walking = false;
            neckSet = false;
            jump = Jump::Ready;
            for (Foot& foot : feet) foot = Foot{};
            std::scoped_lock guard(reachLock);
            reachTime = -1.0;
        }

        bool MenuOpen() { return HandMenu::IsOpen() || MenuState::panelOpen.load() || Emotes::Choosing(); }

        void Pause() {
            const Vector3 still(0.0f, 0.0f, 0.0f);
            const bool ground = Grounded();
            if (running) Drive(still, false, ground, 0.0f);
            running = false;
            neckSet = false;
            jump = Jump::Ready;
            if (feet[0].weight <= 0.0f && feet[1].weight <= 0.0f) return Rest();
            MoveArms(player->Body()->GetTransform(), still, false, ground, 0.0f);
            Share(true);
        }

        void Walk() {
            if (Emotes::Dancing()) return Rest();
            if (MenuOpen()) return Pause();
            running = true;
            ::Transform* body = player->Body()->GetTransform();
            const Vector3 way = Way(body);
            const bool moving = way.sqrMagnitude() > 0.1f;
            const bool ground = Grounded();
            const float speed = Options::walkSpeed.Float();
            Drive(way, moving && jump != Jump::Crouch, ground, speed);
            Leap(way, moving, ground, speed);
            MoveArms(body, way, moving, ground, speed);
            TurnNeck();
            Share(false);
        }
    }

    bool Active() { return running; }

    bool Arm(int side, Reach& reach) {
        std::scoped_lock guard(reachLock);
        if (reachTime < 0.0 || Runtime::Now() - reachTime > kStale || reaches[side].weight <= 0.0f) return false;
        reach = reaches[side];
        return true;
    }

    void Stiffen(std::uint8_t* data) {
        if (running && neckSet) At<Quaternion>(data, PoseLayout().headRotation) = Scene::Euler(neckPitch, neckYaw, 0.0f);
    }

    void Register() {
        Registry::AddToggle(Category::kExperimental, "Bot Movement",
                            "Not tested. You walk and jump like a robot: left stick walks, A jumps, hold a grip to use that hand yourself. Pauses while the menu is open", Walk, {}, Rest,
                            {"Stick Walk", "Jump Button", "Joystick Fly", "Velo Fly"});
    }
}
