#include "Prefabs.hpp"
#include "BurgerBot.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Data.hpp"
#include "Gun.hpp"
#include "ItemMods.hpp"
#include "SpawnGuard.hpp"
#include "SpawnPace.hpp"

#include <algorithm>
#include <memory>

namespace Hamburbur::Prefabs {
    using namespace Game;

    namespace {
        constexpr float kNearest = 2.5f;

        using Entry = std::unique_ptr<Ref<::Component>>;

        std::vector<Entry> spawned;
        Gun spawnGun;
        Gun deleteGun;

        BNM::Class ObjectType() {
            static BNM::Class type("Fusion", "NetworkObject");
            return type;
        }

        BNM::Method<Il2CppObject*>& Runner() {
            static BNM::Method<Il2CppObject*> method = Find("PrefabGenerator").GetMethod("get_runner", 0);
            return method;
        }

        BNM::Method<void>& Despawn() {
            static BNM::Method<void> method = BNM::Class("Fusion", "NetworkRunner").GetMethod("Despawn", 1);
            return method;
        }

        BNM::Method<bool>& HasAuthority() {
            static BNM::Method<bool> method = ObjectType().GetMethod("get_HasStateAuthority", 0);
            return method;
        }

        BNM::Method<bool>& IsChildOf() {
            static BNM::Method<bool> method = BNM::Class("UnityEngine", "Transform").GetMethod("IsChildOf", 1);
            return method;
        }

        void Prune() {
            std::erase_if(spawned, [](const Entry& entry) {
                if (entry->Get()) return false;
                entry->Set(nullptr);
                return true;
            });
        }

        bool Delete(::Component* object) {
            static BNM::Method<void> request = ObjectType().GetMethod("RequestStateAuthority", 0);
            Il2CppObject* runner = Runner()();
            if (!runner) return false;
            if (!HasAuthority()[object]()) {
                if (request.IsValid()) request[object]();
                return false;
            }
            Despawn()[runner](object);
            return true;
        }

        ::Component* Aimed(const RaycastHit& hit) {
            auto* collider = static_cast<::Component*>(hit.GetCollider());
            ::Transform* touched = collider && collider->Alive() ? collider->GetTransform() : nullptr;
            ::Component* nearest = nullptr;
            float distance = kNearest;
            for (const Entry& entry : spawned) {
                ::Component* object = entry->Get();
                if (!object) continue;
                ::Transform* transform = object->GetTransform();
                if (touched && IsChildOf()[touched](transform)) return object;
                const float away = Vector3::Distance(transform->GetPosition(), hit.point);
                if (away >= distance) continue;
                distance = away;
                nearest = object;
            }
            return nearest;
        }

        void DeleteAimed(const RaycastHit& hit) {
            Prune();
            ::Component* object = Aimed(hit);
            if (!object) Runtime::Notify("Prefab Delete Gun", "Aim at something you spawned");
            else if (!Delete(object)) Runtime::Notify("Prefab Delete Gun", "Someone else holds it, try again");
        }

        void DeleteLast() {
            Prune();
            if (spawned.empty()) Runtime::Notify("Delete Last Prefab", "Nothing left to delete");
            else if (!Delete(spawned.back()->Get())) Runtime::Notify("Delete Last Prefab", "Someone else holds it, try again");
        }

        void DeleteAll() {
            ItemMods::StopSpawning();
            BurgerBot::Forget();
            Prune();
            int left = 0;
            for (const Entry& entry : spawned) {
                ::Component* object = entry->Get();
                if (object && !Delete(object)) ++left;
            }
            if (left > 0) Runtime::Notify("Delete All Prefabs", std::to_string(left) + " held by others, try again");
        }

        Quaternion Facing() {
            Vector3 forward = player->Head()->GetForward();
            forward.y = 0.0f;
            return forward.sqrMagnitude() > 0.0001f ? Quaternion::LookRotation(Vector3::Normalize(forward)) : Quaternion();
        }

        const std::string& Picked() { return Data::prefabs[Options::prefab.Int()]; }
    }

    bool CanDelete() {
        return ObjectType().IsValid() && Runner().IsValid() && Despawn().IsValid() && HasAuthority().IsValid() && IsChildOf().IsValid();
    }

    bool CanSpawn() { return HasMethod("NetworkPrefabSheet", "GetByName", 1) && HasMethod("PrefabGenerator", "SpawnNetworkObject", 3); }

    void Track(Il2CppObject* object) {
        auto* component = reinterpret_cast<::Component*>(object);
        if (!component || !component->Alive() || !ObjectType().IsValid()) return;
        ::Component* network = component->GetComponentInParent(ObjectType().GetMonoType(), true);
        if (!network || !network->Alive()) return;
        Prune();
        spawned.push_back(std::make_unique<Ref<::Component>>());
        spawned.back()->Set(network);
    }

    std::vector<::Component*> Tracked() {
        Prune();
        std::vector<::Component*> result;
        for (const Entry& entry : spawned) if (::Component* object = entry->Get()) result.push_back(object);
        return result;
    }

    bool Exists(::Component* object) {
        static BNM::Method<bool> valid = ObjectType().GetMethod("get_IsValid", 0);
        if (!object || !object->Alive()) return false;
        if (!valid.IsValid()) return true;
        ::Component* network = object->GetComponentInParent(ObjectType().GetMonoType(), true);
        return network && network->Alive() && valid[network]();
    }

    bool Mine(::Component* object) {
        if (!object || !object->Alive() || !ObjectType().IsValid() || !HasAuthority().IsValid()) return false;
        ::Component* network = object->GetComponentInParent(ObjectType().GetMonoType(), true);
        return network && network->Alive() && HasAuthority()[network]();
    }

    void Reclaim(::Component* object) {
        static BNM::Method<void> request = ObjectType().GetMethod("RequestStateAuthority", 0);
        if (!object || !object->Alive() || !request.IsValid()) return;
        ::Component* network = object->GetComponentInParent(ObjectType().GetMonoType(), true);
        if (network && network->Alive()) request[network]();
    }

    void Remove(::Component* object) {
        if (!CanDelete() || !Mine(object)) return;
        Delete(object->GetComponentInParent(ObjectType().GetMonoType(), true));
    }

    ::Component* Spawn(const std::string& name, Vector3 position, Quaternion rotation) {
        static BNM::Class type = Find("NetworkPrefabSheet");
        static BNM::Method<Il2CppObject*> getInstance = type.GetMethod("get_instance", 0);
        static BNM::Method<Il2CppObject*> getByName = type.GetMethod("GetByName", 1);
        static BNM::Method<Il2CppObject*> spawn = Find("PrefabGenerator").GetMethod("SpawnNetworkObject", 3);
        if (std::find(Data::mobs.begin(), Data::mobs.end(), name) != Data::mobs.end()) {
            Runtime::Notify("Blocked", "Monsters crash the game as prefabs, use Spawn Monster");
            return nullptr;
        }
        Il2CppObject* sheet = getInstance();
        Il2CppObject* prefab = sheet ? getByName[sheet](BNM::CreateMonoString(name)) : nullptr;
        if (!prefab) {
            Runtime::Notify("Not found", name);
            return nullptr;
        }
        if (!SpawnGuard::Begin(name)) return nullptr;
        SpawnPace::Count();
        Il2CppObject* object = spawn(prefab, position, rotation);
        if (!object) {
            Runtime::Notify("Could not spawn " + name, "Join a room first");
            return nullptr;
        }
        Track(object);
        return reinterpret_cast<::Component*>(object);
    }

    void Register() {
        using namespace Registry;
        const std::string category = Category::kPrefabs;
        AddToggle(category, "Prefab Gun", "Spawns the prefab picked in Prefab List", [] {
            spawnGun.Tick(ItemMods::SpawnDelay(), [](const RaycastHit& hit) {
                ItemMods::SpawnMany(1.5f, [place = hit.point + Vector3(0.0f, 0.1f, 0.0f), name = Picked(), facing = Facing()](Vector3 offset) { return Spawn(name, place + offset, facing); });
            });
        }, {}, [] { spawnGun.Hide(); }, kGunNames).supported = CanSpawn;
        AddToggle(category, "Prefab Delete Gun", "Deletes prefabs, items and monsters you spawned", [] {
            deleteGun.Tick(0.2f, DeleteAimed);
        }, {}, [] { deleteGun.Hide(); }, kGunNames).supported = CanDelete;
        AddButton(category, "Spawn Prefab", "Spawns the picked prefab in front of you", [] {
            Vector3 forward = player->Head()->GetForward();
            forward.y = 0.0f;
            if (forward.sqrMagnitude() > 0.0001f) forward = Vector3::Normalize(forward);
            const Vector3 centre = player->Head()->GetPosition() + forward * 3.0f;
            ItemMods::SpawnMany(1.5f, [centre, name = Picked(), facing = Facing()](Vector3 offset) { return Spawn(name, centre + offset, facing); });
        }).supported = CanSpawn;
        AddButton(category, "Delete Last Prefab", "Deletes the last thing you spawned", DeleteLast).supported = CanDelete;
        AddButton(category, "Delete All Prefabs", "Deletes everything you spawned", DeleteAll).supported = CanDelete;
        AddButton(category, "Unblock Crashed Spawns", "Lets you spawn things again that were blocked for crashing the game", SpawnGuard::Forgive);
    }
}
