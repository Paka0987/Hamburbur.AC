#include "Mods.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Data.hpp"
#include "AirStrike.hpp"
#include "BlackHole.hpp"
#include "BotWalk.hpp"
#include "Builder.hpp"
#include "BurgerBot.hpp"
#include "Domain.hpp"
#include "Dumper.hpp"
#include "Emotes.hpp"
#include "Experimental.hpp"
#include "Giveaway.hpp"
#include "Goop.hpp"
#include "Gun.hpp"
#include "HollowPurple.hpp"
#include "ItemMods.hpp"
#include "ItemWeight.hpp"
#include "Kits.hpp"
#include "LinePool.hpp"
#include "Loot.hpp"
#include "MenuUsers.hpp"
#include "Monsters.hpp"
#include "Motion.hpp"
#include "Movement.hpp"
#include "Prefabs.hpp"
#include "Projectiles.hpp"
#include "Protection.hpp"
#include "QuickWheel.hpp"
#include "Rig.hpp"
#include "Size.hpp"
#include "Survival.hpp"
#include "Tags.hpp"
#include "Travel.hpp"
#include "VoiceChanger.hpp"
#include "Vision.hpp"
#include "Weapons.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <unordered_set>

namespace Hamburbur::Mods {
    using namespace Game;

    namespace {
        constexpr float kSpawnRate = -2.0f;

        struct ScaledFields {
            std::vector<const char*> names;
            std::vector<float> originals;
            Player* owner = nullptr;

            explicit ScaledFields(std::vector<const char*> names) : names(std::move(names)) {}

            void Apply(float multiplier) {
                if (owner != player) {
                    owner = player;
                    originals.clear();
                    for (const char* name : names) originals.push_back(player->Get(name));
                }
                for (std::size_t i = 0; i < names.size(); ++i) player->Set(names[i], originals[i] * multiplier);
            }

            void Restore() {
                if (owner && owner == player) {
                    for (std::size_t i = 0; i < names.size(); ++i) player->Set(names[i], originals[i]);
                }
                owner = nullptr;
            }
        };

        struct GravityHold {
            Player* owner = nullptr;
            Vector3 original;

            Vector3 Base() {
                if (owner != player) {
                    owner = player;
                    original = player->Gravity();
                }
                return original;
            }

            void Restore() {
                if (owner && owner == player) player->SetGravity(original);
                owner = nullptr;
            }
        };

        ScaledFields speedFields({"maxJumpSpeed", "jumpMultiplier"});
        ScaledFields gripFields({"maxJumpSpeed", "jumpMultiplier"});
        ScaledFields slipFields({"defaultSlideFactor"});
        ScaledFields armFields({"baseMaxArmLength"});
        GravityHold gravityHold;
        GravityHold spiderHold;

        void JoystickFly() {
            ::Transform* body = player->Body()->GetTransform();
            float vertical = input.rightY;
            if (Options::flyBob.On()) vertical += std::sin(static_cast<float>(Runtime::Now()) * 2.0f) * 0.05f;
            const Vector3 target = (Flat(body->GetRight()) * input.leftX + Flat(body->GetForward()) * input.leftY + kUp * vertical)
                    * Options::flySpeed.Float();
            ::Rigidbody* rigid = player->Rigid();
            rigid->SetVelocity(Vector3::Lerp(rigid->GetVelocity(), target, 1.0f - std::exp(-10.0f * DeltaTime())));
        }

        void VeloFly() {
            if (input.now.a) AddVelocity(player->RightHand()->GetForward() * (DeltaTime() * Options::flySpeed.Float() * 2.0f));
        }

        void HeadFly() {
            if (input.now.x) player->Rigid()->SetVelocity(player->Head()->GetForward() * Options::flySpeed.Float());
        }

        void IronMan() {
            for (bool left : {true, false}) {
                if (Grip(left)) AddVelocity(Hand(left)->GetRight() * ((left ? -1.0f : 1.0f) * DeltaTime() * Options::flySpeed.Float() * 2.0f));
            }
        }

        void UpAndDown() {
            const float strength = Options::flySpeed.Float() * 3.0f * DeltaTime();
            if (input.now.rightTrigger) AddVelocity(kUp * strength);
            if (input.now.leftTrigger) AddVelocity(kUp * -strength);
        }

        void Dash() {
            if (input.Pressed(&Buttons::x)) AddVelocity(player->Head()->GetForward() * Options::dashStrength.Float());
        }

        struct Platform {
            Ref<::GameObject> object;
            bool held = false;
        };
        Platform platforms[2];

        void Platforms() {
            for (bool left : {true, false}) {
                Platform& platform = platforms[left ? 0 : 1];
                const bool grip = Grip(left);
                if (grip && !platform.held) {
                    ::Transform* hand = Hand(left);
                    const float size = Options::platformSize.Float();
                    const int shape = Options::platformShape.Int();
                    const auto type = shape == 1 ? ::PrimitiveType::Sphere : shape == 2 ? ::PrimitiveType::Cylinder : ::PrimitiveType::Cube;
                    const bool sticky = Options::platformSticky.On();
                    const float height = shape == 1 ? size : 0.02f;
                    const float drop = sticky ? 0.0f : 0.06f + height * 0.5f;
                    ::GameObject* object = Primitive(type, hand->GetPosition() - kUp * drop, Quaternion(), Vector3(size, height, size), ThemeColour(), true);
                    if (Options::platformInvisible.On()) {
                        reinterpret_cast<::Renderer*>(object->GetComponent(::Renderer::GetType()))->SetEnabled(false);
                    }
                    platform.object.Set(object);
                } else if (!grip && platform.held) {
                    platform.object.Destroy();
                }
                platform.held = grip;
            }
        }

        void ClearPlatforms() {
            for (Platform& platform : platforms) {
                platform.object.Destroy();
                platform.held = false;
            }
        }

        double nextIce = 0.0;

        void Frozone() {
            const double now = Runtime::Now();
            if (now < nextIce) return;
            nextIce = now + 0.05;
            for (bool left : {true, false}) {
                if (!Grip(left)) continue;
                ::GameObject* ice = Primitive(::PrimitiveType::Cube, Hand(left)->GetPosition() - kUp * 0.1f,
                                              player->Body()->GetTransform()->GetRotation(), Vector3(0.3f, 0.02f, 0.4f),
                                              Color(0.55f, 0.85f, 1.0f, 1.0f), true);
                ::GameObject::Destroy(ice, 1.0f);
            }
        }

        std::unordered_set<void*> hiddenColliders;
        bool noclipActive = false;

        void SetNoclip(bool active) {
            if (noclipActive == active) return;
            noclipActive = active;
            for (UnityObject* object : Objects(::MeshCollider::GetClass())) {
                auto* collider = reinterpret_cast<::Collider*>(object);
                if (active && collider->GetEnabled()) {
                    collider->SetEnabled(false);
                    hiddenColliders.insert(object);
                } else if (!active && hiddenColliders.count(object)) {
                    collider->SetEnabled(true);
                }
            }
            if (!active) hiddenColliders.clear();
        }

        void GravityModifier() {
            const Vector3 base = gravityHold.Base();
            constexpr float factors[] = {0.0f, 0.35f, 2.0f, -1.0f};
            player->SetGravity(base * factors[Options::gravityType.Int()]);
        }

        void WallAssist() {
            for (bool left : {true, false}) {
                Vector3 normal;
                if (!Grip(left) || !player->Contact(left, normal)) continue;
                if (std::fabs(normal.y) < 0.6f) AddVelocity(normal * (-Options::wallStrength.Float() * 4.0f * DeltaTime()));
            }
        }

        void SpiderWalk() {
            const float strength = spiderHold.Base().magnitude();
            for (bool left : {true, false}) {
                Vector3 normal;
                if (player->Contact(left, normal)) player->SetGravity(normal * -strength);
            }
        }

        bool wasTouching[2] = {};

        void PullMod() {
            for (bool left : {true, false}) {
                bool& previous = wasTouching[left ? 0 : 1];
                Vector3 normal;
                const bool touching = player->Contact(left, normal);
                if (previous && !touching && Grip(left)) {
                    Vector3 velocity = player->Rigid()->GetVelocity();
                    velocity.y = 0.0f;
                    AddVelocity(velocity * (Options::pullStrength.Float() * 0.1f));
                }
                previous = touching;
            }
        }

        Player* scaledOwner = nullptr;
        Vector3 originalScale;

        void LongArms() {
            ::Transform* transform = player->GetTransform();
            if (scaledOwner != player) {
                scaledOwner = player;
                originalScale = transform->GetLocalScale();
            }
            transform->SetLocalScale(originalScale * Options::armLength.Float());
            if (HasField("GorillaLocomotion", "baseMaxArmLength")) armFields.Apply(Options::armLength.Float());
        }

        void RestoreArms() {
            if (scaledOwner && scaledOwner == player) player->GetTransform()->SetLocalScale(originalScale);
            scaledOwner = nullptr;
            armFields.Restore();
        }

        Vector3 lastHands[2];
        bool handsKnown = false;
        std::vector<std::unique_ptr<Ref<NetPlayer>>> cachedPlayers;
        std::vector<std::unique_ptr<Ref<::Component>>> cachedMobs;
        double nextPlayerScan = 0.0;
        double nextMobScan = 0.0;

        BNM::Class MobType() {
            static BNM::Class type = Find("MobController");
            return type;
        }

        std::vector<NetPlayer*> Others() {
            const double now = Runtime::Now();
            if (now >= nextPlayerScan) {
                nextPlayerScan = now + 1.0;
                cachedPlayers.clear();
                for (UnityObject* object : Objects(NetPlayer::Type())) {
                    auto entry = std::make_unique<Ref<NetPlayer>>();
                    entry->Set(reinterpret_cast<NetPlayer*>(object));
                    cachedPlayers.push_back(std::move(entry));
                }
            }
            std::vector<NetPlayer*> result;
            for (const auto& entry : cachedPlayers) {
                NetPlayer* other = entry->Get();
                if (other && !other->IsMine()) result.push_back(other);
            }
            return result;
        }

        std::vector<::Component*> Mobs() {
            const double now = Runtime::Now();
            if (now >= nextMobScan) {
                nextMobScan = now + 0.5;
                cachedMobs.clear();
                for (UnityObject* object : Objects(MobType())) {
                    auto entry = std::make_unique<Ref<::Component>>();
                    entry->Set(reinterpret_cast<::Component*>(object));
                    cachedMobs.push_back(std::move(entry));
                }
            }
            std::vector<::Component*> result;
            for (const auto& entry : cachedMobs) if (auto* mob = entry->Get()) result.push_back(mob);
            return result;
        }

        std::vector<std::pair<NetPlayer*, std::pair<Vector3, Vector3>>> punchHands;

        void PunchMod() {
            const Vector3 head = player->Head()->GetPosition();
            std::vector<std::pair<NetPlayer*, std::pair<Vector3, Vector3>>> next;
            for (NetPlayer* other : Others()) {
                ::Transform* left = other->Part("handLeft");
                ::Transform* right = other->Part("handRight");
                if (!left || !right) continue;
                const Vector3 positions[2] = {left->GetPosition(), right->GetPosition()};
                const auto known = std::find_if(punchHands.begin(), punchHands.end(), [other](const auto& entry) { return entry.first == other; });
                if (known != punchHands.end()) {
                    const Vector3 before[2] = {known->second.first, known->second.second};
                    for (int i = 0; i < 2; ++i) {
                        const Vector3 motion = positions[i] - before[i];
                        if (Vector3::Distance(positions[i], head) < 0.25f && motion.magnitude() > 0.005f) AddVelocity(Vector3::Normalize(motion) * 5.0f);
                    }
                }
                next.push_back({other, {positions[0], positions[1]}});
            }
            punchHands = std::move(next);
        }

        struct Pearl {
            Ref<::GameObject> object;
            Vector3 position;
            Vector3 velocity;
            double expires = 0.0;
            bool flying = false;
        };
        Pearl pearl;

        void EnderPearl() {
            ::Transform* hand = player->RightHand();
            const Vector3 position = hand->GetPosition();
            const Vector3 handVelocity = handsKnown ? (position - lastHands[1]) / std::max(DeltaTime(), 0.001f) : Vector3(0, 0, 0);
            lastHands[1] = position;
            handsKnown = true;

            if (pearl.flying) {
                ::GameObject* object = pearl.object.Get();
                if (!object || Runtime::Now() > pearl.expires) {
                    pearl.object.Destroy();
                    pearl.flying = false;
                    return;
                }
                pearl.velocity += Vector3(0.0f, -9.81f, 0.0f) * DeltaTime();
                const Vector3 step = pearl.velocity * DeltaTime();
                RaycastHit hit;
                if (step.magnitude() > 0.0001f && Runtime::Now() > pearl.expires - 7.85 &&
                    Raycast(pearl.position, Vector3::Normalize(step), hit, step.magnitude() + 0.05f, kMapLayers)) {
                    pearl.object.Destroy();
                    pearl.flying = false;
                    player->Teleport(hit.point + hit.normal * 0.5f);
                    return;
                }
                pearl.position += step;
                object->GetTransform()->SetPosition(pearl.position);
                return;
            }

            ::GameObject* object = pearl.object.Get();
            if (input.now.rightGrip) {
                if (!object) {
                    object = Primitive(::PrimitiveType::Sphere, position, Quaternion(), Vector3(0.1f, 0.1f, 0.1f), Color(0.05f, 0.45f, 0.4f, 1.0f), false);
                    pearl.object.Set(object);
                }
                object->GetTransform()->SetPosition(position);
            } else if (object) {
                pearl.position = position;
                pearl.velocity = handVelocity * 2.0f;
                pearl.expires = Runtime::Now() + 8.0;
                pearl.flying = true;
            }
        }

        void ClearPearl() {
            pearl.object.Destroy();
            pearl.flying = false;
            handsKnown = false;
        }

        struct Web {
            Line line;
            Vector3 anchor;
            float length = 0.0f;
            bool attached = false;
            bool held = false;
        };
        Web webs[2];

        void WebShooters() {
            for (bool left : {true, false}) {
                Web& web = webs[left ? 0 : 1];
                const bool trigger = left ? input.now.leftTrigger : input.now.rightTrigger;
                ::Transform* hand = Hand(left);
                const Vector3 origin = hand->GetPosition();
                if (trigger && !web.held) {
                    RaycastHit hit;
                    web.attached = Raycast(origin, hand->GetForward(), hit, 100.0f, kMapLayers);
                    web.anchor = hit.point;
                    web.length = hit.distance * 0.8f;
                }
                web.held = trigger;
                if (!trigger || !web.attached) {
                    web.attached = false;
                    web.line.Hide();
                    continue;
                }
                const Vector3 rope = web.anchor - origin;
                const float distance = rope.magnitude();
                if (distance > web.length && distance > 0.1f) {
                    const float pull = std::min((distance - web.length) * 8.0f, 40.0f);
                    AddVelocity(rope / distance * (pull * DeltaTime()));
                }
                web.line.Draw({origin, web.anchor}, 0.01f, Color(1.0f, 1.0f, 1.0f, 1.0f), false);
            }
        }

        void ClearWebs() {
            for (Web& web : webs) {
                web.line.Hide();
                web.attached = false;
                web.held = false;
            }
        }

        Gun blankGun;
        Gun teleportGun;
        Gun flyGun;
        Gun itemGun;
        Gun mobGun;
        Gun effectGun;

        std::string ItemId() { return Data::items[Options::item.Int()]; }

        void SpawnPickedItem(Vector3 position) {
            ItemMods::SpawnMany(0.2f, [position, id = ItemId()](Vector3 offset) { return ItemMods::Spawn(id, position + offset, Quaternion()); });
        }

        void SpawnPickedMonster(Vector3 position) {
            Monsters::Spawn(Data::mobs[Options::mob.Int()], position);
        }

        void SlowTime() {
            ::Rigidbody* body = player->Rigid();
            const Vector3 velocity = body->GetVelocity();
            if (velocity.magnitude() > 1.5f) body->SetVelocity(Vector3::Normalize(velocity) * 1.5f);
        }
        int Effect() { return Data::vfx[Options::vfx.Int()]; }

        double nextEffect = 0.0;
        double nextSound = 0.0;
        double nextRainbow = 0.0;

        void HandEffects() {
            const double now = Runtime::Now();
            if (!input.now.rightGrip || now < nextEffect) return;
            nextEffect = now + 0.15;
            PlayEffect(Effect(), player->RightHand()->GetPosition(), player->RightHand()->GetRotation());
        }

        void SoundButton() {
            const double now = Runtime::Now();
            if (!input.Pressed(&Buttons::x) || now < nextSound) return;
            nextSound = now + 1.0;
            PlaySound(143, player->LeftHand()->GetPosition());
        }

        void RainbowMonsters() {
            static BNM::Method<void> method = MobType().GetMethod("RPC_SetColorHSV", {"duration", "hue", "saturation", "brightness"});
            const double now = Runtime::Now();
            if (now < nextRainbow) return;
            nextRainbow = now + 0.2;
            const float hue = static_cast<float>(std::fmod(now * 0.25, 1.0));
            for (::Component* mob : Mobs()) method[mob](0.3f, hue, 1.0f, 1.0f);
        }

        void KillMonsters() {
            for (::Component* mob : Mobs()) HitMonster(mob);
        }

        LinePool playerTracers;
        LinePool playerBoxes;
        LinePool mobTracers;
        LinePool mobBoxes;

        std::vector<Vector3> Targets(bool mobs) {
            std::vector<Vector3> result;
            const Vector3 origin = player->Head()->GetPosition();
            const auto add = [&](::Transform* transform) {
                if (!transform || !transform->Alive()) return;
                const Vector3 position = transform->GetPosition();
                if (Vector3::Distance(origin, position) <= Options::espRange.Float()) result.push_back(position);
            };
            if (mobs) {
                for (::Component* mob : Mobs()) add(mob->GetTransform());
            } else {
                for (NetPlayer* other : Others()) add(other->Part("head"));
            }
            return result;
        }

        void Tracers(LinePool& pool, bool mobs) {
            pool.Begin();
            const Vector3 start = player->RightHand()->GetPosition();
            for (const Vector3& target : Targets(mobs)) pool.Draw({start, target}, EspColour(mobs));
            pool.End();
        }

        void Boxes(LinePool& pool, bool mobs) {
            pool.Begin();
            for (const Vector3& target : Targets(mobs)) {
                const float low = mobs ? 0.0f : -0.7f;
                const float high = mobs ? 1.2f : 0.25f;
                const auto corner = [&](float x, float y, float z) { return target + Vector3(x * 0.3f, y, z * 0.3f); };
                pool.Draw({corner(-1, low, -1), corner(1, low, -1), corner(1, low, 1), corner(-1, low, 1), corner(-1, low, -1),
                           corner(-1, high, -1), corner(1, high, -1), corner(1, low, -1), corner(1, high, -1), corner(1, high, 1),
                           corner(1, low, 1), corner(1, high, 1), corner(-1, high, 1), corner(-1, low, 1), corner(-1, high, 1),
                           corner(-1, high, -1)}, EspColour(mobs));
            }
            pool.End();
        }

        double nextList = 0.0;
    }

    std::vector<::Component*> Creatures() { return Mobs(); }

    std::vector<NetPlayer*> OtherPlayers() { return Others(); }

    bool NoclipActive() { return noclipActive; }

    bool CanHitMonsters() { return HasMethod("MobController", "RPC_Hit", 4) || HasMethod("MobController", "RPC_Hit", 2); }

    void HitMonster(::Component* mob) {
        static BNM::Method<void> method = MobType().GetMethod("RPC_Hit", {"damage", "point", "isCritical", "playerId"});
        static BNM::Method<void> older = MobType().GetMethod("RPC_Hit", {"damage", "point"});
        static BNM::Method<int> own = NetPlayer::Type().GetMethod("get_localPlayerID", 0);
        const Vector3 point = mob->GetTransform()->GetPosition();
        if (method.IsValid()) method[mob](999999, point, false, own.IsValid() ? own() : -1);
        else if (older.IsValid()) older[mob](999999, point);
    }

    void Register() {
        using namespace Registry;
        AddToggle(Category::kFlying, "Joystick Fly", "Left stick moves, right stick goes up and down", JoystickFly);
        AddToggle(Category::kFlying, "Velo Fly", "Hold A to accelerate where your right hand points", VeloFly);
        AddToggle(Category::kFlying, "Head Fly", "Hold X to fly where you look", HeadFly, {}, {}, {"Dash", "Sound Button"});
        AddToggle(Category::kFlying, "Iron Man", "Hold the grips to thrust away from your palms", IronMan);
        AddToggle(Category::kFlying, "Up & Down", "Right trigger goes up, left trigger goes down", UpAndDown, {}, {}, {"Web Shooters"});
        AddToggle(Category::kSpeed, "Dash", "Press X to dash where you look", Dash);
        AddToggle(Category::kClimbing, "Platforms", "Hold a grip to stand on air", Platforms, {}, ClearPlatforms, {"Frozone"});
        AddToggle(Category::kClimbing, "Frozone", "Hold a grip to leave an ice trail", Frozone);
        AddToggle(Category::kMovement, "Noclip", "Hold B to pass through the map", [] { SetNoclip(input.now.b); }, {}, [] { SetNoclip(false); });
        AddToggle(Category::kSpeed, "Speed Boost", "Raises your jump speed", [] { speedFields.Apply(Options::speedMultiplier.Float()); }, {},
                  [] { speedFields.Restore(); }, {"Grip Speed Boost"});
        AddToggle(Category::kSpeed, "Grip Speed Boost", "Speed boost while the right grip is held",
                  [] { gripFields.Apply(input.now.rightGrip ? Options::speedMultiplier.Float() : 1.0f); }, {}, [] { gripFields.Restore(); });
        AddToggle(Category::kMovement, "Gravity Modifier", "Uses the gravity picked in Movement Settings", GravityModifier, {},
                  [] { gravityHold.Restore(); }, {"Spider Walk"});
        AddToggle(Category::kClimbing, "Spider Walk", "Gravity follows the last surface you touched", SpiderWalk, {}, [] { spiderHold.Restore(); });
        AddToggle(Category::kClimbing, "Wall Assist", "Hold grip on a wall to be pulled towards it", WallAssist);
        AddToggle(Category::kSpeed, "Pull Mod", "Hold grip while pushing off to go further", PullMod);
        AddToggle(Category::kClimbing, "No Slip", "Your hands never slide", [] { slipFields.Apply(0.0f); }, {}, [] { slipFields.Restore(); });
        AddToggle(Category::kSelf, "Long Arms", "Uses the arm length from Yourself Settings", LongArms, {}, RestoreArms, {"Size Changer"});
        Size::Register();
        AddToggle(Category::kSpeed, "Time Changer", "Uses the time scale from Movement Settings",
                  [] { ::Time::SetTimeScale(Options::timeScale.Float()); }, {}, [] { ::Time::SetTimeScale(1.0f); });
        AddToggle(Category::kSpeed, "Slow Time", "Caps your own speed at 1.5 m/s", SlowTime);
        AddToggle(Category::kSelf, "Punch Mod", "Other players can punch you around", PunchMod, {}, [] { punchHands.clear(); });
        AddToggle(Category::kTeleport, "Ender Pearl", "Hold right grip, throw, and teleport where it lands", EnderPearl, {}, ClearPearl);
        AddToggle(Category::kMovement, "Web Shooters", "Hold a trigger to swing from a web", WebShooters, {}, ClearWebs);

        const auto addGun = [](const char* category, const char* name, const char* description, Gun& gun, float delay, Gun::Action action) {
            AddToggle(category, name, description, [&gun, delay, action] { gun.Tick(delay == kSpawnRate ? ItemMods::SpawnDelay() : delay, action); }, {}, [&gun] { gun.Hide(); }, kGunNames);
        };
        addGun(Category::kFun, "Blank Gun", "Shows the gun without doing anything", blankGun, -1.0f, [](const RaycastHit&) {});
        addGun(Category::kTeleport, "Teleport Gun", "Grip to aim, trigger to teleport there", teleportGun, -1.0f,
               [](const RaycastHit& hit) { player->Teleport(hit.point + hit.normal * 0.5f); });
        addGun(Category::kFlying, "Fly Towards Gun", "Grip to aim, hold trigger to fly there", flyGun, 0.0f, [](const RaycastHit& hit) {
            const Vector3 path = hit.point - player->Body()->GetTransform()->GetPosition();
            if (path.magnitude() > 0.5f) player->Rigid()->SetVelocity(Vector3::Normalize(path) * Options::flySpeed.Float());
        });
        addGun(Category::kSpawnItems, "Item Gun", "Spawns the item picked in Item Settings", itemGun, kSpawnRate,
               [](const RaycastHit& hit) { SpawnPickedItem(hit.point + kUp * 0.2f); });
        addGun(Category::kMonsters, "Monster Gun", "Spawns the monster picked in Item Settings", mobGun, kSpawnRate,
               [](const RaycastHit& hit) { SpawnPickedMonster(hit.point); });
        addGun(Category::kFun, "Effect Gun", "Plays the effect picked in Item Settings", effectGun, 0.2f,
               [](const RaycastHit& hit) { PlayEffect(Effect(), hit.point, Quaternion()); });

        AddButton(Category::kSpawnItems, "Spawn Item", "Spawns the picked item at your right hand",
                  [] { SpawnPickedItem(player->RightHand()->GetPosition()); });
        AddButton(Category::kMonsters, "Spawn Monster", "Spawns the picked monster in front of you", [] {
            SpawnPickedMonster(player->Head()->GetPosition() + Flat(player->Head()->GetForward()) * 3.0f);
        });
        AddButton(Category::kPowers, "Hollow Purple", "Red and blue balls merge into a purple ball that shoots forward", HollowPurple::Cast)
                .supported = HollowPurple::Supported;
        AddButton(Category::kSelf, "Give Self Money", "Adds 999999 to your own money", [] { AddMoney(999999); });
        AddButton(Category::kMonsters, "Kill All Monsters", "Kills every monster on the map", KillMonsters);
        AddToggle(Category::kMonsters, "Rainbow Monsters", "Cycles the color of every monster", RainbowMonsters);
        AddToggle(Category::kFun, "Hand Effects", "Hold right grip to play the picked effect", HandEffects);
        AddToggle(Category::kFun, "Sound Button", "Press X to play a sound", SoundButton, {}, {}, {"Dash"});

        Movement::Register();
        Travel::Register();
        Survival::Register();
        Vision::Register();
        Tags::Register();
        QuickWheel::Register();
        Rig::Register();
        Loot::Register();
        Kits::Register();
        Prefabs::Register();
        Weapons::Register();
        Protection::Register();
        ItemMods::Register();
        Giveaway::Register();
        Projectiles::Register();
        Domain::Register();
        BlackHole::Register();
        AirStrike::Register();
        Builder::Register();
        Goop::Register();
        Emotes::Register();
        BurgerBot::Register();
        Experimental::Register();
        BotWalk::Register();
        Dumper::Register();
        MenuUsers::Register();
        VoiceChanger::Register();
        ItemWeight::Register();

        AddToggle(Category::kEsp, "Player Tracers", "Lines from your hand to every player", [] { Tracers(playerTracers, false); }, {}, [] { playerTracers.Clear(); });
        AddToggle(Category::kEsp, "Player Boxes", "Boxes around every player", [] { Boxes(playerBoxes, false); }, {}, [] { playerBoxes.Clear(); });
        AddToggle(Category::kEsp, "Monster Tracers", "Lines from your hand to every monster", [] { Tracers(mobTracers, true); }, {}, [] { mobTracers.Clear(); });
        AddToggle(Category::kEsp, "Monster Boxes", "Boxes around every monster", [] { Boxes(mobBoxes, true); }, {}, [] { mobBoxes.Clear(); });

        const auto needs = [](std::initializer_list<const char*> names, std::function<bool()> test) {
            for (const auto& mod : Registry::Mods()) {
                for (const char* name : names) if (mod->name == name) mod->supported = test;
            }
        };
        needs({"No Slip"}, [] { return HasField("GorillaLocomotion", "defaultSlideFactor"); });
        needs({"Time Changer"}, [] { return ::Time::TimeScaleSetter().Usable(); });
        needs({"Item Gun", "Spawn Item"}, [] { return HasMethod("PrefabGenerator", "SpawnItem", 5) || HasMethod("PrefabGenerator", "SpawnItem", 4); });
        needs({"Monster Gun", "Spawn Monster"}, Monsters::CanSpawn);
        needs({"Effect Gun", "Hand Effects"}, [] { return HasMethod("ParticleManager", "Play", 5); });
        needs({"Sound Button"}, [] { return HasMethod("SFXManager", "PlaySFXNetworked", 4); });
        needs({"Give Self Money"}, [] { return HasMethod("GameManager", "AddPlayerMoney", 1); });
        needs({"Kill All Monsters"}, CanHitMonsters);
        needs({"Rainbow Monsters"}, [] { return HasMethod("MobController", "RPC_SetColorHSV", 4); });
        needs({"Monster Tracers", "Monster Boxes"}, [] { return MobType().IsValid(); });
    }

    void UpdatePlayers() {
        const double now = Runtime::Now();
        if (now < nextList) return;
        nextList = now + 1.0;
        const std::vector<NetPlayer*> others = Others();
        MenuUsers::Update(others);
        BurgerBot::Update(others);
        std::vector<PlayerEntry> entries;
        const Vector3 origin = player->Head()->GetPosition();
        for (NetPlayer* other : others) {
            ::Transform* head = other->Part("head");
            if (!head || !head->Alive()) continue;
            const Vector3 position = head->GetPosition();
            entries.push_back({other->DisplayName(), Vector3::Distance(origin, position), {position.x, position.y, position.z}, MenuUsers::Role(other)});
        }
        Runtime::SetPlayers(std::move(entries));
    }

    void TeleportTo(float x, float y, float z) { player->Teleport(Vector3(x, y, z)); }
}
