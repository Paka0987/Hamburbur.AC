#include "Goop.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"
#include "GoopStore.hpp"
#include "Motion.hpp"
#include "Online.hpp"
#include "SpawnGuard.hpp"
#include "SpawnPace.hpp"
#include "Weapons.hpp"

#include <json.hpp>

#include <cstddef>
#include <iterator>

namespace Hamburbur::Goop {
    using namespace Game;
    using nlohmann::json;

    namespace {
        using BNM::Structures::Mono::Array;
        using BNM::Structures::Mono::String;

        const std::string kTitle = "Goop Builds";

        struct StuckChild;

        struct SavedItem {
            String* itemID;
            String* jsonData;
            int stashPos;
            Array<SavedItem>* children;
            Array<StuckChild>* stuckChildren;
            Array<float>* grabPos;
            Array<float>* grabRot;
            int state;
            int ammo;
            bool isBlueprint;
            int scaleModifier;
            std::uint8_t colorHue;
            int colorSaturation;
            std::uint8_t jellyStrength;
            String* customState;
        };

        struct StuckChild {
            SavedItem item;
            std::uint8_t subParentID;
            Array<float>* pos;
            Array<float>* rot;
            Array<float>* posePos;
            Array<float>* poseRot;
            bool wasDynamicStuck;
        };

        struct Spot {
            const char* name;
            std::size_t offset;
        };

        constexpr Spot kItemLayout[] = {{"itemID", offsetof(SavedItem, itemID)},
                                        {"jsonData", offsetof(SavedItem, jsonData)},
                                        {"stashPos", offsetof(SavedItem, stashPos)},
                                        {"children", offsetof(SavedItem, children)},
                                        {"stuckChildren", offsetof(SavedItem, stuckChildren)},
                                        {"grabPos", offsetof(SavedItem, grabPos)},
                                        {"grabRot", offsetof(SavedItem, grabRot)},
                                        {"state", offsetof(SavedItem, state)},
                                        {"ammo", offsetof(SavedItem, ammo)},
                                        {"isBlueprint", offsetof(SavedItem, isBlueprint)},
                                        {"scaleModifier", offsetof(SavedItem, scaleModifier)},
                                        {"colorHue", offsetof(SavedItem, colorHue)},
                                        {"colorSaturation", offsetof(SavedItem, colorSaturation)},
                                        {"jellyStrength", offsetof(SavedItem, jellyStrength)},
                                        {"customState", offsetof(SavedItem, customState)}};

        constexpr Spot kChildLayout[] = {{"item", offsetof(StuckChild, item)},
                                         {"subParentID", offsetof(StuckChild, subParentID)},
                                         {"pos", offsetof(StuckChild, pos)},
                                         {"rot", offsetof(StuckChild, rot)},
                                         {"posePos", offsetof(StuckChild, posePos)},
                                         {"poseRot", offsetof(StuckChild, poseRot)},
                                         {"wasDynamicStuck", offsetof(StuckChild, wasDynamicStuck)}};

        template <std::size_t Count>
        bool Matches(const char* type, const Spot (&layout)[Count]) {
            const std::vector<BNM::FieldBase> fields = BNM::Class("AnimalCompany.API", type, BNM::Image("AnimalCompany.dll")).GetFields(false);
            if (fields.size() != Count) return false;
            const auto* first = fields[0].GetInfo();
            for (std::size_t i = 0; i < Count; ++i) {
                const auto* info = fields[i].GetInfo();
                if (!first || !info || !info->name || std::string(info->name) != layout[i].name) return false;
                if (static_cast<std::size_t>(info->offset - first->offset) != layout[i].offset) return false;
            }
            return true;
        }

        std::string Text(String* text) { return text ? text->str() : ""; }

        json Numbers(Array<float>* numbers) {
            json result = json::array();
            for (std::size_t i = 0; numbers && i < numbers->GetCapacity(); ++i) result.push_back(numbers->GetData()[i]);
            return result;
        }

        json Write(const SavedItem& item) {
            json children = json::array();
            json stuck = json::array();
            for (std::size_t i = 0; item.children && i < item.children->GetCapacity(); ++i) children.push_back(Write(item.children->GetData()[i]));
            for (std::size_t i = 0; item.stuckChildren && i < item.stuckChildren->GetCapacity(); ++i) {
                const StuckChild& child = item.stuckChildren->GetData()[i];
                stuck.push_back({{"item", Write(child.item)},
                                 {"subParentID", child.subParentID},
                                 {"pos", Numbers(child.pos)},
                                 {"rot", Numbers(child.rot)},
                                 {"posePos", Numbers(child.posePos)},
                                 {"poseRot", Numbers(child.poseRot)},
                                 {"wasDynamicStuck", child.wasDynamicStuck}});
            }
            return {{"itemID", Text(item.itemID)},
                    {"jsonData", Text(item.jsonData)},
                    {"stashPos", item.stashPos},
                    {"children", children},
                    {"stuckChildren", stuck},
                    {"grabPos", Numbers(item.grabPos)},
                    {"grabRot", Numbers(item.grabRot)},
                    {"state", item.state},
                    {"ammo", item.ammo},
                    {"isBlueprint", item.isBlueprint},
                    {"scaleModifier", item.scaleModifier},
                    {"colorHue", item.colorHue},
                    {"colorSaturation", item.colorSaturation},
                    {"jellyStrength", item.jellyStrength},
                    {"customState", Text(item.customState)}};
        }

        BNM::Class StateRoot() {
            static BNM::Class type = [] {
                const auto field = Find("Quiver").GetField("_tempItemState");
                return field.IsValid() ? BNM::Class(field.GetInfo()->type) : BNM::Class();
            }();
            return type;
        }

        Il2CppObject* AsItem(Il2CppObject* object) {
            static BNM::Method<bool> method = Find("GrabbableItemUtils").GetMethod("TryGetGrabbableItem", 2);
            Il2CppObject* item = nullptr;
            return object && method(object, &item) ? item : nullptr;
        }

        Il2CppObject* HeldBuild() {
            static BNM::Method<Il2CppObject*> root = Find("GrabbableObject").GetMethod("get_rootGrabbable", 0);
            for (const bool left : {true, false}) {
                ::Component* held = Weapons::HeldItem(left);
                if (!held || !held->Alive()) continue;
                Il2CppObject* whole = root[static_cast<void*>(held)]();
                if (Il2CppObject* item = AsItem(whole)) return item;
            }
            return nullptr;
        }

        void Upload(const std::string& name, const std::string& data) {
            Online::SaveBuild(name, data, [name](bool worked, const std::string& answer) {
                if (worked) GoopStore::SetCode(name, answer);
                Runtime::Notify(kTitle, worked ? name + " has the code " + answer : name + " got no code: " + answer);
            });
        }

        void Spawn() {
            const auto build = GoopStore::Picked();
            if (!build) {
                Runtime::Notify(kTitle, "Nothing saved yet, hold a goop build and press Save Held Build");
                return;
            }
            const std::string guard = "Goop build " + build->name;
            if (SpawnGuard::Blocked(guard)) {
                Runtime::Notify("Blocked", guard + " crashed the game before");
                return;
            }
            if (!SpawnPace::Quiet()) {
                Runtime::Notify(kTitle, "Wait a second, other things are still spawning");
                return;
            }
            static BNM::Method<SavedItem> parse = Find("GoopInventionPreviewBuilder").GetMethod("ParseLoadoutItemJson", 1);
            static BNM::Method<void> load = Find("GrabbableItemState").GetMethod("FromAPI", {"apiItem", "version", "loadGrabInfo", "isNestedItem", "ignoreAllowSaveFlag"});
            static BNM::Method<Il2CppObject*> stateOf = StateRoot().GetMethod("get_state", 0);
            static BNM::Method<void> apply = Find("GrabbableItem").GetMethod("Deserialize", 5);
            const SavedItem saved = parse(BNM::CreateMonoString(build->data));
            Il2CppObject* nothing = nullptr;
            Il2CppObject* root = StateRoot().CreateNewObjectParameters(nothing);
            Il2CppObject* state = stateOf[root]();
            load[state](saved, 1, false, false, true);
            ::Transform* head = player->Head();
            const Vector3 forward = Flat(head->GetForward());
            const Vector3 spot = head->GetPosition() + forward * 1.2f;
            const Quaternion turn = forward.sqrMagnitude() > 0.0f ? Quaternion::LookRotation(forward) : Quaternion();
            const std::string id = Text(saved.itemID);
            Il2CppObject* item = AsItem(SpawnItem(id, spot, turn));
            if (!item) {
                if (!SpawnGuard::Blocked(id)) Runtime::Notify(kTitle, "Could not spawn " + build->name + ", join a room first");
                return;
            }
            if (!SpawnGuard::Begin(guard)) return;
            apply[item](state, false, false, true, false);
            for (int i = 1; i < build->pieces; ++i) SpawnPace::Count();
            Runtime::Notify(kTitle, "Spawned " + build->name);
        }
    }

    bool Supported() {
        static const bool supported = [] {
            return Matches("ApiUserLoadoutItem", kItemLayout) && Matches("ApiUserLoadoutStuckChild", kChildLayout) && HasMethod("GrabbableItem", "Serialize", 8)
                    && HasMethod("GrabbableItem", "Deserialize", 5) && HasMethod("GrabbableObject", "get_rootGrabbable", 0) && HasMethod("GrabbableItemState", "FromAPI", 5)
                    && HasMethod("GoopInventionPreviewBuilder", "ParseLoadoutItemJson", 1) && HasMethod("GrabbableItemUtils", "TryGetGrabbableItem", 2)
                    && StateRoot().IsValid() && StateRoot().GetMethod("get_state", 0).IsValid() && Weapons::CanSeeHeldItems();
        }();
        return supported;
    }

    void SaveHeld(const std::string& name) {
        static BNM::Method<SavedItem> save = Find("GrabbableItem").GetMethod("Serialize", 8);
        Il2CppObject* item = HeldBuild();
        if (!item) {
            Runtime::Notify(kTitle, "Hold the goop build you want to save");
            return;
        }
        Il2CppObject* filter = nullptr;
        const SavedItem saved = save[item](false, false, 0, 0, false, filter, true, false);
        auto build = GoopStore::Read(name, Write(saved).dump(-1, ' ', false, json::error_handler_t::replace));
        if (!build) {
            Runtime::Notify(kTitle, "This can't be saved, builds go up to " + std::to_string(GoopStore::kMostPieces) + " pieces");
            return;
        }
        if (build->pieces < 2) {
            Runtime::Notify(kTitle, "Nothing is stuck to it, use goop to stick items together first");
            return;
        }
        const int pieces = build->pieces;
        if (!GoopStore::Add(std::move(*build))) {
            Runtime::Notify(kTitle, "Could not save the build");
            return;
        }
        const auto added = GoopStore::Picked();
        Runtime::Notify(kTitle, "Saved " + added->name + " with " + std::to_string(pieces) + " pieces");
        if (Online::Connected()) Upload(added->name, added->data);
    }

    void AddByCode(const std::string& code) {
        Online::FindBuild(code, [code](bool worked, const std::string& answer, const std::string& data) {
            auto build = worked ? GoopStore::Read(answer, data) : std::nullopt;
            if (!build) {
                Runtime::Notify(kTitle, worked ? "That build is broken" : "Could not get it: " + answer);
                return;
            }
            build->code = code;
            if (GoopStore::Add(std::move(*build))) Runtime::Notify(kTitle, "Added " + GoopStore::Picked()->name + ", press Spawn Goop Build");
            else Runtime::Notify(kTitle, "Could not save the build");
        });
    }

    void GetCode(const std::string& name) {
        for (const GoopStore::Build& build : GoopStore::All()) if (build.name == name) return Upload(build.name, build.data);
    }

    void Remove(const std::string& name) {
        for (const GoopStore::Build& build : GoopStore::All()) {
            if (build.name != name) continue;
            if (!build.code.empty()) Online::DeleteBuild(build.code);
            GoopStore::Remove(name);
            Runtime::Notify(kTitle, "Deleted " + name);
        }
    }

    void Register() {
        Registry::AddButton(Category::kGoop, "Spawn Goop Build", "Spawns the picked build in front of you", Spawn).supported = Supported;
    }
}
