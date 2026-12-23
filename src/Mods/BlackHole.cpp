#include "BlackHole.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"
#include "Prefabs.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <list>
#include <string>
#include <utility>
#include <vector>

namespace Hamburbur::BlackHole {
    using namespace Game;

    namespace {
        constexpr float kThrowSpeed = 12.0f;
        constexpr float kThrowDistance = 10.0f;
        constexpr float kOrbit = 1.2f;
        constexpr double kCrushTime = 0.8;
        constexpr float kLeaveDistance = 80.0f;
        constexpr int kStride = 4;
        const std::string kTitle = "Item Black Hole";
        const Vector3 kUp(0.0f, 1.0f, 0.0f);

        enum class Phase { Off, Flying, Pulling, Crushing };

        struct Caught {
            Ref<::Component> item;
            Ref<::Rigidbody> body;
            bool gravity = true;
            bool mine = false;
            double nextClaim = 0.0;
        };

        std::list<Caught> caught;
        Ref<::GameObject> ball;
        Line ring;
        Phase phase = Phase::Off;
        Vector3 centre;
        Vector3 direction;
        float travelled = 0.0f;
        double changed = 0.0;
        int turnToCheck = 0;

        BNM::Class ItemType() {
            static const BNM::Class type = Find("GrabbableObject");
            return type;
        }

        bool Attached(::Component* item) {
            static BNM::Method<bool> attached = ItemType().GetMethod("get_isAttached", 0);
            static BNM::Method<bool> stuck = ItemType().GetMethod("get_isStuck", 0);
            return attached[item]() || (stuck.IsValid() && stuck[item]());
        }

        bool Fixed(::Component* item) {
            static BNM::Method<bool> fixed = ItemType().GetMethod("get_defaultIsKinematic", 0);
            return fixed.IsValid() && fixed[item]();
        }

        void Release(Caught& entry) {
            ::Rigidbody* body = entry.body.Get();
            if (body && entry.mine) body->SetUseGravity(entry.gravity);
            entry.item.Set(nullptr);
            entry.body.Set(nullptr);
        }

        void Close() {
            for (Caught& entry : caught) Release(entry);
            caught.clear();
            ball.Destroy();
            ring.Hide();
            phase = Phase::Off;
        }

        void Collect() {
            std::vector<std::pair<float, ::Component*>> near;
            for (UnityObject* object : Objects(ItemType())) {
                auto* item = reinterpret_cast<::Component*>(object);
                if (!item || !item->Alive()) continue;
                const float distance = Vector3::Distance(item->GetTransform()->GetPosition(), centre);
                if (distance <= Options::holeRadius.Float()) near.emplace_back(distance, item);
            }
            std::sort(near.begin(), near.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            for (const auto& [distance, item] : near) {
                if (static_cast<int>(caught.size()) >= Options::holeCount.Int()) break;
                if (Attached(item) || Fixed(item)) continue;
                auto* body = reinterpret_cast<::Rigidbody*>(item->GetComponentInChildren(::Rigidbody::GetType(), true));
                if (!body || !body->Alive()) continue;
                const bool mine = Prefabs::Mine(item);
                if (mine && body->GetIsKinematic()) continue;
                Caught& entry = caught.emplace_back();
                entry.item.Set(item);
                entry.body.Set(body);
                entry.gravity = !mine || body->GetUseGravity();
            }
        }

        void Open() {
            phase = Phase::Pulling;
            changed = Runtime::Now();
            Collect();
            if (!caught.empty()) return;
            Close();
            Runtime::Notify(kTitle, "There are no loose items nearby");
        }

        void Fly() {
            const float step = kThrowSpeed * DeltaTime();
            RaycastHit hit;
            if (FindWall(centre, direction, hit, step + 0.4f)) {
                centre = hit.point + hit.normal;
                Open();
                return;
            }
            centre = centre + direction * step;
            travelled += step;
            if (travelled >= kThrowDistance) Open();
        }

        void Check(Caught& entry, ::Component* item, ::Rigidbody* body) {
            entry.mine = Prefabs::Mine(item);
            const double now = Runtime::Now();
            if (!entry.mine) {
                if (now < entry.nextClaim) return;
                entry.nextClaim = now + 0.3;
                Prefabs::Reclaim(item);
                return;
            }
            body->SetIsKinematic(false);
            body->SetUseGravity(false);
        }

        Vector3 Pull(Vector3 position, float time) {
            const Vector3 path = centre - position;
            const float distance = std::max(path.magnitude(), 0.01f);
            const Vector3 inward = path / distance;
            if (phase == Phase::Crushing) return inward * std::min(distance * 10.0f, 15.0f);
            const Vector3 around = Vector3::Cross(kUp, inward);
            const float speed = std::min(3.0f + time * 4.0f, 14.0f);
            if (distance > kOrbit) return inward * speed + around * (speed * 0.6f);
            return around * 6.0f + inward * ((distance - kOrbit * 0.8f) * 6.0f);
        }

        void MoveItems(float time) {
            turnToCheck = (turnToCheck + 1) % kStride;
            int index = 0;
            for (auto entry = caught.begin(); entry != caught.end();) {
                ::Component* item = entry->item.Get();
                ::Rigidbody* body = entry->body.Get();
                const bool check = index++ % kStride == turnToCheck;
                if (!item || !body || (check && Attached(item))) {
                    Release(*entry);
                    entry = caught.erase(entry);
                    continue;
                }
                if (check) Check(*entry, item, body);
                if (entry->mine) body->SetVelocity(Pull(item->GetTransform()->GetPosition(), time));
                ++entry;
            }
        }

        void Blast() {
            int index = 0;
            for (Caught& entry : caught) {
                ::Component* item = entry.item.Get();
                ::Rigidbody* body = entry.body.Get();
                if (!item || !body || !entry.mine || Attached(item)) continue;
                const float angle = static_cast<float>(index++) * 2.4f;
                const Vector3 outward = Vector3::Normalize(Vector3(std::cos(angle), 0.35f, std::sin(angle)));
                body->SetVelocity(outward * Options::holeBlast.Float());
            }
            Close();
        }

        void Show(float size) {
            const float time = static_cast<float>(Runtime::Now());
            ::GameObject* sphere = ball.Get();
            if (!sphere) {
                sphere = Primitive(::PrimitiveType::Sphere, centre, Quaternion(0.0f, 0.0f, 0.0f, 1.0f), Vector3(size, size, size), Color(0.0f, 0.0f, 0.0f, 1.0f), false);
                ball.Set(sphere);
            }
            sphere->GetTransform()->SetPosition(centre);
            sphere->GetTransform()->SetLocalScale(Vector3(size, size, size));
            std::vector<Vector3> points;
            for (int i = 0; i <= 32; ++i) {
                const float angle = static_cast<float>(i) * 0.19634954f;
                points.push_back(centre + Vector3(std::cos(angle), std::sin(angle + time * 2.0f) * 0.25f, std::sin(angle)) * (size * 0.9f));
            }
            ring.Draw(points, 0.03f, Color(0.6f, 0.1f, 1.0f, 1.0f), false);
        }

        void Throw() {
            if (phase != Phase::Off) {
                Runtime::Notify(kTitle, "One is already open");
                return;
            }
            ::Transform* head = player->Head();
            direction = Vector3::Normalize(head->GetForward());
            centre = head->GetPosition() + direction * 0.5f;
            travelled = 0.0f;
            phase = Phase::Flying;
        }
    }

    void Tick() {
        if (phase == Phase::Off) return;
        try {
            const double time = Runtime::Now() - changed;
            if (Vector3::Distance(player->Head()->GetPosition(), centre) > kLeaveDistance) {
                Close();
                return;
            }
            if (phase == Phase::Flying) {
                Show(0.3f);
                Fly();
                return;
            }
            MoveItems(static_cast<float>(time));
            const float length = Options::holeTime.Float();
            if (phase == Phase::Pulling) {
                Show(0.5f + 0.5f * static_cast<float>(time) / length + 0.05f * std::sin(static_cast<float>(time) * 12.0f));
                if (time < length) return;
                phase = Phase::Crushing;
                changed = Runtime::Now();
                return;
            }
            Show(std::max(1.0f - static_cast<float>(time / kCrushTime) * 0.85f, 0.15f));
            if (time >= kCrushTime) Blast();
        } catch (const std::exception& error) {
            Close();
            Runtime::Notify("Item Black Hole stopped", error.what());
        }
    }

    void Register() {
        Registry::AddButton(Category::kItems, kTitle, "Throws a black hole that pulls in loose items, crushes them together and blasts them out", Throw)
                .supported = [] { return HasMethod("GrabbableObject", "get_isAttached", 0) && Prefabs::CanDelete(); };
    }
}
