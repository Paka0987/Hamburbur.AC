#include "HollowPurple.hpp"
#include "Core.hpp"
#include "Game.hpp"
#include "Sound.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace Hamburbur::HollowPurple {
    using namespace Game;

    namespace {
        constexpr int kRedHue = 0;
        constexpr int kBlueHue = 170;
        constexpr int kPurpleHue = 200;
        constexpr float kOrbSize = 0.35f;
        constexpr float kPurpleSize = 1.0f;
        constexpr float kSmallest = -1.0f;
        constexpr float kSnapDistance = 4.0f;

        struct Orb {
            Ref<::Component> object;
            Ref<::Component> item;
            Ref<::Rigidbody> body;
            int hue = -1;
            float size = -100.0f;
            double nextSize = 0.0;
            double nextAuthority = 0.0;
            double nextNoclip = 0.0;
        };

        Orb red;
        Orb blue;
        bool active = false;
        double started = 0.0;
        Vector3 centre;
        Vector3 right;
        Vector3 launch;
        Vector3 parkedRed;
        Vector3 parkedBlue;

        BNM::Class ItemType() {
            static BNM::Class type = Find("GrabbableObject");
            return type;
        }

        float Clamp01(float value) { return std::clamp(value, 0.0f, 1.0f); }

        float Smooth(float value) {
            value = Clamp01(value);
            return value * value * (3.0f - 2.0f * value);
        }

        float Pop(float value) {
            constexpr float overshoot = 1.70158f;
            value = Clamp01(value) - 1.0f;
            return value * value * ((overshoot + 1.0f) * value + overshoot) + 1.0f;
        }

        float Distance(Vector3 origin, Vector3 direction, float limit) {
            RaycastHit hit;
            return Raycast(origin, direction, hit, limit, kMapLayers) ? hit.distance : -1.0f;
        }

        void Noclip(::Component* object) {
            ::GameObject* holder = object->GetGameObject();
            auto* colliders = holder ? holder->GetComponentsInChildren(::Collider::GetType()) : nullptr;
            if (!colliders) return;
            for (::Component* component : colliders->ToVector()) {
                auto* collider = reinterpret_cast<::Collider*>(component);
                if (collider && collider->Alive() && collider->GetEnabled()) collider->SetEnabled(false);
            }
        }

        void Move(::Rigidbody* body, Vector3 position) {
            static BNM::Method<void> method = ::Rigidbody::GetClass().GetMethod("set_position", 1);
            if (method.IsValid()) method[body](position);
            else body->GetTransform()->SetPosition(position);
        }

        void RequestAuthority(Orb& orb) {
            static BNM::Method<void> request = BNM::Class("Fusion", "NetworkObject").GetMethod("RequestStateAuthority", 0);
            if (request.IsValid()) request[orb.object.Get()]();
        }

        void Forget(Orb& orb) {
            orb.object.Set(nullptr);
            orb.item.Set(nullptr);
            orb.body.Set(nullptr);
            orb.hue = -1;
            orb.size = -100.0f;
            orb.nextSize = 0.0;
            orb.nextAuthority = 0.0;
            orb.nextNoclip = 0.0;
        }

        void Remove(Orb& orb) {
            static BNM::Method<void> teleport = ItemType().GetMethod("Teleport", 1);
            const Vector3 away(0.0f, -9999999.0f, 0.0f);
            if (::Component* object = orb.object.Get()) {
                if (::Rigidbody* body = orb.body.Get()) {
                    body->SetVelocity(Vector3(0.0f, 0.0f, 0.0f));
                    body->SetUseGravity(false);
                    body->SetIsKinematic(true);
                    Move(body, away);
                }
                object->GetTransform()->SetPosition(away);
                ::Component* item = orb.item.Get();
                if (item && teleport.IsValid()) teleport[item](away);
            }
            Forget(orb);
        }

        void Stop() {
            active = false;
            Remove(red);
            Remove(blue);
        }

        bool Make(Orb& orb, Vector3 position) {
            Forget(orb);
            auto* object = reinterpret_cast<::Component*>(SpawnItem("item_metal_ball", position, Quaternion()));
            if (!object || !object->Alive()) return false;
            orb.object.Set(object);
            ::Component* item = object->GetComponentInChildren(ItemType().GetMonoType(), true);
            if (!item || !item->Alive()) return false;
            orb.item.Set(item);
            auto* body = reinterpret_cast<::Rigidbody*>(object->GetComponentInChildren(::Rigidbody::GetType(), true));
            if (body && body->Alive()) {
                orb.body.Set(body);
                body->SetVelocity(Vector3(0.0f, 0.0f, 0.0f));
                body->SetUseGravity(false);
            }
            Noclip(object);
            return true;
        }

        void Style(Orb& orb, int hue, float size) {
            static BNM::Method<void> setHue = ItemType().GetMethod("set_colorHue", 1);
            static BNM::Method<void> setSaturation = ItemType().GetMethod("set_colorSaturation", 1);
            static BNM::Method<void> hueChanged = ItemType().GetMethod("HandleColorHueChanged", 0);
            static BNM::Method<void> saturationChanged = ItemType().GetMethod("HandleColorSaturationChanged", 0);
            static BNM::Method<void> setSize = ItemType().GetMethod("SetNormalizedScaleModifier", 1);
            static BNM::Method<void> sizeChanged = ItemType().GetMethod("HandleScaleChanged", 0);
            ::Component* item = orb.item.Get();
            if (!item) return;
            if (orb.hue != hue) {
                setHue[item](static_cast<BNM::Types::byte>(hue));
                if (setSaturation.IsValid()) setSaturation[item](static_cast<std::int8_t>(127));
                if (hueChanged.IsValid()) hueChanged[item]();
                if (saturationChanged.IsValid()) saturationChanged[item]();
                orb.hue = hue;
            }
            const double now = Runtime::Now();
            size = std::clamp(size, -1.0f, 1.0f);
            if (std::abs(size - orb.size) <= 0.004f || now < orb.nextSize) return;
            setSize[item](size);
            if (sizeChanged.IsValid()) sizeChanged[item]();
            orb.size = size;
            orb.nextSize = now + 0.03;
        }

        void Place(Orb& orb, Vector3 position) {
            static BNM::Method<bool> hasAuthority = BNM::Class("Fusion", "NetworkBehaviour").GetMethod("get_HasStateAuthority", 0);
            static BNM::Method<void> setKinematic = ItemType().GetMethod("set_defaultIsKinematic", 1);
            static BNM::Method<void> setSpin = ::Rigidbody::GetClass().GetMethod("set_angularVelocity", 1);
            ::Component* object = orb.object.Get();
            ::Component* item = orb.item.Get();
            if (!object || !item) throw std::runtime_error("a ball was removed by the game");
            const double now = Runtime::Now();
            if (hasAuthority.IsValid() && !hasAuthority[item]() && now >= orb.nextAuthority) {
                orb.nextAuthority = now + 0.2;
                RequestAuthority(orb);
            }
            if (now >= orb.nextNoclip) {
                orb.nextNoclip = now + 0.15;
                Noclip(object);
            }
            ::Rigidbody* body = orb.body.Get();
            if (!body) {
                object->GetTransform()->SetPosition(position);
                return;
            }
            if (setKinematic.IsValid()) setKinematic[item](false);
            body->SetIsKinematic(false);
            body->SetUseGravity(false);
            const Vector3 path = position - body->GetTransform()->GetPosition();
            if (path.magnitude() > kSnapDistance) {
                Move(body, position);
                body->SetVelocity(Vector3(0.0f, 0.0f, 0.0f));
            } else {
                body->SetVelocity(path * (1.0f / std::max(DeltaTime(), 0.008f)));
            }
            if (setSpin.IsValid()) setSpin[body](Vector3(0.0f, 0.0f, 0.0f));
        }

        void Animate(float time) {
            const auto between = [](Vector3 from, Vector3 to, float amount) { return Vector3::Lerp(from, to, amount); };
            const float approach = Smooth((time - 3.2f) / 5.0f);
            const auto appear = [](float since) { return Pop(since * 4.0f) * (kOrbSize - kSmallest) + kSmallest; };
            Vector3 position = parkedBlue;
            if (time >= 2.4f && time < 8.6f) {
                position = between(centre + right * 0.9f, centre + right * 0.12f, approach);
                if (time > 8.2f) position = between(position, centre, Smooth((time - 8.2f) / 0.4f));
            } else if (time >= 8.6f && time < 10.3f) {
                position = centre;
            } else if (time >= 10.3f) {
                const float flight = time - 10.3f;
                position = centre + launch * ((1.0f - std::exp(flight * -0.55f)) * 13.5f + flight * 4.0f);
            }
            Place(blue, position);
            if (time < 2.4f) Style(blue, kBlueHue, kSmallest);
            else if (time < 8.6f) Style(blue, kBlueHue, appear(time - 2.4f));
            else Style(blue, kPurpleHue, kOrbSize + (kPurpleSize - kOrbSize) * Smooth((time - 8.6f) / 0.8f));

            if (time < 0.5f) {
                Place(red, parkedRed);
                Style(red, kRedHue, kSmallest);
            } else if (time < 8.4f) {
                Place(red, between(centre - right * 0.9f, centre - right * 0.12f, approach));
                Style(red, kRedHue, appear(time - 0.5f));
            } else {
                Place(red, position);
                Style(red, kPurpleHue, blue.size);
            }
        }

        void Aim() {
            ::Transform* head = player->Head();
            const Vector3 up(0.0f, 1.0f, 0.0f);
            const auto flatten = [](Vector3 value) {
                value.y = 0.0f;
                return value.sqrMagnitude() > 0.0001f ? Vector3::Normalize(value) : Vector3(0.0f, 0.0f, 1.0f);
            };
            const Vector3 forward = Vector3::Normalize(head->GetForward());
            const Vector3 flat = flatten(forward);
            launch = forward.y < 0.0f ? flat : forward;
            right = Vector3(flat.z, 0.0f, -flat.x);
            const Vector3 origin = head->GetPosition();
            const float wall = Distance(origin + launch * 0.3f, launch, 2.2f);
            const float reach = wall < 0.0f ? 1.6f : std::max(0.6f, wall - 0.3f);
            centre = origin + launch * reach - up * 0.15f;
            const float drop = Distance(centre + up * 0.5f, up * -1.0f, 8.0f);
            if (drop >= 0.0f) centre.y = std::max(centre.y, centre.y + 0.5f - drop + 1.6f);
            parkedRed = centre + Vector3(-0.6f, 40.0f, 0.0f);
            parkedBlue = centre + Vector3(0.6f, 40.0f, 0.0f);
        }
    }

    bool Supported() {
        return (HasMethod("PrefabGenerator", "SpawnItem", 5) || HasMethod("PrefabGenerator", "SpawnItem", 4))
                && HasMethod("GrabbableObject", "set_colorHue", 1) && HasMethod("GrabbableObject", "SetNormalizedScaleModifier", 1);
    }

    void Cast() {
        Stop();
        Aim();
        if (!Make(red, parkedRed) || !Make(blue, parkedBlue)) {
            Stop();
            Runtime::Notify("Hollow Purple", "Could not spawn the balls, join a room first");
            return;
        }
        started = Runtime::Now();
        active = true;
        SoundBoard::PlayBuiltIn("Hollow Purple");
    }

    void Tick() {
        if (!active) return;
        const auto time = static_cast<float>(Runtime::Now() - started);
        try {
            if (time < 14.0f) Animate(time);
            else Stop();
        } catch (const std::exception& error) {
            active = false;
            Forget(red);
            Forget(blue);
            Runtime::Notify("Hollow Purple stopped", error.what());
        }
    }
}
