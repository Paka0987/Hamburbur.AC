#include "Weapons.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"

#include <array>
#include <deque>
#include <initializer_list>
#include <map>

namespace Hamburbur::Weapons {
    using namespace Game;

    namespace {
        constexpr double kFireDelay = 0.05;
        constexpr std::ptrdiff_t kShootTimeOffset = 0x34;
        constexpr std::ptrdiff_t kPushOffsets[] = {0x2C, 0x30};

        struct FloatPair {
            float first = 0.0f;
            float second = 0.0f;
        };

        struct LoadedState {
            bool loaded = false;
            int ammo = 0;
        };

        struct Overrides {
            struct Entry {
                Pin object;
                std::ptrdiff_t offset = 0;
                float original = 0.0f;
            };
            std::deque<Entry> entries;

            static float& At(void* object, std::ptrdiff_t offset) {
                return *reinterpret_cast<float*>(static_cast<char*>(object) + offset);
            }

            void Set(void* object, std::ptrdiff_t offset, float value) {
                bool known = false;
                for (const Entry& entry : entries) known = known || (entry.offset == offset && entry.object.Get() == object);
                if (!known) {
                    Entry& entry = entries.emplace_back();
                    entry.object.Set(object);
                    entry.offset = offset;
                    entry.original = At(object, offset);
                }
                At(object, offset) = value;
            }

            void Set(void* object, const BNM::FieldBase& field, float value) {
                if (field.IsValid()) Set(object, static_cast<std::ptrdiff_t>(field.GetOffset()), value);
            }

            void Restore() {
                for (Entry& entry : entries) {
                    if (void* object = entry.object.Get()) At(object, entry.offset) = entry.original;
                    entry.object.Set(nullptr);
                }
                entries.clear();
            }
        };

        std::atomic<bool> infiniteAmmo{false};
        std::atomic<bool> rapidFiring{false};
        std::atomic<bool> noCooldown{false};
        std::atomic<bool> noRecoil{false};
        Overrides cooldowns;
        Overrides pushes;
        Overrides shotgunCooldowns;
        Overrides laserHeat;
        Overrides laserRange;
        double nextFire = 0.0;
        std::map<void*, int> rocketTypes;

        bool Loaded() { return infiniteAmmo; }
        bool Firing() { return rapidFiring; }
        bool Ready() { return infiniteAmmo || rapidFiring; }

        ::Component* Held(bool left) {
            static BNM::Method<Il2CppObject*> local = NetPlayer::Type().GetMethod("get_localPlayer", 0);
            static BNM::Method<Il2CppObject*> hand = NetPlayer::Type().GetMethod("GetHandInteractor", 1);
            static BNM::Method<Il2CppObject*> anchor = Find("HandInteractor").GetMethod("get_itemAnchor", 0);
            static BNM::Method<Il2CppObject*> object = Find("AttachedItemAnchor").GetMethod("get_grabbableObject", 0);
            if (!hand.IsValid() || !anchor.IsValid() || !object.IsValid()) return nullptr;
            Il2CppObject* mine = local();
            if (!mine || !reinterpret_cast<NetPlayer*>(mine)->Alive()) return nullptr;
            Il2CppObject* interactor = hand[mine](left ? 0 : 1);
            Il2CppObject* slot = interactor ? anchor[interactor]() : nullptr;
            auto* item = slot ? reinterpret_cast<::Component*>(object[slot]()) : nullptr;
            return item && item->Alive() ? item : nullptr;
        }

        ::Component* As(::Component* item, const char* name) {
            static std::map<std::string, BNM::MonoType*> types;
            auto found = types.find(name);
            if (found == types.end()) {
                const BNM::Class type = Find(name);
                found = types.emplace(name, type.IsValid() ? type.GetMonoType() : nullptr).first;
            }
            if (!item || !found->second) return nullptr;
            struct Known {
                Ref<::Component> item;
                Ref<::Component> part;
                double expires = 0.0;
            };
            static std::map<std::string, std::array<Known, 2>> cache;
            auto& known = cache[name];
            const double now = Runtime::Now();
            for (Known& entry : known) if (now < entry.expires && entry.item.Get() == item) return entry.part.Get();
            Known& entry = known[known[0].expires <= known[1].expires ? 0 : 1];
            ::Component* part = item->GetComponentInChildren(found->second, true);
            entry.item.Set(item);
            entry.part.Set(part && part->Alive() ? part : nullptr);
            entry.expires = now + 0.5;
            return entry.part.Get();
        }

        Il2CppObject* GunConfig(Il2CppObject* gun) {
            static BNM::Method<Il2CppObject*> method = Find("Gun").GetMethod("get_config", 0);
            return gun && method.IsValid() ? method[gun]() : nullptr;
        }

        BNM::FieldBase ShootTime(Il2CppObject* config) { return BNM::Class(config).GetField("shootTime"); }

        void ClearShootTimer(Il2CppObject* gun) {
            static BNM::Method<void> method = Find("Gun").GetMethod("set_shootTimer", 1);
            if (gun && method.IsValid()) method[gun](0);
        }

        bool (*oldShoot)(void*, void*) = nullptr;
        bool NewShoot(void* self, void* method) {
            if (self && (noCooldown || noRecoil)) {
                auto* gun = static_cast<Il2CppObject*>(self);
                if (Il2CppObject* config = GunConfig(gun)) {
                    const BNM::FieldBase time = ShootTime(config);
                    if (noCooldown) cooldowns.Set(config, time, 0.0f);
                    if (noRecoil && time.IsValid() && static_cast<std::ptrdiff_t>(time.GetOffset()) == kShootTimeOffset) {
                        for (const std::ptrdiff_t offset : kPushOffsets) pushes.Set(config, offset, 0.0f);
                    }
                }
                if (noCooldown) ClearShootTimer(gun);
            }
            return oldShoot(self, method);
        }

        void (*oldRailgun)(void*, Vector3, std::uint8_t, void*) = nullptr;
        void NewRailgun(void* self, Vector3 direction, std::uint8_t charge, void* method) {
            if (!noRecoil) oldRailgun(self, direction, charge, method);
        }

        FloatPair (*oldKnockback)(void*, int, void*) = nullptr;
        FloatPair NewKnockback(void* self, int type, void* method) { return noRecoil ? FloatPair{} : oldKnockback(self, type, method); }

        template <int Slot>
        struct HandRecoil {
            static inline Vector3 (*original)(void*, void*) = nullptr;
            static Vector3 Replacement(void* self, void* method) { return noRecoil ? Vector3(0.0f, 0.0f, 0.0f) : original(self, method); }
        };

        Vector3 (*oldHandRecoil)(void*, int, void*) = nullptr;
        Vector3 NewHandRecoil(void* self, int side, void* method) {
            return noRecoil ? Vector3(0.0f, 0.0f, 0.0f) : oldHandRecoil(self, side, method);
        }

        template <typename Replacement, typename Original>
        void Hook(const char* type, const char* name, int parameters, Replacement replacement, Original& original) {
            const BNM::Class owner = Find(type);
            if (!owner.IsValid()) return;
            const auto method = owner.GetMethod(name, parameters);
            if (method.IsValid()) BNM::BasicHook(method, replacement, original);
        }

        template <int Slot, typename Value, Value Forced, bool (*When)()>
        struct Getter {
            static inline Value (*original)(void*, void*) = nullptr;
            static Value Replacement(void* self, void* method) { return When() ? Forced : original(self, method); }
            static void Install(const char* type, const char* name) { Hook(type, name, 0, Replacement, original); }
        };

        template <int Slot>
        using Ammo = Getter<Slot, std::uint8_t, 159, Loaded>;
        template <int Slot>
        using LoadedFlag = Getter<Slot, bool, true, Loaded>;
        template <int Slot>
        using FireSlot = Getter<Slot, bool, true, Firing>;

        void KeepRocketLoaded(::Component* rocket) {
            static BNM::Method<LoadedState> get = Find("RPG").GetMethod("get_loadedState", 0);
            static BNM::Method<void> set = Find("RPG").GetMethod("set_loadedState", 1);
            static const bool known = [] {
                if (!get.IsValid() || !set.IsValid()) return false;
                const BNM::Class state(get.GetInfo()->return_type);
                const auto loaded = state.GetField("isLoaded");
                const auto ammo = state.GetField("ammoType");
                return loaded.IsValid() && ammo.IsValid() && loaded.GetOffset() == offsetof(LoadedState, loaded)
                        && ammo.GetOffset() == offsetof(LoadedState, ammo);
            }();
            if (!known) return;
            LoadedState state = get[rocket]();
            if (state.loaded) {
                rocketTypes[rocket] = state.ammo;
                return;
            }
            const auto type = rocketTypes.find(rocket);
            if (type != rocketTypes.end()) state.ammo = type->second;
            state.loaded = true;
            set[rocket](state);
        }

        void KeepLoaded() {
            for (bool left : {true, false}) {
                if (::Component* rocket = As(Held(left), "RPG")) KeepRocketLoaded(rocket);
            }
        }

        void FireRifle(::Component* rifle) {
            static BNM::Class type = Find("PrecisionRifle");
            static BNM::Method<void> chamber = type.GetMethod("set__isChambered", 1);
            static BNM::Method<void> ammo = type.GetMethod("set__ammoLeft", 1);
            static BNM::Field<Il2CppObject*> gun = type.GetField("_gun");
            static BNM::Field<bool> held = type.GetField("_triggerButtonHeld");
            static BNM::Field<bool> squeezed = type.GetField("_triggerSqueezed");
            if (infiniteAmmo && ammo.IsValid()) ammo[rifle](static_cast<BNM::Types::byte>(99));
            if (gun.IsValid()) ClearShootTimer(gun[static_cast<void*>(rifle)].Get());
            if (held.IsValid()) held[static_cast<void*>(rifle)].Set(true);
            if (squeezed.IsValid()) squeezed[static_cast<void*>(rifle)].Set(true);
            if (chamber.IsValid()) chamber[rifle](true);
        }

        void RapidFire() {
            rapidFiring = input.now.leftTrigger || input.now.rightTrigger;
            const double now = Runtime::Now();
            if (!rapidFiring || now < nextFire) return;
            nextFire = now + kFireDelay;
            static BNM::Class type = Find("GrabbableObject");
            static BNM::Method<void> use = type.GetMethod("HandleTriggerUse", 0);
            static BNM::Method<void> release = type.GetMethod("HandleTriggerUseUp", 0);
            for (bool left : {true, false}) {
                if (!(left ? input.now.leftTrigger : input.now.rightTrigger)) continue;
                ::Component* item = Held(left);
                if (!item || As(item, "Hookshot") || As(item, "Minigun") || As(item, "MiningLaser")) continue;
                if (::Component* rifle = As(item, "PrecisionRifle")) {
                    FireRifle(rifle);
                    continue;
                }
                use[item]();
                if (release.IsValid()) release[item]();
            }
        }

        void ShotgunCooldown() {
            static BNM::Class type = Find("Shotgun");
            static BNM::Field<float> reload = type.GetField("_reloadTimer");
            static BNM::Field<Il2CppObject*> gun = type.GetField("_gun");
            static BNM::Method<void> ammo = type.GetMethod("set__ammoLeft", 1);
            for (bool left : {true, false}) {
                ::Component* shotgun = As(Held(left), "Shotgun");
                if (!shotgun) continue;
                if (reload.IsValid()) reload[static_cast<void*>(shotgun)].Set(0.0f);
                if (ammo.IsValid()) ammo[shotgun](static_cast<BNM::Types::byte>(99));
                if (!gun.IsValid()) continue;
                if (Il2CppObject* config = GunConfig(gun[static_cast<void*>(shotgun)].Get())) shotgunCooldowns.Set(config, ShootTime(config), 0.01f);
            }
        }

        void LaserHeat() {
            static BNM::Class type = Find("MiningLaser");
            static BNM::FieldBase penalty = type.GetField("_overheatPenaltyDelay");
            static BNM::FieldBase regenDelay = type.GetField("_regenDelay");
            static BNM::FieldBase hitDelay = type.GetField("_hitInterval");
            static BNM::FieldBase drain = type.GetField("_consumedFuelPerSecond");
            static BNM::FieldBase regen = type.GetField("_regenFuelPerSecond");
            static const auto either = [](const char* first, const char* second) {
                const BNM::FieldBase field = type.GetField(first);
                return field.IsValid() ? field : type.GetField(second);
            };
            static BNM::Field<bool> hot = either("__didOverheat", "_didOverheat");
            static BNM::Field<float> fuel = either("__fuel", "_fuel");
            static BNM::Field<float> full = type.GetField("_maxFuel");
            for (bool left : {true, false}) {
                ::Component* laser = As(Held(left), "MiningLaser");
                if (!laser) continue;
                for (const BNM::FieldBase& field : {penalty, regenDelay, hitDelay, drain}) laserHeat.Set(laser, field, 0.0f);
                laserHeat.Set(laser, regen, 999.0f);
                if (hot.IsValid()) hot[static_cast<void*>(laser)].Set(false);
                if (fuel.IsValid() && full.IsValid()) fuel[static_cast<void*>(laser)].Set(full[static_cast<void*>(laser)].Get());
            }
        }

        void LaserRange() {
            static BNM::FieldBase range = Find("MiningLaser").GetField("_maxDistance");
            for (bool left : {true, false}) {
                if (::Component* laser = As(Held(left), "MiningLaser")) laserRange.Set(laser, range, 9999.0f);
            }
        }
    }

    ::Component* HeldItem(bool left) { return Held(left); }

    bool CanSeeHeldItems() {
        return HasMethod("NetPlayer", "GetHandInteractor", 1) && HasMethod("HandInteractor", "get_itemAnchor", 0)
                && HasMethod("AttachedItemAnchor", "get_grabbableObject", 0);
    }

    void Register() {
        using namespace Registry;
        const std::string weapons = Category::kHeldWeapons;
        const auto holding = CanSeeHeldItems;

        AddToggle(weapons, "Infinite Ammo", "Guns stay loaded, including the RPG, minigun and water gun", KeepLoaded,
                  [] { infiniteAmmo = true; }, [] {
                      infiniteAmmo = false;
                      rocketTypes.clear();
                  });
        AddToggle(weapons, "Rapid Fire", "Hold a trigger to fire what you hold 20 times a second", RapidFire, {}, [] { rapidFiring = false; })
                .supported = [holding] { return holding() && HasMethod("GrabbableObject", "HandleTriggerUse", 0); };
        AddToggle(weapons, "No Gun Cooldown", "Removes the wait between shots", {}, [] { noCooldown = true; }, [] {
            noCooldown = false;
            cooldowns.Restore();
        }).supported = [] { return HasMethod("Gun", "Shoot", 0) && HasMethod("Gun", "get_config", 0); };
        AddToggle(weapons, "No Shotgun Cooldown", "Removes the reload and the wait between shots of a held shotgun", ShotgunCooldown, {},
                  [] { shotgunCooldowns.Restore(); })
                .supported = [holding] { return holding() && HasField("Shotgun", "_reloadTimer"); };
        AddToggle(weapons, "No Recoil", "Guns do not push you or kick your hands", {}, [] { noRecoil = true; }, [] {
            noRecoil = false;
            pushes.Restore();
        }).supported = [] { return HasMethod("Gun", "Shoot", 0) || HasMethod("PlayerController", "GetHandRecoilOffset", 1); };
        AddToggle(weapons, "No Laser Overheat", "The mining laser never overheats or runs out of fuel", LaserHeat, {}, [] { laserHeat.Restore(); })
                .supported = [holding] { return holding() && HasField("MiningLaser", "_maxFuel"); };
        AddToggle(weapons, "Infinite Laser Range", "The mining laser reaches as far as you can see", LaserRange, {}, [] { laserRange.Restore(); })
                .supported = [holding] { return holding() && HasField("MiningLaser", "_maxDistance"); };
    }

    void InstallHooks() {
        LoadedFlag<0>::Install("FlareGun", "get_hasAmmo");
        Ammo<0>::Install("Revolver", "get_ammoLoaded");
        LoadedFlag<1>::Install("Revolver", "get_isHammerCocked");
        Ammo<1>::Install("Shotgun", "get__ammoLeft");
        Ammo<2>::Install("ArenaShotgun", "get__ammoLeft");
        Ammo<3>::Install("AutoReloadGun", "get__ammoLeft");
        Ammo<4>::Install("Pistol", "get__ammoLeft");
        Ammo<5>::Install("PrecisionRifle", "get__ammoLeft");
        Ammo<6>::Install("BBGun", "get__ammoLeft");
        Ammo<7>::Install("Hydra", "get__ammoLeft");
        Ammo<8>::Install("WireframeGun", "get__ammoLeft");
        Ammo<9>::Install("WaterGun", "get__ammoLeft");
        LoadedFlag<2>::Install("WaterGun", "get_isLoaded");
        LoadedFlag<3>::Install("PorcuspinePistol", "get_isLoaded");
        Getter<0, std::uint16_t, 0x3FF, Loaded>::Install("PorcuspinePistol", "get__quillMask");
        Getter<1, std::uint16_t, 999, Loaded>::Install("Minigun", "get_n_ammo");
        Getter<0, bool, true, Ready>::Install("PrecisionRifle", "get_isReadyToFire");
        Getter<1, bool, true, Ready>::Install("PrecisionRifle", "get__isChambered");
        Getter<0, bool, false, Ready>::Install("PrecisionRifle", "get_isCoolingDown");
        FireSlot<0>::Install("BBGun", "TryClaimFireSlot");
        FireSlot<1>::Install("WaterGun", "TryClaimFireSlot");
        Hook("Gun", "Shoot", 0, NewShoot, oldShoot);
        Hook("Railgun", "ApplyRecoil", 2, NewRailgun, oldRailgun);
        Hook("RPGLoadedAmmoConfig", "GetKnockbackForces", 1, NewKnockback, oldKnockback);
        Hook("PlayerController", "get_leftHandRecoilOffset", 0, HandRecoil<0>::Replacement, HandRecoil<0>::original);
        Hook("PlayerController", "get_rightHandRecoilOffset", 0, HandRecoil<1>::Replacement, HandRecoil<1>::original);
        Hook("PlayerController", "GetHandRecoilOffset", 1, NewHandRecoil, oldHandRecoil);
    }
}
