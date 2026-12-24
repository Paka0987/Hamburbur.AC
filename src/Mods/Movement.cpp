#include "Movement.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"
#include "Motion.hpp"
#include "Scene.hpp"

#include <algorithm>
#include <cmath>

namespace Hamburbur::Movement {
    using namespace Game;

    namespace {
        constexpr float kStickDeadZone = 0.15f;
        constexpr float kStepHeight = 0.5f;
        constexpr float kStepReach = 0.5f;
        constexpr float kStepLift = 3.0f;
        constexpr float kClimbFollow = 20.0f;
        constexpr float kClimbFastest = 15.0f;
        constexpr float kClimbReach = 1.0f;
        constexpr float kGlideSink = 1.5f;
        constexpr float kLandingSpeed = 4.0f;
        constexpr float kFastFall = 7.0f;

        bool walking = false;

        bool StepAhead(Vector3 way) {
            const float reach = kStepReach * way.magnitude();
            return reach >= 0.05f && LedgeAhead(Vector3::Normalize(way), 0.1f, kStepHeight, reach);
        }

        void StickWalk() {
            const float push = std::sqrt(input.leftX * input.leftX + input.leftY * input.leftY);
            const Vector3 velocity = Velocity();
            if (push < kStickDeadZone) {
                if (walking && Grounded()) SetVelocity(Vector3(0.0f, velocity.y, 0.0f));
                walking = false;
                return;
            }
            walking = true;
            ::Transform* body = player->Body()->GetTransform();
            const Vector3 way = Flat(body->GetRight()) * input.leftX + Flat(body->GetForward()) * input.leftY;
            Vector3 next = Vector3::Lerp(velocity, way * Options::walkSpeed.Float(), Follow(12.0f));
            next.y = StepAhead(way) ? std::max(velocity.y, kStepLift) : velocity.y;
            SetVelocity(next);
        }

        struct Hold {
            Vector3 anchor;
            bool held = false;
            bool lost = false;
        };
        Hold holds[2];

        void ClimbAnywhere() {
            Vector3 pull(0.0f, 0.0f, 0.0f);
            int count = 0;
            for (const bool left : {true, false}) {
                Hold& hold = holds[left ? 0 : 1];
                if (!Grip(left)) {
                    hold.held = false;
                    hold.lost = false;
                    continue;
                }
                const Vector3 hand = Hand(left)->GetPosition();
                Vector3 normal;
                if (!hold.held && !hold.lost && player->Contact(left, normal)) {
                    hold.held = true;
                    hold.anchor = hand;
                    Scene::Vibrate(left, 0.4f, 0.05f);
                }
                if (!hold.held) continue;
                const Vector3 path = hold.anchor - hand;
                if (path.magnitude() > kClimbReach) {
                    hold.held = false;
                    hold.lost = true;
                    continue;
                }
                pull += path;
                ++count;
            }
            if (count == 0) return;
            Vector3 velocity = pull * (kClimbFollow / static_cast<float>(count));
            const float speed = velocity.magnitude();
            if (speed > kClimbFastest) velocity = velocity * (kClimbFastest / speed);
            SetVelocity(velocity);
        }

        void LetGo() {
            for (Hold& hold : holds) hold = Hold{};
        }

        int airJumps = 0;

        void JumpButton() {
            if (!input.Pressed(&Buttons::a)) return;
            if (Grounded()) {
                airJumps = 0;
            } else if (airJumps >= Options::airJumps.Int()) {
                return;
            } else {
                ++airJumps;
            }
            Vector3 velocity = Velocity();
            velocity.y = std::max(velocity.y, Options::jumpStrength.Float());
            SetVelocity(velocity);
        }

        void Glider() {
            const Vector3 velocity = Velocity();
            const float span = Vector3::Distance(player->LeftHand()->GetPosition(), player->RightHand()->GetPosition());
            if (span < Options::glideSpan.Float() || velocity.y > 0.5f || Grounded()) return;
            const Vector3 look = player->Head()->GetForward();
            const float dive = std::clamp(-look.y, 0.0f, 1.0f);
            const Vector3 target = Flat(look) * (Options::glideSpeed.Float() * (1.0f + dive));
            Vector3 next = Vector3::Lerp(velocity, target, Follow(1.5f));
            const float sink = kGlideSink + dive * Options::glideSpeed.Float() * 0.6f;
            next.y = velocity.y + (-sink - velocity.y) * Follow(4.0f) - player->Gravity().y * DeltaTime();
            SetVelocity(next);
        }

        void SoftLanding() {
            Vector3 velocity = Velocity();
            const float fall = -velocity.y;
            if (fall < kFastFall) return;
            RaycastHit floor;
            if (!FindWall(BodyPosition(), kDown, floor, fall * 0.1f + 1.5f)) return;
            velocity.y = -kLandingSpeed;
            SetVelocity(velocity);
        }
    }

    bool LedgeAhead(Vector3 way, float low, float high, float reach) {
        const Vector3 body = BodyPosition();
        RaycastHit floor;
        if (!FindWall(body, kDown, floor, 1.2f)) return false;
        RaycastHit wall;
        const bool blocked = FindWall(Vector3(body.x, floor.point.y + low, body.z), way, wall, reach) && wall.normal.y < 0.5f;
        return blocked && !FindWall(Vector3(body.x, floor.point.y + high, body.z), way, wall, reach + 0.1f);
    }

    void Register() {
        using namespace Registry;
        AddToggle(Category::kMovement, "Stick Walk", "Left stick walks you around and up steps, no arm swinging needed", StickWalk, {},
                  [] { walking = false; }, {"Joystick Fly"});
        AddToggle(Category::kMovement, "Jump Button", "Press A to jump, and again in the air for extra jumps", JumpButton, {}, {}, {"Velo Fly"});
        AddToggle(Category::kMovement, "Glider", "Stretch both arms out while falling to glide where you look, look down to dive", Glider);
        AddToggle(Category::kMovement, "Soft Landing", "Slows a long fall just before you hit the ground", SoftLanding);
        AddToggle(Category::kClimbing, "Climb Anywhere", "Hold grip on any wall or ceiling and pull yourself along it", ClimbAnywhere, {}, LetGo,
                  {"Platforms", "Frozone", "Wall Assist", "Pull Mod", "Iron Man"});
    }
}
