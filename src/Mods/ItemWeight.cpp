#include "ItemWeight.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"

namespace Hamburbur::ItemWeight {
    using namespace Game;

    namespace {
        void Carry(float weight) {
            static BNM::Method<void> set = Find("GorillaLocomotion").GetMethod("SetItemWeight", 1);
            set[static_cast<void*>(player)](weight);
        }

        void Update() {
            static BNM::Field<float> carried = Find("GorillaLocomotion").GetField("_itemMass");
            if (carried[static_cast<void*>(player)].Get() != 0.0f) Carry(0.0f);
        }

        void Restore() {
            static BNM::Method<Il2CppObject*> instance = Find("PlayerController").GetMethod("get_instance", 0);
            static BNM::Method<float> held = Find("PlayerController").GetMethod("get_heldItemWeight", 0);
            auto* controller = reinterpret_cast<::Component*>(instance());
            if (player && player->Alive() && controller && controller->Alive()) Carry(held[static_cast<void*>(controller)]());
        }
    }

    void Register() {
        Registry::AddToggle(Category::kSpeed, "No Item Weight", "Items you hold or wear don't slow you down", Update, {}, Restore).supported = [] {
            return HasField("GorillaLocomotion", "_itemMass") && HasMethod("GorillaLocomotion", "SetItemWeight", 1) && HasMethod("PlayerController", "get_heldItemWeight", 0);
        };
    }
}
