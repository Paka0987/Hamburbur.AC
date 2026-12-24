#include "ItemMods.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Data.hpp"
#include "Gun.hpp"
#include "LinePool.hpp"
#include "Prefabs.hpp"
#include "SpawnGuard.hpp"
#include "SpawnPace.hpp"
#include "Weapons.hpp"

#include <android/log.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <exception>
#include <list>
#include <optional>
#include <random>

namespace Hamburbur::ItemMods {
    using namespace Game;

    namespace {
        const Vector3 kUp(0.0f, 1.0f, 0.0f);

        constexpr float kMostPerSecond = static_cast<float>(SpawnPace::kMostPerSecond);
        constexpr int kAtOnce = 10;
        constexpr int kLayer = 25;
        constexpr std::size_t kMostKept = 250;
        constexpr std::size_t kMostTurns = 4;

        struct Paint {
            std::uint8_t hue = 0;
            std::int8_t strength = 0;
        };

        struct Look {
            std::optional<Paint> paint;
            std::optional<float> size;
        };

        struct Pending {
            Ref<::Component> item;
            Look look;
            double ready = 0.0;
            double expires = 0.0;
        };

        std::list<Pending> waiting;
        std::list<Ref<::Component>> loose;
        std::list<Ref<::Component>> kept;

        struct Turn {
            int next = 0;
            int count = 0;
            double gap = 0.0;
            std::function<bool(int)> spawn;
        };

        std::deque<Turn> turns;
        double nextTurn = 0.0;

        struct Shot {
            Ref<::Component> object;
            double born = 0.0;
        };

        struct ShotReport {
            int launched = 0;
            int refused = 0;
            int cleared = 0;
            int gone = 0;
            double shortest = 0.0;
            double since = 0.0;
        };

        std::list<Shot> shots;
        ShotReport report;
        Mod* colourSpawned = nullptr;
        Mod* resizeSpawned = nullptr;
        Mod* randomSpawned = nullptr;
        double nextWarning = 0.0;
        double nextBusy = 0.0;

        BNM::Class ObjectType() {
            static BNM::Class type = Find("GrabbableObject");
            return type;
        }

        BNM::Class ItemType() {
            static BNM::Class type = Find("GrabbableItem");
            return type;
        }

        BNM::Method<BNM::Structures::Mono::String*>& ItemIdGetter() {
            static BNM::Method<BNM::Structures::Mono::String*> method = ItemType().GetMethod("get_itemID", 0);
            return method;
        }

        int Between(int low, int high) {
            static std::mt19937 engine{std::random_device{}()};
            return std::uniform_int_distribution<int>(std::min(low, high), std::max(low, high))(engine);
        }

        const std::string& RandomId() {
            const auto pick = [] { return static_cast<std::size_t>(Between(0, static_cast<int>(Data::items.size()) - 1)); };
            std::size_t index = pick();
            for (int tries = 0; tries < 20 && SpawnGuard::Blocked(Data::items[index]); ++tries) index = pick();
            return Data::items[index];
        }
        const std::string& PickedId() { return Data::items[Options::item.Int()]; }

        Paint PickedPaint() {
            return {static_cast<std::uint8_t>(Options::itemHue.Int()), static_cast<std::int8_t>(Options::itemSaturation.Int() * 127 / 100)};
        }

        float PickedSize() { return Options::itemSize.Float() / 100.0f; }

        Look RandomLook() {
            Look look;
            look.paint = Paint{static_cast<std::uint8_t>(Between(0, 255)), static_cast<std::int8_t>(Between(60, 127))};
            look.size = static_cast<float>(Between(Options::randomSmallest.Int(), Options::randomLargest.Int())) / 100.0f;
            return look;
        }

        Look SpawnLook() {
            if (randomSpawned && randomSpawned->enabled.load()) return RandomLook();
            Look look;
            if (colourSpawned && colourSpawned->enabled.load()) look.paint = PickedPaint();
            if (resizeSpawned && resizeSpawned->enabled.load()) look.size = PickedSize();
            return look;
        }

        ::Component* Grabbable(::Component* item) {
            if (!item || !item->Alive()) return nullptr;
            ::Component* object = item->GetComponent(ObjectType().GetMonoType());
            if (!object || !object->Alive()) object = item->GetComponentInChildren(ObjectType().GetMonoType(), true);
            return object && object->Alive() ? object : nullptr;
        }

        bool Apply(::Component* item, const Look& look) {
            static BNM::Method<void> setHue = ObjectType().GetMethod("set_colorHue", 1);
            static BNM::Method<void> setStrength = ObjectType().GetMethod("set_colorSaturation", 1);
            static BNM::Method<void> hueChanged = ObjectType().GetMethod("HandleColorHueChanged", 0);
            static BNM::Method<void> strengthChanged = ObjectType().GetMethod("HandleColorSaturationChanged", 0);
            static BNM::Method<void> setSize = ObjectType().GetMethod("SetNormalizedScaleModifier", 1);
            static BNM::Method<void> sizeChanged = ObjectType().GetMethod("HandleScaleChanged", 0);
            ::Component* object = Grabbable(item);
            if (!object || !Prefabs::Mine(object)) return false;
            if (look.paint) {
                setHue[object](static_cast<BNM::Types::byte>(look.paint->hue));
                setStrength[object](static_cast<BNM::Types::sbyte>(look.paint->strength));
                if (hueChanged.IsValid()) hueChanged[object]();
                if (strengthChanged.IsValid()) strengthChanged[object]();
            }
            if (look.size) {
                setSize[object](std::clamp(*look.size, -1.0f, 1.0f));
                if (sizeChanged.IsValid()) sizeChanged[object]();
            }
            return true;
        }

        Look Current(::Component* item) {
            static BNM::Method<BNM::Types::byte> hue = ObjectType().GetMethod("get_colorHue", 0);
            static BNM::Method<BNM::Types::sbyte> strength = ObjectType().GetMethod("get_colorSaturation", 0);
            static BNM::Method<BNM::Types::sbyte> size = ObjectType().GetMethod("get_scaleModifier", 0);
            Look look;
            ::Component* object = Grabbable(item);
            if (!object) return look;
            if (hue.IsValid() && strength.IsValid()) {
                look.paint = Paint{static_cast<std::uint8_t>(hue[object]()), static_cast<std::int8_t>(strength[object]())};
            }
            if (size.IsValid()) look.size = static_cast<float>(static_cast<std::int8_t>(size[object]())) / 127.0f;
            return look;
        }

        ::Component* SpawnWith(const std::string& id, Vector3 position, Quaternion rotation, const Look& look) {
            auto* item = reinterpret_cast<::Component*>(SpawnItem(id, position, rotation));
            const double now = Runtime::Now();
            if (!item || !item->Alive()) {
                if (now >= nextWarning && !SpawnGuard::Blocked(id)) {
                    nextWarning = now + 3.0;
                    Runtime::Notify("Could not spawn " + id, "Join a room first");
                }
                return nullptr;
            }
            if (look.paint || look.size) {
                Pending& entry = waiting.emplace_back();
                entry.item.Set(item);
                entry.look = look;
                entry.ready = now + 0.05;
                entry.expires = now + 1.0;
            }
            return item;
        }

        bool IsHeld(::Component* item) {
            if (!Weapons::CanSeeHeldItems()) return false;
            ::Component* object = Grabbable(item);
            return object && (object == Weapons::HeldItem(true) || object == Weapons::HeldItem(false));
        }

        void Keep(std::list<Ref<::Component>>& items, ::Component* item, std::size_t most) {
            for (auto entry = items.begin(); entry != items.end();) {
                if (entry->Get()) {
                    ++entry;
                    continue;
                }
                entry->Set(nullptr);
                entry = items.erase(entry);
            }
            items.emplace_back().Set(item);
            for (int removed = 0; items.size() > most && removed < 4; ++removed) {
                ::Component* oldest = items.front().Get();
                if (oldest && !IsHeld(oldest)) Prefabs::Remove(oldest);
                items.front().Set(nullptr);
                items.pop_front();
            }
        }

        void KeepLoose(::Component* item) { Keep(loose, item, static_cast<std::size_t>(std::max(Options::itemLimit.Int(), Options::spawnAmount.Int()))); }

        void KeepShot(::Component* object) {
            Shot& shot = shots.emplace_back();
            shot.object.Set(object);
            shot.born = Runtime::Now();
            ++report.launched;
        }

        void ReportShots(double now) {
            if (now - report.since < 5.0) return;
            if (report.launched || report.refused || report.cleared || report.gone) {
                __android_log_print(ANDROID_LOG_INFO, "Hamburbur", "projectiles: %d launched, %d refused, %d cleared by menu, %d gone by themselves (shortest %.2f s), %d left",
                                    report.launched, report.refused, report.cleared, report.gone, report.shortest, static_cast<int>(shots.size()));
            }
            report = {};
            report.since = now;
        }

        void ClearShots() {
            const double now = Runtime::Now();
            std::size_t extra = shots.size() - std::min(shots.size(), static_cast<std::size_t>(Options::projectileLimit.Int()));
            for (auto shot = shots.begin(); shot != shots.end();) {
                ::Component* object = shot->object.Get();
                const double age = now - shot->born;
                if (object && extra == 0 && age < Options::projectileLife.Float()) {
                    ++shot;
                    continue;
                }
                if (object) {
                    if (!IsHeld(object)) Prefabs::Remove(object);
                    ++report.cleared;
                } else {
                    report.shortest = report.gone ? std::min(report.shortest, age) : age;
                    ++report.gone;
                }
                if (extra > 0) --extra;
                shot->object.Set(nullptr);
                shot = shots.erase(shot);
            }
            ReportShots(now);
        }

        ::Component* SpawnLoose(const std::string& id, Vector3 position, const Look& look) {
            ::Component* item = SpawnWith(id, position, Quaternion(), look);
            if (item) KeepLoose(item);
            return item;
        }

        Vector3 InFront(float distance) {
            ::Transform* head = player->Head();
            Vector3 forward = head->GetForward();
            forward.y = 0.0f;
            forward = forward.sqrMagnitude() > 0.0001f ? Vector3::Normalize(forward) : Vector3(0.0f, 0.0f, 1.0f);
            return head->GetPosition() + forward * distance;
        }

        Vector3 Spread(int index) {
            const float angle = static_cast<float>(index) * 2.4f;
            const float radius = 0.2f * std::sqrt(static_cast<float>(index));
            return Vector3(std::cos(angle) * radius, 0.0f, std::sin(angle) * radius);
        }

        void RandomItem() {
            const std::string& id = RandomId();
            if (SpawnWith(id, InFront(0.8f), Quaternion(), RandomLook())) Runtime::Notify("Random Item", id);
        }

        void Batch(bool random) {
            const Vector3 centre = InFront(1.2f);
            const std::string picked = PickedId();
            SpawnInTurn(Options::itemAmount.Int(), [centre, picked, random](int index) {
                ::Component* item = SpawnWith(random ? RandomId() : picked, centre + Pile(index), Quaternion(), random ? RandomLook() : SpawnLook());
                if (item) Keep(kept, item, kMostKept);
                return item != nullptr;
            });
        }

        Mod* rain = nullptr;
        double nextDrop = 0.0;

        void ItemRain() {
            const double now = Runtime::Now();
            if (now < nextDrop) return;
            nextDrop = now + SpawnDelay();
            const Vector3 head = player->Head()->GetPosition();
            const float angle = static_cast<float>(Between(0, 359)) * 0.0174533f;
            const float radius = static_cast<float>(Between(10, 30)) * 0.1f;
            RaycastHit hit;
            const float height = Raycast(head, kUp, hit, 4.5f, kMapLayers) ? std::max(hit.distance - 0.5f, 0.2f) : 4.0f;
            const Vector3 centre = head + Vector3(std::cos(angle) * radius, height, std::sin(angle) * radius);
            SpawnInTurn(Options::spawnAmount.Int(), [centre](int index) { return rain->enabled.load() && SpawnLoose(RandomId(), centre + Spread(index % kLayer), RandomLook()); });
        }

        double nextLaunch = 0.0;

        void Launch(bool random) {
            const double now = Runtime::Now();
            if (!input.now.rightGrip || !input.now.rightTrigger || now < nextLaunch) return;
            nextLaunch = now + SpawnDelay();
            SpawnInTurn(Options::spawnAmount.Int(), [random](int index) {
                if (!input.now.rightGrip || !input.now.rightTrigger) return false;
                ::Transform* hand = player->RightHand();
                const Vector3 direction = hand->GetForward();
                const Vector3 position = hand->GetPosition() + direction * 0.4f + Spread(index % kAtOnce);
                ::Component* item = SpawnLoose(random ? RandomId() : PickedId(), position, random ? RandomLook() : SpawnLook());
                if (item) Push(item, direction * Options::launchSpeed.Float());
                return item != nullptr;
            });
        }

        template <typename Action>
        void ForHeld(const char* title, Action action) {
            bool found = false;
            for (bool left : {true, false}) {
                ::Component* item = Weapons::HeldItem(left);
                if (!item || !item->Alive()) continue;
                found = true;
                action(item);
            }
            if (!found) Runtime::Notify(title, "Hold an item first");
        }

        template <typename Action>
        void ForSpawned(const char* title, Action action) {
            int count = 0;
            for (::Component* object : Prefabs::Tracked()) if (Grabbable(object)) action(object, count++);
            if (count == 0) Runtime::Notify(title, "You have not spawned any items");
        }

        void Duplicate() {
            ForHeld("Duplicate Held Item", [](::Component* held) {
                ::Component* item = held->GetComponent(ItemType().GetMonoType());
                BNM::Structures::Mono::String* id = item && item->Alive() ? ItemIdGetter()[item]() : nullptr;
                if (id) SpawnWith(id->str(), InFront(0.6f), Quaternion(), Current(held));
                else Runtime::Notify("Duplicate Held Item", "This can't be copied");
            });
        }

        double nextRainbow = 0.0;

        void RainbowHeld() {
            const double now = Runtime::Now();
            if (now < nextRainbow) return;
            nextRainbow = now + 0.1;
            Look look;
            look.paint = Paint{static_cast<std::uint8_t>(std::fmod(now * 64.0, 256.0)), 127};
            for (bool left : {true, false}) if (::Component* item = Weapons::HeldItem(left)) Apply(item, look);
        }

        struct Edit {
            void* item = nullptr;
            float size = 0.0f;
            float hue = 0.0f;
        };
        std::array<Edit, 2> edits;
        double nextEdit = 0.0;

        void StickEditor() {
            const double now = Runtime::Now();
            if (std::fabs(input.rightY) < 0.4f || now < nextEdit) return;
            nextEdit = now + 0.05;
            for (bool left : {true, false}) {
                Edit& edit = edits[left ? 0 : 1];
                ::Component* item = Weapons::HeldItem(left);
                if (!item || !item->Alive()) {
                    edit.item = nullptr;
                    continue;
                }
                if (edit.item != item) {
                    const Look current = Current(item);
                    edit = {item, current.size.value_or(0.0f), current.paint ? static_cast<float>(current.paint->hue) : 0.0f};
                }
                Look look;
                if (input.now.x) {
                    edit.hue = std::fmod(edit.hue + input.rightY * 5.0f + 256.0f, 256.0f);
                    look.paint = Paint{static_cast<std::uint8_t>(edit.hue), 127};
                } else {
                    edit.size = std::clamp(edit.size + input.rightY * 0.04f, -1.0f, 1.0f);
                    look.size = edit.size;
                }
                Apply(item, look);
            }
        }

        LinePool finderLines;
        std::deque<Ref<::Component>> matches;
        double nextFind = 0.0;

        void ForgetMatches() {
            for (auto& match : matches) match.Set(nullptr);
            matches.clear();
        }

        void ItemFinder() {
            const double now = Runtime::Now();
            if (now >= nextFind) {
                nextFind = now + 2.0;
                ForgetMatches();
                const std::string& wanted = PickedId();
                for (UnityObject* object : Objects(ItemType())) {
                    auto* item = reinterpret_cast<::Component*>(object);
                    if (!item || !item->Alive()) continue;
                    BNM::Structures::Mono::String* id = ItemIdGetter()[item]();
                    if (id && id->str() == wanted) matches.emplace_back().Set(item);
                }
            }
            finderLines.Begin();
            const Vector3 start = player->RightHand()->GetPosition();
            for (const auto& match : matches) {
                ::Component* item = match.Get();
                if (!item) continue;
                const Vector3 position = item->GetTransform()->GetPosition();
                if (Vector3::Distance(start, position) <= Options::espRange.Float()) finderLines.Draw({start, position}, ThemeColour());
            }
            finderLines.End();
        }

        void StopFinder() {
            finderLines.Clear();
            ForgetMatches();
            nextFind = 0.0;
        }

        void BringItems() {
            static BNM::Method<void> teleport = ObjectType().GetMethod("Teleport", {"position"});
            const Vector3 centre = InFront(1.2f);
            ForSpawned("Bring My Items", [&](::Component* item, int index) {
                if (Prefabs::Mine(item) && !IsHeld(item)) teleport[Grabbable(item)](centre + Spread(index));
            });
        }

        Gun randomGun;

        bool CanEditHeld() { return CanEdit() && Weapons::CanSeeHeldItems(); }
        bool CanReadId() { return HasMethod("GrabbableItem", "get_itemID", 0); }
    }

    static void SpawnTurns(double now) {
        nextTurn = std::max(nextTurn, now - 0.1);
        for (int spawned = 0; spawned < 2 && !turns.empty() && now >= nextTurn && SpawnPace::Ready(); ++spawned) {
            Turn& turn = turns.front();
            nextTurn += turn.gap;
            bool more = false;
            try {
                more = turn.spawn(turn.next++);
            } catch (const std::exception&) {
            }
            if (!more || turn.next >= turn.count) turns.pop_front();
        }
    }

    std::optional<Style> Describe(::Component* held) {
        if (!CanReadId()) return std::nullopt;
        ::Component* item = held->GetComponent(ItemType().GetMonoType());
        BNM::Structures::Mono::String* id = item && item->Alive() ? ItemIdGetter()[item]() : nullptr;
        if (!id) return std::nullopt;
        const Look look = Current(held);
        Style style;
        style.id = id->str();
        if (look.paint) {
            style.hue = look.paint->hue;
            style.strength = look.paint->strength;
        }
        style.size = look.size.value_or(0.0f);
        return style;
    }

    float SpawnDelay() {
        const float amount = static_cast<float>(Options::spawnAmount.Int());
        return std::max(1.0f / Options::spawnSpeed.Float(), amount / kMostPerSecond);
    }

    Vector3 Pile(int index) { return Spread(index % kLayer) + kUp * (0.3f * static_cast<float>(index / kLayer % 3)); }

    void SpawnInTurn(int count, const std::function<bool(int)>& spawn, float perSecond, int atOnce) {
        int next = 0;
        while (next < std::min(count, atOnce) && SpawnPace::Ready()) if (!spawn(next++)) return;
        if (next >= count) return;
        if (turns.size() >= kMostTurns) {
            if (Runtime::Now() < nextBusy) return;
            nextBusy = Runtime::Now() + 3.0;
            return Runtime::Notify("Still spawning", "Wait until the last ones are out");
        }
        turns.push_back({next, count, 1.0 / perSecond, spawn});
    }

    void StopSpawning() { turns.clear(); }

    void SpawnMany(float spacing, const std::function<::Component*(Vector3)>& spawn, bool projectiles) {
        SpawnInTurn(Options::spawnAmount.Int(), [spacing, spawn, projectiles](int index) {
            const Vector3 offset = spacing < 0.3f ? Pile(index) : Spread(projectiles ? index % kLayer : index) * (spacing / 0.2f);
            ::Component* object = spawn(offset);
            if (!object || !object->Alive()) {
                report.refused += projectiles;
                return false;
            }
            if (projectiles) KeepShot(object);
            else KeepLoose(object);
            return true;
        });
    }

    void Hold(::Component* object, bool many) {
        if (many) Keep(kept, object, kMostKept);
        else KeepLoose(object);
    }

    void HoldShot(::Component* object) { KeepShot(object); }

    void Despawn(::Component* object) {
        static BNM::Method<void> despawn = ObjectType().GetMethod("Despawn", {"despawnStuckChildren"});
        static BNM::Method<void> older = ObjectType().GetMethod("Despawn", 0);
        ::Component* item = Grabbable(object);
        if (!item) return;
        if (despawn.IsValid()) despawn[item](false);
        else if (older.IsValid()) older[item]();
    }

    void Push(::Component* object, Vector3 velocity) {
        auto* body = reinterpret_cast<::Rigidbody*>(object->GetComponentInChildren(::Rigidbody::GetType(), true));
        if (!body || !body->Alive()) return;
        body->SetIsKinematic(false);
        body->SetVelocity(velocity);
    }

    bool CanSpawn() { return HasMethod("PrefabGenerator", "SpawnItem", 5) || HasMethod("PrefabGenerator", "SpawnItem", 4); }

    bool CanEdit() {
        return HasMethod("GrabbableObject", "set_colorHue", 1) && HasMethod("GrabbableObject", "set_colorSaturation", 1)
                && HasMethod("GrabbableObject", "SetNormalizedScaleModifier", 1);
    }

    ::Component* SpawnStyled(const std::string& id, Vector3 position, Quaternion rotation, int hue, int strength, float size) {
        return SpawnWith(id, position, rotation, {Paint{static_cast<std::uint8_t>(hue), static_cast<std::int8_t>(strength)}, size});
    }

    ::Component* Spawn(const std::string& id, Vector3 position, Quaternion rotation) { return SpawnWith(id, position, rotation, SpawnLook()); }

    void Tick() {
        ClearShots();
        const double now = Runtime::Now();
        SpawnTurns(now);
        for (auto entry = waiting.begin(); entry != waiting.end();) {
            if (now < entry->ready) {
                ++entry;
                continue;
            }
            bool finished = now >= entry->expires;
            try {
                ::Component* item = entry->item.Get();
                finished = !item || !CanEdit() || Apply(item, entry->look) || finished;
            } catch (const std::exception&) {
                finished = true;
            }
            if (!finished) {
                ++entry;
                continue;
            }
            entry->item.Set(nullptr);
            entry = waiting.erase(entry);
        }
    }

    void Register() {
        using namespace Registry;

        AddButton(Category::kSpawnItems, "Random Item", "Spawns a random item with a random size and color", RandomItem).supported = CanSpawn;
        AddButton(Category::kSpawnItems, "Random Item Batch", "Spawns several random items at once", [] { Batch(true); }).supported = CanSpawn;
        AddToggle(Category::kSpawnItems, "Random Item Gun", "Shoots random items with random sizes and colors where you aim", [] {
            randomGun.Tick(SpawnDelay(), [](const RaycastHit& hit) {
                SpawnMany(0.2f, [place = hit.point + kUp * 0.2f](Vector3 offset) { return SpawnWith(RandomId(), place + offset, Quaternion(), RandomLook()); });
            });
        }, {}, [] { randomGun.Hide(); }, kGunNames).supported = CanSpawn;
        AddToggle(Category::kSpawnItems, "Random Item Launcher", "Hold right grip and trigger to shoot random items", [] { Launch(true); }, {}, {}, kGunNames)
                .supported = CanSpawn;
        rain = &AddToggle(Category::kSpawnItems, "Item Rain", "Random items fall around you", ItemRain);
        rain->supported = CanSpawn;

        std::vector<std::string> launcherClashes = kGunNames;
        launcherClashes.push_back("Random Item Launcher");
        AddToggle(Category::kSpawnItems, "Item Launcher", "Hold right grip and trigger to shoot the picked item", [] { Launch(false); }, {}, {}, launcherClashes)
                .supported = CanSpawn;
        AddButton(Category::kSpawnItems, "Picked Item Batch", "Spawns several of the picked item at once", [] { Batch(false); }).supported = CanSpawn;

        Mod& colour = AddToggle(Category::kEditItems, "Color Spawned Items", "Items you spawn get the color from Item Settings", [] {});
        Mod& resize = AddToggle(Category::kEditItems, "Resize Spawned Items", "Items you spawn get the size from Item Settings", [] {});
        Mod& random = AddToggle(Category::kEditItems, "Randomize Spawned Items", "Items you spawn get a random size and color", [] {}, {}, {},
                                {"Color Spawned Items", "Resize Spawned Items"});
        colourSpawned = &colour;
        resizeSpawned = &resize;
        randomSpawned = &random;
        for (Mod* mod : {colourSpawned, resizeSpawned, randomSpawned}) mod->supported = CanEdit;

        AddButton(Category::kEditItems, "Color Held Item", "Gives the item in your hand the color from Item Settings", [] {
            ForHeld("Color Held Item", [](::Component* item) { Apply(item, {PickedPaint(), {}}); });
        }).supported = CanEditHeld;
        AddButton(Category::kEditItems, "Resize Held Item", "Gives the item in your hand the size from Item Settings", [] {
            ForHeld("Resize Held Item", [](::Component* item) { Apply(item, {{}, PickedSize()}); });
        }).supported = CanEditHeld;
        AddButton(Category::kEditItems, "Randomize Held Item", "Random size and color for the item in your hand", [] {
            ForHeld("Randomize Held Item", [](::Component* item) { Apply(item, RandomLook()); });
        }).supported = CanEditHeld;
        AddButton(Category::kEditItems, "Reset Held Item", "Puts back the normal size and color", [] {
            ForHeld("Reset Held Item", [](::Component* item) { Apply(item, {Paint{}, 0.0f}); });
        }).supported = CanEditHeld;
        AddToggle(Category::kEditItems, "Stick Item Editor", "Right stick up and down resizes your held item, hold X to change color", StickEditor, {},
                  [] { edits = {}; }, {"Joystick Fly"}).supported = CanEditHeld;
        AddToggle(Category::kEditItems, "Rainbow Held Item", "Cycles the color of the item in your hand", RainbowHeld).supported = CanEditHeld;
        AddButton(Category::kEditItems, "Duplicate Held Item", "Copies the item in your hand with its size and color", Duplicate)
                .supported = [] { return CanSpawn() && CanReadId() && Weapons::CanSeeHeldItems(); };

        AddButton(Category::kEditItems, "Randomize My Items", "Random size and color for every item you spawned", [] {
            ForSpawned("Randomize My Items", [](::Component* item, int) { Apply(item, RandomLook()); });
        }).supported = CanEdit;
        AddButton(Category::kItems, "Bring My Items", "Teleports every item you spawned in front of you", BringItems)
                .supported = [] { return HasMethod("GrabbableObject", "Teleport", 1); };
        AddToggle(Category::kItems, "Item Finder", "Lines to every copy of the picked item on the map", ItemFinder, {}, StopFinder).supported = CanReadId;
    }
}
