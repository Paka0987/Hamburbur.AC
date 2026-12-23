#include "Projectiles.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Gun.hpp"
#include "ItemMods.hpp"
#include "Prefabs.hpp"
#include "Scene.hpp"

#include <cstdlib>
#include <iterator>

namespace Hamburbur::Projectiles {
    using namespace Game;

    namespace {
        constexpr const char* kPrefabs[] = {"RPGRocket", "RPGRocketEgg", "RPGRocketShoe", "RPGRocketSpear", "GrenadeProjectile",
                                            "FlareGunProjectile", "rebar_projectile", "ExplosiveEgg", "ExplosiveEggClustered"};
        constexpr int kCount = static_cast<int>(std::size(kPrefabs));
        constexpr int kRandom = kCount;
        constexpr const char* kSnowball = "item_snowball";
        constexpr float kSpacing = 0.5f;

        Gun gun;

        int Picked() {
            const int picked = Options::projectile.Int();
            return picked == kRandom ? std::rand() % (kCount + 1) : picked;
        }

        ::Component* Launch(Vector3 position, Vector3 direction) {
            const int picked = Picked();
            ::Component* object = picked < kCount ? Prefabs::Spawn(kPrefabs[picked], position, Scene::Look(direction))
                                                  : reinterpret_cast<::Component*>(SpawnItem(kSnowball, position, Scene::Look(direction)));
            if (object && object->Alive()) ItemMods::Push(object, direction * Options::projectileSpeed.Float());
            return object;
        }

        void Fire(const RaycastHit& hit) {
            const Vector3 hand = (Options::gunHand.Int() == 1 ? player->LeftHand() : player->RightHand())->GetPosition();
            const Vector3 path = hit.point - hand;
            if (path.magnitude() < 0.1f) return;
            const Vector3 direction = Vector3::Normalize(path);
            ItemMods::SpawnMany(kSpacing, [start = hand + direction * 1.2f, direction](Vector3 offset) { return Launch(start + offset, direction); }, true);
        }

        void SpawnInFront() {
            ::Transform* head = player->Head();
            const Vector3 direction = head->GetForward();
            const Vector3 centre = head->GetPosition() + direction * 2.0f;
            ItemMods::SpawnMany(kSpacing, [centre, direction](Vector3 offset) { return Launch(centre + offset, direction); }, true);
        }
    }

    ::Component* Launch(int kind, Vector3 position, Vector3 direction, float speed) {
        ::Component* object = Prefabs::Spawn(kPrefabs[kind], position, Scene::Look(direction));
        if (!object || !object->Alive()) return nullptr;
        ItemMods::Push(object, direction * speed);
        ItemMods::HoldShot(object);
        return object;
    }

    void Register() {
        using namespace Registry;
        const std::string category = Category::kProjectiles;
        AddToggle(category, "Projectile Gun", "Grip to aim, hold trigger to shoot the projectile from Spawning Settings", [] {
            gun.Tick(ItemMods::SpawnDelay(), Fire, false);
        }, {}, [] { gun.Hide(); }, kGunNames).supported = Prefabs::CanSpawn;
        AddButton(category, "Spawn Projectiles", "Launches the picked projectile from in front of you", SpawnInFront).supported = Prefabs::CanSpawn;
    }
}
