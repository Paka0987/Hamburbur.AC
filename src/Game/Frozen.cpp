#include "Frozen.hpp"
#include "Core.hpp"
#include "Prefabs.hpp"

namespace Hamburbur {
    using namespace Game;

    namespace {
        void DisableColliders(::Component* object) {
            ::GameObject* holder = object->GetGameObject();
            auto* colliders = holder ? holder->GetComponentsInChildren(::Collider::GetType()) : nullptr;
            if (!colliders) return;
            for (::Component* component : colliders->ToVector()) {
                auto* collider = reinterpret_cast<::Collider*>(component);
                if (collider && collider->Alive() && collider->GetEnabled()) collider->SetEnabled(false);
            }
        }
    }

    void StopFalling(::Component* item) {
        static const BNM::Class type = Find("GrabbableObject");
        static BNM::Method<bool> fixed = type.GetMethod("get_defaultIsKinematic", 0);
        static BNM::Method<void> setFixed = type.GetMethod("set_defaultIsKinematic", 1);
        static BNM::Method<bool> gravity = type.GetMethod("get_useGravity", 0);
        static BNM::Method<void> setGravity = type.GetMethod("set_useGravity", 1);
        ::Component* object = item->GetComponentInChildren(type.GetMonoType(), true);
        if (!object || !object->Alive()) return;
        if (fixed.IsValid() && setFixed.IsValid() && !fixed[object]()) setFixed[object](true);
        if (gravity.IsValid() && setGravity.IsValid() && gravity[object]()) setGravity[object](false);
    }

    void Frozen::Catch(::Component* item) {
        object.Set(item);
        auto* found = reinterpret_cast<::Rigidbody*>(item->GetComponentInChildren(::Rigidbody::GetType(), true));
        if (found && found->Alive()) body.Set(found);
    }

    bool Frozen::Hold(Vector3 position) {
        static BNM::Method<void> move = ::Rigidbody::GetClass().GetMethod("set_position", 1);
        ::Component* item = object.Get();
        if (!item) return false;
        DisableColliders(item);
        if (!Prefabs::Mine(item)) {
            const double now = Runtime::Now();
            if (now >= nextClaim) {
                nextClaim = now + 0.2;
                Prefabs::Reclaim(item);
            }
            return false;
        }
        StopFalling(item);
        ::Rigidbody* rigid = body.Get();
        if (rigid) {
            rigid->SetUseGravity(false);
            if (!rigid->GetIsKinematic()) {
                rigid->SetVelocity(Vector3(0.0f, 0.0f, 0.0f));
                rigid->SetIsKinematic(true);
            }
        }
        if (Vector3::Distance(item->GetTransform()->GetPosition(), position) > 0.03f) {
            if (rigid && move.IsValid()) move[rigid](position);
            else item->GetTransform()->SetPosition(position);
        }
        return true;
    }

    void Frozen::Release() {
        object.Set(nullptr);
        body.Set(nullptr);
        nextClaim = 0.0;
    }
}
